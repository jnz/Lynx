#include "ParticleSystemRocket.h"
#include "math/mathconst.h"
#include <math.h>
#include <algorithm>

#define ROCKET_DROP     0.2f    // the model stands on the lower end of its sphere, see CGameObjProjectile
#define ROCKET_TAIL     0.55f   // from the center to the engine
#define SMOKE_STEP      0.45f   // distance between two smoke particles
#define MAX_TELEPORT    20.0f

CParticleSystemRocket::CParticleSystemRocket(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos)
{
    m_smoke = AddLayer(resman, "smoke.tga", false);
    m_fire = AddLayer(resman, "fire.tga", true);
    m_glow = AddLayer(resman, "glow.tga", true);
    m_lastpos = ownerpos - vec3_t(0.0f, ROCKET_DROP, 0.0f);
    m_distance = 0.0f;
    m_flying = false;
}

CParticleSystemRocket::~CParticleSystemRocket(void)
{
}


void CParticleSystemRocket::Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit)
{
    CParticleSystem::Update(dt, ticks, ownerpos, emit);

    const vec3_t center = ownerpos - vec3_t(0.0f, ROCKET_DROP, 0.0f);
    const vec3_t path = center - m_lastpos;
    const float length = path.Abs();
    m_flying = emit && length > 0.001f && length < MAX_TELEPORT;
    if(m_flying)
    {
        // The trail depends on the distance, so it doesn't matter how many
        // frames we have. When the rocket stops, the trail fades out.
        const vec3_t dir = path/length;
        const vec3_t tail = center - dir*ROCKET_TAIL;
        m_exhaust = tail - dir*0.8f;
        for(m_distance += length; m_distance >= SMOKE_STEP; m_distance -= SMOKE_STEP)
        {
            const vec3_t pos = tail - dir*std::min(m_distance - SMOKE_STEP, length);

            particle_t p;
            p.layer = m_smoke;
            p.origin = pos + RandomDir()*0.1f;
            p.vel = RandomDir()*0.5f - dir*2.0f;
            p.drag = 2.0f;
            p.gravity = -0.8f;
            p.startsize = 0.5f;
            p.endsize = Random(1.6f, 2.6f);
            p.startcolor = vec3_t(1.0f, 0.75f, 0.5f);
            p.endcolor = vec3_t(0.45f, 0.45f, 0.47f);
            p.alpha = 0.4f;
            p.fadein = 0.08f;
            p.rotation = Random(0.0f, lynxmath::PI*2.0f);
            p.rotationspeed = Random(-1.0f, 1.0f);
            AddParticle(p, Random(0.7f, 1.3f));

            p.layer = m_fire;
            p.vel = -dir*4.0f + RandomDir();
            p.startsize = Random(0.6f, 0.9f);
            p.endsize = 0.3f;
            p.startcolor = vec3_t(3.5f, 1.8f, 0.6f);
            p.endcolor = vec3_t(1.0f, 0.2f, 0.02f);
            p.alpha = 0.8f;
            AddParticle(p, Random(0.06f, 0.14f));
        }

        // the glow of the engine, only for this frame
        particle_t p;
        p.layer = m_glow;
        p.origin = tail;
        p.vel = path/std::max(dt, 0.001f);
        p.startsize = p.endsize = Random(2.0f, 2.6f);
        p.startcolor = p.endcolor = vec3_t(2.2f, 1.2f, 0.5f);
        p.alpha = 0.7f;
        p.fadein = 0.001f;
        AddParticle(p, 0.02f);
    }
    m_lastpos = center;
}

bool CParticleSystemRocket::GetLight(const vec3_t& ownerpos, dynlight_t* light) const
{
    const float flicker = 0.9f + 0.1f*sinf(m_age*60.0f);
    light->pos = ownerpos;
    light->color = vec3_t(1.0f, 0.55f, 0.2f) * flicker;
    light->radius = 18.0f;
    return true;
}

void CParticleSystemRocket::GetHaze(const vec3_t& ownerpos, std::vector<haze_t>& hazes) const
{
    if(!m_flying)
        return;
    haze_t haze;
    haze.pos = m_exhaust;
    haze.radius = haze.height = 1.3f;
    haze.strength = 0.07f;
    hazes.push_back(haze);
}

std::string CParticleSystemRocket::GetConfigString(const vec3_t& dir)
{
    std::string s = "";
    s += "dx=";
    s += CLynx::FloatToString(dir.x, 4);
    s += ",dy=";
    s += CLynx::FloatToString(dir.y, 4);
    s += ",dz=";
    s += CLynx::FloatToString(dir.z, 4);

    return s;
}

