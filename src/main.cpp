#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <GL/glew.h>
#include "lynxsys.h"
#include <time.h>
#include "Renderer.h"
#include "Mixer.h"
#include "Server.h"
#include "Client.h"
#include "WorldClient.h"
#include "Menu.h"
#include "Console.h"
#include "NetGraph.h"
#include <algorithm>
#include <random>
#include "Font.h"
#include "Draw.h"
#include "Settings.h"
#include "GameZombie.h"
#include "Files.h"
#include "Screenshot.h"

#define WINDOW_TITLE        "Lynx"
#define SCREEN_WIDTH        (CLynx::cfg.GetVarAsInt("width", 800, true))
#define SCREEN_HEIGHT       (CLynx::cfg.GetVarAsInt("height", 600, true))
#define FULLSCREEN          (CLynx::cfg.GetVarAsInt("fullscreen", 0, true)) // 0 = no fullscreen, 1 = fullscreen
#define SV_PORT             (CLynx::cfg.GetVarAsInt("port", 9999, true))

static bool g_screenshot = false; // F12: save the next picture

bool restartserver(CWorld** worldsv,
                   CServer** server,
                   CGameZombie** game,
                   const int port,
                   const char* level);

struct serveraddress_t;
bool clconnect(CWorldClient** worldcl,
               CRenderer** renderer,
               CMixer** mixer,
               CGameZombie** clgame,
               CClient** client,
               const serveraddress_t& server);

void shutdown(CWorld** worldsv,
              CServer** server,
              CGameZombie** game,
              CWorldClient** worldcl,
              CRenderer** renderer,
              CMixer** mixer,
              CGameZombie** clgame,
              CClient** client);

bool menu_func_host(const char *levelname, const int svport, const bool join_as_client);
bool menu_func_join(const char *svaddr, const int port);
void menu_func_quit();
bool menu_func_ingame();
void menu_func_fullscreen(const bool fullscreen);
void menu_func_vsync(const bool vsync);
void menu_func_graphics();

bool initSDLvideo(int width, int height, int fullscreen);
void shutdownSDLvideo();
void shutdownall(); // delete all client and server game components
void updatetextinput(); // the text input is only active in the menu and in the console
void toggleconsole();
void resize(); // window size has changed
void handleSDLevents(); // process system events from SDL

// Global Game Components
// These components are the core of the Lynx engine
// ----------------------------------------------------
// Client
CWorldClient* g_worldcl = NULL; // Model, Game state management
CRenderer* g_renderer   = NULL; // View, OpenGL rendering
CMixer* g_mixer         = NULL; // View, Sound output
CGameZombie* g_clgame   = NULL; // Controller, Client side interpolation
CClient* g_client       = NULL; // Controller, Network

// Server
CWorld* g_worldsv       = NULL; // Model, Server side game state
CServer* g_server       = NULL; // Controller, Server network
CGameZombie* g_svgame   = NULL; // Controller, Server game logic

// Menu
CMenu g_menu;
CFont g_consolefont;
CConsole* g_console = NULL; // see main
CNetGraph g_netgraph;

// The last server
struct serveraddress_t
{
    std::string address;
    int         port;
    std::string password; // "" = use the setting
};
serveraddress_t g_lastserver;
uint32_t g_reconnecttime = 0; // try it again at this time, 0 = no
int g_reconnecttries     = 0;
#define RECONNECT_DELAY     1500 // ms
#define RECONNECT_TRIES     3

std::string connectioncommand(const std::string& cmd, const std::string& value); // from the console
bool joinserver(const serveraddress_t& server);
void changelevel(const std::string& level); // we are the host
static std::string randomkey();

int g_run; // the app runs, as long as this is not zero

// Window
SDL_Window* g_window     = NULL;
SDL_GLContext g_glcontext = NULL;
int g_width              = 0; // current window size in pixel
int g_height             = 0;
// ----------------------------------------------------

