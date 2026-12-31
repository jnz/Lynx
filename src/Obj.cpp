#include <float.h>
#include <math.h>
#include <algorithm>
#include <string>
#include <stdio.h>
#include "lynx.h"
#include "Obj.h"
#include <math.h>
#include <sstream> // Particle Tokenizer
#include <string.h>
#include "ModelMD5.h"
#include "ModelMD2.h"

#define TELEPORT_DISTANCE        (40.0f) // between two snapshots

// The frequent ones are first, so that the flags need only one byte
#define OBJ_STATE_ORIGIN         (1 <<  0)
#define OBJ_STATE_VEL            (1 <<  1)
#define OBJ_STATE_ROT            (1 <<  2)
#define OBJ_STATE_ANIMATION      (1 <<  3)
#define OBJ_STATE_LATER          (1 <<  4) // see WriteLater, without any other flag
#define OBJ_STATE_EXACT          (1 <<  5) // the movement has the full accuracy
#define OBJ_STATE_FLAGS          (1 <<  6)
#define OBJ_STATE_RADIUS         (1 <<  7)
#define OBJ_STATE_RESOURCE       (1 <<  8)
#define OBJ_STATE_PARTICLES      (1 <<  9)
#define OBJ_STATE_WEAPON         (1 << 10)
#define OBJ_STATE_SCALE          (1 << 11)

#define OBJ_STATE_MOVEMENT       (OBJ_STATE_ORIGIN|OBJ_STATE_VEL|OBJ_STATE_ROT)
#define OBJ_STATE_FULLUPDATE     (OBJ_STATE_MOVEMENT|OBJ_STATE_ANIMATION|OBJ_STATE_FLAGS|OBJ_STATE_RADIUS| \
                                  OBJ_STATE_RESOURCE|OBJ_STATE_PARTICLES|OBJ_STATE_WEAPON|OBJ_STATE_SCALE)

// Powers of two, so there is no rounding error
#define NET_ORIGIN_SCALE         128
#define NET_VEL_SCALE            16
#define NET_ROT_SCALE            2048
#define NET_MAX_VALUE            (1000000000)
#define NET_MAX_PREDICTION       500     // in ms

int CObj::m_idpool = 0;

CObj::CObj(CWorld* world)
{
    assert(world);
    m_id = ++m_idpool;
    state.radius = 2*lynxmath::SQRT_2;
    state.animation = ANIMATION_NONE;
    state.flags = 0;
    state.weapon = 0;
    state.scale = 100;
    m_mesh = NULL;
    m_mesh_state = NULL;
    m_animspeed = -1.0f;
    m_sound = NULL;
    m_world = world;
    UpdateMatrix();

    // Local attributes
    m_locIsOnGround = false;
    m_locLadder = LADDER_NONE;
    m_locJumpKey = false;
}

CObj::~CObj(void)
{
    SAFE_RELEASE(m_mesh_state);
}

void CObj::SetRot(const quaternion_t& rotation)
{
    bool bupdate = state.rot != rotation;
    if(bupdate)
    {
        state.rot = rotation;
        UpdateMatrix();
    }
}

void CObj::GetDir(vec3_t* dir, vec3_t* up, vec3_t* side) const
{
    state.rot.GetVec3(dir, up, side);
}

void CObj::UpdateMatrix()
{
    state.rot.ToMatrix(m);
}

float CObj::GetRadius() const
{
    return state.radius;
}

void CObj::SetRadius(float radius)
{
    state.radius = radius;
}

void CObj::SetHitBox(const vec3_t& min, const vec3_t& max)
{
    m_hitboxmin = min;
    m_hitboxmax = max;
}

void CObj::SetHeadBox(const vec3_t& min, const vec3_t& max)
{
    m_headboxmin = min;
    m_headboxmax = max;
}

vec3_t CObj::ToLocal(const vec3_t& pos) const
{
    return state.rot.Inverse().Vec3Multiply(pos - state.origin + vec3_t(0.0f, state.radius, 0.0f));
}

vec3_t CObj::ToWorld(const vec3_t& local) const
{
    return state.origin - vec3_t(0.0f, state.radius, 0.0f) + state.rot.Vec3Multiply(local);
}

float CObj::GetBodyRadius() const
{
    if(m_hitboxmin == m_hitboxmax)
        return state.radius;
    return 0.5f*std::max(m_hitboxmax.x - m_hitboxmin.x, m_hitboxmax.z - m_hitboxmin.z);
}

