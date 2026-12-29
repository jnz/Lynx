#pragma once
#include "GameObj.h"
#include "GameLogic.h"
#include "Weapon.h"

class CGameObjProjectile;

// Everything a player gets back after a lost connection
struct player_state_t
{
    int             health;
    weapon_type_t   weapon;
    bool            owned[WEAPON_COUNT];
    int             clip[WEAPON_COUNT];
    int             reserve[WEAPON_COUNT];
    int             throwables[THROW_COUNT];
};

class CGameObjPlayer :
    public CGameObj
{
public:
    CGameObjPlayer(CWorld* world);
    ~CGameObjPlayer(void);

    virtual int     GetType() const { return GAME_OBJ_TYPE_PLAYER; }

    void            CmdFire(bool active, bool click = false); // Is cmd active? Has to be called every frame
    // click: the key was released and pressed again since the last call
    void            CmdReload();
    // The same for every type of throwable, one per click
    void            CmdThrow(const throw_type_t type, const bool active);
    void            CmdZoom(bool active) { m_zoom = active; }
    void            ActivateWeapon(weapon_type_t type);
    void            SwitchWeapon(const int step); // 1 = next, -1 = previous
    void            SwitchSidearm(); // sidearm and back to the weapon before
    void            RefillAmmo();
    void            ResetWeapons(); // only the ones from the start
    void            GiveAllWeapons();
    bool            GiveAmmo(); // from a box, a third of the reserve. false: there is no space for it
    bool            GiveWeapon(const weapon_type_t type); // or ammo for it. false: there is nothing to take
    bool            GiveHealth(); // from a medkit. false: not hurt
    bool            HasWeapon(const int type) const { return m_owned[type]; }
    void            SetGodMode(const bool god) { m_godmode = god; } // only works with sv_cheats 1
    bool            GetGodMode() const { return m_godmode; }

    bool            IsDead() const { return GetHealth() <= 0; }

    virtual void    Respawn(const vec3_t& location,
                            const quaternion_t& rotation);

    virtual void    DealDamage(int damage,
                               const vec3_t& hitpoint,
                               const vec3_t& dir,
                               CGameObj* dealer,
                               bool& killed_me);

    void            SetLookDir(const quaternion_t& dir) { m_lookdir = dir; }
    quaternion_t    GetLookDir() { return m_lookdir; }

    void            Respawn();

    void            InitHUD();

    // Network related: access to client HUD
    int             GetClientID() { return m_clientid; }
    void            SetClientID(CGameLogic* logic, int clientid);
    bool            IsClient();
    CClientInfo*    GetClient();
    // GetClient: remember, it is possible, that this object is in the world,
    // but the client is long gone, so this method will return NULL.

    const weapon_t* GetWeapon() const { return weapon_t::Get(m_weapon); }
    int             GetClip() const { return m_clip[m_weapon]; }
    int             GetThrowables(const throw_type_t type) const { return m_throwables[type]; }
    int             GetReserve() const { return m_reserve[m_weapon]; } // -1 = unlimited
    bool            IsReloading() const { return m_reloadend != 0; }
    // Points for a player that might be gone already
    static void     AddScore(CWorld* world, const int playerid, const int score);
    void            Teleport(const vec3_t& location);

    player_state_t  GetState() const;
    void            SetState(const player_state_t& state);
    void            Kill(); // give up

protected:
    void            OnTeleport(); // the server has moved the player
    void            FireBullets();
    void            FireRocket();
    void            FireGrenade();
    // Put it in front of the eyes, but not behind a wall or a monster
    void            Launch(CGameObjProjectile* projectile, const vec3_t& offset, const vec3_t& vel);
    void            UpdateReload();
    void            WeaponSound(const char* suffix, const uint32_t lifetime);
    void            UpdateHUD();
    void            Die();

private:
    bool            m_shotdone;     // the weapon has already fired since the fire key is down
    bool            m_firedown;     // fire key in the last frame
    uint32_t        m_burststart;   // leveltime of the first shot since the fire key is down
    uint32_t        m_clickend;     // leveltime until the last click counts, 0 = it is done
    uint32_t        m_sidearmaim;   // leveltime until the sidearm is aiming after a shot
    uint32_t        m_holstertime;  // leveltime when the sidearm was put away
    uint32_t        m_otherfire;    // m_nextfire of the weapon before the sidearm
    uint32_t        m_nextfire;     // leveltime when the weapon is ready again
    uint32_t        m_reloadend;    // leveltime when the reload is finished, 0 = not reloading
    int             m_reloadsounds; // how many sounds of this reload have been played
    bool            m_zoom;         // is the player aiming or looking through the scope?
    quaternion_t    m_lookdir;

    int             m_clientid;
    CGameLogic*     m_gamelogic;

    weapon_type_t   m_weapon;
    weapon_type_t   m_lastweapon; // that is not the sidearm
    bool            m_owned[WEAPON_COUNT];
    bool            m_godmode;
    int             m_throwables[THROW_COUNT];
    bool            m_throwdone[THROW_COUNT]; // since the key is down
    uint32_t        m_nextthrow; // leveltime
    int             m_clip[WEAPON_COUNT];
    int             m_reserve[WEAPON_COUNT];
};
