#pragma once
#include "ParticleSystem.h"

// Trail of a bullet: a thin beam between the barrel and the hit point. With full
// strength there is also a thin line of smoke, that slowly drifts apart.
// The position of the object is the end of the trail.
class CParticleSystemTrail :
    public CParticleSystem
{
public:
    CParticleSystemTrail(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);

    int  GetShooter() const { return m_shooter; }
    bool IsHiddenForShooter() const { return m_exact; }
    void MoveTo(const vec3_t& pos); // only the first call: the trail stays where it is
    void Render(const vec3_t& side, const vec3_t& up, const vec3_t& campos);

    const vec3_t& GetStart() const { return m_start; }
    const vec3_t& GetEnd() const { return m_end; }

    // strength: 0..1
    // exact: without spread the client of the shooter knows the way of the bullet
    // and draws its own trail, without the delay of the network
    static std::string GetConfigString(const vec3_t& path, const float strength, const int shooter, const bool exact);

private:
    void CreateSmoke();

    vec3_t m_start, m_end;
    float  m_strength;
    float  m_lifetime; // of the beam in [s]
    int    m_shooter;
    int    m_beam, m_smoke; // layers
    bool   m_exact;
    bool   m_placed;
};
