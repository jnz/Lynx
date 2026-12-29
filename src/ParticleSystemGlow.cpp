#include "ParticleSystemGlow.h"
#include <math.h>
#include <algorithm>

#define TRAIL_STEP      0.35f   // distance between two sparks
#define MAX_TELEPORT    20.0f
#define GRENADE_DROP    0.12f   // the model is in the lower half of its sphere, see CGameObjProjectile

CParticleSystemGlow::CParticleSystemGlow(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos)
{
    m_glow = AddLayer(resman, "glow.tga", true);
    m_lastpos = ownerpos;
    m_distance = 0.0f;
}

float CParticleSystemGlow::GetBrightness() const
{
    return 0.8f + 0.2f*sinf(m_age*18.0f);
}

void CParticleSystemGlow::Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit)
{
    CParticleSystem::Update(dt, ticks, ownerpos, emit);

    const vec3_t path = ownerpos - m_lastpos;
    const float length = path.Abs();
    if(emit && length < MAX_TELEPORT)
    {
        particle_t p;
        p.layer = m_glow;
        p.startcolor = vec3_t(3.0f, 1.2f, 0.3f);
        p.endcolor = vec3_t(0.8f, 0.12f, 0.02f);
        p.fadein = 0.001f;
        for(m_distance += length; m_distance >= TRAIL_STEP; m_distance -= TRAIL_STEP)
        {
            p.origin = ownerpos - path*std::min((m_distance - TRAIL_STEP)/std::max(length, 0.001f), 1.0f);
            p.startsize = 0.45f;
            p.endsize = 0.05f;
            p.alpha = 0.6f;
            AddParticle(p, 0.4f);
        }

        // Only for this frame
        p.origin = ownerpos - vec3_t(0.0f, GRENADE_DROP, 0.0f);
        p.vel = path/std::max(dt, 0.001f);
        p.startcolor = p.endcolor = vec3_t(4.0f, 1.7f, 0.5f)*GetBrightness();
        p.startsize = p.endsize = 0.95f;
        p.alpha = 0.8f;
        AddParticle(p, 0.02f);
    }
    m_lastpos = ownerpos;
}

bool CParticleSystemGlow::GetLight(const vec3_t& ownerpos, dynlight_t* light) const
{
    light->pos = ownerpos + vec3_t(0.0f, 0.3f, 0.0f); // not in the floor
    light->color = vec3_t(0.7f, 0.3f, 0.09f)*GetBrightness();
    light->radius = 9.0f;
    return true;
}
