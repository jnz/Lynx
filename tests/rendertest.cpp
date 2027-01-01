// Runs the C++ code of the client that needs OpenGL: menu, renderer, HUD, effects, sound.
// There is no window. It looks for crashes, OpenGL errors, and for the texts and icons on
// the screen, but it does not judge the work of the shaders. A graphics card is not
// necessary, Mesa can also draw with the CPU:
//     LIBGL_ALWAYS_SOFTWARE=1 ../build/rendertest
// "rendertest <folder>" also saves the pictures there. The working directory has to be the
// game folder. The result is 77 if there is no OpenGL 3.3.

#include <GL/glew.h>
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <filesystem>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "Client.h"
#include "Console.h"
#include "Draw.h"
#include "Files.h"
#include "GameObjItem.h"
#include "GameObjPlayer.h"
#include "GameObjThrown.h"
#include "GameObjZombie.h"
#include "GameZombie.h"
#include "Menu.h"
#include "Mixer.h"
#include "NetGraph.h"
#include "Renderer.h"
#include "Screenshot.h"
#include "Server.h"
#include "Settings.h"
#include "Sound.h"
#include "WorldClient.h"
#include "lynxsys.h"

#define NO_OPENGL 77
#define PORT      29950

static int g_failed = 0;
#define CHECK(x) do { if(!(x)) { \
    fprintf(stderr, "%s:%i: CHECK failed: %s\n", __FILE__, __LINE__, #x); \
    g_failed++; } } while(0)

static int g_width = 320, g_height = 180;
static std::string g_folder; // for the pictures, "" = don't save them

struct picture_t
{
    std::vector<uint8_t> rgb;

    // Average brightness of a color channel in a part of the picture (0..1, y = 0: top)
    float Get(const int channel, const float x0=0.0f, const float y0=0.0f, const float x1=1.0f, const float y1=1.0f) const
    {
        double sum = 0.0;
        int count = 0;
        for(int y=(int)((1.0f - y1)*g_height);y<(int)((1.0f - y0)*g_height);y++)
            for(int x=(int)(x0*g_width);x<(int)(x1*g_width);x++, count++)
                sum += rgb[3*(y*g_width + x) + channel];
        return count ? (float)(sum/count/255.0) : 0.0f;
    }
    float GetBrightness() const { return (Get(0) + Get(1) + Get(2))/3.0f; }
    // Part of the pixels that are not the same, 0..1
    float GetDifference(const picture_t& other) const
    {
        int count = 0;
        for(size_t i=0;i<rgb.size();i+=3)
            if(abs(rgb[i] - other.rgb[i]) + abs(rgb[i+1] - other.rgb[i+1]) + abs(rgb[i+2] - other.rgb[i+2]) > 24)
                count++;
        return 3.0f*count/rgb.size();
    }
};

// What is on the screen now. There must not be an OpenGL error until here
static picture_t Look(const std::string& name)
{
    const GLenum error = glGetError();
    if(error != GL_NO_ERROR)
        fprintf(stderr, "OpenGL error 0x%x: %s\n", error, name.c_str());
    CHECK(error == GL_NO_ERROR);
    picture_t picture;
    picture.rgb.resize(3*g_width*g_height);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, g_width, g_height, GL_RGB, GL_UNSIGNED_BYTE, picture.rgb.data());
    if(!g_folder.empty())
    {
        FILE* f = fopen((g_folder + "/" + name + ".ppm").c_str(), "wb");
        if(f)
        {
            fprintf(f, "P6 %i %i 255\n", g_width, g_height);
            for(int y=g_height-1;y>=0;y--)
                fwrite(&picture.rgb[3*y*g_width], 3, g_width, f);
            fclose(f);
        }
    }
    return picture;
}

// The same as in main.cpp, but nobody can see it
static bool OpenWindow()
{
#ifndef _WIN32
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
#endif
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    if(!SDL_Init(SDL_INIT_VIDEO))
        return false;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_Window* window = SDL_CreateWindow("Lynx test", g_width, g_height, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if(!window || !SDL_GL_CreateContext(window))
        return false;
    SDL_GetWindowSizeInPixels(window, &g_width, &g_height);
    glewExperimental = GL_TRUE;
    const GLenum error = glewInit();
    if((error != GLEW_OK && error != GLEW_ERROR_NO_GLX_DISPLAY) || !GLEW_VERSION_3_3)
        return false;
    while(glGetError() != GL_NO_ERROR) {} // from GLEW
    fprintf(stderr, "OpenGL %s, %s\n", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));
    glViewport(0, 0, g_width, g_height);
    glClearDepth(1.0f);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return true;
}

