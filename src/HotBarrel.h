#pragma once

#include "ParticleSystem.h"
#include "Weapon.h"

/*
    Every shot heats the barrel of our own weapon. It smokes when the shooting
    is over, and the MP5, the shotguns and the rifles start to glow after one or
    two magazines.
    Every weapon has its own temperature, and also cools down on the back.
    Only the client knows this, it makes no difference for the game.
*/
class CHotBarrel :
    public CParticleSystem // for the smoke
{
public:
    CHotBarrel();
    void  Init(CResourceManager* resman);
    void  Shoot(const int weapon);
    void  Cool(const float dt);
    void  Reset(); // new weapons
    // pos: end of the barrel. strength: 0..1, less smoke in front of the sights, 0 = none
    // rain: 0..1, the drops turn to steam
    void  Smoke(const float dt, const int weapon, const vec3_t& pos, const vec3_t& vel, const float strength, const float rain=0.0f);

    float GetHeat(const int weapon) const { return m_heat[weapon]; } // 1 = very hot
    float GetGlow(const int weapon) const; // 0..1
    // Part of the weapon that glows, in MD5 units
    static void GetSize(const int weapon, float* length, float* radius);

private:
    int    m_smoke; // particle layer
    float  m_heat[WEAPON_COUNT];
    float  m_quiet;   // time since the last shot in [s]
    float  m_pending; // not yet created particles
    vec3_t m_lastpos;
};
