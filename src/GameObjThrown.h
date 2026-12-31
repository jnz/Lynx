#pragma once
#include "GameObjProjectile.h"
#include "Weapon.h"

// From the grenade launcher. It explodes at the first player or monster, bounces from
// walls and explodes after some time
class CGameObjGrenade :
    public CGameObjProjectile
{
public:
    CGameObjGrenade(CWorld* world);

    virtual void     OnHitWall(const vec3_t& location, const vec3_t& normal);
    virtual void     OnHitObj(const vec3_t& location, CGameObj* obj);
    virtual void     Fly(const float dt);
    virtual float    GetBounce() const { return 0.4f; }
    virtual float    GetGravityScale() const { return THROW_GRAVITY; }
    virtual float    GetSplashDamageRadius() const { return 13.0f; }
    virtual float    GetDamage() const { return (float)weapon_t::Get(WEAPON_GRENADE)->damage; }
    virtual float    GetOwnerFactor() const { return 0.4f; } // it hurts, but it is not the end
    virtual const char* GetWeaponName() const { return weapon_t::Get(WEAPON_GRENADE)->name; }

    static float     GetLaunchSpeed() { return 74.0f; } // m/s
    static const float THROW_GRAVITY; // the normal one is good for jumps, but nobody could throw something

private:
    uint32_t         m_explodetime; // leveltime
};

// Breaks at the first contact and leaves a CGameObjFire
class CGameObjMolotov :
    public CGameObjProjectile
{
public:
    CGameObjMolotov(CWorld* world);

    virtual void     OnHitWall(const vec3_t& location, const vec3_t& normal);
    virtual void     OnHitObj(const vec3_t& location, CGameObj* obj);
    virtual void     Fly(const float dt);
    virtual float    GetGravityScale() const { return CGameObjGrenade::THROW_GRAVITY; }

    static float     GetThrowSpeed() { return 50.0f; } // m/s

private:
    void             Break(const vec3_t& location);
};

/// It burns for some seconds with a bright light. Zombies run away from it, but it hurts
/// nobody. See CGameObjZombie::UpdateFear
class CGameObjFlare :
    public CGameObjProjectile
{
public:
    CGameObjFlare(CWorld* world);

    virtual void     OnHitWall(const vec3_t& location, const vec3_t& normal);
    virtual void     OnHitObj(const vec3_t& location, CGameObj* obj);
    virtual void     Fly(const float dt);
    virtual float    GetBounce() const { return 0.3f; }
    virtual float    GetGravityScale() const { return CGameObjGrenade::THROW_GRAVITY; }

    /// Is there still light?
    bool             IsBurning();

    static float     GetThrowSpeed() { return 42.0f; } ///< m/s
    static float     GetFearRadius() { return 17.5f; } ///< no zombie wants to be closer
    static float     GetSightRadius() { return 60.0f; } ///< who sees it from here does not attack
    static uint32_t  GetBurnTime() { return 8000; } ///< ms

private:
    uint32_t         m_burnend; ///< leveltime
    bool             m_landed;  ///< it has touched the level
};

// Burning floor. Zombies catch fire, players only get hurt as long as they are
// in it.
class CGameObjFire :
    public CGameObj
{
public:
    CGameObjFire(CWorld* world, const vec3_t& location, const int owner);

    void             Burn(); // hurt everybody who is in it
    virtual int      GetAttacker() const { return m_owner; }
    virtual const char* GetWeaponName() const { return "Molotov"; }
    bool             IsInside(const CObj* obj) const;
    const std::vector<vec3_t>& GetFlames() const { return m_flames; }

    // In ms. rain: 0..1, see CRain
    static uint32_t  GetBurnTime(const float rain=0.0f) { return (uint32_t)(7000.0f*(1.0f - 0.6f*rain)); }

private:
    int              m_owner;
    std::vector<vec3_t> m_flames; // places on the floor
};
