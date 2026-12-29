#pragma once
#include "ParticleSystem.h"

class CParticleSystemDust :
    public CParticleSystem
{
public:
    CParticleSystemDust(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);
    ~CParticleSystemDust(void);

    static std::string GetConfigString(const vec3_t& dir);

protected:
    bool GetDecal(decal_t* decal) const;

private:
    vec3_t m_dir; // away from the wall
};