// ----------------------------------------------------------------------------
// Menu

static int g_quit, g_hosted, g_joined, g_changes;
static bool g_ingame;

static void TestMenu(const std::string& tmpdir)
{
    menu_engine_callback_t callback;
    memset(&callback, 0, sizeof(callback));
    callback.menu_func_host = [](const char* level, const int, const bool) { g_hosted++; return level != NULL; };
    callback.menu_func_join = [](const char*, const int) { g_joined++; return false; };
    callback.menu_func_quit = []() { g_quit++; };
    callback.menu_func_ingame = []() { return g_ingame; };
    callback.menu_func_fullscreen = [](const bool) { g_changes++; };
    callback.menu_func_vsync = [](const bool) { g_changes++; };
    callback.menu_func_graphics = []() { g_changes++; };
    CMenu menu;
    CHECK(menu.Init(g_width, g_height, callback));
    menu.Resize(g_width, g_height);
    const auto draw = [&](const std::string& name) {
        menu.DrawDefaultBackground();
        menu.Update(0.01f, 1000);
        return Look("menu_" + name);
    };
    menu.MakeVisible();
    menu.DisplayLoadingScreen();
    const picture_t loading = draw("loading");
    CHECK(loading.GetBrightness() > 0.005f && loading.GetBrightness() < 0.3f); // it is dark
    menu.DisplayMain();
    const picture_t main = draw("main");
    CHECK(main.GetDifference(loading) > 0.005f);

    // The sounds have to be in memory before we leave the game folder
    menu.KeyDown();
    CHECK(draw("cursor").GetDifference(main) > 0.0f);
    menu.KeyUp();
    CHECK(draw("main").GetDifference(main) < 0.05f); // the cube turns
    menu.KeyEnter();
    menu.KeyEsc();
    const std::filesystem::path old = std::filesystem::current_path();
    std::filesystem::current_path(tmpdir); // not the settings.cfg of the player

    // Every page, and there every item
    enum { HOST, JOIN, SETTINGS, CREDITS, QUIT };
    const auto open = [&](const int item) {
        menu.DisplayMain();
        menu.MakeVisible();
        for(int i=0;i<item;i++)
            menu.KeyDown();
        menu.KeyEnter();
    };
    open(HOST);
    CHECK(draw("host").GetDifference(main) > 0.005f);
    menu.KeyRight(); // another level
    menu.KeyLeft();
    for(int i=0;i<5 && g_hosted == 0;i++, menu.KeyDown())
        if(menu.IsVisible())
            menu.KeyEnter();
    CHECK(g_hosted == 1 && !menu.IsVisible());

    open(JOIN);
    draw("join");
    menu.TextInput("x\xc3\xa4");
    CHECK(draw("join").GetDifference(main) > 0.005f);
    menu.KeyBackspace();
    for(int i=0;i<6 && g_joined == 0;i++, menu.KeyDown())
        menu.KeyEnter();
    CHECK(g_joined == 1);
    CHECK(menu.IsError()); // our server does not answer
    draw("error");
    menu.DisplayWrongPassword("example.org", 9999);
    CHECK(!menu.IsError());
    draw("password");

    open(CREDITS);
    CHECK(draw("credits").GetDifference(main) > 0.005f);
    open(SETTINGS);
    CHECK(draw("settings").GetDifference(main) > 0.005f);
    for(int i=0;i<20;i++) // all of the settings: there and back again
    {
        menu.TextInput("a\"#"); // the name, without " and #
        menu.KeyRight();
        menu.KeyLeft();
        menu.KeyBackspace();
        menu.KeyDown();
    }
    CHECK(g_changes > 0);
    CHECK(std::filesystem::exists("settings.cfg"));

    // Change a key. The page with the keys is behind one of the items
    for(int i=0;i<20 && !menu.IsWaitingForKey();i++)
    {
        open(SETTINGS);
        for(int k=0;k<i;k++)
            menu.KeyDown();
        menu.KeyEnter();
        menu.KeyEnter();
    }
    CHECK(menu.IsWaitingForKey());
    draw("keys");
    menu.SetKey(SDL_SCANCODE_KP_7);
    CHECK(!menu.IsWaitingForKey() && CSettings::IsBound(SDL_SCANCODE_KP_7));
    CSettings::Load(); // it is in the file
    CHECK(CSettings::IsBound(SDL_SCANCODE_KP_7));
    CSettings::ResetKeys();
    CHECK(!CSettings::IsBound(SDL_SCANCODE_KP_7));
    for(int i=0;i<ACTION_COUNT;i++)
        CHECK(CSettings::GetKeyName(CSettings::GetKey((action_t)i)) != "" && CSettings::GetLabel((action_t)i)[0] != 0);

    open(QUIT);
    CHECK(g_quit == 1);
    menu.DisplayMain();
    menu.KeyEsc(); // there is no game behind the menu
    CHECK(menu.IsVisible());
    g_ingame = true;
    menu.KeyEsc();
    CHECK(!menu.IsVisible());
    menu.KeyEsc();
    CHECK(menu.IsVisible());
    menu.Unload();
    std::filesystem::current_path(old);
}

