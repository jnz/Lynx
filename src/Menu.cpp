#include "lynx.h"
#include <stdio.h>
#include <math.h>
#include <GL/glew.h>
#include <algorithm>
#include <vector>
#include "Menu.h"
#include "BSPLevel.h"
#include "Sound.h"
#include "Draw.h"
#include "Settings.h"
#include "ClientHUD.h"
#include "GameLogic.h"

//-Menu Global Stuff----------------------------------------------------

// The menu layout is defined in the

// All coordinates are set for a virtual screen, the real
// coordinates are calculated according to the current physical
// screen resolution. The menu is positioned in the center.

#define VIRTUAL_WIDTH  800.0f
#define VIRTUAL_HEIGHT 600.0f
#define MAX_PLAYER_NAME  15
#define MAX_PASSWORD     40
#define TEXT_FIELD_WIDTH 400.0f // longer texts are cut off
#define TEXT_FIELD_LEFT  45.0f  // inner part of serveraddr.tga
#define TEXT_FIELD_RIGHT 497.0f
#define TEXT_SIZE        44.0f
#define LABEL_SIZE       62.0f
#define BUTTON_HEIGHT    96.0f // of a label in the main menu, with some space around the text
#define SETTING_COLUMN   250.0f // the values are here

// Label and variable in the host menu
static const char* const FRIENDLYFIRE_ITEM[] = { "Friendly fire", "sv_friendlyfire" };
static const char* const REFLECT_ITEM[] = { "Reflect damage", "sv_friendlyfire_reflect" };

enum
{
    MENU_MAIN = 0,
    MENU_HOST,
    MENU_JOIN,
    MENU_CREDITS,
    MENU_SETTINGS,
    MENU_KEYS,
    MENU_LOADING,
    MENU_ERROR_SCREEN,
    MENU_COUNT // make this the last item
};

//----------------------------------------------------------------------

CMenu::CMenu(void)
{
    m_resman = new CResourceManager(NULL);

    m_visible = true;
    m_phy_width = 0;
    m_phy_height = 0;
    m_cur_menu = MENU_MAIN;
    m_cursor = 0;
    m_level = 0;
    m_waitkey = false;
    m_animation = 0.0f;
    m_cratevisible = false;
    m_cratevao = 0;
}

void CMenu::FindLevels()
{
    m_level = 0;
    m_levels = CBSPLevel::FindLevels();

    // Start with the level from the config file
    const auto iter = std::find(m_levels.begin(), m_levels.end(), DEFAULT_LEVEL);
    if(iter != m_levels.end())
        m_level = (int)(iter - m_levels.begin());
}

static int GetPercent(const std::string& name, const int default_value)
{
    return std::max(0, std::min(CLynx::cfg.GetVarAsInt(name, default_value), 100));
}

void CMenu::ChangeOption(const int step)
{
    if(!m_visible || m_waitkey)
        return;
    const menu_t& menu = m_menus[m_cur_menu];
    if(menu.items.empty())
        return;
    const menu_item_t& item = menu.items[m_cursor];
    if(item.type == MENU_CHOICE && !m_levels.empty())
    {
        const int count = (int)m_levels.size();
        m_level = (m_level + step + count) % count;
    }
    else if(item.type == MENU_SETTING && item.func == MENU_FUNC_CHANGE)
    {
        const std::string& name = item.fieldid;
        if(name == "m_sensitiviy")
        {
            const float old = CLynx::cfg.GetVarFloat(name, 3.0f)->value;
            char value[32];
            snprintf(value, sizeof(value), "%.1f", std::max(0.1f, std::min(floorf(old*10.0f + 0.5f)/10.0f + 0.1f*step, 20.0f)));
            CSettings::Set(name, value);
        }
        else if(name == "volume")
        {
            CSettings::Set(name, std::to_string(std::max(0, std::min(GetPercent(name, 80) + 5*step, 100))));
            CSound::UpdateVolume();
        }
        else if(name == "fov")
            CSettings::Set(name, std::to_string(std::max(FOV_MIN, std::min(CClientHUD::GetFOVSetting() + 5*step, FOV_MAX))));
        else if(name == "sv_friendlyfire")
        {
            char value[32];
            const int percent = (int)(100.0f*CGameLogic::GetFriendlyFire() + 0.5f);
            snprintf(value, sizeof(value), "%.1f", 0.1f*std::max(0, std::min(percent/10 + step, 10)));
            CSettings::Set(name, value);
        }
        else if(name == "blood")
            CSettings::Set(name, std::to_string((CSettings::GetBlood() + step + 3) % 3));
        else if(name == "graphics")
        {
            const int old = CSettings::GetGraphics();
            CSettings::SetGraphics(old == GRAPHICS_CUSTOM ? GRAPHICS_HIGH : (graphics_t)((old + step + GRAPHICS_COUNT) % GRAPHICS_COUNT));
            m_callback.menu_func_graphics();
        }
        else if(name != "playername") // on or off
        {
            const bool on = CLynx::cfg.GetVarAsInt(name, 0) == 0;
            CSettings::Set(name, on ? "1" : "0");
            if(name == "fullscreen")
                m_callback.menu_func_fullscreen(on);
            else if(name == "vsync")
                m_callback.menu_func_vsync(on);
        }
        else
            return;
    }
    else
        return;
    PlayMenuSound("change.ogg");
}

