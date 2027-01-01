#pragma once

#include "lynx.h"
#include "math/vec3.h"
#include <string>
#include <map>
#include <vector>
#include "ResourceManager.h"
#include "Shader.h"
#include "BSPLevel.h"

/**
 * @class CParticleSystem
 * Base class for all effects made of particles: smoke, blood, fire, dust ...
 *
 * The basic principle is, that the server creates a particlesystem
 * by simply defining a string and set this string to the
 * object.state.particle property. (see CGameObj::SpawnParticle* functions)
 *
 * The network system takes care of distributing this property to all
 * clients. If a client sees, that the object.state.particle string
 * has changed, it will create a particle system object
 * by calling CreateSystem and SetPropertyMap.
 * The renderer will take this particlesystem and render it each frame on
* the client.
 */

/// A particle_layer_t is the look that many particles have in common.
struct particle_layer_t
{
    int  texture; ///< OpenGL texture
    bool additive; ///< fire and light: added to the background. Otherwise e.g. smoke
    float softdistance; ///< in [m], fade out close to walls. Small for small particles
    /// Relative to the distance: small particles don't disappear, and close ones
    /// don't cover the screen. 0 = no limit
    float minsize, maxsize;
};

/// A stain on the wall, see Decals.h
struct decal_t
{
    enum { BULLETHOLE, SCORCH, BLOOD } type;
    vec3_t pos;
    vec3_t normal; ///< of the wall. BLOOD: direction in which it is flying
    float  size;   ///< in [m]
    /// SCORCH: a fire on the floor instead of an explosion
    float  time = 0.0f;         ///< how long it burns in [s]
    std::vector<vec3_t> places; ///< of the flames, relative to pos
};

/// Burning fuel on the floor, see Puddles.h
struct fuel_t
{
    int    objid; ///< ID of the object that burns
    vec3_t pos;
    float  amount; ///< 0..1, grows at first and is burnt at the end
};

/// Hot air that distorts everything behind it, see Haze.h
struct haze_t
{
    vec3_t pos;            ///< center
    float  radius, height; ///< half size in [m]
    float  strength;       ///< in [m]
    float  front = 0.0f;   ///< > 0: shock wave, 1 = it has reached the radius
};

/// Pieces of a body, see Gibs.h
struct gibs_t
{
    vec3_t dir; ///< direction in which they fly
    int    count; ///< number of pieces
    float  speed = 0.0f; ///< of the whole body
    bool   bits = false; ///< only tiny bits that were torn out by a bullet, see CGibs::AddBits
};

/// Bullets have hit a body, see CModelMD5::AddWound
struct wounds_t
{
    int    objid; ///< the body
    vec3_t dir; ///< of the bullets
    int    count; ///< number of bullets
    bool   headless; ///< they have taken the head
    float  blood; ///< size of the splatter, see CParticleSystemBlood::GetConfigString
};

/// Everything between start and end is interpolated during the lifetime.
struct particle_t
{
    particle_t()
    {
        layer = 0;
        startsize = endsize = 1.0f;
        startcolor = endcolor = vec3_t(1.0f, 1.0f, 1.0f);
        alpha = 1.0f;
        fadein = 0.1f;
        lifetime = totallifetime = 1.0f;
        gravity = 0.0f;
        drag = 0.0f;
        rotation = rotationspeed = 0.0f;
        streak = 0.0f;
        bounce = 0.0f;
        floor = 0.0f;
    }

    int     layer;          ///< index of particle_layer_t
    vec3_t  origin; ///< position in the world
    vec3_t  vel; ///< velocity in m/s
    float   startsize, endsize;
    vec3_t  startcolor, endcolor; ///< can be brighter than 1.0
    float   alpha;          ///< max. alpha value
    float   fadein;         ///< part of the lifetime (0..1) until alpha is reached
    float   lifetime;       ///< time left in [s]
    float   totallifetime; ///< at the beginning, in [s]
    float   gravity;        ///< negative: moving up (hot smoke)
    float   drag;           ///< how fast it is slowed down by the air
    float   rotation;       ///< in [rad]
    float   rotationspeed; ///< in [rad/s]
    float   streak;         ///< > 0: stretched along the velocity (sparks), in [s]
    float   bounce;         ///< > 0: part of the speed that is left after hitting the floor
    float   floor;          ///< height of it
};

