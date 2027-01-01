#include <assert.h>
#include <algorithm>
#include <stdio.h>
#include "GameZombie.h"
#include "GameObjZombie.h"
#include "GameObjProjectile.h"

#define MAX_ZOMBIES         500
#define MAX_BODIES          60      // dead zombies in the level, the oldest is removed first
#define BODY_MIN_TIME       1500    // ms, it has to fall down first
#define BODY_TIME           60000   // ms, without waves. Otherwise they stay until the pause
#define BODY_PAUSE_DELAY    4000    // ms since the start of the pause
#define BODY_PAUSE_INTERVAL 250     // then one after another
#define MAX_ZOMBIE_SPEED    15.3f   // the player has a chance to run away
#define WAVE_FIRST_PAUSE    15000   // ms, enough time to find something
#define WAVE_PAUSE_TIME     25000
#define WAVE_RESPAWN_HEALTH 50      // of a dead player after the wave, it is not better than to survive
#define WAVE_GAMEOVER_TIME  7000
#define WAVE_SPAWN_INTERVAL 400     // ms between two zombies, for one player
#define SPAWN_MIN_DIST      25.0f   // length of the way to the next player in m
#define SPAWN_MAX_DIST      120.0f
#define BEEP_DIST           22.0f   // 10 m: listen, it is close
#define BEEP_INTERVAL       4500    // ms
#define ITEM_MIN_DIST       15.0f   // length of the way to the next player in m
#define ITEM_MAX_DIST       90.0f   // if possible. Nobody finds a box at the other end of a large level
#define ITEM_DIST           25.0f   // between two items
#define ITEM_MIN_ITEM_DIST  5.0f    // if there is not enough space
#define ITEM_LOST_DIST      130.0f  // everybody has left: put it somewhere else
#define RARE_AMMO_CHANCE    40      // percent, for a box with rockets or grenades in a pause
#define ITEM_TRIES          4       // one per second, then a hidden place is not necessary any more
#define SESSION_TIME        300000  // ms, a player with a lost connection can come back
#define SESSION_WAIT        60000   // ms, the game waits for the last player
#define ADMIN_TRIES         3
#define INPUT_TIMEOUT       250     // ms without a packet, until the fire key gets released

/// Virus samples, see sample_t
static const struct
{
    const char* name;
    int chance;     ///< percent, 100 together
    int percent;    ///< so many zombies less in the next wave
} SAMPLES[SAMPLE_COUNT] =
{
    {"",        0,  0},
    {"green",  65, 30},
    {"yellow", 25, 50},
    {"red",    10, 70}
};

CGameZombie::CGameZombie(CWorld* world, CServer* server) : CGameLogic(world, server)
{
    m_wavestate = WAVE_OFF;
    m_wave = 0;
    m_sample = SAMPLE_NONE;
    m_nextbeep = 0;
    m_tospawn = 0;
    m_statetime = 0;
    m_nextspawn = 0;
    m_spawninterval = WAVE_SPAWN_INTERVAL;
    m_nextnav = 0;
    m_nexthelp = 0;
    m_oldtime = 0;
    m_nextsink = 0;
    m_restock = false;
    std::fill(m_rareammo, m_rareammo + WEAPON_COUNT, false);
    for(int i=0;i<ITEM_COUNT;i++)
    {
        m_nextitem[i] = 0;
        m_newitems[i] = 0;
        m_itemtries[i] = 0;
    }
}

CGameZombie::~CGameZombie(void)
{

}

// Precache functions
struct gamezombie_precache_t
{
    const char* path; // path to resource
    resource_type_t type; // see ResourceManager.h
};

