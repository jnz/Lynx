#include "ParticleSystemFire.h"
#include "math/mathconst.h"
#include <algorithm>
#include <math.h>

#define FLAMES_PER_SECOND   13.0f   // for every place on the floor
#define FLAMES_BODY         55.0f   // for a burning body
#define FADE_TIME           1.2f    // the fire gets smaller at the end

CParticleSystemFire::CParticleSystemFire(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos)
{
    float count;
    GetProperty(properties, "n", &count, 0.0f);
    GetProperty(properties, "t", &m_time, 1e6f);
    GetProperty(properties, "h", &m_height, 0.0f);
    GetProperty(properties, "s", &m_size, 1.0f);
    for(int i=0;i<(int)count;i++)
    {
        const std::string number = std::to_string(i);
        vec3_t pos;
        GetProperty(properties, "x" + number, &pos.x, 0.0f);
        GetProperty(properties, "y" + number, &pos.y, 0.0f);
        GetProperty(properties, "z" + number, &pos.z, 0.0f);
        m_flames.push_back(pos);
    }
    m_lastpos = ownerpos;
    m_pending = 0.0f;
    m_smoke = AddLayer(resman, "smoke.tga", false);
    m_fire = AddLayer(resman, "fire.tga", true, 0.4f);
    m_glow = AddLayer(resman, "glow.tga", true);
}

float CParticleSystemFire::GetStrength() const
{
    return std::max(0.0f, std::min(1.0f, (m_time - m_age)/FADE_TIME));
}

void CParticleSystemFire::AddFlame(const vec3_t& pos, const vec3_t& vel, const float size)
{
    particle_t p;
    p.layer = m_fire;
    p.origin = pos;
    p.vel = vec3_t(Random(-0.5f, 0.5f), Random(1.5f, 4.0f), Random(-0.5f, 0.5f))*size + vel;
    p.gravity = -5.0f*size;
    p.drag = 0.8f;
    p.startsize = Random(1.5f, 2.2f)*size;
    p.endsize = Random(0.4f, 0.8f)*size;
    p.startcolor = vec3_t(1.9f, 0.85f, 0.25f);
    p.endcolor = vec3_t(1.0f, 0.18f, 0.02f);
    p.alpha = 0.5f;
    p.fadein = 0.2f;
    p.rotation = Random(0.0f, lynxmath::PI*2.0f);
    p.rotationspeed = Random(-2.5f, 2.5f);
    AddParticle(p, Random(0.35f, 0.75f)*std::min(1.0f, 0.5f + 0.5f*size));

    if(Random(0.0f, 1.0f) < 0.13f)
    {
        p.layer = m_smoke;
        p.origin.y += 1.2f*size;
        p.vel = vec3_t(Random(-0.6f, 0.6f), Random(2.5f, 4.5f), Random(-0.6f, 0.6f))*size;
        p.gravity = -1.0f;
        p.startsize = 1.0f*size;
        p.endsize = Random(2.8f, 4.2f)*size;
        p.startcolor = vec3_t(0.30f, 0.17f, 0.09f);
        p.endcolor = vec3_t(0.10f, 0.10f, 0.10f);
        p.alpha = 0.28f;
        p.fadein = 0.3f;
        AddParticle(p, Random(0.9f, 1.6f));
    }
    if(Random(0.0f, 1.0f) < 0.10f) // sparks
    {
        p.layer = m_glow;
        p.origin = pos;
        p.vel = vec3_t(Random(-1.5f, 1.5f), Random(4.0f, 8.0f), Random(-1.5f, 1.5f))*size;
        p.gravity = 1.0f;
        p.startsize = p.endsize = 0.09f;
        p.startcolor = vec3_t(5.0f, 2.6f, 0.8f);
        p.endcolor = vec3_t(2.0f, 0.4f, 0.05f);
        p.alpha = 1.0f;
        p.fadein = 0.05f;
        AddParticle(p, Random(0.5f, 1.1f));
    }
}

