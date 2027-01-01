#pragma once

#include <stddef.h>

#include <stdint.h>
#include "math/vec3.h"

typedef enum
{
    WEAPON_NONE = 0,
    WEAPON_PISTOL,
    WEAPON_MP5,
    WEAPON_SHOTGUN,
    WEAPON_DOUBLE_SHOTGUN,
    WEAPON_ROCKET,
    WEAPON_SNIPER,
    WEAPON_K98,
    WEAPON_GRENADE,
    WEAPON_COUNT // last item
} weapon_type_t;

typedef struct
{
    unsigned int    time;       // ms after the start of the reload, 0 = end of the list
    const char*     suffix;     // sound/weapon/<sound><suffix>.ogg
} reloadsound_t;

#define UNITS_PER_METER         (2.278f) // the player is 4.1 high
#define WALL_DAMAGE_LOSS        (0.6f)  // for the thickest possible wall

/// How precise is a shot?
enum aim_t
{
    AIM_STANDING = 0,
    AIM_RUNNING,
    AIM_SIGHTS,     ///< through the sights or the scope
    AIM_COUNT       ///< make this the last one
};

// Client and server have got the same table, so only the type is transmitted.
struct weapon_t
{
    weapon_type_t   type;
    const char*     name;       // human readable
    const char*     cmd;        // command of the client to select this weapon
    const char*     resource;   // model md5 path
    int             damage;     // per bullet. Twice as much for a hit in the head
    int             bullets;    // per shot
    float           spread;     // max. deviation in degree
    float           aimspread;  // the same while aiming or with the scope
    unsigned int    firespeed;  // fire a shot every x ms
    bool            automatic;  // false: every shot needs a new click
    float           maxdist;    // effective range
    float           closerange; // full damage up to this distance, then it decreases. 0 = it is always the same
    int             pierce;     // a bullet can go through this many bodies
    float           wall;       // a bullet can go through this much of a wall in real meters
    int             clip;       // size of the magazine
    int             pershot;    // ammo that is used for one shot
    int             reserve;    // max. ammo without the magazine, -1 = unlimited
    unsigned int    reloadtime; // ms
    bool            reloadsingle; // the reloadtime is for one bullet, not for the magazine
    float           push;       // speed of a body that was hit, less if it is still alive
    float           splatter;   // amount of blood. Less than 1: the body stays in one piece
    unsigned int    raisetime;  // ms until the weapon is ready after a change
    bool            scope;      // with zoom
    bool            retroblood; // the bullet leaves a trail of blood behind the body
    float           trail;      // brightness of the bullet trail, 0 = none
    const char*     sound;      // sound/weapon/*.ogg for a shot, *_out.ogg and *_in.ogg to reload
    const reloadsound_t* reloadsounds = NULL; // NULL: *_out.ogg at the start, *_in.ogg shortly before the end
    const reloadsound_t* emptysounds = NULL; // with an empty magazine, NULL: the same
    bool            aimsingle = false; // no automatic fire while aiming
    float           runspread = 0.0f; // spread while running without aiming, 0 = running makes no difference

    static const weapon_t* Get(int type); // never NULL
    /// Both shotguns use the same shells: there is only one reserve and one kind of box for them
    static weapon_type_t GetAmmoType(const int type)
    {
        return type == WEAPON_DOUBLE_SHOTGUN ? WEAPON_SHOTGUN : (weapon_type_t)type;
    }
    // Damage of one bullet
    float           GetDamage(const float dist) const
    {
        return closerange > 0.0f && dist > closerange ? damage*closerange/dist : damage;
    }
    const reloadsound_t* GetReloadSounds(const bool empty) const { return empty && emptysounds ? emptysounds : reloadsounds; }
    float           GetSpread(const aim_t aim) const // in degree
    {
        return aim == AIM_SIGHTS ? aimspread : aim == AIM_RUNNING && runspread > 0.0f ? runspread : spread;
    }
    static bool     IsRunning(const vec3_t& vel); // too fast for a precise shot
    bool            IsSidearm() const { return type == WEAPON_PISTOL; }
    float           GetWallDepth() const { return wall*UNITS_PER_METER; }
    // How much of the damage is left after a wall
    static float    GetWallFactor(const float thickness, const float maxthickness)
    {
        return 1.0f - WALL_DAMAGE_LOSS*thickness/maxthickness;
    }
};

// These have their own keys and are thrown without a change of the weapon
typedef enum
{
    THROW_MOLOTOV = 0,
    THROW_FLARE,    // the zombies are afraid of it
    THROW_COUNT // last item
} throw_type_t;

struct throwable_t
{
    const char*     name;       // for the HUD
    const char*     cmd;        // command of the client to throw it
    int             max;        // more than that is too heavy
    bool            supply;     // everybody has it from the start. Otherwise it has to be found

    static const throwable_t* Get(int type);
};

// Line over the sights, in the coordinates of tools/weapons/models.py (m, x forward,
// z up). The player looks along it while aiming.
struct sight_t
{
    float           rearx, rearz;
    float           frontx, frontz;
    float           eye;        // distance from the eye to the rear sight
    float           zoom = 0.75f; // size of the picture
    float           calm = 0.0f;  // 0..1, less movement of the weapon while aiming

    static const sight_t* Get(int type); // NULL: this weapon has none
};

typedef enum
{
    CASING_PISTOL = 0,
    CASING_RIFLE,
    CASING_SHELL,   // of the shotgun
    CASING_COUNT // last item
} casing_type_t;

// Where the empty cases come out, the same coordinates (y to the left)
struct port_t
{
    float           x, y, z;
    float           delay = 0.0f; // s after the shot, until the bolt is open
    casing_type_t   casing = CASING_PISTOL;

    static const port_t* Get(int type); // NULL: nothing to see
};

#define HEADSHOT_FACTOR         2

// The pistol is always there: fast in the hand, it aims on its own after a shot, and
// it is loaded again after some time in the holster
#define CMD_USE                 "+use" // as long as the key is down
#define CMD_SIDEARM             "w_last" // the sidearm, or back to the weapon before
#define CMD_NEXTWEAPON          "w_next" // skips the weapons that the player does not have
#define CMD_PREVWEAPON          "w_prev"
#define SIDEARM_AIM_TIME        1500    // ms after the last shot
#define SIDEARM_HOLSTER_TIME    10000   // ms
#define SIDEARM_DRAW_TIME       80      // ms from the hip to the eyes, the first shot waits for it
#define SINGLE_SHOT_TIME        140     // ms, a shorter click is only one shot with an automatic weapon
#define THROW_TIME              450     // ms, the weapon is down
#define CLICK_BUFFER            200     // ms, a click just before the weapon is ready still counts
#define AIM_SPEED               (0.8f)  // the player is slower while aiming