void obj_movement_t::Interpolate(const obj_movement_t& a, const obj_movement_t& b, const float f,
                                 vec3_t* origin, quaternion_t* rot)
{
    // Nothing is that fast, the server has moved it to another place
    if((a.origin - b.origin).AbsSquared() > TELEPORT_DISTANCE*TELEPORT_DISTANCE)
    {
        const obj_movement_t& m = f < 1.0f ? a : b;
        *origin = m.origin;
        *rot = m.rot;
        return;
    }
    if((a.origin - b.origin).AbsSquared() > 0.3f*0.3f) // short distance: linear, otherwise a hermite curve
    {
        vec3_t vel1 = a.vel, vel2 = b.vel;
        if(!vel1.IsNullEpsilon())
            vel1.Normalize();
        if(!vel2.IsNullEpsilon())
            vel2.Normalize();
        *origin = vec3_t::Hermite(a.origin, b.origin, vel1, vel2, f);
    }
    else
    {
        *origin = vec3_t::Lerp(a.origin, b.origin, f);
    }
    *rot = quaternion_t(a.rot, b.rot, f); // Quaternion Slerp
}

bool CObj::TraceRay(const vec3_t& start, const vec3_t& dir, const float extend,
                    float* f, vec3_t* normal) const
{
    if(m_hitboxmin == m_hitboxmax) // sphere
    {
        const vec3_t toobj = state.origin - start;
        const float radius = state.radius + extend;
        if(toobj.AbsSquared() < radius*radius)
        {
            // we are already inside of the sphere (point blank shot)
            *f = 0.0f;
            *normal = -dir;
            return toobj*dir > 0.0f; // false: looking away
        }
        if(!vec3_t::RaySphereIntersect(start, dir, state.origin, radius, f) || *f < 0.0f)
            return false;
        *normal = (start + *f*dir - state.origin).Normalized();
        return true;
    }

    float enter;
    if(!TraceBox(start, dir, extend, m_hitboxmin, m_hitboxmax, &enter, normal))
        return false;
    if(enter <= 0.0f) // we are inside of the body, impossible to miss
    {
        *f = 0.0f;
        *normal = -dir;
        return true;
    }
    *f = enter;
    return true;
}

bool CObj::TraceHead(const vec3_t& start, const vec3_t& dir) const
{
    float enter;
    vec3_t normal;
    return m_headboxmin != m_headboxmax &&
           TraceBox(start, dir, 0.0f, m_headboxmin, m_headboxmax, &enter, &normal);
}

bool CObj::TraceBox(const vec3_t& start, const vec3_t& dir, const float extend,
                    const vec3_t& boxmin, const vec3_t& boxmax,
                    float* f, vec3_t* normal) const
{
    // Move the ray to the coordinate system of the box
    const quaternion_t inv = state.rot.Inverse();
    const vec3_t s = ToLocal(start);
    const vec3_t d = inv.Vec3Multiply(dir);
    const float start3[3] = { s.x, s.y, s.z };
    const float dir3[3] = { d.x, d.y, d.z };
    const float min3[3] = { boxmin.x, boxmin.y, boxmin.z };
    const float max3[3] = { boxmax.x, boxmax.y, boxmax.z };

    float enter = -FLT_MAX, leave = FLT_MAX;
    int axis = 0;
    for(int i=0;i<3;i++)
    {
        const float a = min3[i] - extend - start3[i];
        const float b = max3[i] + extend - start3[i];
        if(fabsf(dir3[i]) < 1e-6f) // parallel
        {
            if(a > 0.0f || b < 0.0f)
                return false;
            continue;
        }
        const float f1 = std::min(a/dir3[i], b/dir3[i]);
        const float f2 = std::max(a/dir3[i], b/dir3[i]);
        if(f1 > enter)
        {
            enter = f1;
            axis = i;
        }
        leave = std::min(leave, f2);
    }
    if(enter > leave || leave < 0.0f)
        return false;

    const float sign = dir3[axis] > 0.0f ? -1.0f : 1.0f;
    *f = enter;
    *normal = state.rot.Vec3Multiply(vec3_t(axis == 0 ? sign : 0.0f,
                                            axis == 1 ? sign : 0.0f,
                                            axis == 2 ? sign : 0.0f));
    return true;
}

const std::string& CObj::GetResource() const
{
    return state.resource;
}

