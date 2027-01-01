#pragma once
#include "ParticleSystem.h"

/// Blood of somebody who was hit, with stains on the wall
class CParticleSystemBlood :
    public CParticleSystem
{
public:
    CParticleSystemBlood(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);
    ~CParticleSystemBlood(void);

    //virtual void Update(const float dt, const uint32_t ticks);

    /// Settings for CParticleSystem::CreateSystem.
    /// @param dir       direction of the bullet
    /// @param size      1 = normal
    /// @param victim    object ID of the body that gets the wounds, 0 = none
    /// @param bullets   number of wounds
    /// @param headless  the head is gone
    /// @param bits      the bullet takes so many tiny bits with it
    static std::string GetConfigString(const vec3_t& dir, const float size,
                                       const int victim=0, const int bullets=0, const bool headless=false, const int bits=0);

protected:
    bool GetDecal(decal_t* decal) const;
    bool GetWounds(wounds_t* wounds) const;
    bool GetGibs(gibs_t* gibs) const;

private:
    vec3_t m_dir; ///< direction of the bullet
    float  m_size;
    wounds_t m_wounds;
    int    m_bits;
};
