#pragma once
#include "ParticleSystem.h"

class CParticleSystemExplosion :
    public CParticleSystem
{
public:
    CParticleSystemExplosion(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);
    ~CParticleSystemExplosion(void);

    bool GetLight(const vec3_t& ownerpos, dynlight_t* light) const;
    void GetHaze(const vec3_t& ownerpos, std::vector<haze_t>& hazes) const;

    static std::string GetConfigString(const float size);
protected:
    bool GetDecal(decal_t* decal) const;

private:
    float m_size;
};