void CObj::SetResource(std::string resource)
{
    // longer than 256 characters? technically no problem,
    // but there is probably something wrong.
    assert(resource.size() < 256);
    if(resource.size() >= USHRT_MAX)
        return;

    if(state.resource != resource)
    {
        state.resource = resource;
        UpdateResources();
        if(m_mesh)
        {
            state.radius = m_mesh->GetSphere();
        }
    }
}

animation_t CObj::GetAnimation() const
{
    return state.animation;
}

void CObj::SetAnimation(animation_t animation)
{
    if(animation != state.animation)
    {
        state.animation = animation;
        UpdateResources();
    }
}

bool CObj::IsMonster() const
{
    return !(state.flags & (OBJ_FLAGS_GHOST|OBJ_FLAGS_BODY)) &&
           (state.resource.find("zombie/") != std::string::npos || state.resource.find("crawler/") != std::string::npos);
}

float CObj::GetSunk() const
{
    if((state.flags & (OBJ_FLAGS_BODY|OBJ_FLAGS_SINK)) != (OBJ_FLAGS_BODY|OBJ_FLAGS_SINK) || !m_mesh || !m_mesh_state ||
       (state.animation != ANIMATION_DEATH && state.animation != ANIMATION_DEATH_FRONT))
        return 0.0f;
    const float t = std::max(0.0f, std::min((m_mesh->GetTime(m_mesh_state) - BODY_REST_TIME)/BODY_FADE_TIME, 1.0f));
    return t*t*(3.0f - 2.0f*t);
}

void CObj::Animate(const float dt)
{
    if(!m_mesh || !m_mesh_state || dt <= 0.0f)
        return;

    if((state.flags & OBJ_FLAGS_BODY) &&
       (state.animation == ANIMATION_DEATH || state.animation == ANIMATION_DEATH_FRONT))
    {
        const float time = m_mesh->GetTime(m_mesh_state);
        if(!(state.flags & OBJ_FLAGS_SINK) && time >= BODY_REST_TIME)
            return; // it does not move any more
        if((state.flags & OBJ_FLAGS_SINK) && time < BODY_REST_TIME)
            m_mesh->Seek(m_mesh_state, BODY_REST_TIME);
    }

    vec3_t way = GetOrigin() - m_animpos;
    way.y = 0.0f;
    m_animpos = GetOrigin();
    const float movespeed = m_mesh->GetMoveSpeed(state.animation)*GetScale(); // longer legs, longer steps
    if(movespeed <= 0.0f)
    {
        m_animspeed = -1.0f;
        m_mesh->Animate(m_mesh_state, dt);
        return;
    }
    if(m_animspeed < 0.0f) // has just started
        m_animspeed = movespeed;
    // The network is not perfectly smooth. And a teleport is not a sprint.
    const float speed = std::min(way.Abs()/dt, 3.0f*movespeed);
    m_animspeed += (speed - m_animspeed)*std::min(8.0f*dt, 1.0f);
    m_mesh->Animate(m_mesh_state, dt*std::max(0.4f, std::min(m_animspeed/movespeed, 2.0f)));
}

OBJFLAGTYPE CObj::GetFlags() const
{
    return state.flags;
}

void CObj::SetFlags(OBJFLAGTYPE flags)
{
    state.flags = flags;
}

void CObj::AddFlags(OBJFLAGTYPE flags)
{
    state.flags |= flags;
}

void CObj::RemoveFlags(OBJFLAGTYPE flags)
{
    state.flags = state.flags & ~flags;
}

void CObj::UpdateParticles()
{
    if(!GetWorld()->IsClient())
        return;

    if(state.particles.size() < 1)
    {
        m_particlesys = std::unique_ptr<CParticleSystem>();
        return;
    }

    std::istringstream iss(state.particles);
    std::string psystem, pconfig;
    if(getline(iss, psystem, '|'))
    {
        getline(iss, pconfig, '|'); // not every system has properties
        PROPERTYMAP properties;
        CParticleSystem::SetPropertyMap(pconfig, properties);
        m_particlesys = std::unique_ptr<CParticleSystem>(
                                        CParticleSystem::CreateSystem(
                                        psystem,
                                        properties,
                                        GetWorld()->GetResourceManager(),
                                        GetOrigin()
                                        ));
    }
    else
    {
        assert(0);
    }
}

void CObj::SetParticleSystem(const std::string psystem)
{
    state.particles = psystem;
    UpdateParticles();
}

