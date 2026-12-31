#pragma once
#include "ParticleSystem.h"

// Muzzle flash of the gun
class CParticleSystemMuzzle :
    public CParticleSystem
{
public:
    CParticleSystemMuzzle(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);
    ~CParticleSystemMuzzle(void);

    int  GetShooter() const { return m_shooter; }
    void MoveTo(const vec3_t& pos);
    bool TakeShot(vec3_t* dir);
    bool GetLight(const vec3_t& ownerpos, dynlight_t* light) const;

    static std::string GetConfigString(const vec3_t& dir, const int shooter);

private:
    vec3_t m_pos; // end of the barrel
    int    m_shooter;
    vec3_t m_dir;
    bool   m_taken; // see TakeShot
};
