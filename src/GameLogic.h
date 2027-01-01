#pragma once

#include "Subject.h"
#include "Events.h"
#include "World.h"
#include "Server.h"

/// Size of the world: a player has 4.1 units, so 1 m (real) = 2.28 units. For
/// historical reasons, the units are called m in the comments.
#define PLAYER_SPEED    (17.0f) ///< m/s
#define STEP_LENGTH     (5.5f)  ///< m, the players are fast
#define JUMP_SPEED      (35.0f) ///< m/s, this is a height of 5.1 m, a bit more than in Quake 2
#define CLIMB_SPEED     (14.0f) ///< m/s on a ladder
#define LADDER_DIST     (0.4f)  ///< max. distance to a ladder in m

class CGameObj;
class CGameObjPlayer;

/// Base class for the rules of the game, and the movement code of the players.
///
/// The movement (ClientMove) is used by the client too: it moves the player at once and
/// does not wait for the server. The server checks it, see CMoveCheck. CGameZombie
/// is the implementation of the rules.
class CGameLogic : public CObserver<EventNewClientConnected>,
                   public CObserver<EventClientDisconnected>
{
public:
    CGameLogic(CWorld* world, CServer* server); ///< If a client is using this class, set server to NULL
    virtual ~CGameLogic(void);

    /// Load the level and prepare a new game. Has to be implemented by the subclass
    /// @param level path, e.g. "urban/urban.lbsp"
    /// @return false if the level can't be loaded
    virtual bool InitGame(const char* level);
    /// Calculate one frame of the game. Has to be implemented by the subclass
    /// @param dt     time since the last frame in s
    /// @param ticks  current time in ms
    virtual void Update(const float dt, const uint32_t ticks);

    /// Returns true if the object is on a ladder. Then the velocity is already set.
    bool ClientClimb(CObj* clientobj, const vec3_t& look, const vec3_t& side,
                     const float forward, const float right, const bool jump);
    /// Between zombies the way ahead is slower. 1 = nobody is in the way
    float GetCrowdFactor(const CObj* clientobj, const vec3_t& dir) const;
    /// Set the velocity of a player. The client is using the same movement code.
    /// clcmdlist: pressed keys, "+mf" (forward), "+mb" (back), "+ml", "+mr", "+jmp", "+zoom"
    virtual void ClientMove(CObj* clientobj, const std::vector<std::string>& clcmdlist);
    /// Turn the player. Only lon (left/right) is visible for the others, lat is ignored
    /// here. Both in degree
    virtual void ClientMouse(CObj* clientobj, float lat, float lon);

    virtual void Precache(CResourceManager* resman) {} ///< gets called by InitGame to preload resources

    /// false: a dead player has to wait until the game logic calls Respawn
    virtual bool IsInstantRespawn() const { return true; }

    /// Friendly fire: do these two players fight together? other can be NULL: the player who
    /// has fired e.g. a rocket has left the game
    virtual bool IsTeammate(const CGameObjPlayer* player, const CGameObjPlayer* other) const { return false; }
    /// Setting sv_friendlyfire: 0..1, this part of the damage is left for a teammate.
    /// With sv_friendlyfire_reflect the attacker gets it instead
    static float GetFriendlyFire();
    /// A player is dead: points and messages. It is called before the player respawns.
    /// @param victim     the player
    /// @param dealer     see CGameObj::DealDamage, can be NULL
    /// @param reflected  it was the own weapon, but the victim has aimed at a teammate
    virtual void OnPlayerKilled(CGameObjPlayer* victim, CGameObj* dealer, const bool reflected) {}
    /// A player was revived by another one, see CGameObjPlayer::UpdateRevive
    virtual void OnPlayerRevived(CGameObjPlayer* player, CGameObjPlayer* helper) {}

    /// NULL on a client
    CServer* GetServer() { return m_server; }

protected:
    /// A player has joined
    virtual void Notify(EventNewClientConnected);
    /// A player has left
    virtual void Notify(EventClientDisconnected);

    /// The world of this game
    CWorld* GetWorld() { return m_world; }
    /// The same for const functions
    const CWorld* GetWorldConst() const { return m_world; }

private:
    CWorld* m_world;
    CServer* m_server;

    // Rule of three
    CGameLogic(const CGameLogic&);
    CGameLogic& operator=(const CGameLogic&);
};
