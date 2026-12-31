#include <algorithm>
#include <math.h>
#include "GameObjThrown.h"
#include "GameObjPlayer.h"
#include "GameObjZombie.h"
#include "ParticleSystemFire.h"
#include "ParticleSystemFlare.h"
#include "Rain.h"

#define GRENADE_TIME        2600    // ms until it explodes
#define GRENADE_EXPLOSION   10.0f
#define BOUNCE_SOUND_SPEED  4.0f
#define THROW_SPIN          11.0f   // rad/s
#define FIRE_INTERVAL       250     // ms
#define FIRE_PLAYER_DAMAGE  5       // per interval
#define FIRE_FLAME_RADIUS   1.4f    // of one flame in [m]
#define FIRE_FADE_TIME      600     // ms

const float CGameObjGrenade::THROW_GRAVITY = 0.5f;

static void Spin(CGameObj* obj, const float dt)
{
    obj->SetRot(obj->GetRot()*quaternion_t(vec3_t::xAxis, -THROW_SPIN*dt));
}

// Grenade --------------------------------------------------------------------

CGameObjGrenade::CGameObjGrenade(CWorld* world) : CGameObjProjectile(world)
{
    SetResource(CLynx::GetBaseDirModel() + "grenade/grenade.md5mesh");
    SetAnimation(ANIMATION_NONE);
    SetParticleSystem("glow"); // everybody has to see where it is
    m_explodetime = GetWorld()->GetLeveltime() + GRENADE_TIME;
}

void CGameObjGrenade::OnHitWall(const vec3_t& location, const vec3_t& normal)
{
    if(GetVel()*normal < BOUNCE_SOUND_SPEED) // it is only rolling
        return;
    CreateSoundObj(location, CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("bounce%i.ogg", 2), 200);
}

void CGameObjGrenade::OnHitObj(const vec3_t& location, CGameObj* obj)
{
    Explode(location, vec3_t::origin, GRENADE_EXPLOSION);
}

void CGameObjGrenade::Fly(const float dt)
{
    if(GetWorld()->GetLeveltime() >= m_explodetime)
    {
        Explode(GetOrigin() + vec3_t(0.0f, 0.3f, 0.0f), vec3_t::origin, GRENADE_EXPLOSION);
        return;
    }
    if(!locGetIsOnGround())
        Spin(this, dt);
    else
    {
        SetVel(GetVel()*std::max(0.0f, 1.0f - 2.5f*dt));
        vec3_t dir; // it is lying on the floor
        GetRot().GetVec3(&dir, NULL, NULL);
        SetRot(quaternion_t(vec3_t::yAxis, atan2f(dir.x, dir.z)));
    }
}

// Molotov cocktail -----------------------------------------------------------

CGameObjMolotov::CGameObjMolotov(CWorld* world) : CGameObjProjectile(world)
{
    SetResource(CLynx::GetBaseDirModel() + "molotov/molotov.md5mesh");
    SetAnimation(ANIMATION_NONE);
    SetParticleSystem("fire|" + CParticleSystemFire::GetConfigString(0.2f, 0.4f)); // the rag
}

void CGameObjMolotov::OnHitWall(const vec3_t& location, const vec3_t& normal)
{
    Break(location + normal*0.1f);
}

void CGameObjMolotov::OnHitObj(const vec3_t& location, CGameObj* obj)
{
    Break(location);
}

void CGameObjMolotov::Fly(const float dt)
{
    Spin(this, dt);
}

void CGameObjMolotov::Break(const vec3_t& location)
{
    CreateSoundObj(location, CLynx::GetBaseDirSound() + "molotov.ogg", 300);
    GetWorld()->AddObj(new CGameObjFire(GetWorld(), location, GetOwner()));
    FadeOut();
}

// Flare ----------------------------------------------------------------------

CGameObjFlare::CGameObjFlare(CWorld* world) : CGameObjProjectile(world)
{
    SetResource(CLynx::GetBaseDirModel() + "flare/flare.md5mesh");
    SetAnimation(ANIMATION_NONE);
    SetParticleSystem("flare|" + CParticleSystemFlare::GetConfigString(0.001f*GetBurnTime()));
    m_burnend = GetWorld()->GetLeveltime() + GetBurnTime();
    m_landed = false;
}

bool CGameObjFlare::IsBurning()
{
    return !(GetFlags() & OBJ_FLAGS_GHOST) && (int32_t)(m_burnend - GetWorld()->GetLeveltime()) > 0;
}

void CGameObjFlare::OnHitWall(const vec3_t& location, const vec3_t& normal)
{
    if(!m_landed)
        CreateSoundObj(location, CLynx::GetBaseDirSound() + "flare.ogg", 300);
    m_landed = true;
    if(GetVel()*normal >= BOUNCE_SOUND_SPEED)
        CreateSoundObj(location, CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("bounce%i.ogg", 2), 200);
}

void CGameObjFlare::OnHitObj(const vec3_t& location, CGameObj* obj)
{
    SetVel(vec3_t(0.0f, std::min(GetVel().y, 0.0f), 0.0f)); // it falls down there
}

