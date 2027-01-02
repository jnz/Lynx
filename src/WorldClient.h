#pragma once
#include "Scoreboard.h"
#include "World.h"
#include "ClientHUD.h"
#include "ServerClock.h"

/**
    @class CWorldClient
    CWorldClient collects the world snapshots from the server.
    CWorldClient itself is the latest known snapshot from the server.
    The snapshots are normally delta-compressed.
    For a nice interpolation, the latest snapshot is not rendered,
    but instead a interpolated snapshot is created, based on the
    history buffer (collected worldstate snapshots) with a
    delay of two snapshots (100 ms). The time of the server is used for
    this, see CServerClock. This interpolated snapshot has the CWorldInterp
    class.
 */
class CWorldClient;

/// The world between two snapshots of the server (interpolated), this is what the
/// renderer draws. See CWorldClient
class CWorldInterp : public CWorld
{
public:
    CWorldInterp() { f = 1.0f; }
    ~CWorldInterp() {}

    virtual bool                IsClient() const { return true; }

    const virtual CBSPLevel*    GetBSP() const { return m_pbsp; }
    virtual CResourceManager*   GetResourceManager() { return m_presman; }

    /// Lerp this world snapshot
    /// rendertime: leveltime we want to see
    void                        Interpolate(const uint32_t rendertime);

    /// Have we reached the end of state2?
    bool                        IsFinished(const uint32_t rendertime) const;

    /// The leveltime of the objects on the screen. 0 if there is nothing yet.
    uint32_t                    GetRenderTime() const;

protected:
    CBSPLevel*                  m_pbsp;
    CResourceManager*           m_presman;
    world_state_t               state1; ///< older snapshot
    world_state_t               state2; ///< newer snapshot
    float                       f; ///< Current lerp factor (0..1)

    friend class CWorldClient;
};

class CWorldClient :
    public CWorld
{
public:
    CWorldClient(void);
    ~CWorldClient(void);

    virtual bool    IsClient() const { return true; }

    /// LocalObj is the object, the server has assigned to the player
    CObj*           GetLocalObj() const;
    /// teleportid is changed by the server, if the player has to be moved to
    /// the server position (e.g. respawn).
    void            SetLocalObj(int id, uint8_t teleportid);
    uint8_t         GetTeleportID() const { return m_teleportid; }
    /// This is a client side only object, that the player directly controls
    /// with the keyboard and the mouse. The server does not know about this
    /// object.
    CObj*           GetLocalController() { return &m_ghostobj; }

    /// The Update function takes care of:
    ///  - Collision detection for the LocalController object
    ///  - Updating the lerped world snapshot
    void            Update(const float dt, const uint32_t ticks);

    /// When a new snapshot from the server arrives, it is processed here
    virtual bool    Serialize(bool write, CStream* stream, const world_state_t* oldstate=NULL);

    /// Time between two snapshots in ms
    void            SetUpdateTime(const uint32_t updatetime);
    /// Sum of all frame times the local controller was moved in ms
    uint32_t        GetMoveTime() const { return m_movetime; }
    /// We see the world this much later than the snapshots arrive, in ms
    uint32_t        GetRenderDelay() const;
    uint32_t        GetRenderTime() const { return m_interpworld.GetRenderTime(); }

    CWorld*         GetInterpWorld() { return &m_interpworld; } ///< Get lerped snapshot

    CClientHUD      m_hud; ///< health, ammo, ... of the local player
    CScoreboard     m_scoreboard; ///< points of all players

protected:
     /// Push world snapshot to history buffer:
    void            AddWorldToHistory();
    /// Create a lerped snapshot from two snapshots from the history buffer:
    void            CreateClientInterp(const uint32_t rendertime);

    /// A player stops from full speed to zero at once. It feels right for the player, but it looks strange for the
    /// others. So they see the average of the positions shortly before and after rendertime: we already know that
    /// somebody is going to stop. It is the same with turning. The position of somebody who runs straight on is not changed
    void            SmoothPlayers(const uint32_t rendertime);
    /// Position and direction of an object in the history, or shortly after it. false: unknown
    bool            GetPosition(const int id, const uint32_t time, vec3_t* pos, quaternion_t* rot) const;

    /// Far objects are not in every snapshot. Fill the gaps in the history,
    /// so that they move as smooth as the others.
    void            FillGaps();
    struct last_movement_t
    {
        uint32_t        time; ///< leveltime
        obj_movement_t  movement;
    };
    std::map<int, last_movement_t> m_lastmovement; ///< the latest position from the server for every object

    std::list<world_state_t> m_history; ///< world snapshot history buffer, the latest one first
    CServerClock m_clock; ///< estimates the time of the server
    uint32_t m_updatetime; ///< see SetUpdateTime
    uint32_t m_movetime; ///< see GetMoveTime
    CWorldInterp m_interpworld; ///< Lerped snapshot

private:
    /// Pointer to the object that the server linked us to (the player object).
    /// We normally don't want to render this object in a first person shooter.
    CObj* m_localobj;
    int m_localobjid; ///< 0 if there is no such object
    uint8_t m_teleportid; ///< the last teleport we have executed
    /// This is a client side only object, that the player directly controls
    /// with the keyboard and the mouse. The server does not know about this
    /// object. You can access this object with the
    /// GetLocalController object.
    CObj m_ghostobj;
};