// ----------------------------------------------------------------------------
// Game

// The host, and a second player who does not draw anything
struct rendergame_t
{
    rendergame_t(const char* level) :
        server(&worldsv), svgame(&worldsv, &server), clgame(&worldcl, NULL), client(&worldcl, &clgame),
        mategame(&mateworld, NULL), mate(&mateworld, &mategame), renderer(&worldcl), mixer(&worldcl)
    {
        ((CSubject<EventNewClientConnected>*)&server)->AddObserver(&svgame);
        ((CSubject<EventClientDisconnected>*)&server)->AddObserver(&svgame);
        CHECK(renderer.Init(g_width, g_height));
        CHECK(mixer.Init());
        CHECK(server.Create(PORT));
        CHECK(svgame.InitGame(level));
        // Everything is the same thread: if one of the clients needs too long to load, nobody
        // answers in time and the connection is lost. So load before, it is only done once
        for(CWorldClient* world : { &worldcl, &mateworld })
        {
            CHECK(world->LoadLevel(CLynx::GetBaseDirLevel() + level));
            clgame.Precache(world->GetResourceManager());
        }
        CHECK(client.Connect("127.0.0.1", PORT));
        CHECK(!client.IsInGame());
        Draw();
        CHECK(Look("connecting").GetBrightness() < 0.01f);
        for(int i=0;i<1000 && !GetPlayer(0);i++)
            Run(10);
        CHECK(mate.Connect("127.0.0.1", PORT));
        for(int i=0;i<1000 && !GetPlayer(1);i++)
            Run(10);
        Run(300);
        lasttime = CLynxSys::GetTicks();
        CHECK(client.IsInGame() && mate.IsInGame() && worldcl.GetBSP()->IsLoaded());
    }
    ~rendergame_t()
    {
        fprintf(stderr, "%u pictures, %u ms each\n", pictures, drawtime/std::max(pictures, 1u));
        mixer.Shutdown();
        renderer.Shutdown();
    }

