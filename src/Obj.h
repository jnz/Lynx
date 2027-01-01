#pragma once

class CObj;
struct obj_state_t;
#include "math/vec3.h"
#include "math/matrix.h"
#include "math/quaternion.h"
#include "Stream.h"
#include <string>
#include "World.h"
#include "Model.h"
#include "Sound.h"
#include <memory>
#include "ParticleSystem.h"

#define OBJ_FLAGS_BODY          (1 << 0) ///< dead: visible, but nothing hits it
#define OBJ_FLAGS_NOGRAVITY     (1 << 1) ///< it does not fall
#define OBJ_FLAGS_GHOST         (1 << 2) ///< not part of the game, see below
#define OBJ_FLAGS_ITEM          (1 << 3) ///< visible, but shots go through it

#define OBJ_FLAGS_HEADLESS      (1 << 4) ///< a body without a head

#define OBJ_FLAGS_SINK          (1 << 5) ///< the body disappears in the floor

/// The animation of a death ends with a body that sinks into the floor (SINK in
/// tools/zombie/animate.py). It waits at this time in s for OBJ_FLAGS_SINK.
#define BODY_FALL_TIME          (1.3f)   ///< in s of the animation: it lies on the floor
#define BODY_FALL_SPEED         1.6f     ///< the animation is faster until then
#define BODY_REST_TIME          (5.2f)
#define BODY_FADE_TIME          0.75f    ///< in s, it is gone before it reaches the floor
#define BODY_SINK_TIME          1300     ///< ms, until nothing is visible any more

#define OBJFLAGTYPE             uint8_t ///< all OBJ_FLAGS_* have to fit in here

// Ghost objects:
// --------------
// For light weight objects with no graphical representation.
// Consequences of the GHOST flag:
//  - World::GetNearObj skips these objects
//  - World::ObjMove skips these objects
//  - World::TraceObj skips these objects
//  - The object is not rendered

/// The part of the object state that is interpolated by the client
struct obj_movement_t
{
    vec3_t       origin; ///< position
    vec3_t       vel; ///< velocity in m/s
    quaternion_t rot; ///< rotation

    /// Position between a and b (f=0..1). The client uses this to draw the
    /// objects, the server uses it to know what the client has seen.
    static void Interpolate(const obj_movement_t& a, const obj_movement_t& b, const float f,
                            vec3_t* origin, quaternion_t* rot);
};

/// Everything about an object that the clients have to know. This is what is sent over
/// the network.
///
/// If you change this in any way, update WriteState, ReadState and GetChanges!
/// The basic object state has no acceleration (f=ma) property. The Lynx physical model
/// is in general pretty simple. But forces should be handled on the server side anyway.
struct obj_state_t
{
    /// Only the part that is interpolated
    obj_movement_t GetMovement() const { return { origin, vel, rot }; }

    vec3_t          origin;         ///< Position
    vec3_t          vel;            ///< Direction/Velocity
    quaternion_t    rot;            ///< Rotation

    float           radius; ///< size of the sphere for the collision with the level
    std::string     resource; ///< path of the model or the sound, "" = nothing to see
    animation_t     animation; ///< current animation of the model
    OBJFLAGTYPE     flags; ///< OBJ_FLAGS_*
    std::string     particles;      ///< Particlesystem bound to this object. The
                                    ///< string looks something like this:
                                    ///< "blood|dx=0.1,dy=0.6,dz=23".
    uint8_t         weapon;         ///< weapon_type_t in the hand of a player or on the floor, 0 = none
    uint8_t         scale;          ///< size of the model in percent. The boxes and the radius already include it
};

/// An object in the world: players, monsters, projectiles, but also sounds and particle
/// systems. The server and the clients use this class, CGameObj adds the game logic of
/// the server.
///
/// Only the obj_state_t is sent to the clients. Model, sound and particles are created
/// from it when the state changes. The loc* functions are for values that exist only on
/// one side.
class CObj
{
public:
    /// The object gets a new unique ID. It has to be added with CWorld::AddObj
    CObj(CWorld* world);
    virtual ~CObj(void);

    /// Unique ID, the same for the server and the clients
    int         GetID() const { return m_id; }
    virtual int GetType() const { return 0; } ///< poor man's rtti

    /// Network: the movement is sent with a limited accuracy (origin: 1/128,
    /// velocity: 1/16, rotation: 1/2048). Quantize returns exactly what the
    /// client gets. Doing this twice does not change the result.
    static obj_movement_t Quantize(const obj_movement_t& movement);

    /// OBJ_STATE_* flags of everything that is different.
    /// exact: compare the movement with the full accuracy
    static uint32_t GetChanges(const obj_state_t& state, const obj_state_t& oldstate, const bool exact);

