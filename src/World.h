#pragma once

class CWorld;
struct obj_movement_t;
#include <map>
#include <unordered_map>
#include <list>
#include <memory>
#include "Obj.h"
#include "BSPLevel.h"
#include "ResourceManager.h"

/**
    @class CWorld
    CWorld is the core of the Lynx engine.
    The current state of the game is stored in CWorld.
    The data itself is in the world_state_t struct. The CWorld
    class provides the functions to access this data.
    Every frame on the server modifies the world_state_t and the
    task is to distribute the changes to the client. The client
    needs a copy of the current world_state_t to display the game.

    Update() is modifying the world each frame.
    The serialize function writes the world_state to a binary stream.
    This binary stream is send to each client. The major optimization
    is that the serialize function can create a delta snapshot of
    the world state. A new client gets the complete world_state transmitted.
    But then only delta updates are transmitted to the client.

    This is transparent to the server game logic. The game logic is modifying
    the server CWorld and the network logic takes care of distributing the
    deltas to the connected clients.

    world_state_t is not to be modified outside of CWorld.
    world_state_t represents a complete snapshot of the game state.

    If you change world_state_t, change:
    - GetWorldState
    - Serialize
 */

/// State of an object in a snapshot
struct world_state_obj_t
{
    std::shared_ptr<const obj_state_t> state; ///< shared, because most objects are the same in many snapshots
    uint32_t    time; ///< leveltime of the state. It is older than the snapshot, if a new position was not sent yet
};
typedef std::map<int, world_state_obj_t>    WORLD_STATE_OBJMAPTYPE; ///< sorted by the ID
typedef WORLD_STATE_OBJMAPTYPE::iterator       WORLD_STATE_OBJITER;
typedef WORLD_STATE_OBJMAPTYPE::const_iterator WORLD_STATE_OBJITERCONST;
// STL types for our object storage
/// Objects of the world, the key is the ID
typedef std::unordered_map<int, CObj*>      OBJMAPTYPE;
typedef OBJMAPTYPE::iterator                OBJITER;
typedef OBJMAPTYPE::const_iterator          OBJITERCONST;

/// This struct holds one complete snapshot of the game.
///
/// Everything to describe the current state of the game
/// is stored in this struct.
/// A copy is cheap, the states of the objects are shared.
struct world_state_t
{
    uint32_t    leveltime;  ///< time in [ms]
    uint32_t    worldid;    ///< worldid increments every frame, unique identifier
    std::string level;      ///< path to .lbsp level file

    /// Add a copy of this state
    void        AddObjState(const obj_state_t& objstate, const int id);
    /// Add or replace an object, the state is shared and not copied
    void        SetObj(const int id, const world_state_obj_t& obj) { objs[id] = obj; }
    /// Remove an object from the snapshot
    void        DelObj(const int id) { objs.erase(id); }
    /// Other position for an object that exists
    void        SetMovement(const int id, const obj_movement_t& movement);
    const world_state_obj_t* FindObj(const int id) const; ///< NULL if there is no such object
    /// Is there an object with this ID?
    bool        ObjStateExists(const int id) const;
    /// Copy the state to objstate. false: there is no such object
    bool        GetObjState(const int id, obj_state_t& objstate) const;
    WORLD_STATE_OBJITER ObjBegin() { return objs.begin(); }
    WORLD_STATE_OBJITER ObjEnd() { return objs.end(); }
    WORLD_STATE_OBJITERCONST ObjBegin() const { return objs.begin(); }
    WORLD_STATE_OBJITERCONST ObjEnd() const { return objs.end(); }
    /// Number of objects in the snapshot
    int         GetObjCount() const { return (int)objs.size(); }

protected:
    WORLD_STATE_OBJMAPTYPE objs; ///< all objects
};

/// Who gets a snapshot? Used by CWorld::WriteSnapshot
struct snapshot_view_t
{
    int         localobj; ///< The object of the player, sent with the full accuracy, 0 = none
    vec3_t      origin; ///< Position of the player
    float       fardist; ///< Objects with a higher distance are only sent with every second snapshot
    uint32_t    sequence; ///< Increased with every snapshot
};

/// world_obj_trace_t:
/// Search for objects hit by a ray, used by the CWorld::TraceObj function
struct world_obj_trace_t
{
    // Input
    vec3_t  start; ///< start point
    vec3_t  dir; ///< end point = start + dir
    int     excludeobj_id; ///< Which object id should be ignored
    float   radius = 0.0f; ///< size of the projectile. Only for objects, not for the level
    const std::vector<int>* excludelist = NULL; ///< more objects to ignore

    // Output
    vec3_t  hitpoint; ///< only valid, if something was hit
    vec3_t  hitnormal; ///< of the wall or the object
    CObj*   hitobj; ///< NULL, if no object was hit
    bool    headshot; ///< hitobj was hit in the head
    bool    sky; ///< no object, but the sky was hit
};

class CWorld
{
public:
    CWorld();
    virtual ~CWorld();

    /// Remove all objects and the level
    void            Shutdown();

    /// If the world is not a client, some operations can be skipped, e.g. loading textures
    virtual bool    IsClient() const { return false; }

    virtual void    Update(const float dt, const uint32_t ticks); ///< Calculate a new frame.

    void            AddObj(CObj* obj, bool inthisframe=false); ///< Add object to world. World will free the memory of CObj*.
    void            DelObj(int objid); ///< Remove object from the world. Get deleted at the end of the frame.