    void Update(const float dt)
    {
        const uint32_t ticks = CLynxSys::GetTicks();
        worldsv.Update(dt, ticks);
        svgame.Update(dt, ticks);
        server.Update(dt, ticks);
        mixer.Update(dt, ticks);
        if(client.IsInGame())
            worldcl.Update(dt, ticks);
        client.Update(dt, ticks);
        if(mate.IsInGame())
            mateworld.Update(dt, ticks);
        mate.Update(dt, ticks);
    }
    // The game goes on, but there are no pictures
    void Run(const uint32_t ms)
    {
        const uint32_t start = CLynxSys::GetTicks();
        do
        {
            CLynxSys::Delay(5);
            const uint32_t now = CLynxSys::GetTicks();
            Update(std::min(0.001f*(now - lasttime), 0.05f));
            lasttime = now;
        } while(CLynxSys::GetTicks() - start < ms);
    }
    void Draw(const int frames=1)
    {
        for(int i=0;i<frames;i++)
        {
            Run(5);
            const uint32_t start = CLynxSys::GetTicks();
            renderer.Update(0.02f, CLynxSys::GetTicks());
            glFinish();
            drawtime += CLynxSys::GetTicks() - start;
            pictures++;
        }
    }
    CGameObjPlayer* GetPlayer(const int index)
    {
        int i = 0;
        for(CLIENTITER iter=server.GetClientBegin();iter!=server.GetClientEnd();iter++)
            if(i++ == index)
                return CGameObjPlayer::Find(&worldsv, (*iter).second->m_obj);
        return NULL;
    }
    vec3_t GetFloor(const vec3_t& pos)
    {
        bsp_sphere_trace_t trace;
        trace.start = pos;
        trace.dir = vec3_t(0.0f, -60.0f, 0.0f);
        trace.radius = 0.5f;
        worldsv.GetBSP()->TraceSphere(&trace);
        return pos + trace.dir*std::min(trace.f, 1.0f);
    }
    // ahead: distance to the player in the direction of the view, right: to the side
    vec3_t GetPlace(const float ahead, const float right)
    {
        vec3_t dir, side;
        GetPlayer(0)->GetRot().GetVec3(&dir, NULL, &side);
        return GetFloor(GetPlayer(0)->GetOrigin() - dir*ahead + side*right + vec3_t(0.0f, 4.0f, 0.0f));
    }
    CGameObjZombie* AddZombie(const char* model, const float ahead, const float right)
    {
        CLynx::cfg.AddLine(std::string("sv_monster ") + model);
        CGameObjZombie* zombie = new CGameObjZombie(&worldsv);
        CLynx::cfg.AddLine("sv_monster \"\"");
        zombie->SetOrigin(GetPlace(ahead, right) + vec3_t(0.0f, 2.0f, 0.0f));
        worldsv.AddObj(zombie);
        return zombie;
    }
    void SetKey(const action_t action, const bool down) { CLynxSys::SetKeyState(CSettings::GetKey(action), down); }

    CWorld worldsv;
    CServer server;
    CGameZombie svgame;
    CWorldClient worldcl;
    CGameZombie clgame;
    CClient client;
    CWorldClient mateworld;
    CGameZombie mategame;
    CClient mate;
    CRenderer renderer;
    CMixer mixer;
    uint32_t lasttime = 0;
    uint32_t drawtime = 0, pictures = 0;
};

