#include "Weapon.h"
#include "GameLogic.h"

// The order has to match weapon_type_t.
// See tools/weapons/HOWTO.md for the origin of the models
#define MODEL_PISTOL    "pistol/pistol.md5mesh"
#define MODEL_SHOTGUN   "shotgun/shotgun.md5mesh"
#define MODEL_DOUBLE    "double/double.md5mesh"
#define MODEL_SNIPER    "sniper/sniper.md5mesh"
#define MODEL_K98       "k98/k98.md5mesh"
#define MODEL_MP5       "mp5/mp5.md5mesh"
#define MODEL_ROCKET    "launcher/launcher.md5mesh"
#define MODEL_GRENADE   "grenadelauncher/grenadelauncher.md5mesh"

// The HK slap: lock the cocking handle, change the magazine, hit the handle.
// The times belong to the animation in tools/weapons/animate.py
static const reloadsound_t g_reload_mp5[] =
    { { 330, "_cock" }, { 880, "_out" }, { 1690, "_in" }, { 2110, "_slap" }, { 0, NULL } };

// Magazine out, magazine in. After the last shot, the slide is open and has to close
static const reloadsound_t g_reload_pistol[] =
    { { 180, "_out" }, { 790, "_in" }, { 0, NULL } };
static const reloadsound_t g_reload_pistol_empty[] =
    { { 180, "_out" }, { 790, "_in" }, { 1200, "_slide" }, { 0, NULL } };

// Open the bolt, push the cartridges out of the clip, close the bolt
static const reloadsound_t g_reload_k98[] =
    { { 220, "_out" }, { 1500, "_clip" }, { 2350, "_in" }, { 0, NULL } };

// Open, three new grenades, close
static const reloadsound_t g_reload_grenade[] =
    { { 170, "_out" }, { 1760, "_in" }, { 2090, "_close" }, { 0, NULL } };

static const weapon_t g_weapons[] =
{
//    id                     name               command      model          dmg  bullets spread  aimed   rate  auto   range   close  pierce wall   clip shot reserve reload single push  splatter raise  scope  retroblood trail sound
    { WEAPON_NONE,           "",                "",          "",              0,  0,    0.0f,   0.0f,  1000, false,   0.0f,  0.0f,  0,  0.0f ,     0,   0,   0,      1000, false, 0.0f,   1.0f,  400,  false, false,     0.0f, "" },
    { WEAPON_PISTOL,         "Pistol",          "w_pistol",  MODEL_PISTOL,   45,  1,    0.4f,  0.15f,   200, false, 150.0f,  0.0f,  1,  0.15f,    17,   1,  -1,      1500, false, 0.0f,  0.65f,  150,  false, false,     0.0f, "pistol", g_reload_pistol, g_reload_pistol_empty },
    { WEAPON_MP5,            "MP5",             "w_mp5",     MODEL_MP5,      32,  1,    1.4f,   0.8f,    70, true,  150.0f,  0.0f,  1,  0.20f,    30,   1, 180,      2600, false, 0.0f,  0.65f,  800,  false, false,     0.0f, "mp5", g_reload_mp5, NULL, true },
    { WEAPON_SHOTGUN,        "Shotgun",         "w_shotgun", MODEL_SHOTGUN,  10, 14,    3.8f,   3.0f,   900, false,  80.0f,  0.0f,  1,  0.10f,     8,   1,  64,       390, true, 15.0f,   1.0f,  400,  false, false,     0.0f, "shotgun" },
    { WEAPON_DOUBLE_SHOTGUN, "Double Shotgun",  "w_double",  MODEL_DOUBLE,   14, 48,   21.5f,  21.5f,   500, false,  60.0f, 12.0f,  4,  0.10f,     2,   2,  64,      1870, false,22.0f,   1.0f,  400,  false, false,     0.0f, "double" },
    { WEAPON_ROCKET,         "Rocket Launcher", "w_rocket",  MODEL_ROCKET,   80,  1,    0.0f,   0.0f,   667, true,  100.0f,  0.0f,  1,  0.0f ,     4,   1,  20,      2500, false, 0.0f,   1.0f,  400,  false, false,     0.0f, "rocket" },
    { WEAPON_SNIPER,         "Sniper Rifle",    "w_sniper",  MODEL_SNIPER,  150,  1,    1.5f,   0.0f,  1300, false, 400.0f,  0.0f, 10,  0.70f,     6,   1,  36,      2600, false,15.0f,   1.0f,  400,  true,  true,      0.4f, "sniper", NULL, NULL, false, 6.0f },
    { WEAPON_K98,            "K98",             "w_k98",     MODEL_K98,     130,  1,    0.3f,   0.0f,  1500, false, 400.0f,  0.0f,  4,  0.45f,     5,   1,  40,      2800, false,14.0f,   1.0f,  400,  false, true,      1.1f, "k98", g_reload_k98 },
    { WEAPON_GRENADE,        "Grenade Launcher", "w_grenade", MODEL_GRENADE, 180, 1,    0.0f,   0.0f,   350, true,  100.0f,  0.0f,  1,  0.0f ,     3,   1,  18,      2400, false, 0.0f,   1.0f,  400,  false, false,     0.0f, "grenade", g_reload_grenade }
};
static_assert(sizeof(g_weapons)/sizeof(g_weapons[0]) == WEAPON_COUNT, "weapon table is not complete");