/// Settings of a particle system, see CParticleSystem::SetPropertyMap
typedef std::map<std::string, float> PROPERTYMAP;

class CParticleSystem
{
public:
    virtual ~CParticleSystem(void);

    /// Particles are drawn in the order of the layers
    virtual void Render(const vec3_t& side, const vec3_t& up, const vec3_t& campos);
    /// emit: is the system allowed to create new particles?
    virtual void Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit);

    /// Muzzle flash: the id of the shooter, or 0. Only the client knows where the
    /// weapon really is, so it can move the flash to the end of the barrel.
    virtual int  GetShooter() const { return 0; }
    /// See GetShooter
    virtual void MoveTo(const vec3_t& pos) {}
    /// Direction of the shot, only true for the first call
    virtual bool TakeShot(vec3_t* dir) { return false; }
    virtual bool IsHiddenForShooter() const { return true; } ///< the shooter has got an own flash

    /// Does this particle system emit light? Returns false if not.
    virtual bool GetLight(const vec3_t& ownerpos, dynlight_t* light) const { return false; }

    /// Is there a puddle of fuel on the floor? Without objid
    virtual bool GetFuel(const vec3_t& ownerpos, fuel_t* fuel) const { return false; }

    /// Where is the air hot? Adds to the list
    virtual void GetHaze(const vec3_t& ownerpos, std::vector<haze_t>& hazes) const {}

    /// A bullet has hit something at ownerpos. Called before the first Update
    /// floor: height of the floor below
    virtual void HitSurface(const vec3_t& ownerpos, const surface_t surface, const float floor) {}

    /// Does this particle system leave a mark on the wall? This is only true for
    /// the first call, so there is only one mark.
    bool TakeDecal(const vec3_t& ownerpos, decal_t* decal);
    bool TakeGibs(gibs_t* gibs); ///< also only once
    /// Holes in the body that was hit. Also only once
    bool TakeWounds(wounds_t* wounds);

    void Clear() { m_particles.clear(); } ///< no particles anymore
    /// Number of living particles
    int  GetParticleCount() const { return (int)m_particles.size(); }

    /// Create a particle system, the caller has to delete it. NULL: unknown name
    /// @param systemname  e.g. "blood"
    /// @param properties  see SetPropertyMap
    /// @param resman      loads the textures
    /// @param ownerpos    position of the object
    static CParticleSystem* CreateSystem(const std::string systemname,
                                         const PROPERTYMAP& properties,
                                         CResourceManager* resman,
                                         const vec3_t& ownerpos);
    static void SetPropertyMap(const std::string& config, PROPERTYMAP& properties); ///< creates a PROPERTYMAP (to be used by CreateSystem) from a config string. config string example: "dx=0.1,dy=0.3,dz=0.5";

protected:
    CParticleSystem(void);

    int  AddLayer(CResourceManager* resman, const std::string& texture, const bool additive,
                  const float softdistance = 0.8f); ///< returns the index
    /// See particle_layer_t::minsize
    void SetSizeLimit(const int layer, const float minsize, const float maxsize);
    /// Add a copy of p. lifetime in s
    void AddParticle(const particle_t& p, const float lifetime);

    /// Random number between min and max
    static float  Random(const float min, const float max);
    static vec3_t RandomDir(); ///< unit length

    /// Read a setting. false: it is not there and *f is the default value
    bool GetProperty(const PROPERTYMAP& properties, std::string key,
                     float* f, const float default_value);

    /// For TakeDecal, can be overridden
    virtual bool GetDecal(decal_t* decal) const { return false; }
    /// For TakeGibs, can be overridden
    virtual bool GetGibs(gibs_t* gibs) const { return false; }

    /// For TakeWounds, can be overridden
    virtual bool GetWounds(wounds_t* wounds) const { return false; }

    std::vector<particle_t> m_particles; ///< living particles
    std::vector<particle_layer_t> m_layers; ///< see AddLayer
    float m_age; ///< in [s]
    bool  m_decaltaken;
    bool  m_gibstaken;
    bool  m_woundstaken;
};

