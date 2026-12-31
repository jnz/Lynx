#include "ParticleSystemFlare.h"
#include "math/mathconst.h"
#include <algorithm>
#include <math.h>

#define FLARE_PARTICLES     70.0f   // per second
#define FLARE_END           1.8f    // s, everybody can see that the time is over soon

CParticleSystemFlare::CParticleSystemFlare(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos)
{
    GetProperty(properties, "t", &m_time, 8.0f);
    m_pending = 0.0f;
    m_smoke = AddLayer(resman, "smoke.tga", false);
    m_glow = AddLayer(resman, "glow.tga", true);
}

float CParticleSystemFlare::GetStrength() const
{
    const float left = m_time - m_age;
    if(left <= 0.0f)
        return 0.0f;
    if(left > FLARE_END)
        return std::min(1.0f, 0.3f + 4.0f*m_age);
    return (0.35f + 0.65f*left/FLARE_END)*(0.6f + 0.4f*sinf(m_age*38.0f)*sinf(m_age*23.0f));
}

void CParticleSystemFlare::Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit)
{
    CParticleSystem::Update(dt, ticks, ownerpos, emit);
    const float strength = GetStrength();
    if(!emit || strength <= 0.0f)
        return;

    const vec3_t tip = ownerpos + vec3_t(0.0f, 0.15f, 0.0f);
    m_pending += std::min(dt, 0.1f)*FLARE_PARTICLES;
    for(;m_pending >= 1.0f;m_pending -= 1.0f)
    {
        const float kind = Random(0.0f, 1.0f);
        particle_t p;
        p.origin = tip;
        if(kind < 0.45f) // the flame
        {
            p.layer = m_glow;
            p.vel = vec3_t(Random(-0.5f, 0.5f), Random(0.5f, 2.0f), Random(-0.5f, 0.5f));
            p.startsize = Random(0.7f, 1.1f)*(0.5f + 0.5f*strength);
            p.endsize = 0.2f;
            p.startcolor = vec3_t(4.0f, 0.9f, 0.7f);
            p.endcolor = vec3_t(1.6f, 0.05f, 0.05f);
            p.alpha = 0.7f*strength;
            AddParticle(p, Random(0.08f, 0.18f));
        }
        else if(kind < 0.80f) // sparks
        {
            p.layer = m_glow;
            p.vel = vec3_t(Random(-3.5f, 3.5f), Random(2.5f, 8.0f), Random(-3.5f, 3.5f));
            p.gravity = 14.0f;
            p.startsize = p.endsize = 0.07f;
            p.startcolor = vec3_t(5.0f, 1.8f, 1.2f);
            p.endcolor = vec3_t(2.0f, 0.15f, 0.05f);
            p.streak = 0.03f;
            AddParticle(p, Random(0.3f, 0.7f));
        }
        else
        {
            p.layer = m_smoke;
            p.origin.y += 0.3f;
            p.vel = vec3_t(Random(-0.5f, 0.5f), Random(2.0f, 3.5f), Random(-0.5f, 0.5f));
            p.gravity = -1.0f;
            p.drag = 0.4f;
            p.startsize = 0.5f;
            p.endsize = Random(2.4f, 3.6f);
            p.startcolor = vec3_t(0.75f, 0.14f, 0.12f); // lit by the flare
            p.endcolor = vec3_t(0.20f, 0.12f, 0.12f);
            p.alpha = 0.28f;
            p.fadein = 0.2f;
            p.rotation = Random(0.0f, 2.0f*lynxmath::PI);
            p.rotationspeed = Random(-0.6f, 0.6f);
            AddParticle(p, Random(1.2f, 2.0f));
        }
    }
}

bool CParticleSystemFlare::GetLight(const vec3_t& ownerpos, dynlight_t* light) const
{
    const float strength = GetStrength();
    if(strength <= 0.0f)
        return false;
    const float flicker = 0.88f + 0.07f*sinf(m_age*31.0f) + 0.05f*sinf(m_age*53.0f);
    light->pos = ownerpos + vec3_t(0.05f*sinf(m_age*19.0f), 1.2f, 0.05f*sinf(m_age*27.0f));
    light->color = vec3_t(2.3f, 0.20f, 0.14f)*(flicker*strength);
    light->radius = 35.0f; // the zombies wait at CGameObjFlare::GetFearRadius
    return true;
}

std::string CParticleSystemFlare::GetConfigString(const float time)
{
    return "t=" + CLynx::FloatToString(time, 1);
}