std::string CMenu::GetSettingText(const menu_item_t& item) const
{
    if(item.func == MENU_FUNC_BIND)
        return m_waitkey && &item == &m_menus[m_cur_menu].items[m_cursor] ? "press a key ..." :
               CSettings::GetKeyName(CSettings::GetKey((action_t)item.action));
    if(item.fieldid == "playername")
        return &item == &m_menus[m_cur_menu].items[m_cursor] ? CLynx::cfg.GetVarAsStr(item.fieldid, "") : // may be empty while typing
               CSettings::GetPlayerName();
    if(item.fieldid == "password")
        return std::string(CLynx::cfg.GetVarAsStr(item.fieldid, "").length(), '*');
    if(item.fieldid == "volume")
        return "< " + std::to_string(GetPercent(item.fieldid, 80)) + " % >";
    if(item.fieldid == "fov")
        return "< " + std::to_string(CClientHUD::GetFOVSetting()) + " >";
    if(item.fieldid == "sv_friendlyfire")
    {
        const int percent = (int)(100.0f*CGameLogic::GetFriendlyFire() + 0.5f);
        return percent > 0 ? "< " + std::to_string(percent) + " % >" : "< off >";
    }
    if(item.fieldid == "blood")
    {
        static const char* names[] = { "< none >", "< reduced >", "< normal >" };
        return names[CSettings::GetBlood()];
    }
    if(item.fieldid == "graphics")
    {
        static const char* names[] = { "< low >", "< medium >", "< high >", "< custom >" };
        return names[CSettings::GetGraphics()];
    }
    if(item.fieldid == "m_sensitiviy")
    {
        char value[32];
        snprintf(value, sizeof(value), "< %.1f >", CLynx::cfg.GetVarFloat(item.fieldid, 3.0f)->value);
        return value;
    }
    return CLynx::cfg.GetVarAsInt(item.fieldid, 0) ? "< on >" : "< off >";
}

void CMenu::OpenMenu(const int menu, const int cursor)
{
    m_cur_menu = menu;
    m_cursor = cursor;
    m_waitkey = false;
}

void CMenu::SetKey(const int key)
{
    if(!IsWaitingForKey())
        return;
    m_waitkey = false;
    if(CSettings::IsReserved(key)) // changed my mind
    {
        PlayMenuSound("back.ogg");
        return;
    }
    PlayMenuSound("change.ogg");
    CSettings::SetKey((action_t)m_menus[m_cur_menu].items[m_cursor].action, key);
}

CMenu::~CMenu(void)
{
    Unload();
}

void CMenu::Update(const float dt, const uint32_t ticks)
{
    if(!IsVisible())
        return;

    m_animation += dt * 25.0f; // magic menu animation speed in deg per sec.
    RenderGL();
    m_cratevisible = false;
}

static const vec3_t g_textcolor(0.88f, 0.88f, 0.88f), g_activecolor(1.0f, 0.82f, 0.25f); // the background is black and red

void CMenu::DrawLabel(const menu_item_t& item) const
{
    const float size = std::min(LABEL_SIZE, item.bitmap.height);
    DrawFontVirtual(item.text, item.x + 14.0f, item.y + 0.5f*(item.bitmap.height - size), size, g_textcolor, false);
}

