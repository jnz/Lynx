#pragma once

#include <string>
#include <deque>
#include "Stream.h"
#include "ModelMD5.h"
#include "ResourceManager.h"
#include "Weapon.h"
#include "Shot.h"

#define ZOOM_LEVELS         3 ///< 0 = no zoom
#define FOV_DEFAULT         105 ///< see GetFOVSetting
#define KILL_TIME           1.5f ///< in s, the next kill has to be faster for a multikill
#define HEADROW_TIME        1.8f ///< in s, the number of headshots in a row is visible
#define PICKUP_TIME         1.1f ///< in s
#define PICKUPS             3 ///< so many are visible at the same time
#define PICKUP_SHOW         2.2f ///< in s, the name of it is visible
#define HURT_TIME           1.2f ///< in s, the mark for the direction of a hit is visible
#define HURT_MARKS          4
#define HURT_FLASH_TIME     0.5f ///< in s, red screen after a hit
#define FOV_MIN             80
#define FOV_MAX             130

typedef enum
{
    WAVE_OFF = 0,   ///< the game is not using waves
    WAVE_PAUSE,     ///< the next wave starts soon
    WAVE_FIGHT,
    WAVE_GAMEOVER   ///< every player is dead
} wave_state_t;

/// The state of the local player: health, ammo, wave, and the weapon in the hand.
/// The server sends the first part with every snapshot. Aiming and the animation of the
/// weapon are only known by the client.
class CClientHUD
{
public:
    CClientHUD(void);
    ~CClientHUD(void);

    int16_t           score;              ///< current points
    int8_t            health;             ///< health, 0 = dead

    // Weapon
    uint8_t           weapon;             ///< weapon_type_t
    uint8_t           clip;               ///< ammo in the magazine
    int16_t           reserve;            ///< ammo without the magazine, -1 = unlimited
    uint8_t           reloading;          ///< bool
    uint8_t           throwables[THROW_COUNT]; ///< how many are left
    /// These are counters. A change is an event for the client.
    uint8_t           hits;               ///< we have hit someone
    uint16_t          headshots;          ///< in the head, also shown as a number

    uint8_t           headrow;            ///< headshots in a row: another hit or a miss sets it to 0

    uint8_t           healed;             ///< we have taken a medkit
    uint8_t           supplied;           ///< we have taken ammo or a weapon

    uint8_t           pickups;            ///< we have taken something, see AddPickup
    uint8_t           pickuptype;         ///< item_type_t
    uint8_t           pickupdetail;       ///< weapon_type_t or sample_t
    uint16_t          pickupcount;        ///< bullets or health
    uint8_t           faded;              ///< counter: so much health from painkillers is gone. This is not a hit

    uint8_t           hurts;              ///< somebody has hurt us, see AddHurt
    uint8_t           hurtdir;            ///< where is the attacker? 256 = 360 degree around the y axis

    // Help for dead players, see CGameObjPlayer::UpdateRevive
    uint8_t           downtime;           ///< we are lying on the floor: seconds left, 0 = no
    uint8_t           defib;              ///< bool: we have a defibrillator
    uint8_t           revive;             ///< we are helping, or somebody helps us: 0..100, 0 = no

    // Zombie waves
    uint8_t           wavestate;          ///< wave_state_t
    uint8_t           wave;               ///< current wave, starts with 1
    uint16_t          enemies;            ///< zombies left in this wave
    uint8_t           countdown;          ///< seconds until the next wave

