#pragma once

#include <list>
#include <string>
#include <vector>
#include "Draw.h"
#include "ParticleSystem.h"

class CBSPLevel;
class CResourceManager;

/*
    What is left of a fire on the floor: the coals glow below the flames, and
    go out one after another when the fire is over. A bit of smoke and some
    sparks rise from them. They only exist on the client.
*/
class CCoals :
    public CParticleSystem // for the smoke
{
public:
    CCoals() : m_smoke(0), m_sparks(0), m_rain(0.0f) {}
    void  Init(CResourceManager* resman);
    void  Add(const CBSPLevel* level, const decal_t& fire); // needs the places of the decal
    void  SetRain(const float rain) { m_rain = rain; } // 0..1, coals under the open sky go out earlier
    void  Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit);
    // Draws the glow on the floor, the matrix of CDraw has to be set
    void  RenderGlow(const CBSPLevel* level, CResourceManager* resman);

    int   GetCount() const { return (int)m_coals.size(); }
    float GetHeat() const; // 0..1, of the hottest one

private:
    enum { LAYERS = 3 }; // pictures on top of each other, each goes out at another time

    struct coal_t
    {
        vec3_t pos;
        bool   outside;
        float  age;      // in [s]
        float  burntime; // so long there are flames
        float  smoke;    // time until the next cloud
        float  life[LAYERS];  // after the fire
        float  phase[LAYERS];
        std::vector<draw_vertex_t> vertices[LAYERS];
    };
    static float GetHeat(const coal_t& coal, const int layer);

    int m_smoke, m_sparks; // particle layers
    float m_rain;
    std::list<coal_t> m_coals; // the oldest one first
    std::string m_level; // the coals belong to this level
};