const std::string& CObj::GetParticleSystemName() const
{
    return state.particles;
}

// DELTA COMPRESSION CODE ----------------------------------------

// The movement as integers. The server and the client have to get the same
// numbers from the same state, so all calculations are done with them.
struct net_movement_t
{
    int32_t origin[3];
    int32_t vel[3];
    int32_t rot[4];

    net_movement_t() : origin(), vel(), rot() {}
    net_movement_t(const obj_movement_t& m)
    {
        const float o[3] = { m.origin.x, m.origin.y, m.origin.z };
        const float v[3] = { m.vel.x, m.vel.y, m.vel.z };
        const float r[4] = { m.rot.x, m.rot.y, m.rot.z, m.rot.w };
        for(int i=0;i<3;i++)
            origin[i] = ToInt(o[i], NET_ORIGIN_SCALE);
        for(int i=0;i<3;i++)
            vel[i] = ToInt(v[i], NET_VEL_SCALE);
        for(int i=0;i<4;i++)
            rot[i] = ToInt(r[i], NET_ROT_SCALE);
    }

    vec3_t GetOrigin() const { return ToVec3(origin, NET_ORIGIN_SCALE); }
    vec3_t GetVel() const { return ToVec3(vel, NET_VEL_SCALE); }
    quaternion_t GetRot() const
    {
        const float f = 1.0f/NET_ROT_SCALE;
        return quaternion_t(rot[0]*f, rot[1]*f, rot[2]*f, rot[3]*f);
    }

    // Where is the object after dt ms?
    void Predict(const uint32_t dt)
    {
        const int64_t time = std::min(dt, (uint32_t)NET_MAX_PREDICTION);
        for(int i=0;i<3;i++)
            origin[i] = Limit(origin[i] + vel[i]*time*(NET_ORIGIN_SCALE/NET_VEL_SCALE)/1000);
    }

    static int32_t Limit(const int64_t value)
    {
        return (int32_t)std::max((int64_t)-NET_MAX_VALUE, std::min(value, (int64_t)NET_MAX_VALUE));
    }

private:
    static int32_t ToInt(const float value, const int scale)
    {
        const float scaled = value*scale;
        if(!(fabsf(scaled) <= (float)NET_MAX_VALUE)) // or NaN
            return 0;
        return (int32_t)lrintf(scaled);
    }
    static vec3_t ToVec3(const int32_t* v, const int scale)
    {
        const float f = 1.0f/scale;
        return vec3_t(v[0]*f, v[1]*f, v[2]*f);
    }
};

static void WriteDiff(CStream* stream, const int32_t* values, const int32_t* old, const int count)
{
    for(int i=0;i<count;i++)
        stream->WriteVarInt(values[i] - old[i]); // no overflow, see NET_MAX_VALUE
}

static void ReadDiff(CStream* stream, int32_t* values, const int count)
{
    for(int i=0;i<count;i++)
    {
        int32_t diff;
        stream->ReadVarInt(&diff);
        values[i] = net_movement_t::Limit((int64_t)values[i] + diff);
    }
}

static bool IsEqual(const int32_t* a, const int32_t* b, const int count)
{
    return std::equal(a, a + count, b);
}

obj_movement_t CObj::Quantize(const obj_movement_t& movement)
{
    const net_movement_t net(movement);
    return { net.GetOrigin(), net.GetVel(), net.GetRot() };
}

uint32_t CObj::GetChanges(const obj_state_t& state, const obj_state_t& oldstate, const bool exact)
{
    uint32_t changes = 0;
    if(exact)
    {
        // The operators of vec3_t and quaternion_t have a tolerance
        const obj_movement_t a = state.GetMovement(), b = oldstate.GetMovement();
        if(a.origin.x != b.origin.x || a.origin.y != b.origin.y || a.origin.z != b.origin.z ||
           a.vel.x != b.vel.x || a.vel.y != b.vel.y || a.vel.z != b.vel.z ||
           a.rot.x != b.rot.x || a.rot.y != b.rot.y || a.rot.z != b.rot.z || a.rot.w != b.rot.w)
            changes |= OBJ_STATE_MOVEMENT;
    }
    else
    {
        const net_movement_t net(state.GetMovement()), old(oldstate.GetMovement());
        if(!IsEqual(net.origin, old.origin, 3))
            changes |= OBJ_STATE_ORIGIN;
        if(!IsEqual(net.vel, old.vel, 3))
            changes |= OBJ_STATE_VEL;
        if(!IsEqual(net.rot, old.rot, 4))
            changes |= OBJ_STATE_ROT;
    }
    if(state.animation != oldstate.animation)
        changes |= OBJ_STATE_ANIMATION;
    if(state.flags != oldstate.flags)
        changes |= OBJ_STATE_FLAGS;
    if(state.radius != oldstate.radius)
        changes |= OBJ_STATE_RADIUS;
    if(state.resource != oldstate.resource)
        changes |= OBJ_STATE_RESOURCE;
    if(state.particles != oldstate.particles)
        changes |= OBJ_STATE_PARTICLES;
    if(state.weapon != oldstate.weapon)
        changes |= OBJ_STATE_WEAPON;
    if(state.scale != oldstate.scale)
        changes |= OBJ_STATE_SCALE;
    return changes;
}

