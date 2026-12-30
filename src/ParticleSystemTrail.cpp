#include "ParticleSystemTrail.h"
#include "Draw.h"
#include "math/mathconst.h"
#include <algorithm>
#include <math.h>

#define SMOKE_STRENGTH      0.8f    // weaker trails are only a beam
#define BEAM_STRENGTH       0.4f    // the brightest beam
#define BEAM_LIFETIME       1.1f    // in s, it is so faint that it has to stay longer
#define SMOKE_LENGTH        110.0f
#define SMOKE_STEP          0.35f   // distance between two clouds

CParticleSystemTrail::CParticleSystemTrail(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos)
{
    vec3_t path;
    float shooter, exact;
    GetProperty(properties, "x", &path.x, 0.0f);
    GetProperty(properties, "y", &path.y, 0.0f);
    GetProperty(properties, "z", &path.z, -1.0f);
    GetProperty(properties, "s", &m_strength, 1.0f);
    GetProperty(properties, "id", &shooter, 0.0f);
    GetProperty(properties, "e", &exact, 0.0f);
    m_shooter = (int)shooter;
    m_exact = exact > 0.0f;
    m_end = ownerpos;
    m_start = ownerpos - path;
    m_lifetime = BEAM_LIFETIME;
    m_placed = false;
    m_beam = AddLayer(resman, "glow.tga", true, 0.1f);
    m_smoke = AddLayer(resman, "smoke.tga", false, 0.1f);
    if(m_strength >= SMOKE_STRENGTH)
        CreateSmoke();
}

void CParticleSystemTrail::CreateSmoke()
{
    m_particles.clear();
    vec3_t dir = m_end - m_start;
    const float length = dir.Abs();
    if(length < 0.1f)
        return;
    dir = dir*(1.0f/length);

    const float visible = std::min(length, SMOKE_LENGTH);
    for(float way=1.0f;way<visible;way+=SMOKE_STEP*Random(0.7f, 1.3f))
    {
        particle_t p;
        p.layer = m_smoke;
        p.origin = m_start + dir*way;
        p.vel = vec3_t(Random(-0.12f, 0.12f), Random(0.02f, 0.16f), Random(-0.12f, 0.12f));
        p.startsize = 0.05f;
        p.endsize = Random(0.20f, 0.34f);
        p.startcolor = vec3_t(0.62f, 0.62f, 0.64f);
        p.endcolor = vec3_t(0.48f, 0.48f, 0.50f);
        p.alpha = 0.16f*std::min(1.0f, 2.0f*(1.0f - way/SMOKE_LENGTH));
        p.fadein = 0.05f;
        p.rotation = Random(0.0f, 6.28f);
        AddParticle(p, Random(0.8f, 1.4f));
    }
}

void CParticleSystemTrail::MoveTo(const vec3_t& pos)
{
    if(m_placed)
        return;
    m_placed = true;
    // Directly in front of a wall, the barrel can be behind the hit point
    if((m_end - pos)*(m_end - m_start) <= 0.0f)
        return;
    m_start = pos;
    if(m_strength >= SMOKE_STRENGTH)
        CreateSmoke();
}

void CParticleSystemTrail::Render(const vec3_t& side, const vec3_t& up, const vec3_t& campos)
{
    const vec3_t path = m_end - m_start;
    const float length = path.Abs();
    if(m_age < m_lifetime && length > 0.1f)
    {
        const float fade = 1.0f - m_age/m_lifetime;
        const vec3_t color = vec3_t::Lerp(vec3_t(0.35f, 0.5f, 0.75f), vec3_t(0.9f, 0.95f, 1.0f), fade);
        const float alpha = std::min(0.66f*std::min(m_strength, BEAM_STRENGTH)*fade, 1.0f);

        // Short pieces at the barrel, long ones far away
        vec3_t lastpos, lastoffset;
        float way = 0.0f, step = 0.5f;
        for(bool first=true;;first=false)
        {
            const vec3_t pos = m_start + path*(way/length);
            const vec3_t view = campos - pos;
            const float size = std::max(0.05f, 0.0016f*view.Abs()); // at least a pixel
            vec3_t offset = view ^ path;
            offset = offset.AbsSquared() > 1e-6f ? offset.Normalized()*size : side*size;
            if(!first)
            {
                // The middle column of the round texture: soft on both sides
                const draw_vertex_t quad[4] = {
                    { pos + offset,         0.5f, 1.0f, {color.x, color.y, color.z, alpha} },
                    { lastpos + lastoffset, 0.5f, 1.0f, {color.x, color.y, color.z, alpha} },
                    { lastpos - lastoffset, 0.5f, 0.0f, {color.x, color.y, color.z, alpha} },
                    { pos - offset,         0.5f, 0.0f, {color.x, color.y, color.z, alpha} } };
                CDraw::AddQuad(quad);
            }
            if(way >= length)
                break;
            lastpos = pos;
            lastoffset = offset;
            way = std::min(way + step, length);
            step *= 1.5f;
        }
        CDraw::SetAdditive(true);
        CDraw::SetSoftDistance(m_layers[m_beam].softdistance);
        CDraw::Flush(m_layers[m_beam].texture);
    }
    CParticleSystem::Render(side, up, campos); // the smoke
}

std::string CParticleSystemTrail::GetConfigString(const vec3_t& path, const float strength, const int shooter, const bool exact)
{
    return "x=" + CLynx::FloatToString(path.x, 2) +
          ",y=" + CLynx::FloatToString(path.y, 2) +
          ",z=" + CLynx::FloatToString(path.z, 2) +
          ",s=" + CLynx::FloatToString(strength, 2) +
          ",e=" + (exact ? "1" : "0") +
          ",id=" + std::to_string(shooter);
}
