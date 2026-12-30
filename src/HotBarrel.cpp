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

// The order has to match weapon_type_t. A barrel without a size only smokes. The size is
// the visible steel, without the wood behind it: see CShader::SetBarrel
static const struct { float heat, length, radius; } g_barrels[] =
{
    { 0.0f,   0.0f,  0.0f },
    { 0.022f, 0.0f,  0.0f },  // pistol
    { 0.024f, 6.5f,  1.6f },  // MP5
    { 0.13f,  11.0f, 0.8f },  // shotgun
    { 0.26f,  9.0f,  1.35f }, // double shotgun
    { 0.20f,  0.0f,  0.0f },  // rocket launcher
    { 0.17f,  12.0f, 1.1f },  // sniper rifle
    { 0.17f,  7.0f,  0.6f },  // K98
    { 0.20f,  0.0f,  0.0f }   // grenade launcher
};
static_assert(sizeof(g_barrels)/sizeof(g_barrels[0]) == WEAPON_COUNT, "barrel table is not complete");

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
    m_heat[weapon] = std::min(MAX_HEAT, m_heat[weapon] + g_barrels[weapon].heat);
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
    if(g_barrels[weapon].length <= 0.0f)
        return 0.0f;
    return std::max(0.0f, std::min(1.0f, (m_heat[weapon] - GLOW_START)/(GLOW_FULL - GLOW_START)));
}

void CHotBarrel::GetSize(const int weapon, float* length, float* radius)
{
    *length = g_barrels[weapon].length;
    *radius = g_barrels[weapon].radius;
}

void CHotBarrel::Smoke(const float dt, const int weapon, const vec3_t& pos, const vec3_t& vel, const float strength, const float rain)
{
    const vec3_t way = pos - m_lastpos;
    m_lastpos = pos;
    const float amount = std::min(1.0f, (m_heat[weapon]*(1.0f + 0.8f*rain) - SMOKE_START)/(SMOKE_FULL - SMOKE_START));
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