bool CObj::IsMovementOnly(const uint32_t changes)
{
    return changes != 0 && (changes & ~OBJ_STATE_MOVEMENT) == 0;
}

void CObj::WriteState(CStream* stream, const obj_state_t& state, const obj_state_t* oldstate,
                      const uint32_t dt, const uint32_t changes, const bool exact)
{
    assert(stream);
    const uint32_t flags = oldstate ? changes : OBJ_STATE_FULLUPDATE;
    stream->WriteVarUInt(exact ? flags|OBJ_STATE_EXACT : flags);

    if(exact)
    {
        if(flags & OBJ_STATE_ORIGIN)
            stream->WriteVec3(state.origin);
        if(flags & OBJ_STATE_VEL)
            stream->WriteVec3(state.vel);
        if(flags & OBJ_STATE_ROT)
            stream->WriteQuat(state.rot);
    }
    else
    {
        const net_movement_t net(state.GetMovement());
        net_movement_t old;
        if(oldstate)
            old = net_movement_t(oldstate->GetMovement());
        old.Predict(dt);
        if(flags & OBJ_STATE_ORIGIN)
            WriteDiff(stream, net.origin, old.origin, 3);
        if(flags & OBJ_STATE_VEL)
            WriteDiff(stream, net.vel, old.vel, 3);
        if(flags & OBJ_STATE_ROT)
            WriteDiff(stream, net.rot, old.rot, 4);
    }
    if(flags & OBJ_STATE_ANIMATION)
        stream->WriteVarUInt((uint32_t)(uint16_t)state.animation);
    if(flags & OBJ_STATE_FLAGS)
        stream->WriteBytes(&state.flags, sizeof(state.flags));
    if(flags & OBJ_STATE_RADIUS)
        stream->WriteFloat(state.radius);
    if(flags & OBJ_STATE_RESOURCE)
        stream->WriteString(state.resource);
    if(flags & OBJ_STATE_PARTICLES)
        stream->WriteString(state.particles);
    if(flags & OBJ_STATE_WEAPON)
        stream->WriteBYTE(state.weapon);
    if(flags & OBJ_STATE_SCALE)
        stream->WriteBYTE(state.scale);
}

void CObj::WriteLater(CStream* stream)
{
    stream->WriteVarUInt(OBJ_STATE_LATER);
}