    /// Write the changes to a byte stream. Without an oldstate, everything is
    /// written. The client calculates where the object is after "dt" ms with
    /// the old velocity, and only the difference to this position is sent.
    static void WriteState(CStream* stream, const obj_state_t& state, const obj_state_t* oldstate,
                           const uint32_t dt, const uint32_t changes, const bool exact);

    /// Counterpart of WriteState: "objstate" has to be the oldstate that was
    /// used for writing. If there was none, set "full" to true.
    /// later: the object has moved, but the new position comes with one of the
    ///        next snapshots.
    /// Returns false if the data is invalid.
    static bool ReadState(CStream* stream, obj_state_t* objstate, const uint32_t dt, const bool full, bool* later);
    /// Instead of WriteState: the object has moved, but the client has to wait for the
    /// new position. See ReadState
    static void WriteLater(CStream* stream);
    static bool IsMovementOnly(const uint32_t changes); ///< result of GetChanges

    /// Copy of the complete state
    obj_state_t GetObjState() const { return state; }
    /// Position, velocity and rotation
    obj_movement_t GetMovement() const { return state.GetMovement(); }
    /// Replace the complete state and the ID, used by the client for the data of the
    /// server. Models, sounds and particles are only loaded if they have changed
    void        SetObjState(const obj_state_t* objstate, int id);
    /// Copy from other object.
    /// This will also update the resources, but the ID stays the same.
    void        CopyObjStateFrom(const CObj* source);
    /// Server: this client does not get the object, it has already shown the effect itself. 0 = everybody gets it
    void        SetHiddenFor(const int objid) { m_hiddenfor = objid; }
    int         GetHiddenFor() const { return m_hiddenfor; } ///< object ID of a player, see SetHiddenFor
    /// One of the living dead. Also works for the client, it only knows the state
    bool        IsMonster() const;
    float GetSunk() const; ///< a body that sinks into the floor: 0 = visible, 1 = gone

    /// Position: center of the sphere, not the feet
    const vec3_t&       GetOrigin() const { return state.origin; }
    /// Move the object without a collision test
    void                SetOrigin(const vec3_t& origin) { state.origin = origin; }
    /// The origin is the center of the body. The eyes are near the upper end,
    /// but still inside of the sphere, so they are never in a wall or a ceiling.
    vec3_t              GetEyePos() const { return state.origin + vec3_t(0.0f, 0.875f*state.radius, 0.0f); }
    /// Velocity in m/s
    const vec3_t&       GetVel() const { return state.vel; }
    /// Velocity in m/s, CWorld::ObjMove uses it
    void                SetVel(const vec3_t& velocity) { state.vel = velocity; }
    /// Rotation
    const quaternion_t& GetRot() const { return state.rot; }
    /// Rotation, this also updates GetRotMatrix
    void                SetRot(const quaternion_t& rotation);
    /// Axes of the object, NULL is allowed. It looks along -dir
    void                GetDir(vec3_t* dir, vec3_t* up, vec3_t* side) const;

    float               GetRadius() const; ///< Max. object sphere size
    /// Size of the collision sphere
    void                SetRadius(float radius);

    /// Hit box: a better approximation of the body than the sphere. Only used
    /// for shots (World::TraceObj) and not for movement. The box turns with
    /// the object, y = 0 are the feet and -z is the front.
    /// It is not sent to the clients. Without a box, the sphere is used.
    void                SetHitBox(const vec3_t& min, const vec3_t& max);
    void                SetHeadBox(const vec3_t& min, const vec3_t& max); ///< same coordinates as the hit box
    float               GetBodyRadius() const; ///< horizontal size of the body
    /// Does the ray hit this object? The object gets extended by "extend".
    /// dir has to be normalized. f is the distance to the hit point.
    bool                TraceRay(const vec3_t& start, const vec3_t& dir, const float extend,
                                 float* f, vec3_t* normal) const;
    /// Does the ray hit the head? Use this only for an object that is hit
    bool                TraceHead(const vec3_t& start, const vec3_t& dir) const;

    /// Path of the model or sound
    const std::string&  GetResource() const;
    /// Path of the model or sound, it gets loaded on a client
    void                SetResource(std::string resource);
    /// Current animation
    animation_t         GetAnimation() const;
    /// Start an animation. Nothing happens if it is already the current one
    void                SetAnimation(animation_t animation);
    /// Combination of OBJ_FLAGS_*
    OBJFLAGTYPE         GetFlags() const;
    /// Replace all flags
    void                SetFlags(OBJFLAGTYPE flags);
    /// Set these flags and keep the others
    void                AddFlags(OBJFLAGTYPE flags);
    /// Clear these flags and keep the others
    void                RemoveFlags(OBJFLAGTYPE flags);
    /// See obj_state_t::particles, "" = none
    void                SetParticleSystem(const std::string psystem);
    /// See obj_state_t::particles
    const std::string&  GetParticleSystemName() const;