void CParticleSystemFire::Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit)
{
    CParticleSystem::Update(dt, ticks, ownerpos, emit);
    // The flames follow a running monster, otherwise they are only behind it
    vec3_t vel = m_height > 1.0f && dt > 0.0001f ? (ownerpos - m_lastpos)*(1.0f/dt) : vec3_t::origin;
    vel.MaxLength(20.0f);
    m_lastpos = ownerpos;
    const float strength = GetStrength();
    if(!emit || strength <= 0.0f)
        return;

    const float rate = m_flames.empty() ? FLAMES_BODY : FLAMES_PER_SECOND*m_flames.size();
    m_pending += std::min(dt, 0.1f)*rate;
    for(;m_pending >= 1.0f;m_pending -= 1.0f)
    {
        if(m_flames.empty())
        {
            const float r = 0.9f*std::min(1.0f, m_height); // also in front of the body
            AddFlame(ownerpos + vec3_t(Random(-r, r), Random(-0.5f, 0.5f)*m_height, Random(-r, r)), vel, m_size);
            continue;
        }
        // It starts in the middle
        const int count = std::max(1, std::min((int)(m_flames.size()*m_age*4.0f), (int)m_flames.size()));
        const vec3_t& flame = m_flames[std::min((int)Random(0.0f, (float)count), count - 1)];
        AddFlame(ownerpos + flame + vec3_t(Random(-0.9f, 0.9f), Random(0.2f, 0.6f), Random(-0.9f, 0.9f)), vec3_t::origin,
                 m_size*(0.4f + 0.6f*strength));
    }
}

bool CParticleSystemFire::GetLight(const vec3_t& ownerpos, dynlight_t* light) const
{
    const float strength = GetStrength();
    if(m_flames.empty() || strength <= 0.0f) // a horde would have too many lights
        return false;
    const float flicker = 0.85f + 0.09f*sinf(m_age*17.0f) + 0.06f*sinf(m_age*41.0f);
    light->pos = ownerpos + vec3_t(0.1f*sinf(m_age*9.0f), 2.2f, 0.1f*sinf(m_age*13.0f));
    light->color = vec3_t(1.5f, 0.68f, 0.22f)*(flicker*strength*std::min(1.0f, 0.3f + 3.0f*m_age));
    light->radius = 24.0f;
    return true;
}

void CParticleSystemFire::GetHaze(const vec3_t& ownerpos, std::vector<haze_t>& hazes) const
{
    const float strength = GetStrength()*std::min(1.0f, 2.0f*m_age);
    if(strength <= 0.0f || (m_flames.empty() && m_height < 1.0f)) // the rag is too small
        return;
    haze_t haze;
    const bool floor = !m_flames.empty();
    haze.pos = ownerpos + vec3_t(0.0f, floor ? 2.6f : 1.0f, 0.0f);
    haze.radius = floor ? 3.6f : 1.4f;
    haze.height = floor ? 3.2f : 2.2f;
    haze.strength = (floor ? 0.09f : 0.05f)*strength;
    hazes.push_back(haze);
}

bool CParticleSystemFire::GetFuel(const vec3_t& ownerpos, fuel_t* fuel) const
{
    if(m_flames.empty())
        return false;
    const float left = std::min(1.0f, (m_time + 0.8f - m_age)/1.6f); // the last flames are in the middle
    if(left <= 0.0f)
        return false;
    fuel->pos = ownerpos;
    fuel->amount = sqrtf(std::min(1.0f, m_age/0.45f))*sqrtf(left);
    return true;
}

bool CParticleSystemFire::GetDecal(decal_t* decal) const
{
    if(m_flames.empty())
        return false;
    decal->type = decal_t::SCORCH;
    decal->normal = vec3_t::origin; // CDecals searches for the walls
    decal->size = 7.0f;
    decal->time = m_time;
    decal->places = m_flames;
    return true;
}

std::string CParticleSystemFire::GetConfigString(const float height, const float size)
{
    return "h=" + CLynx::FloatToString(height, 2) + ",s=" + CLynx::FloatToString(size, 2);
}

std::string CParticleSystemFire::GetConfigString(const vec3_t& center, const std::vector<vec3_t>& flames, const float time)
{
    std::string s = "t=" + CLynx::FloatToString(time, 1) + ",n=" + std::to_string(flames.size());
    for(size_t i=0;i<flames.size();i++)
    {
        const vec3_t pos = flames[i] - center;
        const std::string number = std::to_string(i);
        s += ",x" + number + "=" + CLynx::FloatToString(pos.x, 1) +
             ",y" + number + "=" + CLynx::FloatToString(pos.y, 1) +
             ",z" + number + "=" + CLynx::FloatToString(pos.z, 1);
    }
    return s;
}
