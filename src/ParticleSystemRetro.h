#pragma once
#include "ParticleSystem.h"

// Blood in the style of Quake 2: small bright dots without any lighting. The
// bullet goes through the body and leaves two strings of dots behind it.
class CParticleSystemRetro :
    public CParticleSystem
{
public:
    CParticleSystemRetro(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);

    // length: free way behind the hit in m
    static std::string GetConfigString(const vec3_t& dir, const float length);

    static particle_t GetDot(const vec3_t& origin, const vec3_t& vel); // also used by CGibs

protected:
    bool GetDecal(decal_t* decal) const;

private:
    vec3_t m_dir;
};
