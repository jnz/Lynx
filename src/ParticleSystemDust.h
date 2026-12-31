#pragma once
#include "ParticleSystem.h"

/// A bullet has hit the level: dust, splinters and a bullet hole, depending on the surface
class CParticleSystemDust :
    public CParticleSystem
{
public:
    CParticleSystemDust(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);
    ~CParticleSystemDust(void);

    void HitSurface(const vec3_t& ownerpos, const surface_t surface, const float floor);

    /// Settings for CParticleSystem::CreateSystem. dir: away from the wall
    static std::string GetConfigString(const vec3_t& dir);

protected:
    bool GetDecal(decal_t* decal) const;

private:
    vec3_t m_dir; ///< away from the wall
    int    m_dust, m_splinter, m_glow; ///< layers
};
