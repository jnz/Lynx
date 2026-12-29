#pragma once
#include "ParticleSystem.h"

// A small burning charge: marks something that flies or lies around, e.g. a grenade
class CParticleSystemGlow :
    public CParticleSystem
{
public:
    CParticleSystemGlow(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);

    void Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit);
    bool GetLight(const vec3_t& ownerpos, dynlight_t* light) const;

private:
    float  GetBrightness() const;
    int    m_glow; // layer
    vec3_t m_lastpos;
    float  m_distance; // since the last spark of the trail
};