    CObj*           GetObj(int objid); ///< Search for object with this id.

    /// Number of currently active objects. Including ghost objects.
    int             GetObjCount() const { return (int)m_objlist.size(); }
    OBJITER         ObjBegin() { return m_objlist.begin(); } ///< Begin Iterator
    OBJITER         ObjEnd() { return m_objlist.end(); } ///< End Iterator

    /// Get objects within radius and the specific type, or every object if type is < 0
    const std::vector<CObj*> GetNearObj(const vec3_t& origin,
                                        const float radius,
                                        const int exclude,
                                        const int type) const;

    /// Returns objects within radius, where the obj type is in objtypes array
    const std::vector<CObj*> GetNearObjByTypeList(const vec3_t& origin,
                                                  const float radius,
                                                  const int exclude,
                                                  const std::vector<int>& objtypes) const;

    /// Serialize the world state to a byte stream.
    /// If there is an oldstate, only the difference is written. The snapshot
    /// contains the worldid of the oldstate, so the client can apply the
    /// difference to exactly this state (and not to its latest one).
    /// write: returns true if the world has changed compared to the oldstate.
    /// read:  returns true if the snapshot was applied. If it is outdated or
    ///        invalid, nothing is changed.
    virtual bool    Serialize(bool write, CStream* stream, const world_state_t* oldstate=NULL);

    /// The same for the server: what does this player need?
    /// current:  result of GetNetState(), it can be used for all players.
    /// oldstate: "known" of an older snapshot that has arrived, or NULL.
    /// known:    what the client knows after it has read this snapshot.
    void            WriteSnapshot(CStream* stream, const world_state_t& current, const world_state_t* oldstate,
                                  const snapshot_view_t* view, world_state_t* known);
    /// Like GetWorldState, but with the accuracy of the network
    world_state_t   GetNetState();

    /// True if the server is using a level that we can't load
    bool            GetLevelError() const { return m_levelerror; }

    bool            LoadLevel(const std::string path); ///< Load the level from a .lbsp file
    /// The level
    const virtual CBSPLevel* GetBSP() const { return &m_bsptree; }
    uint32_t        GetLeveltime() const { return state.leveltime; } ///< Leveltime in ms. Starts at 0 ms.
    uint32_t        GetWorldID() const { return state.worldid; } ///< WorldID get incremented by 1 for each Update() call

    /// Textures, models and sounds
    virtual CResourceManager* GetResourceManager() { return &m_resman; }

    /// Move object and perform collision detection with level geometry
    void            ObjMove(CObj* obj, const float dt) const;
    bool            StepUp(const vec3_t& start, const vec3_t& vel, const float radius, const float dt, vec3_t* result) const; ///< used by ObjMove
    /// Move the object up, if it is stuck in the floor (e.g. too large for the spawn point)
    void            FindFreePosition(CObj* obj) const;
    bool            TryUnstuck(CObj* obj) const; ///< find a position that is not in the world geometry

    /// TraceObj is a core engine function to check if an object can travel along
    /// a vector or if it hits the level geometry.
    /// The level geometry is stored as a KD tree, so this call scales pretty
    /// well even if there are many triangles in the scene.
    ///
    /// returns true if something is hit.
    bool            TraceObj(world_obj_trace_t* trace, const float maxdist);

    /// See CBSPLevel::RemoveSpawnPoints
    void            RemoveSpawnPoints(const std::vector<bool>& remove) { m_bsptree.RemoveSpawnPoints(remove); }

    /// Limits of ObjMove
    static float    StepHeight() { return 1.65f; } ///< an object walks up a step of this height without jumping
    static float    MaxVelocity(); ///< in m/s

    /// In m/s^2. The server decides (sv_gravity), the clients get it with every
    /// snapshot, because they move their player on their own.
    float           GetGravity() const { return m_gravity; }
    /// See GetGravity
    void            SetGravity(const float gravity);
    /// Gravity without the setting sv_gravity
    static float    DefaultGravity();
    /// Lowest value of the last two seconds: a player might still use the old one
    float           GetRecentGravity() const;

    /// Returns true if there is no level geometry between the two points
    bool            IsVisible(const vec3_t& from, const vec3_t& to) const;

    /// Snapshot with the exact values. See GetNetState for the network
    world_state_t   GetWorldState();

protected:
    CResourceManager m_resman;
    world_state_t   state;
    uint32_t        m_leveltimestart;
    float           m_gravity;
    float           m_oldgravity;
    uint32_t        m_gravitytime; ///< leveltime of the last change
    CBSPLevel       m_bsptree;

    OBJMAPTYPE      m_objlist;
    void            UpdatePendingObjs(); ///< Deletes objects and adds new objects (from m_addobj and m_removeobj list)
    void            DeleteAllObjs(); ///< Delete everything

    /// Client: read what WriteSnapshot has written. false: outdated or invalid
    bool            ReadSnapshot(CStream* stream);
    std::map<uint32_t, world_state_t> m_received; ///< Snapshots the server might use as oldstate
    bool            m_levelerror; ///< see GetLevelError

    std::list<CObj*> m_addobj; ///< Objects that will be added by UpdatePendingObjs
    std::list<int>  m_removeobj; ///< Objects that will be deleted by UpdatePendingObjs

private:
    // Rule of three
    CWorld(const CWorld&);
    CWorld& operator=(const CWorld&);
};

