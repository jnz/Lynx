#pragma once

#include "Obj.h"
#include "Think.h"

/*
    CGameObj: Serverside game logic
    Attributes in this class are not transmitted to the client.
 */

enum
{
    GAME_OBJ_TYPE_NONE        = 0, // make sure this is zero
    GAME_OBJ_TYPE_OBJ         = 1, // make sure this is one
    GAME_OBJ_TYPE_ZOMBIE,
    GAME_OBJ_TYPE_PLAYER,
    GAME_OBJ_TYPE_PROJECTILE,
    GAME_OBJ_TYPE_ITEM,
    GAME_OBJ_LAST // last item
};

#define GAME_OBJ_BASE_HEALTH       100

class CGameObj :
    public CObj
{
public:
    CGameObj(CWorld* world);
    virtual ~CGameObj(void);

    virtual int GetType() const { return GAME_OBJ_TYPE_OBJ; }

    int GetHealth() const { return m_health; }
    void SetHealth(int health) { m_health = health; }
    void AddHealth(int health) { m_health += health; }

    quaternion_t TurnTo(const vec3_t& location) const; // rotation along yAxis.

    virtual void Respawn(const vec3_t& location, const quaternion_t& rotation);

    // The same for bullets. headshot: at least one of them has hit the head
    virtual void DealBulletDamage(int damage,
                                  const vec3_t& hitpoint,
                                  const vec3_t& dir,
                                  CGameObj* dealer,
                                  bool& killed_me,
                                  const int bullets,
                                  const bool headshot,
                                  const float push=0.0f, // speed, see weapon_t
                                  const float splatter=1.0f)
                 { DealDamage(damage, hitpoint, dir, dealer, killed_me); }
    virtual void DealDamage(int damage,
                            const vec3_t& hitpoint,
                            const vec3_t& dir,
                            CGameObj* dealer,
                            bool& killed_me);

    // Is this point (world coordinates) at the legs? They get slower, if they are hurt
    virtual bool IsLeg(const vec3_t& hitpoint) const { return false; }
    virtual void HurtLegs(const int damage) {}

    CThink m_think; // schedule events for the future

    // bullets: this many holes in the body of the object "victim". headless: its head is gone
    void         SpawnParticleBlood(const vec3_t& location, const vec3_t& dir, const float size,
                                    const int victim=0, const int bullets=0, const bool headless=false);
    void SpawnParticleRetroBlood(const vec3_t& location, const vec3_t& dir); // sniper rifle and K98
    void SpawnGibs(const vec3_t& location, const vec3_t& dir, const int count, const float speed=0.0f);
    void SpawnParticleDust(const vec3_t& location, const vec3_t& dir);
    void SpawnParticleRocket(const vec3_t& location, const vec3_t& dir);
    void SpawnParticleTrail(const vec3_t& start, const vec3_t& end, const float strength, const int shooter, const bool exact);
    void SpawnParticleMuzzle(const vec3_t& location, const vec3_t& dir, const int shooter);
    void SpawnParticleExplosion(const vec3_t& location, const float size);

    int CreateSoundObj(const vec3_t& location, const std::string& soundpath, uint32_t lifetime); // id of sound obj

private:
    int m_health;
};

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