bool weapon_t::IsRunning(const vec3_t& vel)
{
    return vel.x*vel.x + vel.z*vel.z > 0.05f*PLAYER_SPEED*PLAYER_SPEED;
}

const weapon_t* weapon_t::Get(int type)
{
    return &g_weapons[type > WEAPON_NONE && type < WEAPON_COUNT ? type : WEAPON_NONE];
}

static const sight_t g_sights[] =
{
    {},
    { -0.061f, 0.0266f, 0.103f, 0.0264f, 0.34f }, // pistol
    { -0.102f, 0.0422f, 0.275f, 0.0420f, 0.115f, 0.75f, 0.45f }, // MP5: through the hole of the drum, on the post in its ring
    {  0.005f, 0.0335f, 0.430f, 0.0285f, 0.28f }, // shotgun: the bead
    {},                                           // double shotgun: only for short distances, no need to aim
    {},                                           // rocket launcher: nothing to aim, it has no spread
    {},                                           // sniper rifle: it has a scope
    {  0.114f, 0.0400f, 0.528f, 0.0382f, 0.18f, 0.52f }, // K98: the hands are not in the picture, more zoom
    {}                                            // grenade launcher: the same
};
static_assert(sizeof(g_sights)/sizeof(g_sights[0]) == WEAPON_COUNT, "sight table is not complete");

const sight_t* sight_t::Get(int type)
{
    return type > WEAPON_NONE && type < WEAPON_COUNT && g_sights[type].eye > 0.0f ? &g_sights[type] : NULL;
}

static const port_t g_ports[] =
{
    {},
    { 0.026f, -0.014f, 0.017f }, // pistol
    { 0.050f, -0.020f, 0.014f }, // MP5
    { 0.028f, -0.020f, 0.010f, 0.45f, CASING_SHELL }, // shotgun: when the pump is back
    {}, {},
    { 0.050f, -0.016f, 0.010f, 0.70f, CASING_RIFLE }, // sniper rifle: when the bolt is open, see animate.py
    { 0.020f, -0.014f, 0.012f, 0.76f, CASING_RIFLE }  // K98
};

const port_t* port_t::Get(int type)
{
    return type > WEAPON_NONE && type < (int)(sizeof(g_ports)/sizeof(g_ports[0])) && g_ports[type].x > 0.0f ? &g_ports[type] : NULL;
}

static const throwable_t g_throwables[] =
{
    { "Molotovs", "molotov", 2, true },
    { "Flares",   "flare",   1, false }
};
static_assert(sizeof(g_throwables)/sizeof(g_throwables[0]) == THROW_COUNT, "throwable table is not complete");

const throwable_t* throwable_t::Get(int type)
{
    return &g_throwables[type];
}
