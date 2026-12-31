#pragma once
#include "ParticleSystem.h"

/// Fire and smoke behind a flying rocket
class CParticleSystemRocket :
    public CParticleSystem
{
public:
    CParticleSystemRocket(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);
    ~CParticleSystemRocket(void);

    void Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit);
    bool GetLight(const vec3_t& ownerpos, dynlight_t* light) const;
    void GetHaze(const vec3_t& ownerpos, std::vector<haze_t>& hazes) const;

    /// Settings for CParticleSystem::CreateSystem. dir: direction of the flight
    static std::string GetConfigString(const vec3_t& dir);

private:
    int    m_smoke, m_fire, m_glow; ///< layers
    vec3_t m_lastpos; ///< position of the rocket in the last frame
    vec3_t m_exhaust; ///< hot air behind the engine
    bool   m_flying;
    float  m_distance; ///< since the last smoke particle
};