// list of resources to load
static const gamezombie_precache_t g_game_zombie_precache[] =
{
    // be aware, that Linux is case-sensitive
    {"launcher/launcher.md5mesh"      , LYNX_RESOURCE_TYPE_MD5}   ,
    {"pistol/pistol.md5mesh"          , LYNX_RESOURCE_TYPE_MD5}   ,
    {"shotgun/shotgun.md5mesh"        , LYNX_RESOURCE_TYPE_MD5}   ,
    {"double/double.md5mesh"          , LYNX_RESOURCE_TYPE_MD5}   ,
    {"sniper/sniper.md5mesh"          , LYNX_RESOURCE_TYPE_MD5}   ,
    {"k98/k98.md5mesh"                , LYNX_RESOURCE_TYPE_MD5}   ,
    {"grenadelauncher/grenadelauncher.md5mesh", LYNX_RESOURCE_TYPE_MD5},
    {"mp5/mp5.md5mesh"               , LYNX_RESOURCE_TYPE_MD5}   ,
    {"ammo_mp5/ammo_mp5.md5mesh"        , LYNX_RESOURCE_TYPE_MD5}   ,
    {"ammo_shotgun/ammo_shotgun.md5mesh", LYNX_RESOURCE_TYPE_MD5}   ,
    {"ammo_rocket/ammo_rocket.md5mesh"  , LYNX_RESOURCE_TYPE_MD5}   ,
    {"ammo_sniper/ammo_sniper.md5mesh"  , LYNX_RESOURCE_TYPE_MD5}   ,
    {"ammo_k98/ammo_k98.md5mesh"        , LYNX_RESOURCE_TYPE_MD5}   ,
    {"ammo_grenade/ammo_grenade.md5mesh", LYNX_RESOURCE_TYPE_MD5}   ,
    {"medkit/medkit.md5mesh"         , LYNX_RESOURCE_TYPE_MD5}   ,
    {"painkillers/painkillers.md5mesh", LYNX_RESOURCE_TYPE_MD5}  ,
    {"player/player.md5mesh"         , LYNX_RESOURCE_TYPE_MD5}   ,
    {"crawler/crawler.md5mesh"       , LYNX_RESOURCE_TYPE_MD5}   ,
    {"zombie/zombie.md5mesh"         , LYNX_RESOURCE_TYPE_MD5}   ,
    {"zombie/pale.md5mesh"            , LYNX_RESOURCE_TYPE_MD5}   ,
    {"zombie/fat.md5mesh"             , LYNX_RESOURCE_TYPE_MD5}   ,
    {"zombie/burnt.md5mesh"           , LYNX_RESOURCE_TYPE_MD5}   ,
    {"zombie/armless.md5mesh"         , LYNX_RESOURCE_TYPE_MD5}   ,
    {"rocket/rocket.md5mesh"         , LYNX_RESOURCE_TYPE_MD5}   ,
    {"grenade/grenade.md5mesh"        , LYNX_RESOURCE_TYPE_MD5}   ,
    {"molotov/molotov.md5mesh"        , LYNX_RESOURCE_TYPE_MD5}   ,
    {"flare/flare.md5mesh"            , LYNX_RESOURCE_TYPE_MD5}   ,
    {"aed/aed.md5mesh"                , LYNX_RESOURCE_TYPE_MD5}   ,
    {"sample/sample.md5mesh"          , LYNX_RESOURCE_TYPE_MD5}   ,
    {"sample_yellow/sample_yellow.md5mesh", LYNX_RESOURCE_TYPE_MD5},
    {"sample_red/sample_red.md5mesh"  , LYNX_RESOURCE_TYPE_MD5}   ,
    {"defib/defib.md5mesh"            , LYNX_RESOURCE_TYPE_MD5}   ,
    {"weapon/pistol.ogg"              , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/pistol_out.ogg"          , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/pistol_in.ogg"           , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/pistol_slide.ogg"        , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/mp5.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/mp5_out.ogg"             , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/mp5_in.ogg"              , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/mp5_cock.ogg"            , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/mp5_slap.ogg"            , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/shotgun.ogg"             , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/shotgun_in.ogg"          , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/double.ogg"              , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/double_out.ogg"          , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/double_in.ogg"           , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/rocket.ogg"              , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/rocket_out.ogg"          , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/rocket_in.ogg"           , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/sniper.ogg"              , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/sniper_out.ogg"          , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/sniper_in.ogg"           , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/k98.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/k98_out.ogg"             , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/k98_in.ogg"              , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/grenade.ogg"            , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/grenade_out.ogg"        , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/grenade_in.ogg"         , LYNX_RESOURCE_TYPE_SOUND} ,
    {"weapon/grenade_close.ogg"      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"impact1.ogg"                    , LYNX_RESOURCE_TYPE_SOUND} ,
    {"impact2.ogg"                    , LYNX_RESOURCE_TYPE_SOUND} ,
    {"impact3.ogg"                    , LYNX_RESOURCE_TYPE_SOUND} ,
    {"impact4.ogg"                    , LYNX_RESOURCE_TYPE_SOUND} ,
    {"explosion1.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"explosion2.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"throw.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"bounce1.ogg"                     , LYNX_RESOURCE_TYPE_SOUND} ,
    {"bounce2.ogg"                     , LYNX_RESOURCE_TYPE_SOUND} ,
    {"molotov.ogg"                     , LYNX_RESOURCE_TYPE_SOUND} ,
    {"fire.ogg"                        , LYNX_RESOURCE_TYPE_SOUND} ,
    {"flare.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"defib.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"shock.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"firerain.ogg"                    , LYNX_RESOURCE_TYPE_SOUND} ,
    {"rain.ogg"                        , LYNX_RESOURCE_TYPE_SOUND} ,
    {"thunder.ogg"                     , LYNX_RESOURCE_TYPE_SOUND} ,
    {"gib1.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"gib2.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"gib3.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"flesh1.ogg"                     , LYNX_RESOURCE_TYPE_SOUND} ,
    {"flesh2.ogg"                     , LYNX_RESOURCE_TYPE_SOUND} ,
    {"flesh3.ogg"                     , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiehit1.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiehit2.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiehit3.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiehit4.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiehit5.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiedie1.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiedie2.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiedie3.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiedie4.ogg"                 , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieattack1.ogg"              , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieattack2.ogg"              , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieattack3.ogg"              , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieattack4.ogg"              , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiestartle1.ogg"             , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiestartle2.ogg"             , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiestartle3.ogg"             , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombiestartle4.ogg"             , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieidle1.ogg"                , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieidle2.ogg"                , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieidle3.ogg"                , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieidle4.ogg"                , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieidle5.ogg"                , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieidle6.ogg"                , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieidle7.ogg"                , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zombieidle8.ogg"                , LYNX_RESOURCE_TYPE_SOUND} ,
    {"step1.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"step2.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"step3.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"step4.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"step5.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"step6.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"pain1.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"pain2.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"pain3.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"pain4.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"death.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"land.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"ammo.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"medkit.ogg"                     , LYNX_RESOURCE_TYPE_SOUND} ,
    {"pills.ogg"                      , LYNX_RESOURCE_TYPE_SOUND} ,
    {"draw.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"zoom.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"hit.ogg"                        , LYNX_RESOURCE_TYPE_SOUND} ,
    {"headshot.ogg"                   , LYNX_RESOURCE_TYPE_SOUND} ,
    {"sample.ogg"                     , LYNX_RESOURCE_TYPE_SOUND} ,
    {"wave.ogg"                       , LYNX_RESOURCE_TYPE_SOUND} ,
    {"survived.ogg"                   , LYNX_RESOURCE_TYPE_SOUND} ,
    {"gameover.ogg"                   , LYNX_RESOURCE_TYPE_SOUND} ,

    {"normal.jpg"                    , LYNX_RESOURCE_TYPE_TEXTURE}
};
static const int g_game_zombie_precache_count = sizeof(g_game_zombie_precache) / sizeof(g_game_zombie_precache[0]);

void CGameZombie::Precache(CResourceManager* resman)
{
    std::string names;
    for(int i=0;i<g_game_zombie_precache_count;i++)
    {
        const std::string path = g_game_zombie_precache[i].path;
        names += (i > 0 ? ", " : "") + path.substr(path.rfind('/') + 1);
        resman->Precache(g_game_zombie_precache[i].path,
                         g_game_zombie_precache[i].type);
    }
    if(!resman->IsServer())
        fprintf(stderr, "Precache: %s\n", names.c_str());
}

bool CGameZombie::InitGame(const char* level)
{
    // Loading level
    std::string leveluser(level);
    std::string levelpath;
    if(leveluser.length() < 1)
    {
        fprintf(stderr, "GameZombie init failed, level argument is null");
        return false;
    }
    levelpath = CLynx::GetBaseDirLevel() + leveluser;
    bool success = GetWorld()->LoadLevel(levelpath);
    if(!success)
    {
        fprintf(stderr, "Game: Failed to load level: %s\n", levelpath.c_str());
        return false;
    }

    if(CLynx::cfg.GetVarAsInt("sv_waves", 1))
    {
        m_nav.Build(GetWorld(), 2.0f);
        GetWorld()->RemoveSpawnPoints(m_nav.FindClosedSpawnPoints(GetWorld()));
        const std::vector<bool> area = m_nav.FindPlayerArea(GetWorld());
        m_itemnodes.clear();
        for(int i=0;i<(int)area.size();i++)
            if(area[i])
                m_itemnodes.push_back(i);
        fprintf(stderr, "Path finding: %i nodes, %i for players\n", m_nav.GetNodeCount(), (int)m_itemnodes.size());
        StartPause(WAVE_FIRST_PAUSE);
        return true;
    }

    // Always the same number of zombies
    const int zombocount = std::max(0, std::min(CLynx::cfg.GetVarAsInt("sv_zombies", 10), MAX_ZOMBIES)); // this is zombo.count
    for(int i=0;i<zombocount;i++)
    {
        bspbin_spawn_t point = GetWorld()->GetBSP()->GetRandomSpawnPoint();
        CGameObjZombie* zombie = new CGameObjZombie(GetWorld());

        zombie->Respawn(point.point, point.rot);
        GetWorld()->AddObj(zombie);
    }

    return true;
}

// New client connected
void CGameZombie::Notify(EventNewClientConnected e)
{
    CGameObjPlayer* player;
    vec3_t spawn = GetWorld()->GetBSP()->GetRandomSpawnPoint().point;
    player = new CGameObjPlayer(GetWorld());
    player->SetClientID(this, e.client->GetID()); // let's do this early

    player->SetOrigin(spawn);
    player->SetResource(CLynx::GetBaseDirModel() + "player/player.md5mesh");
    player->SetRadius(2.0f);
    CGameObjPlayer::SetBoxes(player);
    player->SetAnimation(ANIMATION_IDLE);

    GetWorld()->AddObj(player, true); // set this argument to true, so that we are directly in the next serialize message
    e.client->movecheck.Reset(player->GetOrigin(), GetWorld()->GetLeveltime());
    e.client->m_obj = player->GetID(); // Link this object with the client

    player->InitHUD();
    player->ActivateWeapon(WEAPON_MP5); // give this man a gun

    const auto iter = m_sessions.find(e.client->clientid);
    if(e.client->clientid.empty() || iter == m_sessions.end())
        return;
    session_t session = (*iter).second;
    m_sessions.erase(iter);
    if(GetWorld()->GetLeveltime() - session.time > SESSION_TIME)
        return;
    e.client->hud.score = session.score;
    e.client->hud.headshots = session.headshots;
    e.client->deaths = session.deaths;
    e.client->zombiekills = session.zombiekills;
    e.client->playerkills = session.playerkills;
    e.client->multikill = session.multikill;
    // A lost connection is not a way to come back to life
    const bool samewave = m_wavestate != WAVE_OFF && m_wavestate != WAVE_PAUSE && session.wave == m_wave;
    if(session.player.health > 0 || samewave)
        player->SetState(session.player);
}

void CGameZombie::Notify(EventClientDisconnected e)
{
    CGameObjPlayer* player = (CGameObjPlayer*)GetWorld()->GetObj(e.client->m_obj);
    if(!player)
        return;
    assert(player->GetType() == GAME_OBJ_TYPE_PLAYER);
    if(!e.client->clientid.empty())
        m_sessions[e.client->clientid] = { GetWorld()->GetLeveltime(), m_wave, player->GetState(),
                                           e.client->hud.score, e.client->hud.headshots, e.client->deaths,
                                           e.client->zombiekills, e.client->playerkills, e.client->multikill };
    player->SetClientID(this, -1);
    GetWorld()->DelObj(e.client->m_obj);
    e.client->m_obj = 0;

    // in case of confusion: the player object is unlinked from
    // the network client info, because the object will
    // be destroyed at the end of the frame. but in the
    // meantime something could happen with the player object.
    // so we make sure no one gets an invalid CClientInfo* pointer.
}

void CGameZombie::Update(const float dt, const uint32_t ticks)
{
    CGameObj* obj;
    OBJITER iter;
    CClientInfo* client;
    bool thinktick;

    UpdateWaves();
    // Low gravity is a cheat, 100 = normal
    const int gravity = CLynx::cfg.GetVarAsInt("sv_gravity", 100);
    const float factor = CLynx::cfg.GetVarAsInt("sv_cheats", 0) ? 0.01f*std::max(5, std::min(gravity, 400)) : 1.0f;
    GetWorld()->SetGravity(factor*CWorld::DefaultGravity());

    if(ticks - m_oldtime > THINK_INTERVAL)
    {
        thinktick = true;
        m_oldtime = ticks;
    }
    else
    {
        thinktick = false;
    }

    std::vector<CGameObjZombie*> bodies;
    for(iter = GetWorld()->ObjBegin();iter!=GetWorld()->ObjEnd();iter++)
    {
        obj = (CGameObj*)(*iter).second;

        if(obj->GetFlags() & OBJ_FLAGS_BODY)
        {
            if(obj->GetType() == GAME_OBJ_TYPE_ZOMBIE && !(obj->GetFlags() & OBJ_FLAGS_GHOST))
                bodies.push_back((CGameObjZombie*)obj);
            if(obj->locGetIsOnGround()) // it does not slide through the level
                obj->SetVel(obj->GetVel()*std::max(0.0f, 1.0f - 5.0f*dt));
            if(obj->GetType() == GAME_OBJ_TYPE_ZOMBIE)
                ((CGameObjZombie*)obj)->UpdateSpin(dt);
        }

        if(thinktick)
            obj->m_think.DoThink(GetWorld()->GetLeveltime());
        if(thinktick && obj->GetType() == GAME_OBJ_TYPE_ZOMBIE)
            ((CGameObjZombie*)obj)->UpdateFire(GetWorld()->GetLeveltime());

        const vec3_t oldorigin = obj->GetOrigin();
        GetWorld()->ObjMove(obj, dt);
        if(obj->GetOrigin().y < -500.0f)
        {
            fprintf(stderr, "GameZombie: obj in free fall (on ground: %s) obj id: %i res: %s\n",
                    obj->locGetIsOnGround() ? "true" : "false",
                    obj->GetID(), obj->GetResource().c_str());
            // Somehow the object is in free fall. A monster is lost: in a wave,
            // nobody has to search for it. Without waves there is a new one.
            if(obj->GetType() != GAME_OBJ_TYPE_PLAYER)
            {
                if(obj->GetType() == GAME_OBJ_TYPE_ZOMBIE && ((CGameObjZombie*)obj)->GetReplace())
                {
                    ((CGameObjZombie*)obj)->SetReplace(false);
                    ((CGameObjZombie*)obj)->SpawnReplacement();
                }
                GetWorld()->DelObj(obj->GetID());
                continue;
            }
            // Now we just select a random spawn point and place the player with
            // zero velocity there.
            bspbin_spawn_t point = GetWorld()->GetBSP()->GetRandomSpawnPoint();
            if(((CGameObjPlayer*)obj)->IsDead())
                ((CGameObjPlayer*)obj)->Teleport(point.point); // stays dead
            else
                obj->Respawn(point.point, point.rot);
            continue;
        }

        if(obj->GetType() == GAME_OBJ_TYPE_PLAYER)
        {
            // set player animation to run, if horizontal speed is > 0
            const bool pistol = obj->GetWeaponType() == WEAPON_PISTOL;
            ((CGameObjPlayer*)obj)->UpdateDown();
            ((CGameObjPlayer*)obj)->UpdatePainkillers();
            if(obj->GetHealth() <= 0)
                obj->SetAnimation(ANIMATION_DEATH);
            else if((obj->GetVel().x*obj->GetVel().x + obj->GetVel().z*obj->GetVel().z) > 0.25f)
                obj->SetAnimation(pistol ? ANIMATION_RUN_PISTOL : ANIMATION_RUN);
            else
                obj->SetAnimation(pistol ? ANIMATION_IDLE_PISTOL : ANIMATION_IDLE);

            client = ((CGameObjPlayer*)obj)->GetClient();
            if(client) // safety check: maybe the object is associated with an invalid client id
            {
                ProcessClientCmds((CGameObjPlayer*)obj, client);
                if(!((CGameObjPlayer*)obj)->IsDown()) // only the head can turn
                    ClientMouse(obj, client->lat, client->lon);
                std::vector<std::string> commands;
                commands.swap(client->commands);
                for(const std::string& line : commands)
                    ProcessCommand((CGameObjPlayer*)obj, client, line);
            }
        }
        else if(obj->GetType() == GAME_OBJ_TYPE_ZOMBIE && thinktick && obj->GetHealth() > 0)
        {
            // Push the other zombies away. Every zombie looks at all of the others, but this
            // is only a small part of the time, even for a large wave
            OBJITER iter2;
            CGameObj* obj2;
            for(iter2 = GetWorld()->ObjBegin();iter2!=GetWorld()->ObjEnd();iter2++)
            {
                obj2 = (CGameObj*)(*iter2).second;
                if(obj2 == obj || obj2->GetType() != GAME_OBJ_TYPE_ZOMBIE)
                    continue;
                if(obj2->GetHealth() <= 0) // don't push dead bodies
                    continue;

                const float savey = obj2->GetVel().y;
                const float force = 175.0f; // not really a force, where f = ma
                vec3_t diff(obj2->GetOrigin() - obj->GetOrigin());
                float difflen = diff.Abs();
                if(difflen > (obj2->GetRadius()+obj->GetRadius()))
                    continue;
                difflen = lynxmath::Sqrt(difflen);
                if(difflen < 0.75f)
                    difflen = 0.75f;
                diff.y = 0.0f;
                diff = dt*diff*force*1/(difflen*difflen);
                diff += obj2->GetVel();
                if(diff.AbsSquared()>25.0f)
                    diff.SetLength(5.0f);
                diff.y = savey;
                obj2->SetVel(diff);
            }
        }
        else if(obj->GetType() == GAME_OBJ_TYPE_PROJECTILE &&
                !(obj->GetFlags()&OBJ_FLAGS_GHOST))
        {
            // Projectiles are ghosts for a few seconds after the impact, to fade
            // out the particles. ignore them as ghost objects.

            // Check if there was a player or a monster on the way.
            CGameObjProjectile* projectile = (CGameObjProjectile*)obj;
            const vec3_t path = obj->GetOrigin() - oldorigin;
            world_obj_trace_t trace;
            trace.start = oldorigin;
            trace.dir = path;
            trace.radius = obj->GetRadius();
            trace.excludeobj_id = obj->GetID();
            // A player can be as fast as the own rocket (jump). It still hurts
            // if it explodes nearby.
            const std::vector<int> owner(1, projectile->GetOwner());
            trace.excludelist = &owner;
            if(GetWorld()->TraceObj(&trace, path.Abs()) && trace.hitobj &&
               (trace.hitobj->GetType() == GAME_OBJ_TYPE_PLAYER ||
                trace.hitobj->GetType() == GAME_OBJ_TYPE_ZOMBIE)) // we have hit something
            {
                projectile->OnHitObj(trace.hitpoint, (CGameObj*)trace.hitobj);
            }
            if(!(obj->GetFlags()&OBJ_FLAGS_GHOST))
                projectile->Fly(dt);
        }
    }

    UpdateBodies(bodies);
}

// The dead stay where they are, until there is a pause to clean up
void CGameZombie::UpdateBodies(std::vector<CGameObjZombie*>& bodies)
{
    const uint32_t now = GetWorld()->GetLeveltime();
    const int maxbodies = std::max(0, std::min(CLynx::cfg.GetVarAsInt("sv_bodies", MAX_BODIES), MAX_ZOMBIES));
    bodies.erase(std::remove_if(bodies.begin(), bodies.end(),
                                [](const CGameObjZombie* body) { return body->IsSinking(); }), bodies.end());
    std::stable_sort(bodies.begin(), bodies.end(), [](const CGameObjZombie* a, const CGameObjZombie* b) {
        return a->GetDeathTime() < b->GetDeathTime(); });
    for(int i=0;i<(int)bodies.size();i++) // the oldest first
    {
        const uint32_t age = now - bodies[i]->GetDeathTime();
        if(age < BODY_MIN_TIME)
            break;
        if((int)bodies.size() - i > maxbodies || (m_wavestate == WAVE_OFF && age > BODY_TIME))
            bodies[i]->Sink();
        else if(m_wavestate == WAVE_PAUSE && now >= m_nextsink)
        {
            bodies[i]->Sink();
            m_nextsink = now + BODY_PAUSE_INTERVAL;
        }
        else
            break;
    }
}

void CGameZombie::ProcessCommand(CGameObjPlayer* player, CClientInfo* client, const std::string& line)
{
    if(client->disconnected)
        return;
    const size_t space = line.find(' ');
    const std::string cmd = line.substr(0, space);
    std::string value = space == std::string::npos ? "" : line.substr(space + 1);
    value.erase(0, value.find_first_not_of(' '));
    value.erase(value.find_last_not_of(' ') + 1);

    if(cmd == "iddqd" || cmd == "idkfa" || cmd == "respawn")
        ProcessCheat(player, client, cmd);
    else if(cmd == "say")
    {
        if(value != "")
            GetServer()->Print(NULL, client->name + ": " + value);
    }
    else if(cmd == "name")
    {
        if(!CServer::IsValidName(value))
        {
            GetServer()->Print(client, "Invalid name");
            return;
        }
        const std::string name = GetServer()->GetUniqueName(client, value);
        if(name == client->name)
            return;
        GetServer()->Print(NULL, client->name + " is now " + name);
        client->name = name;
    }
    else if(cmd == "kill")
    {
        if(player->IsDead())
            return;
        player->Kill();
        GetServer()->Print(NULL, client->name + " has given up");
    }
    else if(cmd == "admin")
        CheckAdminPassword(client, value);
    else if(cmd == "kick" || cmd == "map" || cmd == "restart" || cmd == "set")
    {
        if(client->admin)
            ProcessAdminCommand(client, cmd, value);
        else
            GetServer()->Print(client, "Only for the admin. Use: admin <password>");
    }
    else
        GetServer()->Print(client, "Unknown command: " + cmd);
}

void CGameZombie::CheckAdminPassword(CClientInfo* client, const std::string& password)
{
    const std::string adminpassword = CLynx::cfg.GetVarAsStr("sv_adminpassword", "");
    if(client->admin)
        GetServer()->Print(client, "You are the admin");
    else if(adminpassword == "")
        GetServer()->Print(client, "This server has no admin password");
    else if(password == adminpassword)
    {
        client->admin = true;
        client->admintries = 0;
        fprintf(stderr, "SV: %s is the admin\n", client->name.c_str());
        GetServer()->Print(client, "You are the admin: kick, map, restart, sv_...");
    }
    else
    {
        fprintf(stderr, "SV: Wrong admin password from %s (%s)\n", client->name.c_str(), client->GetHostname().c_str());
        GetServer()->Print(client, "Wrong password");
        if(++client->admintries >= ADMIN_TRIES)
            GetServer()->Kick(client);
    }
}

void CGameZombie::ProcessAdminCommand(CClientInfo* client, const std::string& cmd, const std::string& value)
{
    if(cmd == "restart")
    {
        RestartGame();
        GetServer()->Print(NULL, "The game starts again");
    }
    else if(cmd == "map")
    {
        std::string list;
        for(const std::string& level : CBSPLevel::FindLevels())
        {
            const std::string name = CBSPLevel::GetLevelName(level);
            if(value == name || value == level)
            {
                m_nextlevel = level;
                GetServer()->Print(NULL, "Next level: " + name);
                return;
            }
            list += " " + name;
        }
        GetServer()->Print(client, "Levels:" + list);
    }
    else if(cmd == "kick")
    {
        // The beginning of the name is enough, if there is only one player
        CClientInfo* found = NULL;
        int count = 0;
        for(CLIENTITER iter=GetServer()->GetClientBegin();iter!=GetServer()->GetClientEnd();iter++)
        {
            CClientInfo* other = (*iter).second;
            if(value == "" || !other->got_challenge || other->disconnected || other->name.compare(0, value.size(), value) != 0)
                continue;
            found = other;
            count++;
            if(other->name == value)
            {
                count = 1;
                break;
            }
        }
        if(count != 1)
        {
            GetServer()->Print(client, count == 0 ? "No player with this name" : "More than one player with this name");
            return;
        }
        GetServer()->Print(NULL, found->name + " was kicked");
        GetServer()->Kick(found);
    }
    else // set <variable> <value>
    {
        const size_t space = value.find(' ');
        const std::string name = value.substr(0, space);
        const cvar_t* cvar = CLynx::cfg.GetVar(name, "", false);
        if(name.compare(0, 3, "sv_") != 0 || !cvar)
        {
            GetServer()->Print(client, "Unknown setting: " + name);
            return;
        }
        const bool secret = name.find("password") != std::string::npos;
        if(space != std::string::npos)
        {
            std::string newvalue = value.substr(space + 1);
            newvalue.erase(std::remove(newvalue.begin(), newvalue.end(), '"'), newvalue.end());
            CLynx::cfg.AddLine(name + " \"" + newvalue + "\"");
        }
        GetServer()->Print(client, secret ? name + " is secret" : name + " is \"" + cvar->string + "\"");
    }
}

bool CGameZombie::IsTeammate(const CGameObjPlayer* player, const CGameObjPlayer* other) const
{
    return m_wavestate != WAVE_OFF || CLynx::cfg.GetVarAsInt("sv_zombies", 10) > 0;
}

void CGameZombie::OnPlayerKilled(CGameObjPlayer* victim, CGameObj* dealer, const bool reflected)
{
    CClientInfo* client = victim->GetClient();
    if(!client)
        return;
    const char* weapon = dealer ? dealer->GetWeaponName() : NULL;
    if(!weapon)
    {
        const bool zombie = dealer && dealer->GetType() == GAME_OBJ_TYPE_ZOMBIE;
        GetServer()->Print(NULL, client->name + (zombie ? " was killed by a zombie" : " has died"));
        return;
    }
    const std::string suffix = std::string(" (") + weapon + ")";
    if(dealer->GetAttacker() == victim->GetID())
    {
        client->hud.score--; // too bad
        GetServer()->Print(NULL, client->name + (reflected ? " was killed by reflected friendly fire" : " has killed themselves") + suffix);
        return;
    }
    CGameObjPlayer* attacker = CGameObjPlayer::Find(GetWorld(), dealer->GetAttacker());
    CClientInfo* killer = attacker ? attacker->GetClient() : NULL;
    if(!killer) // e.g. the grenade of somebody who has left
    {
        GetServer()->Print(NULL, client->name + " has died" + suffix);
        return;
    }
    const bool teammate = IsTeammate(victim, attacker);
    killer->playerkills++;
    if(!teammate) // no points for a friend
    {
        killer->hud.score++;
        killer->AddMultikill(GetWorld()->GetLeveltime());
    }
    GetServer()->Print(NULL, killer->name + " killed " + (teammate ? "teammate " : "") + client->name + suffix);
}

void CGameZombie::OnPlayerRevived(CGameObjPlayer* player, CGameObjPlayer* helper)
{
    if(player->GetClient() && helper->GetClient())
        GetServer()->Print(NULL, helper->GetClient()->name + " has revived " + player->GetClient()->name);
}

void CGameZombie::PrintPickup(CGameObjPlayer* player, const std::string& what, const std::string& hint)
{
    CClientInfo* finder = player->GetClient();
    if(!finder)
        return;
    for(CLIENTITER iter=GetServer()->GetClientBegin();iter!=GetServer()->GetClientEnd();iter++)
    {
        CClientInfo* client = (*iter).second;
        GetServer()->Print(client, client == finder ? "You have found " + what + hint : finder->name + " picked up " + what);
    }
}

void CGameZombie::FindSample(CGameObjPlayer* player, const sample_t sample)
{
    m_sample = std::max(m_sample, sample); // one from the last wave, and one from the pause
    const CClientInfo* finder = player->GetClient();
    for(CLIENTITER iter=GetServer()->GetClientBegin();iter!=GetServer()->GetClientEnd();iter++)
    {
        CClientInfo* client = (*iter).second;
        GetServer()->Print(client, (client == finder || !finder ? std::string("You have") : finder->name + " has") +
                                   std::string(" found a ") + SAMPLES[sample].name + " virus sample: " +
                                   std::to_string(SAMPLES[sample].percent) + " % fewer zombies in the next wave");
    }
}

void CGameZombie::RestartGame()
{
    m_sessions.clear();
    RemoveObjects(GAME_OBJ_TYPE_ITEM);
    if(m_wavestate != WAVE_OFF)
        RemoveObjects(GAME_OBJ_TYPE_ZOMBIE);
    for(OBJITER iter=GetWorld()->ObjBegin();iter!=GetWorld()->ObjEnd();iter++)
    {
        if((*iter).second->GetType() != GAME_OBJ_TYPE_PLAYER)
            continue;
        CGameObjPlayer* player = (CGameObjPlayer*)(*iter).second;
        player->Respawn();
        if(player->GetClient())
        {
            player->GetClient()->hud.score = 0;
            player->GetClient()->hud.headshots = 0;
            player->GetClient()->hud.headrow = 0;
            player->GetClient()->deaths = 0;
            player->GetClient()->zombiekills = 0;
            player->GetClient()->playerkills = 0;
            player->GetClient()->ResetMultikill();
        }
    }
    m_wave = 0;
    m_director.Reset();
    m_sample = SAMPLE_NONE;
    if(m_wavestate != WAVE_OFF)
        StartPause(WAVE_FIRST_PAUSE);
}

void CGameZombie::ProcessCheat(CGameObjPlayer* player, CClientInfo* client, const std::string& cmd)
{
    if(!CLynx::cfg.GetVarAsInt("sv_cheats", 0))
    {
        GetServer()->Print(client, "Cheats are off. The host can use: sv_cheats 1");
        return;
    }
    if(cmd == "respawn")
    {
        const bspbin_spawn_t point = GetWorld()->GetBSP()->GetRandomSpawnPoint();
        player->Respawn(point.point, point.rot);
        return;
    }
    if(player->IsDead())
    {
        GetServer()->Print(client, "Too late, you are dead");
        return;
    }
    // Everyone should know
    if(cmd == "iddqd")
    {
        player->SetGodMode(!player->GetGodMode());
        if(player->GetGodMode())
            player->SetHealth(GAME_OBJ_BASE_HEALTH);
        GetServer()->Print(NULL, client->name + (player->GetGodMode() ? ": god mode on" : ": god mode off"));
    }
    else
    {
        player->GiveAllWeapons();
        GetServer()->Print(NULL, client->name + ": all weapons and ammo");
    }
}

void CGameZombie::ProcessClientCmds(CGameObjPlayer* clientobj, CClientInfo* client)
{
    const uint32_t now = GetWorld()->GetLeveltime();

    if(client->inputs.empty())
    {
        // There is not a packet for every frame. The player is still pressing
        // the same keys, and the world on the screen goes on.
        const uint32_t age = now - client->inputtime;
        if(age > INPUT_TIMEOUT)
            clientobj->CmdUse(false);
        if(client->inputrendertime != 0)
            client->rendertime = client->inputrendertime + age;
        clientobj->UpdateWeapon();
        clientobj->UpdateRevive();
        return;
    }

    for(size_t i=0;i<client->inputs.size();i++)
    {
        const client_input_t& input = client->inputs[i];
        bool bZoom = false;
        bool bUse = false;
        bool bThrow[THROW_COUNT] = {};

        // Calculate real view direction of the player.
        // This is not the same as the player obj rotation quaternion,
        // as the player can look up and down.
        // This has to be done before the shot.
        client->lat = input.lat;
        client->lon = input.lon;
        client->rendertime = input.rendertime;
        client->inputrendertime = input.rendertime;
        client->inputtime = now;
        const quaternion_t qlat(vec3_t::xAxis, input.lat*lynxmath::DEGTORAD);
        const quaternion_t qlon(vec3_t::yAxis, input.lon*lynxmath::DEGTORAD);
        clientobj->SetLookDir(qlon*qlat);

        // The shot is first: for the client, it was before e.g. the reload
        bZoom = std::find(input.cmds.begin(), input.cmds.end(), "+zoom") != input.cmds.end();
        clientobj->CmdZoom(bZoom);
        if(input.shot.IsShot() && (int16_t)(input.shot.id - client->lastshot) > 0) // never the same one twice
        {
            client->lastshot = input.shot.id;
            clientobj->CmdShot((weapon_type_t)input.shot.weapon, (aim_t)input.shot.aim, input.shot.id);
        }
        for(size_t j=0;j<input.cmds.size();j++)
        {
            const std::string& cmd = input.cmds[j];
            if(cmd == CMD_USE)
                bUse = true;
            else if(cmd == "reload")
                clientobj->CmdReload();
            else if(cmd == CMD_SIDEARM)
                clientobj->SwitchSidearm();
            else if(cmd == CMD_NEXTWEAPON)
                clientobj->SwitchWeapon(1);
            else if(cmd == CMD_PREVWEAPON)
                clientobj->SwitchWeapon(-1);
            else
            {
                for(int k=0;k<THROW_COUNT;k++)
                    bThrow[k] |= cmd == throwable_t::Get(k)->cmd;
                for(int k=WEAPON_NONE+1;k<WEAPON_COUNT;k++)
                    if(cmd == weapon_t::Get(k)->cmd)
                        clientobj->ActivateWeapon((weapon_type_t)k);
            }
        }
        clientobj->CmdZoom(bZoom);
        clientobj->UpdateWeapon();
        for(int k=0;k<THROW_COUNT;k++)
            clientobj->CmdThrow((throw_type_t)k, bThrow[k]);
        clientobj->CmdUse(bUse);
        client->processedinput = input.seq;
    }
    clientobj->UpdateRevive();
    client->inputs.clear();
}

// Zombie waves ---------------------------------------------------------------

int CGameZombie::GetWaveSize(const int firstwave, const int wave, const float factor)
{
    const int size = (int)(firstwave*(1.0f + 0.4f*(wave-1)));
    return std::max(1, std::min((int)(size*factor + 0.5f), MAX_ZOMBIES));
}

float CGameZombie::GetTeamFactor(const int players)
{
    const float more = CLynx::cfg.GetVarFloat("sv_zombiesperplayer", 0.6f)->value;
    return more > 0.0f ? 1.0f + std::min(more, 5.0f)*std::max(0, players - 1) : 1.0f; // also for nonsense like NaN
}

int CGameZombie::GetLuckyWaveSize(const int size, const sample_t sample)
{
    return std::max(1, (size*(100 - SAMPLES[sample].percent) + 50)/100);
}

sample_t CGameZombie::GetSampleColor(const int roll)
{
    int sum = 0;
    for(int i=SAMPLE_NONE+1;i<SAMPLE_COUNT;i++)
    {
        sum += SAMPLES[i].chance;
        if(roll < sum)
            return (sample_t)i;
    }
    return SAMPLE_GREEN;
}

void CGameZombie::StartPause(const uint32_t duration)
{
    m_wavestate = WAVE_PAUSE;
    m_restock = true;
    m_nextsink = GetWorld()->GetLeveltime() + BODY_PAUSE_DELAY;
    m_statetime = GetWorld()->GetLeveltime() + duration;
    m_tospawn = 0;
}

void CGameZombie::RemoveObjects(const int type)
{
    for(OBJITER iter=GetWorld()->ObjBegin();iter!=GetWorld()->ObjEnd();iter++)
        if((*iter).second->GetType() == type)
            GetWorld()->DelObj((*iter).first);
}

void CGameZombie::UpdateWaves()
{
    if(m_wavestate == WAVE_OFF)
        return;

    const uint32_t now = GetWorld()->GetLeveltime();
    std::vector<CGameObjPlayer*> players, alive;
    std::vector<CGameObjZombie*> zombies;
    for(OBJITER iter=GetWorld()->ObjBegin();iter!=GetWorld()->ObjEnd();iter++)
    {
        CGameObj* obj = (CGameObj*)(*iter).second;
        if(obj->GetType() == GAME_OBJ_TYPE_PLAYER)
        {
            players.push_back((CGameObjPlayer*)obj);
            if(obj->GetHealth() > 0)
                alive.push_back((CGameObjPlayer*)obj);
        }
        else if(obj->GetType() == GAME_OBJ_TYPE_ZOMBIE && obj->GetHealth() > 0)
            zombies.push_back((CGameObjZombie*)obj);
    }

    if(players.empty()) // nobody is here, wait for the first player
    {
        // Somebody is maybe back in a moment
        for(const auto& iter : m_sessions)
            if(now - iter.second.time < SESSION_WAIT)
                return;
        m_sessions.clear();
        if(!zombies.empty())
            RemoveObjects(GAME_OBJ_TYPE_ZOMBIE);
        RemoveObjects(GAME_OBJ_TYPE_ITEM);
        m_wave = 0;
        m_director.Reset();
        m_sample = SAMPLE_NONE;
        StartPause(WAVE_FIRST_PAUSE);
        return;
    }

    if(now >= m_nextnav)
    {
        std::vector<vec3_t> goals;
        for(const CGameObjPlayer* player : alive)
            goals.push_back(player->GetOrigin());
        m_nav.Update(goals);
        m_nextnav = now + 300;
    }

    std::map<int, int> health;
    for(CGameObjPlayer* player : players)
    {
        health[player->GetID()] = player->GetHealth();
        m_director.Fade(player->GetID(), player->TakeFaded());
    }

    switch(m_wavestate)
    {
    case WAVE_PAUSE:
        if(now < m_statetime)
            break;
        m_wavestate = WAVE_FIGHT;
        m_wave++;
        m_director.StartWave(health);
        m_tospawn = GetWaveSize(std::max(1, CLynx::cfg.GetVarAsInt("sv_zombies", 10)), m_wave, GetTeamFactor((int)players.size()));
        m_spawninterval = (uint32_t)(WAVE_SPAWN_INTERVAL/GetTeamFactor((int)players.size()));
        if(m_sample != SAMPLE_NONE)
        {
            const int size = m_tospawn;
            m_tospawn = GetLuckyWaveSize(size, m_sample);
            for(CLIENTITER iter=GetServer()->GetClientBegin();iter!=GetServer()->GetClientEnd();iter++)
                GetServer()->Print((*iter).second, std::string("The ") + SAMPLES[m_sample].name + " virus sample helps: " + std::to_string(m_tospawn) + " zombies instead of " + std::to_string(size));
        }
        m_sample = SAMPLE_NONE;
        m_nextspawn = now;
        break;
    case WAVE_FIGHT:
        m_director.Update(health);
        if(alive.empty())
        {
            m_wavestate = WAVE_GAMEOVER;
            m_statetime = now + WAVE_GAMEOVER_TIME;
            m_tospawn = 0;
        }
        else if(m_tospawn > 0)
        {
            const int maxzombies = std::max(1, std::min(CLynx::cfg.GetVarAsInt("sv_maxzombies", 100), MAX_ZOMBIES));
            if(now >= m_nextspawn && (int)zombies.size() < maxzombies)
            {
                SpawnZombie(alive);
                m_tospawn--;
                m_nextspawn = now + m_spawninterval;
            }
        }
        else if(zombies.empty()) // well done
        {
            m_director.EndWave(health);
            if(!CLynx::cfg.GetVarAsInt("sv_director", 1))
                m_director.Reset();
            else
                fprintf(stderr, "Director: wave %i, %i %% health lost, mood %.2f (-1 = too hard, 1 = too easy)\n",
                        m_wave, (int)(100.0f*m_director.GetLost() + 0.5f), m_director.GetMood());
            // Everybody has to search for medkits, if there are any
            const int heal = CLynx::cfg.GetVarAsInt("sv_healthpacks", 2) < 1 ? GAME_OBJ_BASE_HEALTH :
                             std::max(0, std::min(CLynx::cfg.GetVarAsInt("sv_waveheal", 0), GAME_OBJ_BASE_HEALTH));
            for(CGameObjPlayer* player : players)
            {
                if(player->IsDead())
                {
                    player->Respawn();
                    player->SetHealth(std::max(WAVE_RESPAWN_HEALTH, heal));
                }
                else
                    player->Heal(heal);
                if(CLynx::cfg.GetVarAsInt("sv_ammoboxes", 4) < 1) // or search for it
                    player->RefillAmmo();
            }
            StartPause(WAVE_PAUSE_TIME);
        }
        break;
    case WAVE_GAMEOVER:
        if(now < m_statetime)
            break;
        RestartGame();
        break;
    default:
        break;
    }

    UpdateItems(alive, players);

    // Nobody wants to search for the last zombie: if it does not find a way to
    // the players, it gets another place.
    if(now >= m_nexthelp)
    {
        m_nexthelp = now + 1000;
        for(CGameObjZombie* zombie : zombies)
        {
            if(!zombie->IsHelpless(now) || alive.empty())
                continue;
            bool visible = false;
            for(const CGameObjPlayer* player : alive)
                visible |= (player->GetOrigin() - zombie->GetOrigin()).AbsSquared() < 15.0f*15.0f &&
                           GetWorld()->IsVisible(player->GetOrigin(), zombie->GetOrigin());
            vec3_t pos;
            if(!visible && FindSpawnPos(alive, &pos))
            {
                zombie->SetOrigin(pos);
                zombie->SetVel(vec3_t::origin);
            }
        }
    }

    for(CGameObjPlayer* player : players)
    {
        CClientInfo* client = player->GetClient();
        if(!client)
            continue;
        client->hud.wavestate = (uint8_t)m_wavestate;
        client->hud.wave = (uint8_t)std::min(m_wave, 255);
        client->hud.enemies = (uint16_t)(zombies.size() + m_tospawn);
        client->hud.countdown = m_wavestate == WAVE_PAUSE && m_statetime > now ?
                                (uint8_t)((m_statetime - now + 999)/1000) : 0;
    }
}

void CGameZombie::UpdateItems(const std::vector<CGameObjPlayer*>& alive, const std::vector<CGameObjPlayer*>& players)
{
    if(alive.empty())
        return;
    const uint32_t now = GetWorld()->GetLeveltime();
    std::vector<CObj*> items;
    for(OBJITER iter=GetWorld()->ObjBegin();iter!=GetWorld()->ObjEnd();iter++)
        if((*iter).second->GetType() == GAME_OBJ_TYPE_ITEM)
            items.push_back((*iter).second);

    const bool pause = m_wavestate == WAVE_PAUSE;
    for(auto iter=items.begin();iter!=items.end();)
    {
        CGameObjItem* item = (CGameObjItem*)*iter;
        const item_type_t type = item->GetItemType();
        const weapon_type_t weapon = (weapon_type_t)item->GetWeaponType();
        CGameObjPlayer* owner = NULL;
        bool lost = pause;
        for(CGameObjPlayer* player : alive)
        {
            lost &= (player->GetOrigin() - item->GetOrigin()).AbsSquared() > ITEM_LOST_DIST*ITEM_LOST_DIST;
            if(owner || !item->IsTouching(player))
                continue;
            const int oldammo = item->m_ammo, oldhealth = player->GetHealth();
            if(!(type == ITEM_AMMO ? player->GiveAmmo(item->GetAmmoType(), item->m_ammo) : type == ITEM_HEALTH ? player->GiveHealth() :
                 type == ITEM_MOLOTOV ? player->GiveThrowable(THROW_MOLOTOV) :
                 type == ITEM_PAINKILLERS ? player->GivePainkillers() :
                 type == ITEM_FLARE ? player->GiveThrowable(THROW_FLARE) : type == ITEM_DEFIB ? player->GiveDefib() :
                 type == ITEM_SAMPLE || player->GiveWeapon(weapon)))
                continue;
            owner = player;
            if(player->GetClient())
                player->GetClient()->hud.AddPickup(type, type == ITEM_AMMO ? item->GetAmmoType() : type == ITEM_SAMPLE ? (int)item->GetSample() : (int)weapon,
                                                   type == ITEM_AMMO ? oldammo - item->m_ammo : player->GetHealth() - oldhealth);
            if(type == ITEM_SAMPLE)
                FindSample(player, item->GetSample());
            if(type == ITEM_FLARE)
                PrintPickup(player, "a flare", ": zombies are afraid of it");
            else if(type == ITEM_DEFIB)
                PrintPickup(player, "a defibrillator", ": revive a dead player with it");
            if(type == ITEM_WEAPON)
            {
                if(pause) // not in the middle of a fight
                    player->ActivateWeapon(weapon);
                PrintPickup(player, std::string(weapon == WEAPON_MP5 ? "an " : "a ") + weapon_t::Get(weapon)->name, "");
            }
        }
        if(!owner && type == ITEM_SAMPLE && now >= m_nextbeep && std::any_of(alive.begin(), alive.end(), [&](const CGameObjPlayer* player) {
               return (player->GetOrigin() - item->GetOrigin()).AbsSquared() < BEEP_DIST*BEEP_DIST; }))
        {
            item->CreateSoundObj(item->GetOrigin(), CLynx::GetBaseDirSound() + "sample.ogg", 200);
            m_nextbeep = now + BEEP_INTERVAL;
        }
        if(!owner && !lost)
        {
            iter++;
            continue;
        }
        if(owner)
            owner->CreateSoundObj(item->GetOrigin(), CLynx::GetBaseDirSound() + (type == ITEM_HEALTH ? "medkit.ogg" : type == ITEM_PAINKILLERS ? "pills.ogg" : type == ITEM_SAMPLE ? "sample.ogg" : "ammo.ogg"), 200);
        else
            m_newitems[type]++;
        // The rest in the box is for the others, also for those who are dead at the moment
        if(owner && type == ITEM_AMMO && item->m_ammo > 0 && std::any_of(players.begin(), players.end(), [&](const CGameObjPlayer* player) {
               return player != owner && player->UsesAmmo(item->GetAmmoType()); }))
        {
            iter++;
            continue;
        }
        GetWorld()->DelObj(item->GetID());
        iter = items.erase(iter);
    }

    if(!pause)
        return;
    if(m_restock)
        Restock(alive, items, (int)players.size());
    m_restock = false;
    for(int i=0;i<ITEM_COUNT;i++)
    {
        if(m_newitems[i] < 1 || now < m_nextitem[i])
            continue;
        const weapon_type_t weapon = i == ITEM_WEAPON ? GetRandomWeapon(alive, items) :
                                     i == ITEM_AMMO ? GetRandomAmmo(alive, items) : WEAPON_NONE;
        if(i == ITEM_WEAPON && weapon == WEAPON_NONE) // everybody has everything
        {
            m_newitems[i] = 0;
            continue;
        }
        vec3_t pos, dir;
        if(i == ITEM_SAMPLE ? !FindHiddenPos(alive, items, &pos, &dir) : !FindItemPos(alive, items, m_itemtries[i] >= ITEM_TRIES, &pos))
        {
            m_itemtries[i]++; // the players are everywhere, or the level is only one room
            m_nextitem[i] = now + 1000;
            continue;
        }
        m_itemtries[i] = 0;
        m_newitems[i]--;
        CGameObjItem* item = new CGameObjItem(GetWorld(), (item_type_t)i, weapon, GetSampleColor(rand()%100));
        item->SetOrigin(pos);
        item->SetRot(quaternion_t(vec3_t::yAxis, i == ITEM_SAMPLE ? atan2f(-dir.x, -dir.z) + 0.6f*CLynx::randf() : CLynx::randf()*lynxmath::PI));
        GetWorld()->AddObj(item);
        items.push_back(item);
    }
}

void CGameZombie::Restock(const std::vector<CGameObjPlayer*>& alive, std::vector<CObj*>& items, const int players)
{
    // Is there a player who has a weapon for this ammo?
    const auto owned = [&](const weapon_type_t ammo) {
        return std::any_of(alive.begin(), alive.end(), [ammo](const CGameObjPlayer* player) { return player->UsesAmmo(ammo); }); };
    // Weapons that nobody wanted, and ammo that nobody needs any more, make room for others, if nobody is looking
    for(auto iter=items.begin();iter!=items.end();)
    {
        const vec3_t pos = (*iter)->GetOrigin();
        const bool seen = std::any_of(alive.begin(), alive.end(), [&](const CGameObjPlayer* player)
            { return GetWorld()->IsVisible(player->GetEyePos(), pos); });
        const CGameObjItem* item = (CGameObjItem*)*iter;
        if(seen || !(item->GetItemType() == ITEM_WEAPON || (item->GetItemType() == ITEM_AMMO && !owned(item->GetAmmoType()))))
        {
            iter++;
            continue;
        }
        GetWorld()->DelObj((*iter)->GetID());
        iter = items.erase(iter);
    }

    for(int i=0;i<WEAPON_COUNT;i++)
        m_rareammo[i] = rand()%100 < RARE_AMMO_CHANCE;

    // A box that is not empty yet is as good as a new one
    for(CObj* item : items)
        ((CGameObjItem*)item)->Fill();

    // More players need more
    const int ammoboxes = CLynx::cfg.GetVarAsInt("sv_ammoboxes", 4);
    const int healthpacks = CLynx::cfg.GetVarAsInt("sv_healthpacks", 2);
    const int painkillers = CLynx::cfg.GetVarAsInt("sv_painkillers", 1);
    const int weapons = CLynx::cfg.GetVarAsInt("sv_weapons", 2);
    const int molotovs = CLynx::cfg.GetVarAsInt("sv_molotovs", 2);
    const int limit[ITEM_COUNT] = { m_director.GetItems(ammoboxes > 0 ? ammoboxes + 2*(players - 1) : 0, 0.5f, 0.25f),
                                    m_director.GetItems(healthpacks > 0 ? healthpacks + players - 1 : 0, 1.0f, 0.5f),
                                    weapons > 0 ? weapons + players - 1 : 0,
                                    m_director.GetItems(molotovs > 0 ? molotovs + players - 1 : 0, 0.5f, 0.5f),
                                    m_director.GetItems(CLynx::cfg.GetVarAsInt("sv_flares", 1), 1.0f, 0.0f),
                                    // Every second wave, and nobody needs it alone
                                    players > 1 && CGameObjPlayer::GetDownTime() > 0 && (m_wave < 2 || m_wave % 2 == 0) ?
                                        std::max(0, CLynx::cfg.GetVarAsInt("sv_defibs", 1)) : 0,
                                    CLynx::cfg.GetVarAsInt("sv_sample", 1) ? 1 : 0,
                                    m_director.GetItems(painkillers > 0 ? painkillers + players - 1 : 0, 1.0f, 0.5f) };
    for(int i=0;i<ITEM_COUNT;i++)
    {
        const int count = (int)std::count_if(items.begin(), items.end(), [&](const CObj* item)
        {
            if(((const CGameObjItem*)item)->GetItemType() != i)
                return false;
            if(i == ITEM_AMMO)
                return owned(((const CGameObjItem*)item)->GetAmmoType());
            const int weapon = item->GetWeaponType(); // something that everybody has does not count
            return i != ITEM_WEAPON || std::any_of(alive.begin(), alive.end(),
                                                   [weapon](const CGameObjPlayer* player) { return !player->HasWeapon(weapon); });
        });
        m_newitems[i] = std::max(std::min(limit[i], 50) - count, 0);
        m_itemtries[i] = 0;
        m_nextitem[i] = 0;
    }
}

// Something that a player doesn't have, and that is not already there
weapon_type_t CGameZombie::GetRandomWeapon(const std::vector<CGameObjPlayer*>& alive, const std::vector<CObj*>& items) const
{
    int best = -1;
    std::vector<weapon_type_t> candidates;
    for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
    {
        if(i == WEAPON_PISTOL || i == WEAPON_MP5) // everyone starts with them
            continue;
        const int missing = (int)std::count_if(alive.begin(), alive.end(), [i](const CGameObjPlayer* player) { return !player->HasWeapon(i); });
        const int there = (int)std::count_if(items.begin(), items.end(), [i](const CObj* item) { return item->GetWeaponType() == i; });
        if(missing <= there) // nobody can take it twice
            continue;
        const int value = there == 0 ? 1 : 0;
        if(value > best)
            candidates.clear();
        best = std::max(best, value);
        if(value == best)
            candidates.push_back((weapon_type_t)i);
    }
    return candidates.empty() ? WEAPON_NONE : candidates[rand()%candidates.size()];
}

bool CGameZombie::FindItemPos(const std::vector<CGameObjPlayer*>& players, const std::vector<CObj*>& items, const bool behind, vec3_t* pos) const
{
    if(m_itemnodes.empty())
        return false;

    for(int i=0;i<100;i++)
    {
        const int node = m_itemnodes[((unsigned int)rand()*32768u + rand()) % m_itemnodes.size()];
        const float way = m_nav.GetNodeDistance(node);
        if(way < ITEM_MIN_DIST || (i < 80 && way > ITEM_MAX_DIST))
            continue;

        bsp_sphere_trace_t trace; // put it on the floor
        trace.start = m_nav.GetNodePos(node);
        trace.dir = vec3_t(0.0f, -4.0f, 0.0f);
        trace.radius = CGameObjItem::Radius();
        GetWorldConst()->GetBSP()->TraceSphere(&trace);
        if(trace.f >= 1.0f || trace.p.m_n.y < 0.9f)
            continue;
        const vec3_t place = trace.start + trace.dir*trace.f;

        bool good = std::any_of(players.begin(), players.end(), [&](const CGameObjPlayer* player) // or it is lost again
            { return (player->GetOrigin() - place).AbsSquared() < 0.8f*0.8f*ITEM_LOST_DIST*ITEM_LOST_DIST; });
        for(size_t j=0;j<players.size() && good;j++)
        {
            const vec3_t eye = players[j]->GetEyePos();
            vec3_t dir;
            players[j]->GetLookDir().GetVec3(&dir, NULL, NULL);
            good = (eye - place).AbsSquared() > ITEM_MIN_DIST*ITEM_MIN_DIST &&
                   ((behind && dir*(place - eye) < 0.0f) ||
                    (!GetWorldConst()->IsVisible(eye, place) &&
                     !GetWorldConst()->IsVisible(eye, place + vec3_t(0.0f, 0.8f, 0.0f))));
        }
        const float itemdist = i < 50 ? ITEM_DIST : ITEM_MIN_ITEM_DIST; // not next to each other, if possible
        for(size_t j=0;j<items.size() && good;j++)
            good = (items[j]->GetOrigin() - place).AbsSquared() > itemdist*itemdist;
        if(!good)
            continue;
        *pos = place;
        return true;
    }
    return false;
}

bool CGameZombie::FindHiddenPos(const std::vector<CGameObjPlayer*>& players, const std::vector<CObj*>& items, vec3_t* pos, vec3_t* dir) const
{
    static const int DIRECTIONS = 8;
    static const float VIEW = 14.0f, WALL = 0.45f; // so far away from the wall, it has to fit
    float best = 1e6f;
    for(int i=0;i<16;i++)
    {
        vec3_t place;
        if(!FindItemPos(players, items, false, &place))
            break; // and the next ones will not be better
        // How much free space is around it?
        float open = 0.0f, nearest = VIEW;
        vec3_t wall, away;
        for(int j=0;j<DIRECTIONS;j++)
        {
            const float angle = 2.0f*lynxmath::PI*j/DIRECTIONS;
            bsp_sphere_trace_t trace;
            trace.start = place + vec3_t(0.0f, 0.3f, 0.0f);
            trace.dir = vec3_t(sinf(angle), 0.0f, cosf(angle))*VIEW;
            trace.radius = WALL;
            GetWorldConst()->GetBSP()->TraceSphere(&trace);
            const float space = VIEW*std::max(0.0f, std::min(trace.f, 1.0f));
            open += space;
            away += trace.dir*space;
            if(space < nearest)
            {
                nearest = space;
                wall = trace.dir.Normalized();
            }
        }
        if(open >= best)
            continue;
        // Next to the wall, but a player has to reach it
        const vec3_t corner = place + wall*std::min(nearest, 1.2f);
        bsp_sphere_trace_t floor;
        floor.start = corner + vec3_t(0.0f, 0.3f, 0.0f);
        floor.dir = vec3_t(0.0f, -1.0f, 0.0f);
        floor.radius = WALL;
        GetWorldConst()->GetBSP()->TraceSphere(&floor);
        const bool good = floor.f < 1.0f && floor.p.m_n.y > 0.9f;
        best = open;
        *pos = good ? floor.start + floor.dir*floor.f + vec3_t(0.0f, CGameObjItem::Radius() - WALL, 0.0f) : place;
        *dir = away.AbsSquared() > 0.01f ? away.Normalized() : -wall;
    }
    return best < 1e6f;
}

bool CGameZombie::FindSpawnPos(const std::vector<CGameObjPlayer*>& players, vec3_t* pos) const
{
    if(m_nav.GetNodeCount() < 1)
        return false;

    // The first try has to be perfect, then we get less picky
    for(int i=0;i<200;i++)
    {
        const int node = (int)(((unsigned int)rand()*32768u + rand()) % m_nav.GetNodeCount());
        const float dist = m_nav.GetNodeDistance(node);
        if(dist < SPAWN_MIN_DIST || (i < 100 && dist > SPAWN_MAX_DIST))
            continue;
        const vec3_t nodepos = m_nav.GetNodePos(node);
        bool visible = false;
        for(size_t j=0;j<players.size() && !visible;j++)
        {
            // head and feet
            const vec3_t eye = players[j]->GetEyePos();
            visible = GetWorldConst()->IsVisible(eye, nodepos + vec3_t(0.0f, 1.8f, 0.0f)) ||
                      GetWorldConst()->IsVisible(eye, nodepos - vec3_t(0.0f, 1.5f, 0.0f));
        }
        if(visible && (i < 150 || dist < 2.0f*SPAWN_MIN_DIST))
            continue;
        *pos = nodepos;
        return true;
    }
    return false;
}

// A horde is not an army: some of them can hardly walk, and a few are running.
// There are more and more runners.
float CGameZombie::GetRandomPace(const int wave, const float kind, const float random)
{
    const float runners = std::min(0.04f + 0.02f*wave, 0.24f);
    if(kind < runners)
        return 1.35f + 0.25f*random;
    if(kind > 0.75f)
        return 0.5f + 0.2f*random;
    return 0.8f + 0.35f*random;
}

float CGameZombie::GetRandomArc(const int wave, const float kind, const float random)
{
    if(kind >= std::min(0.08f*(wave - 1), 0.7f)) // nobody in the first wave
        return 0.0f;
    return random < 0.0f ? -0.35f + 0.35f*random : 0.35f + 0.35f*random; // 20 to 40 degrees
}

void CGameZombie::SpawnZombie(const std::vector<CGameObjPlayer*>& players)
{
    // The first waves are easier
    CGameObjZombie* zombie = new CGameObjZombie(GetWorld(), 40 + 30*m_wave, m_director.GetMood());
    vec3_t pos;
    if(!FindSpawnPos(players, &pos))
        pos = GetWorld()->GetBSP()->GetRandomSpawnPoint().point;
    zombie->Respawn(pos, quaternion_t(vec3_t::yAxis, CLynx::randf()*lynxmath::PI));
    zombie->SetNavGrid(&m_nav);
    zombie->SetReplace(false);
    const float type = 0.1f*zombie->GetSpeed(); // 0.85 = normal
    zombie->SetSpeed(std::min(type*(9.0f + std::min(0.4f*m_wave, 5.0f))*GetRandomPace(std::max(1, m_wave + (int)(4.0f*m_director.GetMood())), CLynx::randfabs(), CLynx::randfabs()), MAX_ZOMBIE_SPEED));
    zombie->SetArc(GetRandomArc(m_wave, CLynx::randfabs(), CLynx::randf()));
    GetWorld()->AddObj(zombie);
}

// Too much of it makes the other weapons useless
static bool IsRareAmmo(const int weapon)
{
    return weapon == WEAPON_ROCKET || weapon == WEAPON_GRENADE;
}

weapon_type_t CGameZombie::GetRandomAmmo(const std::vector<CGameObjPlayer*>& alive, const std::vector<CObj*>& items) const
{
    float best = 1e6f;
    std::vector<weapon_type_t> candidates;
    for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
    {
        if(weapon_t::GetAmmoType(i) != i) // the same box as for another weapon
            continue;
        const int owners = (int)std::count_if(alive.begin(), alive.end(), [i](const CGameObjPlayer* player) { return player->UsesAmmo((weapon_type_t)i); });
        if(owners == 0 || weapon_t::Get(i)->reserve <= 0) // the pistol has enough
            continue;
        const int there = (int)std::count_if(items.begin(), items.end(), [i](const CObj* item) { return ((const CGameObjItem*)item)->GetAmmoType() == i; });
        if(i == WEAPON_MP5 && there == 0) // everybody can use it
            return WEAPON_MP5;
        if(IsRareAmmo(i) && (there > 0 || !m_rareammo[i]))
            continue;
        const float value = (float)there/owners;
        if(value < best)
            candidates.clear();
        best = std::min(best, value);
        if(value == best)
            candidates.push_back((weapon_type_t)i);
    }
    return candidates.empty() ? WEAPON_MP5 : candidates[rand()%candidates.size()];
}
