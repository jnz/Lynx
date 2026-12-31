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
    static std::string GetConfigString(const vec3_t& dir, const float size,
                                       const int victim=0, const int bullets=0, const bool headless=false);

protected:
    bool GetDecal(decal_t* decal) const;
    bool GetWounds(wounds_t* wounds) const;

private:
    vec3_t m_dir; ///< direction of the bullet
    float  m_size;
    wounds_t m_wounds;
};