static void TestGame(const std::string& tmpdir)
{
    CLynx::cfg.AddLine("rain 2"); // the renderer only loads it if it is on
    std::unique_ptr<rendergame_t> memory(new rendergame_t("urban/urban.lbsp"));
    rendergame_t& game = *memory;
    CLynx::cfg.AddLine("rain 0");
    CGameObjPlayer* player = game.GetPlayer(0);
    CGameObjPlayer* mate = game.GetPlayer(1);
    if(!player || !mate)
        return;

    // A street with a lamp
    player->Respawn(game.GetFloor(vec3_t(-4.0f, 10.0f, -70.0f)) + vec3_t(0.0f, 1.7f, 0.0f),
                    quaternion_t(vec3_t::yAxis, lynxmath::PI));
    game.Run(400);
    mate->Respawn(game.GetPlace(14.0f, -4.0f) + vec3_t(0.0f, 2.0f, 0.0f), quaternion_t(vec3_t::yAxis, 0.0f));
    player->SetGodMode(true);
    mate->SetGodMode(true);
    CRenderer::ToggleKeyHelp(); // it is visible at the start
    game.Draw(5);
    const picture_t street = Look("street");
    CHECK(street.GetBrightness() > 0.01f); // there is a picture

    // A screenshot has to be the same, and not upside down
    const std::string file = CScreenshot::Take(tmpdir + "/shots", g_width, g_height, "_at_1.0_2.0_-3.0");
    CHECK(file.find("_at_1.0_2.0_-3.0.png") != std::string::npos);
    CScreenshot::Finish();
    SDL_Surface* png = SDL_LoadPNG(file.c_str());
    CHECK(png && png->w == g_width && png->h == g_height);
    for(int i=0;png && i<1000;i++)
    {
        const int x = i*37 % g_width, y = i*53 % g_height;
        const uint8_t* rgb = &street.rgb[3*((g_height - 1 - y)*g_width + x)];
        uint8_t r, g, b;
        CHECK(SDL_ReadSurfacePixel(png, x, y, &r, &g, &b, NULL) && r == rgb[0] && g == rgb[1] && b == rgb[2]);
    }
    SDL_DestroySurface(png);

    // The help, and the table with the players
    CRenderer::ToggleKeyHelp();
    game.Draw(3);
    CHECK(Look("help").GetDifference(street) > 0.01f);
    CRenderer::ToggleKeyHelp();
    game.SetKey(ACTION_SCORES, true);
    game.Run(700);
    game.Draw(2);
    CHECK(game.worldcl.m_scoreboard.m_entries.size() == 2);
    CHECK(Look("scores").GetDifference(street) > 0.05f);
    game.SetKey(ACTION_SCORES, false);

    // Every weapon: draw it, fire and reload. The zombies are a bit farther away
    for(const char* model : { "zombie/zombie", "zombie/fat", "zombie/pale", "crawler" })
        game.AddZombie(model, 30.0f + 3.0f*(model[7] == 'f'), 3.0f*(model[0] == 'c') - 1.0f)->SetHealth(2000);
    player->GiveAllWeapons();
    std::vector<picture_t> weapons;
    for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
    {
        player->GiveAllWeapons();
        game.SetKey((action_t)(ACTION_WEAPON1 + i - 1), true);
        game.Run(100);
        game.SetKey((action_t)(ACTION_WEAPON1 + i - 1), false);
        game.Run(700);
        game.Draw(2);
        CHECK(player->GetWeapon()->type == i);
        weapons.push_back(Look(std::string("weapon") + std::to_string(i)));
        const int clip = player->GetClip();
        game.SetKey(ACTION_FIRE, true);
        game.Draw(4);
        for(int frame=0;frame<100 && player->GetClip() >= clip;frame++) // a fast computer draws them too early
            game.Draw(1);
        game.SetKey(ACTION_FIRE, false);
        game.Draw(1);
        Look(std::string("weapon") + std::to_string(i) + "_fire");
        CHECK(player->GetClip() < clip);
        game.SetKey(ACTION_ZOOM, true);
        game.Run(400);
        game.Draw(2);
        const picture_t aim = Look(std::string("weapon") + std::to_string(i) + "_aim");
        CHECK(sight_t::Get(i) == NULL || aim.GetDifference(weapons.back()) > 0.05f);
        if(i == WEAPON_SNIPER) // the border of the scope is black
            CHECK(aim.Get(0, 0.0f, 0.0f, 0.1f, 0.9f) < 0.02f && aim.Get(0, 0.45f, 0.45f, 0.55f, 0.55f) > 0.02f);
        game.SetKey(ACTION_ZOOM, false);
        game.Run(100);
        while(game.worldcl.m_hud.zoom > 0) // the other steps of the scope
        {
            game.SetKey(ACTION_ZOOM, true);
            game.Run(50);
            game.SetKey(ACTION_ZOOM, false);
            game.Run(50);
        }
        game.SetKey(ACTION_RELOAD, true);
        game.Run(50);
        game.SetKey(ACTION_RELOAD, false);
        game.Draw(3);
        CHECK(i == WEAPON_NONE+1 || weapons.back().GetDifference(weapons[weapons.size()-2]) > 0.01f);
    }

    // A shower, and the light of a lightning
    game.Run(5000); // the grenade of the last weapon is brighter than every lightning
    CLynx::cfg.AddLine("rain 2");
    game.Draw(3);
    const picture_t shower = Look("shower");
    CLynx::cfg.AddLine("lightning 2");
    game.Draw(1);
    CHECK(Look("lightning").GetBrightness() > 1.05f*shower.GetBrightness());
    CLynx::cfg.AddLine("lightning 0");
    CLynx::cfg.AddLine("rain 0");

    // A flare: light, sparks and smoke
    game.Run(3000); // no smoke of the explosions
    game.Draw(3);
    const picture_t before = Look("dark");
    CGameObjFlare* flare = new CGameObjFlare(&game.worldsv);
    flare->SetOrigin(game.GetPlace(14.0f, 1.0f) + vec3_t(0.0f, 1.0f, 0.0f));
    game.worldsv.AddObj(flare);
    game.Run(1200);
    game.Draw(4);
    CHECK(Look("flare").GetDifference(before) > 0.0f);

    // Fire, with a zombie in it. The others lose their heads
    int zombies[4]; // on a slow computer, the fire is faster than we are
    for(int i=0;i<4;i++)
        zombies[i] = game.AddZombie(i%2 ? "zombie/armless" : "zombie/zombie", 12.0f + 2.0f*i, 2.0f*i - 3.0f)->GetID();
    game.worldsv.AddObj(new CGameObjFire(&game.worldsv, game.GetPlace(16.0f, 0.0f), player->GetID()));
    game.Run(500);
    game.Draw(4);
    CHECK(Look("fire").GetDifference(before) > 0.0f);
    vec3_t dir;
    player->GetRot().GetVec3(&dir, NULL, NULL);
    for(int i=0;i<4;i++)
    {
        bool killed = false;
        CGameObjZombie* zombie = (CGameObjZombie*)game.worldsv.GetObj(zombies[i]);
        if(zombie)
            zombie->DealBulletDamage(i < 2 ? 150 : 4000, zombie->GetOrigin() + vec3_t(0.0f, 1.6f, 0.0f), -dir, player, killed, 1, i%2 == 0);
    }
    game.Draw(4);
    Look("bodies");

    // Boxes on the floor have a label
    const picture_t empty = Look("bodies");
    for(int i=0;i<3;i++)
    {
        CGameObjItem* item = new CGameObjItem(&game.worldsv, ITEM_AMMO, (weapon_type_t)(WEAPON_MP5 + i));
        item->SetOrigin(game.GetPlace(7.0f, 2.0f*i - 2.0f) + vec3_t(0.0f, 0.5f, 0.0f));
        game.worldsv.AddObj(item);
    }
    game.Run(300);
    game.Draw(2);
    CHECK(Look("ammo").GetDifference(empty) > 0.005f);

    // A hit: red border
    player->SetGodMode(false);
    player->SetHealth(100);
    game.Run(300);
    game.Draw(1);
    const picture_t healthy = Look("healthy");
    bool killed = false;
    player->DealDamage(60, player->GetOrigin(), vec3_t::xAxis, NULL, killed); // the flare is gone on a slow computer
    game.Run(60);
    game.Draw(1);
    CHECK(!killed && Look("hurt").GetDifference(healthy) > 0.05f);
}

