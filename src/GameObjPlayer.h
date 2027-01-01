#pragma once
#include "GameObj.h"
#include "GameLogic.h"
#include "Weapon.h"
#include "Trigger.h"
#include "Shot.h"

class CGameObjProjectile;

/// Everything a player gets back after a lost connection
struct player_state_t
{
    int             health; ///< at least 1 for a living player
    weapon_type_t   weapon; ///< in the hand
    bool            owned[WEAPON_COUNT]; ///< the weapons the player has
    int             clip[WEAPON_COUNT]; ///< ammo in the magazine
    int             reserve[WEAPON_COUNT]; ///< ammo without the magazine, -1 = unlimited
    int             throwables[THROW_COUNT]; ///< how many are left
    bool            defib; ///< a defibrillator to revive somebody
    int             temphealth; ///< part of health, see CGameObjPlayer::GetTempHealth
};

/// A player on the server: weapons, ammo, health.
///
/// The movement is calculated by the client (see CGameLogic::ClientMove). The Cmd*
/// functions are called with the keys of the player.
class CGameObjPlayer :
    public CGameObj
{
public:
    CGameObjPlayer(CWorld* world);
    ~CGameObjPlayer(void);

    virtual int     GetType() const { return GAME_OBJ_TYPE_PLAYER; }

    /// Fire key. active: it is down. Has to be called every frame
    /// click: the key was released and pressed again since the last call
    /// Only for players without a client, the others send their shots: see CmdShot
    void            CmdFire(bool active, bool click = false);
    /// The client has fired a shot. false: this is not possible, e.g. because the magazine is empty.
    /// shotid: see CShotRandom
    bool            CmdShot(const weapon_type_t type, const aim_t aim, const uint16_t shotid);
    /// Instead of CmdFire: reloads the weapon. Has to be called every frame
    void            UpdateWeapon();
    /// Start to reload, if there is something to load
    void            CmdReload();
    /// Like CmdFire for every type of throwable, one per click
    void            CmdThrow(const throw_type_t type, const bool active);
    /// The use key is down: revive somebody who is lying in front of us, see UpdateRevive
    void            CmdUse(const bool active) { m_usekey = active; }
    /// Has to be called every frame: goes on with the reviving, if the key is still down
    void            UpdateRevive();
    /// Has to be called every frame: nobody has helped in time
    void            UpdateDown();
    /// Dead, but another player can still help, see sv_revive. After that the player is a ghost
    bool            IsDown() const { return m_downend != 0; }
    /// Get up at the same place, with all weapons
    void            Revive();
    /// The client uses this for the hint on the screen, too.
    /// @param eye,dir  where the helper is looking
    /// @param body     origin of the player on the floor
    static bool     CanRevive(const vec3_t& eye, const vec3_t& dir, const vec3_t& body);
    /// sv_revive: time to help in s, 0 = off
    static int      GetDownTime();
    /// The player is aiming or looks through the scope
    void            CmdZoom(bool active) { m_zoom = active; }
    /// Take this weapon in the hand, if the player has it. It is ready after a moment
    void            ActivateWeapon(weapon_type_t type);
    void            SwitchWeapon(const int step); ///< 1 = next, -1 = previous
    void            SwitchSidearm(); ///< sidearm and back to the weapon before
    /// Full magazines and reserves for all weapons
    void            RefillAmmo();
    void            ResetWeapons(); ///< only the ones from the start
    /// Cheat idkfa
    void            GiveAllWeapons();
    /// Take ammo out of a box, as much as there is space for
    /// @param type  see weapon_t::GetAmmoType
    /// @param left  bullets in the box, less after the call
    /// @return false: the player doesn't have the weapon, or needs nothing
    bool            GiveAmmo(const weapon_type_t type, int& left);
    /// Does the player have a weapon for this ammo? See weapon_t::GetAmmoType
    bool            UsesAmmo(const weapon_type_t type) const;
    bool            GiveWeapon(const weapon_type_t type); ///< false: the player already has it
    bool            GiveHealth(); ///< from a medkit. false: not hurt
    bool            GivePainkillers(); ///< less than a medkit, and most of it goes away. false: not hurt
    /// More health that stays. false: not hurt, painkillers do not count
    bool            Heal(const int amount);
    /// Part of the health from painkillers. It is the first to go if something hurts, and nobody dies from its end
    int             GetTempHealth() const { return std::max(0, std::min(m_temphealth, GetHealth() - 1)); }
    /// Painkillers get weaker, has to be called all the time
    void            UpdatePainkillers();
    /// So much health has gone away like this since the last call
    int             TakeFaded() { const int faded = m_faded; m_faded = 0; return faded; }
    bool            GiveThrowable(const throw_type_t type); ///< false: no space for another one
    bool            GiveDefib(); ///< false: there is already one
    bool            HasDefib() const { return m_defib; } ///< see CmdUse
    /// Does the player have this weapon? See weapon_type_t
    bool            HasWeapon(const int type) const { return m_owned[type]; }
    void            SetGodMode(const bool god) { m_godmode = god; } ///< only works with sv_cheats 1
    /// No damage, see SetGodMode
    bool            GetGodMode() const { return m_godmode; }

    /// Waits for the next wave
    bool            IsDead() const { return GetHealth() <= 0; }

    virtual void    Respawn(const vec3_t& location,
                            const quaternion_t& rotation);

    virtual void    DealDamage(int damage,
                               const vec3_t& hitpoint,
                               const vec3_t& dir,
                               CGameObj* dealer,
                               bool& killed_me);

    /// View direction, also up and down. GetRot is only the direction of the body
    void            SetLookDir(const quaternion_t& dir) { m_lookdir = dir; }
    /// See SetLookDir
    quaternion_t    GetLookDir() { return m_lookdir; }

    /// Start again at a random spawn point
    void            Respawn();

    /// Reset points and headshots
    void            InitHUD();

    /// ID of the client that controls this object, -1 = nobody
    int             GetClientID() { return m_clientid; }
    /// Connect the object with a client
    void            SetClientID(CGameLogic* logic, int clientid);
    /// Is there a client ID? The client itself can be gone already, see GetClient
    bool            IsClient();
    /// Client that controls this object.
    /// Remember, it is possible, that this object is in the world,
    /// but the client is long gone, so this method will return NULL.
    CClientInfo*    GetClient();

    /// Weapon in the hand, never NULL
    const weapon_t* GetWeapon() const { return weapon_t::Get(m_weapon); }
    /// Max. deviation of the next bullet in degree: aiming is precise, running with the sniper rifle is not
    float GetSpread();
    /// Ammo in the magazine
    int             GetClip() const { return m_clip[m_weapon]; }
    /// How many are left?
    int             GetThrowables(const throw_type_t type) const { return m_throwables[type]; }
    int             GetReserve() const { return m_reserve[weapon_t::GetAmmoType(m_weapon)]; } ///< -1 = unlimited
    /// Not able to shoot
    bool            IsReloading() const { return m_reloadend != 0; }
    /// Player with this object ID. NULL: it has left the game, or this is something else
    static void     SetBoxes(CObj* obj); ///< hitbox and head
    static CGameObjPlayer* Find(CWorld* world, const int objid);
    /// Points for somebody who has killed a zombie. Nothing happens, if this is not a player
    static void     AddZombieKill(CWorld* world, const int playerid);
    virtual const char* GetWeaponName() const;
    /// Move the player to another place, without the collision test
    void            Teleport(const vec3_t& location);

    /// Save everything for a reconnect
    player_state_t  GetState() const;
    /// Counterpart of GetState
    void            SetState(const player_state_t& state);
    void            Kill(); ///< give up

protected:
    void            OnTeleport(); ///< the server has moved the player
    /// Shot with pistol, rifle or shotgun: traces for all bullets, damage and effects
    void            FireBullets(const float spread, const uint32_t shotid);
    /// A shot with the weapon in the hand. spread in degree, shotid: see CShotRandom
    void            Fire(const float spread, const uint32_t shotid);
    /// Create a rocket
    void            FireRocket();
    /// Create a grenade
    void            FireGrenade();
    /// Put it in front of the eyes, but not behind a wall or a monster
    void            Launch(CGameObjProjectile* projectile, const vec3_t& offset, const vec3_t& vel);
    /// Play the sounds and fill the magazine at the end
    void            UpdateReload();
    /// Sound of the current weapon, e.g. suffix "_out"
    void            WeaponSound(const char* suffix, const uint32_t lifetime);
    /// Copy the values to the HUD of the client
    void            UpdateHUD();
    /// The player is lying on the floor and waits for help, or is a ghost until the next wave.
    /// down: false = a ghost at once
    void            Die(const bool down = true);
    /// Flare and defibrillator stay at the place of the death, somebody else can use them
    void            DropItems();

private:
    uint32_t        m_holstertime;  ///< leveltime when the sidearm was put away
    CTrigger        m_trigger;      ///< when is the weapon ready?
    uint32_t        m_reloadend;    ///< leveltime when the reload is finished, 0 = not reloading
    int             m_reloadsounds; ///< how many sounds of this reload have been played
    bool            m_zoom;         ///< is the player aiming or looking through the scope?
    quaternion_t    m_lookdir; ///< see SetLookDir

    /// Damage of a teammate: less, none, or it goes back. false: this player is not hurt
    bool            CheckFriendlyFire(int* damage, const vec3_t& dir, CGameObj* dealer);
    int             m_temphealth;  ///< see GetTempHealth
    uint32_t        m_nextfade;    ///< leveltime when the next point of it is gone
    int             m_faded;       ///< see TakeFaded
    bool            m_defib;       ///< see HasDefib
    bool            m_usekey;      ///< see CmdUse
    bool            m_usedone;     ///< since the key is down
    int             m_revivetarget; ///< object ID of the player who gets help, 0 = nobody
    uint32_t        m_revivestart; ///< leveltime
    uint32_t        m_reviveshow;  ///< leveltime until the progress is visible after the end
    uint32_t        m_downend;     ///< leveltime, 0 = not lying on the floor
    uint32_t        m_helptime;    ///< leveltime until somebody is helping, renewed every frame
    uint32_t        m_protected;   ///< leveltime until nothing hurts
    void            ShowRevive(const uint8_t progress); ///< on the screen of the player, 0..100
    bool            m_reflected;   ///< see CGameLogic::OnPlayerKilled

    int             m_clientid;
    CGameLogic*     m_gamelogic;

    weapon_type_t   m_weapon;
    weapon_type_t   m_lastweapon; ///< that is not the sidearm
    bool            m_owned[WEAPON_COUNT];
    bool            m_godmode;
    int             m_throwables[THROW_COUNT];
    bool            m_throwdone[THROW_COUNT]; ///< since the key is down
    uint32_t        m_nextthrow; ///< leveltime
    int             m_clip[WEAPON_COUNT];
    int             m_reserve[WEAPON_COUNT]; ///< see weapon_t::GetAmmoType
};
