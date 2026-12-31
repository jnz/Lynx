#pragma once
#include "GameObj.h"

// Something that is flying through the level: rockets, grenades, ...
// CGameZombie calls Fly and OnHitObj.
class CGameObjProjectile :
    public CGameObj
{
public:
    CGameObjProjectile(CWorld* world);

    virtual int      GetType() const { return GAME_OBJ_TYPE_PROJECTILE; }

    // Has to be called every frame
    virtual void     Fly(const float dt) {}
    // There was a living player or a monster on the way
    virtual void     OnHitObj(const vec3_t& location, CGameObj* obj) = 0;

    virtual float    GetSplashDamageRadius() const { return 10.0f; } // in [m]
    virtual float    GetDamage() const { return 80.0f; } // at the center of the explosion

    virtual float    GetOwnerFactor() const { return 1.0f; } // less damage for the player who fired it

    // Deal damage to all objects in the nearobjs list. The damage gets lower
    // with the distance to the explosion. Walls protect from the explosion.
    void             DealDamageToNearbyObjs(const vec3_t& location,
                                            const std::vector<CObj*>& nearobjs);

    // which player fired this?
    void             SetOwner(int objid) { m_owner = objid; }
    int              GetOwner() const { return m_owner; }
    virtual int      GetAttacker() const { return m_owner; }

protected:
    // Damage, particles and sound. After that, this is only a ghost
    void             Explode(const vec3_t& location, const vec3_t& normal, const float size);
    void             FadeOut(); // only the particles are left

    int m_owner;
};