// Dead, but a teammate can help. And if both are dead, the game is over
static void TestDeath()
{
    CLynx::cfg.AddLine("sv_waves 1");
    CLynx::cfg.AddLine("sv_zombies 1");
    std::unique_ptr<rendergame_t> memory(new rendergame_t("testlvl/level1.lbsp"));
    rendergame_t& game = *memory;
    CGameObjPlayer* player = game.GetPlayer(0);
    CGameObjPlayer* mate = game.GetPlayer(1);
    if(!player || !mate)
        return;
    const CClientHUD& hud = game.worldcl.m_hud;
    for(int i=0;i<200 && hud.wavestate != WAVE_FIGHT;i++)
        game.Run(100);
    CHECK(hud.wavestate == WAVE_FIGHT);
    mate->SetGodMode(true);
    game.Draw(2);
    const picture_t alive = Look("wave");

    bool killed = false;
    player->DealDamage(500, player->GetOrigin(), vec3_t::xAxis, NULL, killed);
    CHECK(killed);
    game.Run(500);
    game.Draw(3);
    CHECK(hud.health == 0 && hud.downtime > 0);
    CHECK(Look("dead").GetDifference(alive) > 0.02f);

    mate->SetGodMode(false);
    mate->DealDamage(500, mate->GetOrigin(), vec3_t::xAxis, NULL, killed);
    CHECK(killed);
    for(int i=0;i<300 && hud.wavestate != WAVE_GAMEOVER;i++)
        game.Run(100);
    CHECK(hud.wavestate == WAVE_GAMEOVER);
    game.Draw(3);
    CHECK(Look("gameover").GetDifference(alive) > 0.05f);
}

