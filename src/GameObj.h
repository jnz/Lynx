#pragma once

#include "Obj.h"
#include "Think.h"

/// Result of CObj::GetType
enum
{
    GAME_OBJ_TYPE_NONE        = 0, ///< make sure this is zero
    GAME_OBJ_TYPE_OBJ         = 1, ///< make sure this is one
    GAME_OBJ_TYPE_ZOMBIE,
    GAME_OBJ_TYPE_PLAYER,
    GAME_OBJ_TYPE_PROJECTILE,
    GAME_OBJ_TYPE_ITEM,
    GAME_OBJ_LAST ///< last item
};

#define GAME_OBJ_BASE_HEALTH       100 ///< health of a new player

/// Object with game logic, only on the server: health, damage and planned actions.
/// Attributes in this class are not transmitted to the client.
class CGameObj :
    public CObj
{
public:
    CGameObj(CWorld* world);
    virtual ~CGameObj(void);

    virtual int GetType() const { return GAME_OBJ_TYPE_OBJ; }

    /// Object ID of the one who is responsible for the damage of this object. For a
    /// rocket this is the player who has fired it, and not the rocket
    virtual int GetAttacker() const { return GetID(); }
    /// Weapon for the message about a dead player. NULL: this is not the weapon of a player
    virtual const char* GetWeaponName() const { return NULL; }

    /// <= 0: dead
    int GetHealth() const { return m_health; }
    /// Change the health, without any consequences
    void SetHealth(int health) { m_health = health; }
    /// Negative values are possible. There is no upper limit
    void AddHealth(int health) { m_health += health; }

    quaternion_t TurnTo(const vec3_t& location) const; ///< rotation around the y axis to look at this place

    /// Start again at this place with full health
    virtual void Respawn(const vec3_t& location, const quaternion_t& rotation);

    /// Like DealDamage, but for bullets. headshot: at least one of them has hit the head
    virtual void DealBulletDamage(int damage,
                                  const vec3_t& hitpoint,
                                  const vec3_t& dir,
                                  CGameObj* dealer,
                                  bool& killed_me,
                                  const int bullets,
                                  const bool headshot,
                                  const float push=0.0f, ///< speed, see weapon_t
                                  const float splatter=1.0f)
                 { DealDamage(damage, hitpoint, dir, dealer, killed_me); }
    /// The object gets hurt.
    /// @param damage     points of health
    /// @param hitpoint   place in the world
    /// @param dir        direction of the shot
    /// @param dealer     who has done it, gets the points
    /// @param killed_me  result: true if the object was alive before and is dead now
    virtual void DealDamage(int damage,
                            const vec3_t& hitpoint,
                            const vec3_t& dir,
                            CGameObj* dealer,
                            bool& killed_me);

    /// Is this point (world coordinates) at the legs? They get slower, if they are hurt
    virtual bool IsLeg(const vec3_t& hitpoint) const { return false; }
    /// See IsLeg
    virtual void HurtLegs(const int damage) {}

    CThink m_think; ///< schedule events for the future

    /// The Spawn* functions create an effect that every client can see. It is an
    /// object with a particle system that removes itself after a short time.
    /// bullets: this many holes in the body of the object "victim". headless: its head is gone.
    /// bits: tiny ones, that fly on and stick to the wall
    void         SpawnParticleBlood(const vec3_t& location, const vec3_t& dir, const float size,
                                    const int victim=0, const int bullets=0, const bool headless=false, const int bits=0);
    void SpawnParticleRetroBlood(const vec3_t& location, const vec3_t& dir); ///< sniper rifle and K98
    /// Pieces of a body, with a sound. speed: of the body before
    void SpawnGibs(const vec3_t& location, const vec3_t& dir, const int count, const float speed=0.0f);
    /// A bullet has hit the level. dir: away from the wall
    void SpawnParticleDust(const vec3_t& location, const vec3_t& dir);
    /// Smoke and fire that is left when a rocket ends
    void SpawnParticleRocket(const vec3_t& location, const vec3_t& dir);
    /// Trail of a bullet in the air. exact: the start is already the end of the barrel
    void SpawnParticleTrail(const vec3_t& start, const vec3_t& end, const float strength, const int shooter, const bool exact);
    /// Muzzle flash. shooter: object ID, only the client knows where the weapon is
    void SpawnParticleMuzzle(const vec3_t& location, const vec3_t& dir, const int shooter);
    /// Explosion with light and a burn mark
    void SpawnParticleExplosion(const vec3_t& location, const float size);

    /// Play a sound in the world. lifetime: of the object in ms, the sound can be longer.
    /// Returns the ID of the object
    int CreateSoundObj(const vec3_t& location, const std::string& soundpath, uint32_t lifetime);

protected:
    int m_effectowner = 0; ///< CObj::SetHiddenFor of the effects and sounds that are created now

private:
    int m_health;
};

/// Removes the object from the world, e.g. at the end of an effect
class CThinkFuncRemoveMe : public CThinkFunc
{
public:
    CThinkFuncRemoveMe(uint32_t time, CWorld* world, CObj* obj) :
      CThinkFunc(time, world, obj) {}
    virtual bool DoThink(uint32_t leveltime)
    {
        GetWorld()->DelObj(GetObj()->GetID());
        return true;
    }
};