    /// See obj_state_t::weapon
    void                SetWeaponType(const int type) { state.weapon = (uint8_t)type; }
    /// See obj_state_t::weapon
    int                 GetWeaponType() const { return state.weapon; }
    /// Size of the model, 1 = like it is in the file
    float               GetScale() const { return 0.01f*state.scale; }
    /// Size of the model, up to 2.55
    void                SetScale(const float scale) { state.scale = (uint8_t)(100.0f*scale + 0.5f); }
    /// World space to the coordinates of the boxes and back
    vec3_t              ToLocal(const vec3_t& pos) const;
    /// Counterpart of ToLocal
    vec3_t              ToWorld(const vec3_t& local) const;

    // Local Attributes
    // Has this object touched the ground? Set by World::ObjMove
    /// Does it stand on the floor? Set by CWorld::ObjMove
    bool                locGetIsOnGround() const { return m_locIsOnGround; }
    /// Set by CGameLogic::ClientMove
    typedef enum
    {
        LADDER_NONE,
        LADDER_CLIMB,   ///< holds the ladder, no gravity
        LADDER_JUMP     ///< has jumped off, but is still next to it
    } ladder_state_t;
    /// Is it on a ladder?
    ladder_state_t      locGetLadder() const { return m_locLadder; }
    /// See locGetLadder
    void                locSetLadder(ladder_state_t state) { m_locLadder = state; }
    /// Was the jump key down in the last frame? A new jump needs a new key press
    bool                locGetJumpKey() const { return m_locJumpKey; }
    /// See locGetJumpKey
    void                locSetJumpKey(bool down) { m_locJumpKey = down; }

    // Rotation
    // Direct access to the rotation matrix, used by the renderer
    const matrix_t*     GetRotMatrix() const { return &m; }

    // Model Data
    /// The model, NULL if there is none. Several objects share the same model
    CModel*             GetMesh() const { return m_mesh; }
    /// Animation state of this object
    model_state_t*      GetMeshState() { return m_mesh_state; }
    void                Animate(const float dt); ///< the speed of the steps depends on the movement

    // Sound Data
    /// Sound object: the sound, otherwise NULL
    const CSound*       GetSound() const { return m_sound; }
    /// Is the sound already playing?
    sound_state_t*      GetSoundState() { return &m_sound_state; }

    // Particle Systems
    /// NULL if there is none
    CParticleSystem*    GetParticleSystem() { return m_particlesys.get(); }

    /// Wallhit notification, called by World::ObjMove(...)
    virtual void        OnHitWall(const vec3_t& location, const vec3_t& normal) {}
    /// How much of the speed is left after the contact with a wall, 0 = slide along it
    virtual float       GetBounce() const { return 0.0f; }
    /// 1 = normal, less for light objects
    virtual float       GetGravityScale() const { return 1.0f; }

protected:
    obj_state_t         state; ///< Core data

    /// Make sure that m_mesh points to the right model
    /// (i.e. the one set in state.resource)
    /// This will also load sounds, if the object has a soundfile
    /// in the state.resource string.
    void                UpdateResources();

    // Animation extension
    CModel*             m_mesh;
    model_state_t*      m_mesh_state;
    vec3_t              m_animpos; ///< at the last call of Animate
    float               m_animspeed; ///< smooth horizontal speed, < 0: unknown

    // Sound
    CSound*             m_sound;
    sound_state_t       m_sound_state;

    /// Hit box, min == max: there is none
    int                 m_hiddenfor = 0;
    vec3_t              m_hitboxmin;
    vec3_t              m_hitboxmax;
    vec3_t              m_headboxmin; ///< the same for the head
    vec3_t              m_headboxmax; ///< see m_headboxmin
    /// f: distance to the box, < 0 if the start is inside
    bool                TraceBox(const vec3_t& start, const vec3_t& dir, const float extend,
                                 const vec3_t& boxmin, const vec3_t& boxmax,
                                 float* f, vec3_t* normal) const;

    // Rotation extension
    /// Calculate m, after a change of the rotation
    void                UpdateMatrix();
    matrix_t            m; ///< rotation matrix

    // Particle extension
    /// Create the particle system, after a change of its name
    void                UpdateParticles();
    std::unique_ptr<CParticleSystem> m_particlesys;

    // Local Attributes
    bool                m_locIsOnGround;
    ladder_state_t      m_locLadder;
    bool                m_locJumpKey; ///< still pressed since the last frame

    friend class CWorld;
    /// The world this object lives in
    CWorld*             GetWorld() { return m_world; }

private:
    // Don't touch these
    int                 m_id;
    CWorld*             m_world;

    static int          m_idpool; ///< unique id number for new objects

    // Rule of three
    CObj(const CObj&);
    CObj& operator=(const CObj&);
};