int main(int argc, char** argv)
{
    fprintf(stderr, "%s #%s\n", LYNX_TITLE, LYNX_BUILD);
    srand((unsigned int)time(NULL));

    float dt;
    uint32_t time, oldtime;
    uint32_t fpstimer, fpscounter=0;

    // Load config file
    if(!CLynx::cfg.AddFile( "game.cfg" ))
        fprintf(stderr, "Failed to open config file.\n"); // bad, but not critical
    CFiles::MountAll(CLynx::GetBaseDir());

    CSettings::Load();
    // The server recognizes us after a lost connection
    if(CLynx::cfg.GetVarAsStr("clientid", "") == "")
        CSettings::Set("clientid", randomkey());

    // Game Modules
    // Startup SDL OpenGL window
    if(!initSDLvideo(SCREEN_WIDTH, SCREEN_HEIGHT, FULLSCREEN))
    {
        shutdownSDLvideo();
        return -1;
    }

    if(!CDraw::Init())
    {
        fprintf(stderr, "Failed to load the shaders. Is the working directory the game folder?\n");
        CDraw::Shutdown();
        shutdownSDLvideo();
        return -1;
    }

    // init menu
    menu_engine_callback_t callback;
    memset(&callback, 0, sizeof(callback));
    callback.menu_func_host = menu_func_host;
    callback.menu_func_join = menu_func_join;
    callback.menu_func_quit = menu_func_quit;
    callback.menu_func_ingame = menu_func_ingame;
    callback.menu_func_fullscreen = menu_func_fullscreen;
    callback.menu_func_vsync = menu_func_vsync;
    callback.menu_func_graphics = menu_func_graphics;
    if(!g_menu.Init(g_width, g_height, callback))
    {
        fprintf(stderr, "Failed to load menu. Is the working directory the game folder?\n");
        g_menu.Unload();
        CDraw::Shutdown();
        shutdownSDLvideo();
        return -1;
    }
    // Console
    CResourceManager consoleres(NULL);
    if(!g_consolefont.Init(&consoleres))
        fprintf(stderr, "No font for the console\n");
    CConsole console({
        menu_func_quit,
        [](const std::string& cmd) {
            if(!g_client || !g_client->IsInGame())
                return false;
            g_client->AddCommand(cmd);
            return true;
        },
        connectioncommand,
        []() { return g_client != NULL && g_server == NULL; } });
    g_console = &console;

    // Draw the menu once, before we continue
    g_menu.DisplayLoadingScreen();
    g_menu.DrawDefaultBackground();
    g_menu.Update(0.0f, 0);
    SDL_GL_SwapWindow(g_window);
    // Ok, now we have something on the screen, now we can load the rest

    // hide the cursor and grab the mouse
    if(!SDL_SetWindowRelativeMouseMode(g_window, true))
        fprintf(stderr, "Failed to grab the mouse: %s\n", SDL_GetError());

    // Init sound
    CSound::InitDevice(); // we don't care, if it won't init. No sound for you.

    // Now we are finished with loading, activate the main menu
    g_menu.DisplayMain();

    g_run = 1;
    bool playing = false; // since the start of the last frame
    oldtime = fpstimer = CLynxSys::GetTicks();
    while(g_run)
    {
        time = CLynxSys::GetTicks();
        dt = 0.001f * (float)(time-oldtime);
        if(dt > 0.150f)
        {
            // Loading a level takes some time, this is fine
            if(playing)
                fprintf(stderr, "Warning: Frame time too large: %f\n", dt);
            dt = 0.150f;
        }
        const bool wasplaying = playing;
        playing = g_client && g_client->IsInGame() && g_worldcl->GetBSP()->IsLoaded();
        oldtime = time;
        g_netgraph.Update(time, wasplaying && playing, g_client && g_client->IsInGame() ? g_client : NULL, g_worldcl);
        fpscounter++;
        if(time - fpstimer > 1000.0f)
        {
            char title[128];
            snprintf(title, sizeof(title), "%s (FPS: %i)", WINDOW_TITLE, (int)fpscounter);
            SDL_SetWindowTitle(g_window, title);
            fpscounter = 0;
            fpstimer = time;
        }

        // Update Server
        if(g_worldsv)
        {
            g_worldsv->Update(dt, time);
            g_svgame->Update(dt, time);
            g_server->Update(dt, time);
            if(g_svgame->GetNextLevel() != "")
            {
                changelevel(g_svgame->GetNextLevel());
                playing = false;
            }
        }

        if(g_reconnecttime != 0 && !g_menu.IsError()) // the player does not want to wait
            g_reconnecttime = 0;
        if(g_reconnecttime != 0 && (int32_t)(time - g_reconnecttime) >= 0)
        {
            const serveraddress_t server = g_lastserver;
            const int tries = g_reconnecttries;
            if(joinserver(server))
                g_menu.MakeInvisible();
            else
                g_menu.DisplayError("Failed to connect");
            g_reconnecttries = tries;
        }

        // Update Client
        if(g_worldcl)
        {
            g_mixer->Update(dt, time);
            if(g_client->IsInGame())
                g_worldcl->Update(dt, time);
            g_client->SetInputActive(!g_console->IsOpen() && !g_menu.IsVisible());
            g_client->Update(dt, time);
            for(const std::string& text : g_client->TakeMessages())
                g_console->Print(text);
            g_renderer->Update(dt, time);

            if(!g_client->IsRunning())
            {
                const uint32_t reason = g_client->GetDisconnectReason();
                const bool wasingame = g_client->WasInGame();
                fprintf(stderr, "Disconnected\n");
                g_console->Print(GetDisconnectText(reason));
                shutdownall();
                if(wasingame)
                    g_reconnecttries = 0;
                if(((reason == DISCONNECT_LOST && (wasingame || g_reconnecttries > 0)) || reason == DISCONNECT_RESTART) &&
                   g_reconnecttries < RECONNECT_TRIES)
                {
                    g_reconnecttries++;
                    g_reconnecttime = time + RECONNECT_DELAY;
                    g_menu.DisplayError(reason == DISCONNECT_LOST ? "Lost connection, trying again" : "Next level, please wait");
                }
                else if(reason == DISCONNECT_PASSWORD)
                    g_menu.DisplayWrongPassword(g_lastserver.address, g_lastserver.port);
                else
                    g_menu.DisplayError(GetDisconnectText(reason));
                g_menu.MakeVisible();
            }
        }
        else
        {
            // We have no gameplay background, let's clear the
            // menu screen. Otherwise the game itself is our
            // background - neat!
            g_menu.DrawDefaultBackground();
            // but since we are not in a game, we don't need > 100 fps
            SDL_Delay(30);
        }

        // Update Menu
        g_menu.Update(dt, time);

        if(g_client && !g_client->IsInGame() && !g_menu.IsVisible())
        {
            const std::string text = "Connecting to " + g_lastserver.address + "...";
            const float size = floorf(g_height/20.0f);
            matrix_t projection;
            projection.Ortho(0.0f, (float)g_width, (float)g_height, 0.0f, 0.0f, 1.0f);
            CDraw::SetMatrix(projection);
            glDisable(GL_DEPTH_TEST);
            g_consolefont.DrawGL(0.5f*(g_width - g_consolefont.GetWidth(text, size)), 0.45f*g_height, size, text);
            glEnable(GL_DEPTH_TEST);
        }

        // Statistics
        g_netgraph.Render(g_consolefont, g_width, g_height, g_client && g_client->IsInGame() ? g_client : NULL, g_worldcl, g_renderer);

        // Update Console
        g_console->Update(dt);
        g_console->Render(g_consolefont, g_width, g_height);

        if(g_screenshot)
        {
            g_screenshot = false;
            char note[96] = ""; // to find the place again
            if(g_client && g_client->IsInGame() && g_worldcl)
            {
                const vec3_t pos = g_worldcl->GetLocalController()->GetOrigin();
                snprintf(note, sizeof(note), "_at_%.1f_%.1f_%.1f_view_%.0f_%.0f", pos.x, pos.y, pos.z, g_client->GetLon(), g_client->GetLat());
            }
            const std::string path = CScreenshot::Take("screenshots", g_width, g_height, note);
            g_console->Print(path.empty() ? "No screenshot, is the folder read-only?" : "Screenshot: " + path);
        }

        // Draw GL buffer
        SDL_GL_SwapWindow(g_window);

        // Limit to 100 fps
        // so my notebook fan is quiet :-)
        const uint32_t frametime = CLynxSys::GetTicks() - time;
        if(frametime < 10)
            CLynxSys::Delay(10 - frametime);

        // Handle system events
        handleSDLevents();
        updatetextinput();
    }

    CScreenshot::Finish();
    shutdownall();
    g_console = NULL;
    consoleres.UnloadAllTextures();
    g_menu.Unload(); // free the textures while the OpenGL context is alive
    CDraw::Shutdown();
    CSound::ShutdownDevice();
    shutdownSDLvideo();

    return 0;
}