void CMenu::DrawMenu() const
{
    // Darker, if the game is behind the menu
    if(!m_cratevisible)
        DrawRect(m_menu_background.texture,
                 0, 0,
                 (float)m_phy_width,
                 (float)m_phy_height);

    // Draw lynx logo. This is the name of the engine, the game has none
    DrawRectVirtual(m_menu_lynx, 10.0f, 10.0f);

    if(m_cur_menu == MENU_MAIN) // on the other pages is no space for it
    {
        const std::string engine = "ENGINE"; // as wide as the logo
        const float left = 37.0f, right = 468.0f, size = 40.0f;
        const float gap = (right - left - m_font.GetWidth(engine, size))/(engine.length() - 1);
        for(size_t i=0;i<engine.length();i++)
            DrawFontVirtual(engine.substr(i, 1), left + m_font.GetWidth(engine.substr(0, i), size) + i*gap, 177.0f, size, g_textcolor, false);

        // The version
        const std::string build = std::string("#") + LYNX_BUILD;
        const float buildsize = std::max(14.0f, floorf(m_phy_height/42.0f));
        m_font.DrawGL(m_phy_width - m_font.GetWidth(build, buildsize) - 0.7f*buildsize, m_phy_height - 1.6f*buildsize, buildsize, build, g_textcolor, 0.8f);
    }

    int i;
    const menu_t& menu = m_menus[m_cur_menu];

    // Draw static images
    const int images = (int)menu.images.size();
    for(i = 0; i < images; i++)
    {
        const menu_item_t& item = menu.images[i];
        if(item.type == MENU_LABEL)
            DrawLabel(item);
        else
            DrawRectVirtual(item.bitmap, item.x, item.y);
    }

    // Draw selectable (active) items
    const int items = (int)menu.items.size();
    for(i = 0; i < items; i++)
    {
        const menu_item_t& item = menu.items[i];
        if(item.type == MENU_LABEL)
        {
            DrawLabel(item);
            continue;
        }
        if(item.type == MENU_SETTING)
        {
            const bool active = i == m_cursor;
            const float size = item.bitmap.height;
            std::string value = GetSettingText(item);
            if(active && (item.fieldid == "playername" || item.fieldid == "password"))
                value += "_";
            DrawFontVirtual(item.text, item.x + 14.0f, item.y, size, g_textcolor, false);
            DrawFontVirtual(value, item.x + item.textoffset_x, item.y, size, active ? g_activecolor : g_textcolor, false);
            continue;
        }
        DrawRectVirtual(item.bitmap, item.x, item.y);
        if(item.type == MENU_CHOICE)
        {
            // <  level  >
            const float left = item.x + TEXT_FIELD_LEFT, y = item.y + item.textoffset_y;
            const float right = item.x + TEXT_FIELD_RIGHT;
            const std::string name = m_levels.empty() ? "no level found" : CBSPLevel::GetLevelName(m_levels[m_level]);
            DrawFontVirtual("<", left, y, TEXT_SIZE);
            DrawFontVirtual(name, 0.5f*(left + right - m_font.GetWidth(name, TEXT_SIZE)), y, TEXT_SIZE);
            DrawFontVirtual(">", right - m_font.GetWidth(">", TEXT_SIZE), y, TEXT_SIZE);
        }
        else if(item.type == MENU_TEXT_FIELD)
        {
            DrawFontVirtual(item.text,
                            item.x + item.textoffset_x,
                            item.y + item.textoffset_y, TEXT_SIZE);
        }
    }

    // Draw cursor next to active item
    if(menu.items.size() > 0)
    {
        const menu_item_t& active_item = menu.items[m_cursor];
        menu_bitmap_t bullet = m_menu_bullet;
        if(active_item.bitmap.height < bullet.height) // small text
            bullet.width = bullet.height = 0.8f*active_item.bitmap.height;
        const float bx = active_item.x - bullet.width - 2.0f; // 2.0: some space between the bullet and the items
        const float by = active_item.y + active_item.bitmap.height*0.5f - bullet.height*0.5f;
        DrawRectVirtual(bullet, bx, by);
    }
}

