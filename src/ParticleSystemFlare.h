#pragma once
#include "ParticleSystem.h"

/// A burning flare: bright red light, sparks and smoke. See CGameObjFlare
class CParticleSystemFlare : public CParticleSystem
{
public:
    CParticleSystemFlare(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);

    virtual void Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit);
    virtual bool GetLight(const vec3_t& ownerpos, dynlight_t* light) const;

    /// time: how long it burns in s
    static std::string GetConfigString(const float time);

private:
    float GetStrength() const; ///< 0..1, it flickers before it goes out

    int   m_smoke, m_glow;
    float m_time;
    float m_pending; ///< not yet created particles
};