void toggleconsole()
{
    g_console->Toggle();
    CLynxSys::ReleaseAllKeys(); // the player should not run away
}

static void consolekey(const SDL_Keycode key)
{
    switch(key)
    {
    case SDLK_ESCAPE:
        toggleconsole();
        break;
    case SDLK_F10:
        g_run = 0;
        break;
    case SDLK_UP:
        g_console->KeyHistory(-1);
        break;
    case SDLK_DOWN:
        g_console->KeyHistory(1);
        break;
    case SDLK_PAGEUP:
        g_console->KeyScroll(5);
        break;
    case SDLK_PAGEDOWN:
        g_console->KeyScroll(-5);
        break;
    case SDLK_TAB:
        g_console->KeyTab();
        break;
    case SDLK_BACKSPACE:
        g_console->KeyBackspace();
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        g_console->KeyEnter();
        CSettings::UpdateKeys();
        CSound::UpdateVolume(); // this might be the changed setting
        break;
    default:
        break;
    }
}

void handleSDLevents()
{
    SDL_Event event;

    CLynxSys::ClearMouseClicks();
    while(SDL_PollEvent(&event))
    {
        switch(event.type)
        {
        case SDL_EVENT_KEY_UP:
            CLynxSys::SetKeyState(event.key.scancode, false);
            break;
        case SDL_EVENT_TEXT_INPUT:
            if(g_console->IsOpen())
                g_console->TextInput(event.text.text);
            else
                g_menu.TextInput(event.text.text);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if(g_menu.IsWaitingForKey() && !g_console->IsOpen())
                g_menu.SetKey(CSettings::KEY_MOUSE + event.button.button);
            else
                CLynxSys::MouseClick(event.button.button);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if(event.wheel.integer_y != 0) // whole notches, a touchpad sends a lot of small steps
            {
                const int key = event.wheel.integer_y > 0 ? CSettings::KEY_WHEELUP : CSettings::KEY_WHEELDOWN;
                if(g_menu.IsWaitingForKey() && !g_console->IsOpen())
                    g_menu.SetKey(key);
                else
                    CLynxSys::MouseClick(key - CSettings::KEY_MOUSE);
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            if(g_menu.IsWaitingForKey() && !g_console->IsOpen())
            {
                if(!event.key.repeat)
                    g_menu.SetKey(event.key.scancode);
                break;
            }
            if(event.key.key == SDLK_F12) // everywhere, also in the menu
            {
                g_screenshot = g_screenshot || !event.key.repeat;
                break;
            }
            // The key next to the 1, it depends on the keyboard: ^ or ~
            if(event.key.scancode == SDL_SCANCODE_GRAVE)
            {
                if(!event.key.repeat)
                    toggleconsole();
                break;
            }
            if(g_console->IsOpen())
            {
                consolekey(event.key.key);
                break;
            }
            if(!event.key.repeat && !g_menu.IsVisible() && g_client && g_client->IsInGame() &&
               (int)event.key.scancode == CSettings::GetKey(ACTION_CHAT))
            {
                g_console->OpenChat();
                CLynxSys::ReleaseAllKeys();
                break;
            }
            CLynxSys::SetKeyState(event.key.scancode, true);

            switch(event.key.key)
            {
            case SDLK_ESCAPE:
                g_menu.KeyEsc();
                break;
            case SDLK_F1:
                if(!event.key.repeat && !g_menu.IsVisible())
                    CRenderer::ToggleKeyHelp();
                break;
            case SDLK_F10:
                g_run = 0;
                break;
            case SDLK_DOWN:
                g_menu.KeyDown();
                break;
            case SDLK_UP:
                g_menu.KeyUp();
                break;
            case SDLK_LEFT:
                g_menu.KeyLeft();
                break;
            case SDLK_RIGHT:
                g_menu.KeyRight();
                break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                g_menu.KeyEnter();
                break;
            case SDLK_BACKSPACE:
                g_menu.KeyBackspace();
                break;
            default:
                break;
            }
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            CLynxSys::ReleaseAllKeys(); // we won't get the key up events
            break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            resize();
            break;
        case SDL_EVENT_QUIT:
            g_run = 0;
            break;
        default:
            break;
        };
    }
}

void updatetextinput()
{
    const bool active = g_menu.IsVisible() || g_console->IsOpen();
    if(active == SDL_TextInputActive(g_window))
        return;

    if(active)
        SDL_StartTextInput(g_window);
    else
        SDL_StopTextInput(g_window);
}

void resize()
{
    int width, height;
    if(!SDL_GetWindowSizeInPixels(g_window, &width, &height) || width < 1 || height < 1)
        return;

    g_width = width;
    g_height = height;
    glViewport(0, 0, g_width, g_height);
    g_menu.Resize(g_width, g_height);
    if(g_renderer)
        g_renderer->Resize(g_width, g_height);
}

void shutdownall()
{
    shutdown(&g_worldsv,
             &g_server,
             &g_svgame,
             &g_worldcl,
             &g_renderer,
             &g_mixer,
             &g_clgame,
             &g_client);
}

void shutdown(CWorld** worldsv,
              CServer** server,
              CGameZombie** game,
              CWorldClient** worldcl,
              CRenderer** renderer,
              CMixer** mixer,
              CGameZombie** clgame,
              CClient** client)
{
    // Client cleanup
    SAFE_RELEASE(*clgame); // first remove the game
    SAFE_RELEASE(*client); // then the network
    SAFE_RELEASE(*renderer); // then the renderer
    SAFE_RELEASE(*mixer); // no one cares about the sound
    SAFE_RELEASE(*worldcl); // last item should be the game world

    // Server cleanup
    SAFE_RELEASE(*game); // first step: stop the game logic
    SAFE_RELEASE(*server); // then the network
    SAFE_RELEASE(*worldsv); // finally the game world
}

bool restartserver(CWorld** worldsv,
                   CServer** server,
                   CGameZombie** game,
                   const int port,
                   const char* level)
{
    SAFE_RELEASE(*game);
    SAFE_RELEASE(*server);
    SAFE_RELEASE(*worldsv);

    *worldsv = new CWorld;
    *server = new CServer(*worldsv);
    (*server)->SetHostKey(randomkey());
    *game = new CGameZombie(*worldsv, *server);

    ((CSubject<EventNewClientConnected>*)*server)->AddObserver(*game);
    ((CSubject<EventClientDisconnected>*)*server)->AddObserver(*game);

    fprintf(stderr, "Starting Server at port: %i\n", port);
    if(!(*server)->Create(port))
    {
        fprintf(stderr, "Failed to create server\n");
        return false;
    }
    if(!(*game)->InitGame(level))
    {
        fprintf(stderr, "Failed to init game\n");
        return false;
    }
    fprintf(stderr, "Server running\n");
    return true;
}

bool clconnect(CWorldClient** worldcl,
               CRenderer** renderer,
               CMixer** mixer,
               CGameZombie** clgame,
               CClient** client,
               const serveraddress_t& server)
{
    SAFE_RELEASE(*client);
    SAFE_RELEASE(*clgame);
    SAFE_RELEASE(*renderer);
    SAFE_RELEASE(*mixer);
    SAFE_RELEASE(*worldcl);

    *worldcl  = new CWorldClient;
    *renderer = new CRenderer(*worldcl);
    *mixer    = new CMixer(*worldcl);
    *clgame   = new CGameZombie(*worldcl, NULL);
    *client   = new CClient(*worldcl, *clgame);

    (*mixer)->Init();
    bool success = (*renderer)->Init(g_width, g_height);
    if(!success)
    {
        fprintf(stderr, "Failed to init renderer\n");
        return false;
    }

    fprintf(stderr, "Connecting to %s:%i\n", server.address.c_str(), server.port);
    if(!(*client)->Connect(server.address.c_str(), server.port, server.password != "" ? server.password.c_str() : NULL))
    {
        fprintf(stderr, "Failed to connect to server\n");
        return false;
    }

    return true;
}

bool initSDLvideo(int width, int height, int fullscreen)
{
    fprintf(stderr, "Initialising OpenGL subsystem...\n");
    if(!SDL_InitSubSystem(SDL_INIT_VIDEO))
    {
        fprintf(stderr, "Failed to init SDL video subsystem: %s\n", SDL_GetError());
        return false;
    }

    // OpenGL 3.3 core profile. Mac OS X only accepts it as forward compatible.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    g_window = SDL_CreateWindow(WINDOW_TITLE, width, height,
                                SDL_WINDOW_OPENGL |
                                SDL_WINDOW_RESIZABLE |
                                (fullscreen ? SDL_WINDOW_FULLSCREEN : 0));
    if(!g_window)
    {
        fprintf(stderr, "Failed to create window: %s\n", SDL_GetError());
        return false;
    }

    g_glcontext = SDL_GL_CreateContext(g_window);
    if(!g_glcontext)
    {
        fprintf(stderr, "Failed to create OpenGL 3.3 context: %s\n", SDL_GetError());
        return false;
    }

    menu_func_vsync(CLynx::cfg.GetVarAsInt("vsync", 1) != 0);

    // In fullscreen mode we get the desktop resolution, and a tiling window
    // manager might also have its own opinion about our size.
    SDL_SyncWindow(g_window);
    if(!SDL_GetWindowSizeInPixels(g_window, &g_width, &g_height))
    {
        g_width = width;
        g_height = height;
    }
    glViewport(0, 0, g_width, g_height);

    fprintf(stderr, "Checking graphic hardware capabilities...\n");
    // Under Wayland there is no GLX. GLEW complains about it, but only after
    // it has successfully loaded all the OpenGL functions.
    glewExperimental = GL_TRUE; // core profile
    const GLenum err = glewInit();
    if(err != GLEW_OK && err != GLEW_ERROR_NO_GLX_DISPLAY)
    {
        fprintf(stderr, "GLEW init error: %s\n", (const char*)glewGetErrorString(err));
        return false;
    }

    fprintf(stderr, "OpenGL %s\n", (const char*)glGetString(GL_VERSION));
    if(!GLEW_VERSION_3_3)
    {
        fprintf(stderr, "Fatal error: No OpenGL 3.3 support\n");
        return false;
    }

    glClearDepth(1.0f);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    return true;
}