bool CMenu::Init(const unsigned int physical_width, const unsigned int physical_height, menu_engine_callback_t callback)
{
    int error = 0; // if this ends up larger than 0, some texture was not loaded
    m_animation = 0.0f;
    m_callback = callback;
    m_phy_width = physical_width;
    m_phy_height = physical_height;
    m_menus.resize(MENU_COUNT);

    // Load a font
    if(!m_font.Init(GetResMan()))
        error++;
    FindLevels();

    // --------resources -------------------



    menu_bitmap_t menu2_serveraddr;


    // loading resources -------------------
    error += LoadMenuBitmap("cube.jpg"            , &m_menu_background_cube);
    error += LoadMenuBitmap("cube_normal.jpg"     , &m_cubenormal);
    error += LoadMenuBitmap("cube_orm.jpg"        , &m_cubeorm);
    error += !m_crateshader.Load("cratevshader.txt", "cratefshader.txt");
    glGenVertexArrays(1, &m_cratevao);
    error += LoadMenuBitmap("background.tga"      , &m_menu_background);
    error += LoadMenuBitmap("lynx.tga"            , &m_menu_lynx);
    error += LoadMenuBitmap("bullet.tga"          , &m_menu_bullet);




    error += LoadMenuBitmap("serveraddr.tga"      , &menu2_serveraddr);


    if(error > 0)
    {
        fprintf(stderr, "Failed to load menu resources.\n");
        return false;
    }

    const float basey = 200.0f;
    const float basex = 225.0f; // read as "base x", ok?
    float x = basex;
    float y = basey;
    // Add some space between the items:
    const float scaleheight = 1.01f; // 1 % space between items

    // -------------------------------------
    // Main menu

    const float mainheight = 0.8f; // the bitmaps have a border
    menu_t menu0; // main

    menu0.parent = -1; // no parent
    menu0.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_HOST, x, y, BUTTON_HEIGHT, "Host a Multiplayer Game")); y += BUTTON_HEIGHT * mainheight;
    menu0.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_JOIN, x, y, BUTTON_HEIGHT, "Join a Multiplayer Game")); y += BUTTON_HEIGHT * mainheight;
    menu0.items.push_back(menu_item_t(
                MENU_LABEL,
                MENU_FUNC_SETTINGS,
                x, y, BUTTON_HEIGHT, "Settings")); y += BUTTON_HEIGHT * mainheight;
    menu0.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_CREDITS, x, y, BUTTON_HEIGHT, "Credits")); y += BUTTON_HEIGHT * mainheight;
    menu0.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_QUIT, x, y, BUTTON_HEIGHT, "Quit"));

    m_menus[MENU_MAIN] = menu0;

    // -------------------------------------
    // Host menu
    y = basey;

    menu_t menu1_host; // host a game

    menu1_host.parent = MENU_MAIN; // parent is main menu
    menu1_host.items.push_back(menu_item_t(
                menu2_serveraddr,
                MENU_CHOICE,
                MENU_FUNC_START_SERVER_AND_CLIENT,
                x, y,
                "",
                30.0f,
                (menu2_serveraddr.height - TEXT_SIZE)/2,
                "level"));
                y += menu2_serveraddr.height * scaleheight;
    for(const char* const* setting : { FRIENDLYFIRE_ITEM, REFLECT_ITEM })
    {
        menu1_host.items.push_back(menu_item_t(MENU_SETTING, MENU_FUNC_CHANGE, x, y, 35.0f, setting[0], setting[1]));
        menu1_host.items.back().textoffset_x = SETTING_COLUMN;
        y += 35.0f;
    }
    y += 6.0f;
    menu1_host.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_START_SERVER_AND_CLIENT, x, y, BUTTON_HEIGHT, "Start Server")); y += BUTTON_HEIGHT * scaleheight;
    menu1_host.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_MAIN, x, y, BUTTON_HEIGHT, "Return"));

    m_menus[MENU_HOST] = menu1_host;

    // -------------------------------------
    // Join menu
    y = basey;

    menu_t menu2_join; // join a game

    menu2_join.parent = MENU_MAIN; // parent is main menu
    menu2_join.items.push_back(menu_item_t(
                menu2_serveraddr,
                MENU_TEXT_FIELD,
                MENU_FUNC_CONNECT,
                x, y,
                (CLynx::cfg.GetVarAsStr("default_server", "localhost", true)), // default text for text field: network address
                60.0f,  // offset for text x
                (menu2_serveraddr.height - TEXT_SIZE)/2, // vertical center
                "connect ip address" // text field name
                ));
                y += menu2_serveraddr.height * scaleheight;
    menu2_join.items.push_back(menu_item_t(
                menu2_serveraddr,
                MENU_TEXT_FIELD,
                MENU_FUNC_CONNECT,
                x, y,
                (CLynx::cfg.GetVarAsStr("default_port", CLynx::cfg.GetVarAsStr("port", "9999", true), true)), // default text for text field: port
                60.0f,  // offset for text x
                (menu2_serveraddr.height - TEXT_SIZE)/2, // vertical center
                "connect ip port" // text field name
                ));
                y += menu2_serveraddr.height * scaleheight;
    menu2_join.items.push_back(menu_item_t(MENU_SETTING, MENU_FUNC_CONNECT, x, y, 35.0f, "Password", "password"));
    menu2_join.items.back().textoffset_x = SETTING_COLUMN;
    y += 41.0f;
    menu2_join.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_CONNECT, x, y, 62.0f, "Connect")); y += 66.0f;
    menu2_join.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_MAIN, x, y, 62.0f, "Return"));

    m_menus[MENU_JOIN] = menu2_join;

    // -------------------------------------
    // Credits menu
    y = basey;

    menu_t menu3_credits; // display some credits

    menu3_credits.parent = MENU_MAIN; // parent is main menu
    for(const char* line : { "Engine, Game & Design: Jan Zwiener", "Co-Developer: Claude (Anthropic)", "Mail: jan@zwiener.org", "Source: www.github.com/jnz/lynx" })
    {
        menu3_credits.images.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_MAIN, x, y, 44.0f, line));
        y += 70.0f;
    }
    menu3_credits.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_MAIN, x, y, BUTTON_HEIGHT, "Return")); //y += BUTTON_HEIGHT * scaleheight;

    m_menus[MENU_CREDITS] = menu3_credits;

    // -------------------------------------
    // Settings
    y = basey;

    menu_t settings;
    settings.parent = MENU_MAIN;
    static const struct { const char* label; const char* var; } settinglist[] = {
        { "Mouse speed", "m_sensitiviy" }, { "Invert mouse", "m_invert" }, { "Volume", "volume" },
        { "Field of view", "fov" }, { "Player name", "playername" }, { "Fullscreen", "fullscreen" },
        { "VSync", "vsync" }, { "Graphics", "graphics" }, { "Blood", "blood" } };
    for(const auto& setting : settinglist)
    {
        settings.items.push_back(menu_item_t(MENU_SETTING, MENU_FUNC_CHANGE, x, y, 29.0f, setting.label, setting.var));
        settings.items.back().textoffset_x = SETTING_COLUMN;
        y += 29.0f;
    }
    y += 6.0f;
    settings.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_KEYS, x, y, 52.0f, "Keys")); y += 54.0f;
    settings.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_MAIN, x, y, 52.0f, "Return"));
    m_menus[MENU_SETTINGS] = settings;

    // -------------------------------------
    // Keys
    y = basey;

    menu_t keys; // two columns
    keys.parent = MENU_SETTINGS;
    for(int i=0;i<ACTION_COUNT;i++)
    {
        const int rows = (ACTION_COUNT + 1)/2;
        const bool right = i >= rows;
        keys.items.push_back(menu_item_t(MENU_SETTING, MENU_FUNC_BIND, right ? 415.0f : 60.0f, y + 23.0f*(i % rows), 23.0f,
                                         CSettings::GetLabel((action_t)i), "", i));
        keys.items.back().textoffset_x = right ? 185.0f : 140.0f;
    }
    keys.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_RESETKEYS, 60.0f, 510.0f, 40.0f, "Default keys"));
    keys.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_SETTINGS, 415.0f, 510.0f, 40.0f, "Return"));
    m_menus[MENU_KEYS] = keys;

    // -------------------------------------
    // Loading menu
    x = (VIRTUAL_WIDTH - m_font.GetWidth("Loading...", LABEL_SIZE))/2 - 14.0f;
    y = (VIRTUAL_HEIGHT - BUTTON_HEIGHT)/2;

    menu_t menu4_loading; // loading menu

    menu4_loading.parent = MENU_MAIN; // parent is main menu
    menu4_loading.images.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_MAIN, x, y, BUTTON_HEIGHT, "Loading..."));

    m_menus[MENU_LOADING] = menu4_loading;

    // -------------------------------------
    // Error screen
    x = (VIRTUAL_WIDTH - menu2_serveraddr.width)/2;
    y = basey;

    menu_t menu5_error; // loading menu

    // To display any text on the error menu screen
    // we use a text field that is set to readonly.
    // Before we display the error screen to the user
    // we set the textfield text.
    menu5_error.parent = MENU_MAIN; // parent is main menu
    menu5_error.items.push_back(menu_item_t(
                menu2_serveraddr,
                MENU_TEXT_FIELD,
                MENU_FUNC_MAIN,
                x, y,
                "Error", // default text for text field: port
                60.0f,  // offset for text x
                (menu2_serveraddr.height - TEXT_SIZE)/2, // vertical center
                "errormsg" // text field name
                ));
    menu5_error.items[menu5_error.items.size()-1].readonly = true;
                y += menu2_serveraddr.height * scaleheight;
    x = basex;
    menu5_error.items.push_back(menu_item_t(MENU_LABEL, MENU_FUNC_MAIN, x, y, BUTTON_HEIGHT, "Return"));

    m_menus[MENU_ERROR_SCREEN] = menu5_error;

    return true;
}

