#include <stdio.h>
#include <algorithm>
#include <string>
#include <assert.h>
#include "lynxsys.h"
#include <time.h>
#include <signal.h>
#include "Server.h"
#include "GameZombie.h"
#include "Files.h"


static volatile sig_atomic_t g_run = 1;
static void quit(int) { g_run = 0; }

// Play one level. nextlevel: "" or the level the admin wants to play
static bool runserver(const int svport, const std::string& level, std::string* nextlevel)
{
    // Game Modules
    CWorld worldsv; // Model
    CServer server(&worldsv); // Controller
    CGameZombie svgame(&worldsv, &server); // Controller

    ((CSubject<EventNewClientConnected>*)&server)->AddObserver(&svgame);
    ((CSubject<EventClientDisconnected>*)&server)->AddObserver(&svgame);

    fprintf(stderr, "Starting Server at port: %i, level: %s\n", svport, level.c_str());
    if(!server.Create(svport))
    {
        fprintf(stderr, "Failed to create server on port: %i\n", svport);
        return false;
    }
    if(!svgame.InitGame(level.c_str()))
    {
        fprintf(stderr, "Failed to init game\n");
        return false;
    }
    fprintf(stderr, "Server running\n");

    uint32_t oldtime = CLynxSys::GetTicks();
    while(g_run && svgame.GetNextLevel() == "")
    {
        const uint32_t time = CLynxSys::GetTicks();
        const float dt = std::min(0.001f * (float)(time-oldtime), 0.150f); // same limit as in lynx3d
        oldtime = time;

        // Update Game Classes
        svgame.Update(dt, time);
        worldsv.Update(dt, time);
        server.Update(dt, time);

        // Limit to 100 fps, the same rate as a game hosted by lynx3d
        const uint32_t frametime = CLynxSys::GetTicks() - time;
        if(frametime < 10)
            CLynxSys::Delay(10 - frametime);
    }
    *nextlevel = svgame.GetNextLevel();
    server.Shutdown(g_run ? DISCONNECT_RESTART : DISCONNECT_QUIT);
    return true;
}

int main(int argc, char** argv)
{
    int svport = 9999;
    std::string level;

    if(argc > 1) // port
    {
        svport = atoi(argv[1]);
    }
    if(argc > 2) // level
    {
        level = argv[2];
    }
    srand((unsigned int)time(NULL));

    if(!CLynx::cfg.AddFile("game.cfg")) // for the sv_ settings
        fprintf(stderr, "Failed to open config file.\n"); // not critical
    CFiles::MountAll(CLynx::GetBaseDir());

    if(level == "")
        level = CLynx::cfg.GetVarAsStr("level", "crossing/crossing.lbsp");

    signal(SIGINT, quit);
    signal(SIGTERM, quit);

    std::string nextlevel = level;
    while(g_run && nextlevel != "")
    {
        const std::string current = nextlevel;
        if(!runserver(svport, current, &nextlevel))
            return -1;
    }

    fprintf(stderr, "Server stopped\n");
    return 0;
}