void shutdownSDLvideo()
{
    if(g_glcontext)
        SDL_GL_DestroyContext(g_glcontext);
    if(g_window)
        SDL_DestroyWindow(g_window);
    g_glcontext = NULL;
    g_window = NULL;
    SDL_Quit();
}

bool menu_func_host(const char *levelname, const int svport, const bool join_as_client)
{
    std::string lvl;
    int port = svport;

    // use default level and port
    if(port == 0)
        port = SV_PORT;
    if(levelname && strlen(levelname) > 0)
        lvl = levelname;
    else
        lvl = DEFAULT_LEVEL;

    // swap the buffer, so that the menu can display
    // it's loading screen
    SDL_GL_SwapWindow(g_window);

    if(!restartserver(&g_worldsv, &g_server, &g_svgame, port, lvl.c_str()))
    {
        shutdownall();
        return false;
    }

    if(join_as_client) // the password makes us the admin
        return joinserver({ "localhost", port, g_server->GetHostKey() });
    else
        return true;
}

bool menu_func_join(const char *svaddr, const int port)
{
    return joinserver({ svaddr, port, "" });
}

bool joinserver(const serveraddress_t& server)
{
    g_lastserver = server;
    g_reconnecttime = 0;
    g_reconnecttries = 0;
    if(!clconnect(&g_worldcl,
                  &g_renderer,
                  &g_mixer,
                  &g_clgame,
                  &g_client,
                  server))
    {
        fprintf(stderr, "Failed to connect\n");
        shutdownall();
        return false;
    }
    if(server.password == "") // not the own game: the menu shows this server the next time
    {
        std::string address = server.address;
        address.erase(std::remove_if(address.begin(), address.end(), [](char c) { return c == '"' || c == '#'; }), address.end());
        if(address != CLynx::cfg.GetVarAsStr("default_server", ""))
            CSettings::Set("default_server", address);
        if(server.port != CLynx::cfg.GetVarAsInt("default_port", SV_PORT))
            CSettings::Set("default_port", std::to_string(server.port));
    }

    return true;
}