void CMenu::Unload()
{
    m_menus.clear();
    m_crateshader.Unload();
    if(m_cratevao)
        glDeleteVertexArrays(1, &m_cratevao);
    m_cratevao = 0;
    SAFE_RELEASE(m_resman);
}

void CMenu::Resize(const unsigned int physical_width, const unsigned int physical_height)
{
    m_phy_width = physical_width;
    m_phy_height = physical_height;
}

void CMenu::DrawDefaultBackground()
{
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);

    while(m_animation > 360.0f)
        m_animation -= 360.0f;

    matrix_t projection, translation, rotation;
    projection.Perspective(120.0f,
                           (float)m_phy_width/(float)m_phy_height,
                           0.1f, // near
                           20.0f); // far
    translation.SetTranslation(0.8f, 0.0f, -1.8f);
    rotation.SetRotationY(m_animation);

    // Whole numbers: nothing jumps after 360 degree
    const float t = m_animation*lynxmath::DEGTORAD;
    const float flicker = 1.0f + 0.10f*sinf(97.0f*t) + 0.07f*sinf(151.0f*t + 1.0f) + 0.05f*sinf(41.0f*t);
    m_crateshader.Bind();
    m_crateshader.SetProjection(projection);
    m_crateshader.SetModelView(translation * rotation);
    m_crateshader.SetLightPos(vec3_t(0.1f + 0.02f*sinf(67.0f*t), -0.95f, -0.3f));
    m_crateshader.SetGlow(m_cur_menu == MENU_MAIN ? flicker : 0.3f*flicker); // small text on the other pages
    const std::pair<int, unsigned int> textures[] = { { SHADER_TEXUNIT_NORMAL, m_cubenormal.texture },
        { SHADER_TEXUNIT_ORM, m_cubeorm.texture }, { SHADER_TEXUNIT_DIFFUSE, m_menu_background_cube.texture } };
    for(const auto& texture : textures) // SHADER_TEXUNIT_DIFFUSE has to stay active
    {
        glActiveTexture(GL_TEXTURE0 + texture.first);
        glBindTexture(GL_TEXTURE_2D, texture.second);
    }
    glBindVertexArray(m_cratevao);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glBindVertexArray(0);
    m_cratevisible = true;
}

