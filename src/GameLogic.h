#pragma once

#include "Subject.h"
#include "Events.h"
#include "World.h"
#include "Server.h"

// Size of the world: a player has 4.1 units, so 1 m (real) = 2.28 units. For
// historical reasons, the units are called m in the comments.
#define PLAYER_SPEED    (20.0f) // m/s
#define STEP_LENGTH     (5.5f)  // m, the players are fast
#define JUMP_SPEED      (35.0f) // m/s, this is a height of 5.1 m, a bit more than in Quake 2
#define CLIMB_SPEED     (14.0f) // m/s on a ladder
#define LADDER_DIST     (0.4f)  // max. distance to a ladder in m

class CGameLogic : public CObserver<EventNewClientConnected>,
                   public CObserver<EventClientDisconnected>
{
public:
    CGameLogic(CWorld* world, CServer* server); // If a client is using this class, set server to NULL
    virtual ~CGameLogic(void);

    virtual bool InitGame(const char* level);
    virtual void Update(const float dt, const uint32_t ticks);

    // Returns true if the object is on a ladder. Then the velocity is already set.
    bool ClientClimb(CObj* clientobj, const vec3_t& look, const vec3_t& side,
                     const float forward, const float right, const bool jump);
    // Between zombies the way ahead is slower. 1 = nobody is in the way
    float GetCrowdFactor(const CObj* clientobj, const vec3_t& dir) const;
    virtual void ClientMove(CObj* clientobj, const std::vector<std::string>& clcmdlist); // Client is using the same movement code
    virtual void ClientMouse(CObj* clientobj, float lat, float lon);

    virtual void Precache(CResourceManager* resman) {} // gets called by InitGame to preload resources

    // false: a dead player has to wait until the game logic calls Respawn
    virtual bool IsInstantRespawn() const { return true; }

    CServer* GetServer() { return m_server; }

protected:
    virtual void Notify(EventNewClientConnected);
    virtual void Notify(EventClientDisconnected);

    CWorld* GetWorld() { return m_world; }
    const CWorld* GetWorldConst() const { return m_world; }

private:
    CWorld* m_world;
    CServer* m_server;

    // Rule of three
    CGameLogic(const CGameLogic&);
    CGameLogic& operator=(const CGameLogic&);
};