void changelevel(const std::string& name)
{
    const std::string level = name; // the original is gone in a moment
    const int port = g_lastserver.port;
    g_menu.DisplayLoadingScreen();
    g_server->Shutdown(DISCONNECT_RESTART); // the other players come back
    shutdownall();
    if(menu_func_host(level.c_str(), port, true))
    {
        g_menu.DisplayMain();
        g_menu.MakeInvisible();
    }
    else
    {
        g_menu.DisplayError("Failed to start game");
        g_menu.MakeVisible();
    }
}

static std::string randomkey()
{
    std::random_device random;
    char key[MAX_CLIENT_ID_LEN + 1];
    snprintf(key, sizeof(key), "%08x%08x%08x", (unsigned int)random(), (unsigned int)random(), (unsigned int)random());
    return key;
}

std::string connectioncommand(const std::string& cmd, const std::string& value)
{
    if(cmd == "name")
    {
        std::string name = value;
        name.erase(std::remove(name.begin(), name.end(), '#'), name.end()); // a comment in the config file
        if(name != "" && !CServer::IsValidName(name))
            return "This name is too long";
        if(name != "")
            CSettings::Set("playername", name); // the client tells it the server
        return "Your name is " + CSettings::GetPlayerName();
    }
    if(cmd == "password")
    {
        if(value != "")
            CSettings::Set("password", value);
        return CLynx::cfg.GetVarAsStr("password", "") == "" ? "There is no password" : "The password is set";
    }
    if(cmd == "disconnect")
    {
        g_reconnecttime = 0;
        if(!g_client)
            return "There is no connection";
        shutdownall();
        g_menu.DisplayMain();
        g_menu.MakeVisible();
        return "Disconnected";
    }

    // connect and reconnect
    serveraddress_t server = g_lastserver;
    if(g_server)
        return "You are the host. Use disconnect first";
    if(cmd == "connect")
    {
        if(value == "")
            return "connect <address> or <address>:<port>";
        const size_t colon = value.find(':');
        server.address = value.substr(0, colon);
        server.port = colon == std::string::npos ? SV_PORT : atoi(value.c_str() + colon + 1);
        server.password = "";
        if(server.port < 1 || server.port > 65535)
            return "Invalid port";
    }
    else if(server.address == "" || server.password != "") // the own game is gone
        return "There is no last server, use connect <address>";
    if(!joinserver(server))
    {
        g_menu.DisplayError("Failed to connect");
        g_menu.MakeVisible();
        return "Failed to connect";
    }
    g_menu.DisplayMain();
    g_menu.MakeInvisible();
    return "Connecting to " + server.address + ":" + std::to_string(server.port);
}

void menu_func_quit()
{
    g_run = 0;
}

void menu_func_fullscreen(const bool fullscreen)
{
    if(!SDL_SetWindowFullscreen(g_window, fullscreen)) // the window size event follows
        fprintf(stderr, "Failed to change the window: %s\n", SDL_GetError());
}

void menu_func_vsync(const bool vsync)
{
    if(!SDL_GL_SetSwapInterval(vsync ? 1 : 0)) // the driver might have its own opinion
        fprintf(stderr, "Failed to change VSync: %s\n", SDL_GetError());
}

void menu_func_graphics()
{
    if(g_renderer) // otherwise the next game uses the settings
        g_renderer->UpdateGraphics();
}

bool menu_func_ingame()
{
    return g_worldcl != NULL;
}

