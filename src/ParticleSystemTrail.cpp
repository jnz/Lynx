#include "ParticleSystemTrail.h"
#include "Draw.h"
#include "math/mathconst.h"
#include <algorithm>
#include <math.h>

#define SPIRAL_STRENGTH     0.8f    // weaker trails are only a beam
#define BEAM_LIFETIME       1.1f    // in s, without a spiral it is so faint that it has to stay longer
#define SPIRAL_LENGTH       110.0f
#define SPIRAL_STEP         0.22f   // distance between two dots
#define SPIRAL_PITCH        3.0f    // length of one turn
#define SPIRAL_RADIUS       0.20f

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
    m_lifetime = m_strength >= SPIRAL_STRENGTH ? 0.25f + 0.6f*m_strength : BEAM_LIFETIME;
    m_placed = false;
    m_beam = AddLayer(resman, "glow.tga", true, 0.1f);
    m_dots = AddLayer(resman, "dot.tga", true, 0.1f);
    if(m_strength >= SPIRAL_STRENGTH)
        CreateSpiral();
}

void CParticleSystemTrail::CreateSpiral()
{
    m_particles.clear();
    vec3_t dir = m_end - m_start;
    const float length = dir.Abs();
    if(length < 0.1f)
        return;
    dir = dir*(1.0f/length);
    const vec3_t side = (dir ^ (fabsf(dir.y) < 0.9f ? vec3_t::yAxis : vec3_t::xAxis)).Normalized();
    const vec3_t up = side ^ dir;

    const float visible = std::min(length, SPIRAL_LENGTH);
    for(float way=1.0f;way<visible;way+=SPIRAL_STEP)
    {
        const float angle = way*2.0f*lynxmath::PI/SPIRAL_PITCH;
        const vec3_t out = side*cosf(angle) + up*sinf(angle);
        particle_t p;
        p.layer = m_dots;
        p.origin = m_start + dir*way + out*SPIRAL_RADIUS;
        p.vel = out*0.25f;
        p.startsize = 0.09f;
        p.endsize = 0.05f;
        p.startcolor = vec3_t(0.45f, 0.7f, 1.1f);
        p.endcolor = vec3_t(0.2f, 0.3f, 0.5f);
        p.alpha = 0.32f*m_strength*std::min(1.0f, 2.0f*(1.0f - way/SPIRAL_LENGTH));
        p.fadein = 0.02f;
        AddParticle(p, Random(0.7f, 1.0f));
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
    if(m_strength >= SPIRAL_STRENGTH)
        CreateSpiral();
}

void CParticleSystemTrail::Render(const vec3_t& side, const vec3_t& up, const vec3_t& campos)
{
    const vec3_t path = m_end - m_start;
    const float length = path.Abs();
    if(m_age < m_lifetime && length > 0.1f)
    {
        const float fade = 1.0f - m_age/m_lifetime;
        const vec3_t color = vec3_t::Lerp(vec3_t(0.35f, 0.5f, 0.75f), vec3_t(0.9f, 0.95f, 1.0f), fade);
        const float alpha = std::min(0.66f*m_strength*(m_strength >= SPIRAL_STRENGTH ? fade*fade : fade), 1.0f);

        // Short pieces at the barrel, long ones far away
        vec3_t lastpos, lastoffset;
        float way = 0.0f, step = 0.5f;
        for(bool first=true;;first=false)
        {
            const vec3_t pos = m_start + path*(way/length);
            const vec3_t view = campos - pos;
            const float size = std::max(0.05f*std::max(1.0f, m_strength), 0.0016f*view.Abs()); // at least a pixel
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
    CParticleSystem::Render(side, up, campos); // the spiral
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