bool CObj::ReadState(CStream* stream, obj_state_t* objstate, const uint32_t dt, const bool full, bool* later)
{
    assert(stream && objstate && later);
    uint32_t flags;
    stream->ReadVarUInt(&flags);
    *later = flags == OBJ_STATE_LATER;
    if(*later)
        return !full && !stream->GetReadOverflow();
    const bool exact = (flags & OBJ_STATE_EXACT) != 0;
    flags &= ~OBJ_STATE_EXACT;
    if((flags & ~OBJ_STATE_FULLUPDATE) != 0 || (full && flags != OBJ_STATE_FULLUPDATE))
        return false;

    if(exact)
    {
        if(flags & OBJ_STATE_ORIGIN)
            stream->ReadVec3(&objstate->origin);
        if(flags & OBJ_STATE_VEL)
            stream->ReadVec3(&objstate->vel);
        if(flags & OBJ_STATE_ROT)
            stream->ReadQuat(&objstate->rot);
    }
    else
    {
        net_movement_t net;
        if(!full)
            net = net_movement_t(objstate->GetMovement());
        net.Predict(dt);
        if(flags & OBJ_STATE_ORIGIN)
        {
            ReadDiff(stream, net.origin, 3);
            objstate->origin = net.GetOrigin();
        }
        if(flags & OBJ_STATE_VEL)
        {
            ReadDiff(stream, net.vel, 3);
            objstate->vel = net.GetVel();
        }
        if(flags & OBJ_STATE_ROT)
        {
            ReadDiff(stream, net.rot, 4);
            objstate->rot = net.GetRot();
        }
    }
    if(flags & OBJ_STATE_ANIMATION)
    {
        uint32_t animation;
        stream->ReadVarUInt(&animation);
        objstate->animation = animation < ANIMATION_COUNT ? (animation_t)animation : (animation_t)ANIMATION_NONE;
    }
    if(flags & OBJ_STATE_FLAGS)
        stream->ReadBytes(&objstate->flags, sizeof(objstate->flags));
    if(flags & OBJ_STATE_RADIUS)
        stream->ReadFloat(&objstate->radius);
    if(flags & OBJ_STATE_RESOURCE)
        stream->ReadString(&objstate->resource);
    if(flags & OBJ_STATE_PARTICLES)
        stream->ReadString(&objstate->particles);
    if(flags & OBJ_STATE_WEAPON)
        stream->ReadBYTE(&objstate->weapon);
    if(flags & OBJ_STATE_SCALE)
        stream->ReadBYTE(&objstate->scale);

    return !stream->GetReadOverflow();
}

void CObj::SetObjState(const obj_state_t* objstate, int id)
{
    const bool newobj = m_id != id;
    m_id = id;
    bool resourcechange = objstate->resource != state.resource ||
                          objstate->animation != state.animation;
    bool rotationchange = objstate->rot != state.rot;
    bool particlechange = objstate->particles != state.particles;
    if((state.flags & OBJ_FLAGS_BODY) && !(objstate->flags & OBJ_FLAGS_BODY))
    {
        m_mesh = NULL; // alive again: without the old wounds
        resourcechange = true;
    }

    state = *objstate;
    if(resourcechange)
        UpdateResources();
    if(rotationchange)
        UpdateMatrix();
    if(particlechange)
        UpdateParticles();
    // We have just joined the game: it is dead for a long time
    if(newobj && (state.flags & OBJ_FLAGS_BODY) && m_mesh && m_mesh_state)
        m_mesh->Seek(m_mesh_state, BODY_REST_TIME);
}

void CObj::CopyObjStateFrom(const CObj* source)
{
    SetObjState(&source->state, m_id);
}

void CObj::UpdateResources()
{
    // The state of the mesh is only a new one for another model. It also knows the wounds and
    // the burnt skin, they have to stay if there is just another animation
    const CModel* oldmesh = m_mesh;
    m_mesh = NULL;
    m_sound = NULL;

    if(state.resource == "")
        return;

    if(state.resource.find(".md5") != std::string::npos)
    {
        CModelMD5* mesh = (CModelMD5*)m_world->GetResourceManager()->GetModel(state.resource);
        if(mesh && (mesh != oldmesh || !m_mesh_state)) // the server has no models
        {
            if(m_mesh_state)
                delete m_mesh_state;
            m_mesh_state = new md5_state_t();
            ((md5_state_t*)m_mesh_state)->blendtime = 0.12f; // smooth change from running to falling
            ((md5_state_t*)m_mesh_state)->blendrelative = true;
        }
        m_mesh = mesh;
        if(m_mesh)
            m_mesh->SetAnimation(m_mesh_state, state.animation);
    }
    else if(state.resource.find(".md2") != std::string::npos)
    {
        CModelMD2* mesh = (CModelMD2*)m_world->GetResourceManager()->GetModel(state.resource);
        if(mesh && (mesh != oldmesh || !m_mesh_state)) // the server has no models
        {
            if(m_mesh_state)
                delete m_mesh_state;
            m_mesh_state = new md2_state_t();
        }
        m_mesh = mesh;
        if(m_mesh)
            m_mesh->SetAnimation(m_mesh_state, state.animation);
    }
    else if(state.resource.find(".ogg") != std::string::npos)
    {
        m_sound = m_world->GetResourceManager()->GetSound(state.resource);
        if(m_sound_state.soundpath != state.resource)
        {
            m_sound_state.init();
            m_sound_state.soundpath = state.resource;
        }
    }
    else
    {
        fprintf(stderr, "Unknown resource: %s\n", state.resource.c_str());
    }
}