void CMenu::RenderGL() const
{
    matrix_t projection;
    projection.Ortho(0.0f, (float)m_phy_width, (float)m_phy_height, 0.0f, 0.0f, 1.0f);
    CDraw::SetMatrix(projection);

    glDisable(GL_DEPTH_TEST);
    DrawMenu();
    glEnable(GL_DEPTH_TEST);
}

void CMenu::DrawRect(const unsigned int texture,
                     const float x,
                     const float y,
                     const float width,
                     const float height) const
{
    CDraw::AddRect(x, y, width, height);
    CDraw::Flush(texture);
}

void CMenu::DrawFontVirtual(std::string text, float x, float y, const float size,
                            const vec3_t& color, const bool shadow) const
{
    if(m_font.GetWidth(text, size) > TEXT_FIELD_WIDTH)
    {
        while(m_font.GetWidth("..." + text, size) > TEXT_FIELD_WIDTH)
            text.erase(0, 1);
        text = "..." + text;
    }
    const float vx = x + floorf((m_phy_width - VIRTUAL_WIDTH)/2);
    const float vy = y + floorf((m_phy_height - VIRTUAL_HEIGHT)/2);
    m_font.DrawGL(vx, vy, size, text, color, 1.0f, shadow);
}

void CMenu::DrawRectVirtual(const menu_bitmap_t& bitmap,
                            const float x,
                            const float y) const
{
    const float vx = x + floorf((m_phy_width - VIRTUAL_WIDTH)/2);
    const float vy = y + floorf((m_phy_height - VIRTUAL_HEIGHT)/2);
    DrawRect(bitmap.texture, vx, vy, bitmap.width, bitmap.height);
}

void CMenu::SetTextFieldValue(const std::string fieldid, const std::string text)
{
    int i, j;
    const int menus = (int)m_menus.size();
    for(i=0;i<menus;i++)
    {
        menu_t& menu = m_menus[i];

        const int items = (int)menu.items.size();
        for(j = 0; j < items; j++)
        {
            menu_item_t& item = menu.items[j];
            if(item.type == MENU_TEXT_FIELD &&
               item.fieldid == fieldid)
            {
                item.text = text;
                return;
            }
        }
    }
    assert(0); // there is no field with fieldid. shame on the developer!
}

