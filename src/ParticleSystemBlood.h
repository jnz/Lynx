#pragma once
#include "ParticleSystem.h"

class CParticleSystemBlood :
    public CParticleSystem
{
public:
    CParticleSystemBlood(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);
    ~CParticleSystemBlood(void);

    //virtual void Update(const float dt, const uint32_t ticks);

    static std::string GetConfigString(const vec3_t& dir, const float size,
                                       const int victim=0, const int bullets=0, const bool headless=false);

protected:
    bool GetDecal(decal_t* decal) const;
    bool GetWounds(wounds_t* wounds) const;

private:
    vec3_t m_dir;
    float  m_size;
    wounds_t m_wounds;
};