// The other level, with the settings that take a different way through the renderer.
// Console and statistics are on top of it
static void TestSettings()
{
    for(const char* line : { "volumetricfog 0", "antialiasing 0", "ambientocclusion 0", "hdr 0", "rain 2", "normalmaps 0", "texturecompression 0" })
        CLynx::cfg.AddLine(line);
    std::unique_ptr<rendergame_t> memory(new rendergame_t("crossing/crossing.lbsp"));
    rendergame_t& game = *memory;
    game.Draw(5);
    CHECK(Look("low").GetBrightness() > 0.005f);
    for(const char* line : { "volumetricfog 1", "antialiasing 2", "ambientocclusion 1", "rain 0" })
        CLynx::cfg.AddLine(line);
    game.renderer.UpdateGraphics();
    game.renderer.Resize(g_width, g_height);
    game.Draw(5);

    const picture_t before = Look("medium");
    CHECK(before.GetBrightness() > 0.005f);
    CFont font;
    CResourceManager resman(NULL);
    CHECK(font.Init(&resman));
    CConsole console({ []() {}, [](const std::string&) { return true; },
                       [](const std::string&, const std::string&) { return std::string(); }, []() { return false; } });
    CNetGraph graph;
    CLynx::cfg.AddLine("netgraph 2");
    CLynx::cfg.AddLine("showfps 1");
    for(int i=0;i<3;i++)
        graph.Update(CLynxSys::GetTicks(), true, &game.client, &game.worldcl);
    glDisable(GL_DEPTH_TEST);
    graph.Render(font, g_width, g_height, &game.client, &game.worldcl, &game.renderer);
    const render_stats_t& stats = game.renderer.GetStats();
    CHECK(stats.level.triangles > 0 && stats.level.chunks > 0 && stats.level.chunks <= game.worldcl.GetBSP()->GetChunkCount());
    const picture_t statistics = Look("statistics");
    CHECK(statistics.GetDifference(before) > 0.005f);
    console.Toggle();
    console.Print("Hello\nworld");
    console.TextInput("say hi");
    console.Update(1.0f);
    console.Render(font, g_width, g_height);
    glEnable(GL_DEPTH_TEST);
    CHECK(Look("console").GetDifference(statistics) > 0.02f);
}

int main(int argc, char** argv)
{
    if(argc > 1)
        g_folder = argv[1];
    if(!CLynx::cfg.AddFile("game.cfg"))
        fprintf(stderr, "No game.cfg, is the working directory the game folder?\n");
    CFiles::MountAll(CLynx::GetBaseDir());
    CSettings::UpdateKeys();
    if(!OpenWindow())
    {
        fprintf(stderr, "No OpenGL 3.3, nothing to test: %s\n", SDL_GetError());
        return NO_OPENGL;
    }
    CHECK(CDraw::Init());
    CSound::InitDevice();
    CSound::UpdateVolume();
    const std::string tmpdir = (std::filesystem::temp_directory_path() / ("lynxrendertest" + std::to_string(std::random_device()()))).string();
    std::filesystem::create_directories(tmpdir);

    const auto run = [](const char* name, const std::function<void()>& test) {
        const uint32_t start = CLynxSys::GetTicks();
        srand(1);
        // Also after the settings menu, it has changed everything
        for(const char* line : { "sv_waves 0", "sv_zombies 0", "sv_cheats 1", "sv_password \"\"", "password \"\"", "rain 0", "lightning 0", "lampflicker 0",
                                 "volumetricfog 0", "antialiasing 0", "ambientocclusion 0" }) // the CPU needs a long time for these
            CLynx::cfg.AddLine(line);
        CLynx::cfg.AddLine("bind_fire \"J\""); // there is no mouse
        CLynx::cfg.AddLine("bind_zoom \"K\"");
        CSettings::UpdateKeys();
        test();
        fprintf(stderr, "Test %s: %u ms\n", name, (unsigned)(CLynxSys::GetTicks() - start));
    };
    run("Menu", [&]() { TestMenu(tmpdir); });
    run("Game", [&]() { TestGame(tmpdir); });
    run("Death", TestDeath);
    run("Settings", TestSettings);

    std::filesystem::remove_all(tmpdir);
    CSound::ShutdownDevice();
    CDraw::Shutdown();
    SDL_Quit();
    fprintf(stderr, g_failed ? "%i checks FAILED\n" : "All tests passed\n", g_failed);
    return g_failed ? 1 : 0;
}