std::string CMenu::GetTextFieldValue(const std::string fieldid)
{
    int i, j;
    const int menus = (int)m_menus.size();
    for(i=0;i<menus;i++)
    {
        const menu_t& menu = m_menus[i];

        const int items = (int)menu.items.size();
        for(j = 0; j < items; j++)
        {
            const menu_item_t& item = menu.items[j];
            if(item.type == MENU_TEXT_FIELD)
            {
                if(item.fieldid == fieldid)
                    return item.text;
            }
        }
    }

    return std::string("");
}

void CMenu::DisplayMain()
{
    m_cur_menu = MENU_MAIN;
    m_cursor = 0;
}

void CMenu::DisplayWrongPassword(const std::string& address, const int port)
{
    SetTextFieldValue("connect ip address", address);
    SetTextFieldValue("connect ip port", std::to_string(port));
    menu_t& menu = m_menus[MENU_JOIN];
    for(int i=0;i<(int)menu.items.size();i++)
        if(menu.items[i].fieldid == "password")
        {
            menu.items[i].text = "Wrong password";
            OpenMenu(MENU_JOIN, i);
        }
}

void CMenu::DisplayLoadingScreen()
{
    m_cur_menu = MENU_LOADING;
    m_cursor = 0;
}

void CMenu::DisplayError(const std::string errormsg)
{
    m_cur_menu = MENU_ERROR_SCREEN;
    // select last item:
    const menu_t& menu = m_menus[m_cur_menu];
    m_cursor = (int)menu.items.size()-1;

    // "errormsg" is the id of the error text field
    // and std::string errormsg is what we want
    // to display
    SetTextFieldValue("errormsg", errormsg);
}

bool CMenu::IsError() const
{
    return m_visible && m_cur_menu == MENU_ERROR_SCREEN;
}

int CMenu::LoadMenuBitmap(const std::string path, menu_bitmap_t* bitmap)
{
    const std::string bd = CLynx::GetBaseDirMenu(); // base dir for menu textures

    // load resources -------------------
    bitmap->texture = GetResMan()->GetTexture(bd + path);
    if(bitmap->texture)
    {
        unsigned int tempwidth;
        unsigned int tempheight;
        if(!GetResMan()->GetTextureDimension(bd + path,
                                             &tempwidth,
                                             &tempheight))
        {
            assert(0); // this should normally work
            return 1; // error
        }
        else
        {
            bitmap->width = (float)tempwidth;
            bitmap->height = (float)tempheight;
            return 0; // it worked
        }
    }
    else
    {
        return 1; // failed to load file
    }
}

void CMenu::PlayMenuSound(const std::string& name) const
{
    const CSound* sound = m_resman->GetSound(CLynx::GetBaseDirSound() + "menu/" + name, true);
    sound_state_t state;
    if(sound)
        sound->Play(&state, 0.6f);
}

void CMenu::KeyDown()
{
    if(!m_visible)
        return;

    const menu_t& menu = m_menus[m_cur_menu];
    const int items = (int)menu.items.size();
    if(items < 1)
        return;

    PlayMenuSound("move.ogg");
    m_cursor++;
    m_cursor = m_cursor%items;
}

void CMenu::KeyUp()
{
    if(!m_visible)
        return;

    const menu_t& menu = m_menus[m_cur_menu];
    const int items = (int)menu.items.size();
    if(items < 1)
        return;

    PlayMenuSound("move.ogg");
    m_cursor--;
    if(m_cursor < 0)
        m_cursor = items-1;
}

