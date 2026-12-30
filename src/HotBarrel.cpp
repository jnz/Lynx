#include "HotBarrel.h"
#include "math/mathconst.h"
#include <algorithm>
#include <math.h>

#define MAX_HEAT        1.1f
#define COOL_TIME       9.0f    // in [s], only 37% are left after that
#define GLOW_START      0.55f
#define GLOW_FULL       1.05f
#define SMOKE_START     0.12f
#define SMOKE_FULL      0.7f
#define SMOKE_DELAY     0.12f   // in [s], after the last shot
#define SMOKE_RATE      26.0f   // particles per second

// Heat of one shot
static float GetShotHeat(const int weapon)
{
    switch(weapon)
    {
    case WEAPON_NONE:           return 0.0f;
    case WEAPON_PISTOL:         return 0.022f;
    case WEAPON_MP5:            return 0.024f;
    case WEAPON_SHOTGUN:        return 0.13f;
    case WEAPON_DOUBLE_SHOTGUN: return 0.30f;
    default:                    return 0.20f;
    }
}

CHotBarrel::CHotBarrel()
{
    m_smoke = 0;
    Reset();
}

void CHotBarrel::Init(CResourceManager* resman)
{
    m_layers.clear();
    m_smoke = AddLayer(resman, "smoke.tga", false, 0.08f);
}

void CHotBarrel::Reset()
{
    std::fill(m_heat, m_heat + WEAPON_COUNT, 0.0f);
    m_quiet = 1000.0f;
    m_pending = 0.0f;
}

void CHotBarrel::Shoot(const int weapon)
{
    m_heat[weapon] = std::min(MAX_HEAT, m_heat[weapon] + GetShotHeat(weapon));
    m_quiet = 0.0f;
}

void CHotBarrel::Cool(const float dt)
{
    m_quiet += dt;
    for(float& heat : m_heat)
        heat *= expf(-dt/COOL_TIME);
}

float CHotBarrel::GetGlow(const int weapon) const
{
    if(weapon != WEAPON_MP5) // the others are too slow
        return 0.0f;
    return std::max(0.0f, std::min(1.0f, (m_heat[weapon] - GLOW_START)/(GLOW_FULL - GLOW_START)));
}

void CHotBarrel::Smoke(const float dt, const int weapon, const vec3_t& pos, const vec3_t& vel, const float strength)
{
    const vec3_t way = pos - m_lastpos;
    m_lastpos = pos;
    const float amount = std::min(1.0f, (m_heat[weapon] - SMOKE_START)/(SMOKE_FULL - SMOKE_START));
    if(amount <= 0.0f || strength <= 0.0f || m_quiet < SMOKE_DELAY)
    {
        m_pending = 0.0f;
        return;
    }
    m_pending += std::min(dt, 0.1f)*SMOKE_RATE;
    const int count = (int)m_pending;
    m_pending -= (float)count;
    const bool jump = way.AbsSquared() > 4.0f; // another place in the level
    for(int i=0;i<count;i++)
    {
        particle_t p;
        p.layer = m_smoke;
        p.origin = jump ? pos : pos - way*((float)i/(float)count); // no gaps
        // It is swirling in the air, but always at the same place like a thread
        const float time = m_quiet - dt*(float)i/(float)count;
        p.vel = vel*0.55f + vec3_t(0.10f*sinf(3.1f*time) + Random(-0.03f, 0.03f), Random(0.55f, 0.7f),
                                   0.10f*sinf(2.3f*time + 1.0f) + Random(-0.03f, 0.03f));
        p.gravity = -0.15f;
        p.drag = 0.8f;
        p.startsize = 0.05f;
        p.endsize = Random(0.30f, 0.45f);
        p.startcolor = vec3_t(1.30f, 1.27f, 1.24f);
        p.endcolor = vec3_t(0.95f, 0.94f, 0.94f);
        p.alpha = 0.16f*amount*strength;
        p.fadein = 0.1f;
        p.rotation = Random(0.0f, 2.0f*lynxmath::PI);
        p.rotationspeed = Random(-1.0f, 1.0f);
        AddParticle(p, Random(1.0f, 1.6f));
    }
}
