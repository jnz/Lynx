#pragma once
#include "ParticleSystem.h"

// A burning floor, a burning monster or the rag of a Molotov cocktail
class CParticleSystemFire : public CParticleSystem
{
public:
    CParticleSystemFire(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);

    virtual void Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit);
    virtual bool GetFuel(const vec3_t& ownerpos, fuel_t* fuel) const;
    virtual bool GetLight(const vec3_t& ownerpos, dynlight_t* light) const;
    virtual void GetHaze(const vec3_t& ownerpos, std::vector<haze_t>& hazes) const;

    // Something that moves. height: from the lowest to the highest flame, size: 1 = as big as a fire on the floor
    static std::string GetConfigString(const float height, const float size);
    // Flames on the floor, for some seconds
    static std::string GetConfigString(const vec3_t& center, const std::vector<vec3_t>& flames, const float time);

protected:
    virtual bool GetDecal(decal_t* decal) const;

private:
    void AddFlame(const vec3_t& pos, const vec3_t& vel, const float size);
    float GetStrength() const; // 0..1

    int   m_smoke, m_fire, m_glow;
    std::vector<vec3_t> m_flames; // relative to the owner, empty: it is moving
    float m_time;    // how long it burns
    float m_height;
    float m_size;
    vec3_t m_lastpos; // of the owner
    float m_pending; // not yet created flames
};