void CMenu::KeyEnter()
{
    if(!m_visible)
        return;

    const menu_t& menu = m_menus[m_cur_menu];
    if(menu.items.empty())
        return;
    PlayMenuSound("select.ogg");
    const menu_item_t& item = menu.items[m_cursor];
    switch(item.func)
    {
        case MENU_FUNC_MAIN: // goto main menu
            m_cur_menu = MENU_MAIN;
            m_cursor = 0;
            break;
        case MENU_FUNC_HOST: // host a game dialog
            m_cur_menu = MENU_HOST;
            m_cursor = 0;
            break;
        case MENU_FUNC_JOIN: // join a game dialog
            m_cur_menu = MENU_JOIN;
            m_cursor = 0;
            break;
        case MENU_FUNC_SETTINGS:
            OpenMenu(MENU_SETTINGS);
            break;
        case MENU_FUNC_KEYS:
            OpenMenu(MENU_KEYS);
            break;
        case MENU_FUNC_BIND:
            m_waitkey = true;
            break;
        case MENU_FUNC_RESETKEYS:
            CSettings::ResetKeys();
            break;
        case MENU_FUNC_CHANGE:
            ChangeOption(1);
            break;
        case MENU_FUNC_CREDITS: // credits screen
            m_cur_menu = MENU_CREDITS;
            m_cursor = 0;
            break;
        case MENU_FUNC_QUIT: // quit game
            m_callback.menu_func_quit();
            break;
        case MENU_FUNC_START_SERVER_AND_CLIENT:
            m_cur_menu = MENU_LOADING;
            m_cursor = 0;
            DrawDefaultBackground();
            RenderGL();
            if(!m_callback.menu_func_host(m_levels.empty() ? NULL : m_levels[m_level].c_str(), 0, true)) // also join as client
            {
                DisplayError("Failed to start game");
                break;
            }
            m_cur_menu = MENU_MAIN;
            MakeInvisible();
            break;
        case MENU_FUNC_CONNECT:
            for(menu_item_t& other : m_menus[MENU_JOIN].items) // see DisplayWrongPassword
                if(other.fieldid == "password")
                    other.text = "Password";
            m_cur_menu = MENU_LOADING;
            m_cursor = 0;
            DrawDefaultBackground();
            RenderGL();

            {
                std::string ipaddress = GetTextFieldValue("connect ip address");
                std::string ipport = GetTextFieldValue("connect ip port");
                if(!m_callback.menu_func_join(ipaddress.c_str(), atoi(ipport.c_str())))
                {
                    DisplayError("Failed to connect");
                    break;
                }
            }

            m_cur_menu = MENU_MAIN;
            MakeInvisible();
            break;
        default:
            assert(0);
            break;
    }
}

void CMenu::TextInput(const char* text)
{
    if(!m_visible)
        return;

    menu_t& menu = m_menus[m_cur_menu];
    if(menu.items.empty())
        return;
    menu_item_t& item = menu.items[m_cursor];

    if(item.type == MENU_SETTING && (item.fieldid == "playername" || item.fieldid == "password"))
    {
        const size_t maxlen = item.fieldid == "password" ? MAX_PASSWORD : MAX_PLAYER_NAME;
        std::string name = CLynx::cfg.GetVarAsStr(item.fieldid, "");
        for(; *text; text++) // the config file does not like " and #
            if(*text >= 32 && *text <= 126 && *text != '"' && *text != '#' && name.length() < maxlen)
                name += *text;
        CSettings::Set(item.fieldid, name);
        return;
    }

    // only use this for text fields
    if(item.type != MENU_TEXT_FIELD || item.readonly)
        return;

    for(; *text; text++)
    {
        // our bitmap font has only got ASCII characters
        if(*text < 32 || *text > 126)
            continue;
        // stop, if the user likes too much typing
        if(item.text.length() >= MENU_MAX_TEXT_LEN)
            return;
        item.text += *text;
    }
}

void CMenu::KeyBackspace()
{
    if(!m_visible)
        return;

    menu_t& menu = m_menus[m_cur_menu];
    if(menu.items.empty())
        return;
    menu_item_t& item = menu.items[m_cursor];

    if(item.type == MENU_SETTING && (item.fieldid == "playername" || item.fieldid == "password"))
    {
        const std::string name = CLynx::cfg.GetVarAsStr(item.fieldid, "");
        if(!name.empty()) // see CSettings::GetPlayerName for an empty name
            CSettings::Set(item.fieldid, name.substr(0, name.length()-1));
        return;
    }
    if(item.type == MENU_SETTING && item.func == MENU_FUNC_BIND)
        CSettings::SetKey((action_t)item.action, 0);

    // only use this for text fields
    if(item.type != MENU_TEXT_FIELD)
        return;
    // check for read only
    if(item.readonly)
        return;

    int textlen = (int)item.text.length();
    if(textlen > 0)
        item.text = item.text.substr(0, textlen-1);
}

void CMenu::KeyEsc()
{
    if(!m_visible) // invisible, make it active
    {
        Toggle();
        return;
    }

    // go back one screen if not in main menu
    // or, if in main menu: hide menu and go back to the game
    const menu_t& menu = m_menus[m_cur_menu];

    if(menu.parent == -1)
    {
        if(m_callback.menu_func_ingame())
            Toggle();
        return;
    }

    PlayMenuSound("back.ogg");
    OpenMenu(menu.parent);
}
