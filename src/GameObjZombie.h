#pragma once
#include "GameObj.h"
#include "NavGrid.h"
#include <limits.h>


#define LIMP_FACTOR         (0.45f) // speed of a zombie with a shot leg

class CGameObjZombie :
    public CGameObj
{
public:
    // maxhealth: only use monster types that are not stronger than that
    CGameObjZombie(CWorld* world, const int maxhealth=INT_MAX);
    ~CGameObjZombie(void);

    virtual int     GetType() const { return GAME_OBJ_TYPE_ZOMBIE; }

    virtual void    Respawn(const vec3_t& location, const quaternion_t& rotation);

    virtual void    DealDamage(int damage,
                               const vec3_t& hitpoint,
                               const vec3_t& dir,
                               CGameObj* dealer,
                               bool& killed_me);

    virtual void    DealBulletDamage(int damage,
                                     const vec3_t& hitpoint,
                                     const vec3_t& dir,
                                     CGameObj* dealer,
                                     bool& killed_me,
                                     const int bullets,
                                     const bool headshot,
                                     const float push=0.0f,
                                     const float splatter=1.0f);
    // It was thrown back by a hit and can't do anything else
    bool            IsStaggered(const uint32_t leveltime) const { return leveltime < m_staggerend; }

    void            FindVictim();
    void            ChangeVictim(); // only for a horde
    // Call this as long as the target is in range
    void            Attack(CGameObj* target, uint32_t leveltime);
    void            StopAttack() { m_nextattack = 0; }
    // Velocity to get away from players and other monsters that are standing
    // at the same place. Zero, if there is enough space.
    vec3_t          GetSeparation();

    // Hunt the players through the whole level. Without a grid, a zombie waits
    // until someone is near and then it runs straight ahead.
    void            SetNavGrid(const CNavGrid* nav) { m_nav = nav; }
    void            SetSpeed(const float speed) { m_speed = speed; }
    float           GetSpeed() const { return IsLimping() ? m_speed*LIMP_FACTOR : m_speed; }
    virtual bool    IsLeg(const vec3_t& hitpoint) const;
    virtual void    HurtLegs(const int damage) { m_legdamage += damage; }
    bool            IsLimping() const { return m_legdamage >= 0.25f*m_basehealth; }
    // Create a new zombie after the death of this one?
    void            SetReplace(const bool replace) { m_replace = replace; }
    bool            GetReplace() const { return m_replace; }
    // Where should we go, to get to the target?
    vec3_t          GetWayTo(const CGameObj* target);
    bool            UpdateJump(const uint32_t leveltime); // true: the monster is in the air
    // Has to be called regularly. true: no movement for some seconds
    bool            IsHelpless(const uint32_t leveltime);

    // Set it on fire. owner: the player who gets the points
    void            Ignite(const int owner);
    bool            IsBurning() const { return m_burnend != 0; }
    void            UpdateFire(const uint32_t leveltime); // has to be called regularly

    // Dead bodies stay in the level, until the game removes them. They sink into the floor
    uint32_t        GetDeathTime() const { return m_deathtime; }
    bool            IsSinking() const { return m_sinktime != 0; }
    uint32_t        GetSinkTime() const { return m_sinktime; } // the end
    void            Sink();

    // Put a new one into the level, instead of this one
    void            SpawnReplacement();

    int             currenttarget;

private:
    uint32_t        m_nextattack; // leveltime of the next hit, 0 = not attacking
    int             m_damage;     // damage per hit, depends on the monster type
    int             m_basehealth; // depends on the monster type and the size
    int             m_legdamage;
    int             m_bullets;    // in this hit, only during DealBulletDamage
    bool            m_headshot;
    float           m_push;
    float           m_splatter;
    uint32_t        m_staggerend; // leveltime
    const CNavGrid* m_nav;
    float           m_speed;
    bool            m_replace;
    vec3_t          m_lastpos;    // for IsHelpless
    uint32_t        m_lastmoved;
    bool            m_jumping; // jump up to the next floor
    CNavGrid::step_t m_jump;
    uint32_t        m_jumptime;
    uint32_t        m_jumpmax; // give up after this time in ms
    vec3_t          m_blockedpos; // didn't get away from here ...
    uint32_t        m_blockedtime; // ... since this time
    uint32_t        m_deathtime; // leveltime
    uint32_t        m_sinktime;
    uint32_t        m_burnend; // leveltime, 0 = it is not burning
    uint32_t        m_nextburn; // leveltime of the next damage
    int             m_burnowner;
    void            StartJump(const CNavGrid::step_t& next);
};

// First call: the next zombie. After that it waits for Sink, and removes the body
class CThinkFuncRespawnZombie : public CThinkFunc
{
public:
    CThinkFuncRespawnZombie(uint32_t time, CWorld* world, CObj* obj) :
      CThinkFunc(time, world, obj) {}
    virtual bool DoThink(uint32_t leveltime);
};

class CThinkFuncZombie : public CThinkFunc
{
public:
    CThinkFuncZombie(uint32_t time, CWorld* world, CObj* obj) :
      CThinkFunc(time, world, obj) {}
    virtual bool DoThink(uint32_t leveltime);
};
