#pragma once
#include "ParticleSystem.h"

/// Explosion with fire, smoke, light and a burn mark
class CParticleSystemExplosion :
    public CParticleSystem
{
public:
    CParticleSystemExplosion(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);
    ~CParticleSystemExplosion(void);

    bool GetLight(const vec3_t& ownerpos, dynlight_t* light) const;
    void GetHaze(const vec3_t& ownerpos, std::vector<haze_t>& hazes) const;

    /// Settings for CParticleSystem::CreateSystem. size: 1 = normal
    static std::string GetConfigString(const float size);
protected:
    bool GetDecal(decal_t* decal) const;

private:
    float m_size;
};