void CGameObjFlare::Fly(const float dt)
{
    if(!IsBurning())
    {
        FadeOut();
        return;
    }
    if(!locGetIsOnGround())
        Spin(this, dt);
    else
    {
        SetVel(GetVel()*std::max(0.0f, 1.0f - 4.0f*dt));
        vec3_t dir;
        GetRot().GetVec3(&dir, NULL, NULL);
        SetRot(quaternion_t(vec3_t::yAxis, atan2f(dir.x, dir.z)));
    }
}

// Fire -----------------------------------------------------------------------

class CThinkFuncFire : public CThinkFunc
{
public:
    CThinkFuncFire(uint32_t time, uint32_t end, CWorld* world, CObj* obj) :
      CThinkFunc(time, world, obj), m_end(end) {}
    virtual bool DoThink(uint32_t leveltime)
    {
        if(leveltime >= m_end) // nothing burns any more, but there is still some smoke
            return true;
        ((CGameObjFire*)GetObj())->Burn();
        SetThinktime(leveltime + FIRE_INTERVAL);
        return false;
    }
private:
    const uint32_t m_end;
};

CGameObjFire::CGameObjFire(CWorld* world, const vec3_t& location, const int owner) : CGameObj(world)
{
    m_owner = owner;
    SetRadius(0.0f);
    AddFlags(OBJ_FLAGS_NOGRAVITY);

    // The fuel runs down the wall and spreads over the floor, but not through
    // walls or over an abyss
    const CBSPLevel* bsp = GetWorld()->GetBSP();
    const auto drop = [bsp](const vec3_t& start, const float depth, vec3_t* floor)
    {
        bsp_sphere_trace_t trace;
        trace.start = start;
        trace.dir = vec3_t(0.0f, -depth, 0.0f);
        trace.radius = 0.2f;
        bsp->TraceSphere(&trace);
        *floor = start + trace.dir*std::min(trace.f, 1.0f) - vec3_t(0.0f, trace.radius, 0.0f);
        return trace.f < 1.0f && trace.p.m_n.y > 0.5f;
    };
    vec3_t center;
    drop(location, 15.0f, &center);
    m_flames.push_back(center);
    static const struct { int count; float radius; } rings[] = { { 5, 2.1f }, { 8, 4.0f } };
    for(const auto& ring : rings)
        for(int i=0;i<ring.count;i++)
        {
            const float angle = 2.0f*lynxmath::PI*(i + 0.5f*CLynx::randfabs())/ring.count;
            bsp_sphere_trace_t trace;
            trace.start = center + vec3_t(0.0f, 1.0f, 0.0f);
            trace.dir = vec3_t(cosf(angle), 0.0f, sinf(angle))*(ring.radius*(0.85f + 0.25f*CLynx::randfabs()));
            trace.radius = 0.2f;
            bsp->TraceSphere(&trace);
            vec3_t pos;
            if(trace.f > 0.4f && drop(trace.start + trace.dir*std::min(trace.f, 1.0f), 3.0f, &pos))
                m_flames.push_back(pos);
        }

    SetOrigin(center);
    const float rain = CRain::GetWeather(bsp).rain;
    const uint32_t burntime = GetBurnTime(rain > 0.0f && CRain::IsOpenSky(bsp, center + vec3_t(0.0f, 1.0f, 0.0f)) ? rain : 0.0f);
    SetParticleSystem("fire|" + CParticleSystemFire::GetConfigString(center, m_flames, 0.001f*burntime));
    CreateSoundObj(center, CLynx::GetBaseDirSound() + "fire.ogg", 300);
    const uint32_t now = GetWorld()->GetLeveltime();
    m_think.AddFunc(new CThinkFuncFire(now, now + burntime, GetWorld(), this));
    m_think.AddFunc(new CThinkFuncRemoveMe(now + burntime + FIRE_FADE_TIME, GetWorld(), this));
}

bool CGameObjFire::IsInside(const CObj* obj) const
{
    const vec3_t feet = obj->GetOrigin() - vec3_t(0.0f, obj->GetRadius(), 0.0f);
    return std::any_of(m_flames.begin(), m_flames.end(), [&feet](const vec3_t& flame)
    {
        const vec3_t diff = feet - flame;
        const float radius = FIRE_FLAME_RADIUS + 0.6f; // the body is not a point
        return diff.x*diff.x + diff.z*diff.z < radius*radius && diff.y > -2.0f && diff.y < 2.0f;
    });
}

void CGameObjFire::Burn()
{
    std::vector<int> objtypes;
    objtypes.push_back(GAME_OBJ_TYPE_PLAYER);
    objtypes.push_back(GAME_OBJ_TYPE_ZOMBIE);
    for(CObj* obj : GetWorld()->GetNearObjByTypeList(GetOrigin(), 10.0f, GetID(), objtypes))
    {
        if(((CGameObj*)obj)->GetHealth() <= 0 || !IsInside(obj))
            continue;
        if(obj->GetType() == GAME_OBJ_TYPE_ZOMBIE)
        {
            ((CGameObjZombie*)obj)->Ignite(m_owner);
            continue;
        }
        bool killed = false;
        ((CGameObj*)obj)->DealDamage(FIRE_PLAYER_DAMAGE, obj->GetOrigin(), vec3_t(0.0f, 1.0f, 0.0f), this, killed);
    }
}