    /// This is not transmitted: only the client knows it
    uint8_t           shots;              ///< counter: we have fired ownshot. A change is an event
    ownshot_t         ownshot;            ///< the last one
    /// Client: our weapon has fired ownshot. The server does not know it yet, it gets it with the input seq
    void              Shoot(const uint32_t seq);
    /// Client: clip without the shots that the server does not know yet. The display shows clip
    int               GetLoaded() const;
    /// Client: the server has processed our input up to seq, so the next clip from it includes these shots
    void              SettleShots(const uint32_t seq);
    int               zoom;               ///< 0..ZOOM_LEVELS-1
    bool              aimkey;             ///< look over the sights of a weapon without a scope
    float             aim;                ///< 0..1, weapon in front of the eyes, see UpdateAim
    float             aimzoom;            ///< 0..1, only with the key and not for the sidearm after a shot
    float             throwing;           ///< s, one hand is busy: the weapon is down
    float             aimhold;            ///< s, the sidearm is still aiming
    int               kills;              ///< one after the other, a multikill if there are at least 2
    float             killtime;           ///< s, counts down from KILL_TIME
    float             headrowtime;        ///< s, counts down from HEADROW_TIME
    float             healtime, supplytime; ///< s, feedback for healed and supplied: counts down from PICKUP_TIME
    /// The last things we have taken, the newest one is the first
    struct pickup_t { uint8_t type, detail; uint16_t count; float time; }; ///< time: s, counts down from PICKUP_SHOW
    pickup_t          lastpickups[PICKUPS];
    /// Server: the player has taken an item. detail: weapon_type_t or sample_t, count: bullets or health
    void              AddPickup(const int type, const int detail, const int count);
    /// Hits of the last moments. The angle is atan2(x, z) of the direction to the attacker
    struct hurt_t { float angle, time; }; ///< rad, and s that counts down from HURT_TIME
    hurt_t            hurtmarks[HURT_MARKS];
    uint8_t           pains;              ///< counter: less health than before because of a hit, not because of painkillers
    float             hurttime;           ///< s, less health than before: counts down from HURT_FLASH_TIME
    float             hurtstrength;       ///< 0..1, how bad it was
    float             hurtkick;           ///< like hurtstrength, the renderer takes it for the view and sets it to 0
    /// Server: the player was hurt. dir: direction of the bullet, away from the attacker
    void              AddHurt(const vec3_t& dir);
    /// Move the weapon in front of the eyes or back, has to be called every frame
    void              UpdateAim(const float dt);
    bool              flashlight; ///< is it on?
    bool              showscores;         ///< the player wants to see the scoreboard
    float             GetFOV() const;     ///< vertical, in degree
    float             GetAimSize() const; ///< of the picture while aiming, 1 = no zoom
    /// The setting "fov" is the horizontal one on a 16:9 screen, this is what most
    /// games show. Other screens have the same vertical one and see more or less.
    static int        GetFOVSetting();
    float             GetMouseScale() const; ///< slower with a scope or while aiming
    /// Properties of the weapon in the hand
    const weapon_t*   GetWeapon() const { return weapon_t::Get(weapon); }

    /**
        Server side: calls Serialize(true, stream, NULL)
        Client side: calls Serialize(false, stream, resman), then the matching
                     CModelMD5 gets loaded, so the renderer can quickly access
                     the model by a GetModel() call.
     */
    void        Serialize(const bool write, CStream* stream, CResourceManager* resman);

    /// Weapon in the hand of the player, *model is NULL if there is none
    void        GetModel(CModelMD5** model, md5_state_t** state);
    void        Animate(float dt); ///< weapon model
    /// The defibrillator in both hands. false: there is only the weapon
    bool        GetDefib(CModelMD5** model, md5_state_t** state);
    void        AnimateDefib(const float dt); ///< call it as soon as it is visible
    /// Reloading and raising the weapon have to end in time: the server has the
    /// times from the weapon table
    static float GetAnimationSpeed(const CModelMD5* model, animation_t animation, const weapon_t* weapon);
    /// Without this animation, the renderer lowers the weapon to reload
    bool        HasReloadAnimation() const { return m_model && m_model->HasAnimation(ANIMATION_RELOAD); }

protected:
    void        AddHurtMark(const float angle); ///< a new one, or an old one from the same direction again
    void        UpdateModel(CResourceManager* resman); ///< Load CModelMD5 for "weapon"

    std::deque<std::pair<uint32_t, uint8_t>> m_newshots; ///< the server does not know them yet: input, weapon
    CModelMD5*  m_model;
    md5_state_t m_model_state;
    bool        m_startreload; ///< play the reload animation as soon as the weapon is quiet
    CModelMD5*  m_defibmodel; ///< see GetDefib, NULL = it is not in the hands
    md5_state_t m_defib_state; ///< animation of m_defibmodel
    bool        m_known; ///< there was a packet of the server

private:
    // Rule of three
    CClientHUD(const CClientHUD&);
    CClientHUD& operator=(const CClientHUD&);
};
