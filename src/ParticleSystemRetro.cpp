#include "ParticleSystemRetro.h"
#include "Settings.h"
#include "math/mathconst.h"
#include <math.h>

particle_t CParticleSystemRetro::GetDot(const vec3_t& origin, const vec3_t& vel)
{
    // Eight shades of red, like in the palette of the game
    const float shade = (float)(rand()%8)/7.0f;
    particle_t p;
    p.origin = origin;
    p.vel = vel;
    p.startsize = 0.10f;
    p.endsize = 0.08f;
    p.startcolor = vec3_t(0.45f + 1.2f*shade, 0.01f + 0.13f*shade*shade, 0.01f + 0.02f*shade);
    p.endcolor = p.startcolor*0.35f;
    p.fadein = 0.001f;
    return p;
}

CParticleSystemRetro::CParticleSystemRetro(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos)
{
    float length;
    GetProperty(properties, "dx", &m_dir.x, 0);
    GetProperty(properties, "dy", &m_dir.y, 0);
    GetProperty(properties, "dz", &m_dir.z, -1.0f);
    GetProperty(properties, "len", &length, 5.0f);
    m_dir.Normalize();
    length = std::max(0.0f, std::min(length, 20.0f));

    // A dot is never smaller than a few pixels
    SetSizeLimit(AddLayer(resman, "dot.tga", false, 0.02f), 0.0045f, 0.022f);

    const blood_t setting = CSettings::GetBlood();
    if(setting == BLOOD_NONE)
        return;
    const bool reduced = setting == BLOOD_REDUCED;

    for(int i=0;i<(reduced ? 20 : 90);i++) // the hit
    {
        particle_t p = GetDot(ownerpos + RandomDir()*Random(0.0f, 0.35f),
                              m_dir*Random(0.0f, 7.0f) + RandomDir()*Random(0.5f, 4.0f));
        p.gravity = 14.0f;
        AddParticle(p, Random(0.4f, 1.1f));
    }

    const vec3_t helper = fabsf(m_dir.y) < 0.9f ? vec3_t::yAxis : vec3_t::xAxis;
    const vec3_t side = (helper ^ m_dir).Normalized();
    const vec3_t up = m_dir ^ side;
    for(float d=0.0f;d<length;d+=reduced ? 0.35f : 0.09f) // two strings
    {
        const float angle = d*0.7f;
        const vec3_t offset = (side*cosf(angle) + up*sinf(angle))*(0.12f + 0.02f*d);
        for(const float sign : { -1.0f, 1.0f })
        {
            particle_t p = GetDot(ownerpos + m_dir*d + offset*sign + RandomDir()*0.05f,
                                  m_dir*Random(0.0f, 1.5f) + offset*sign*0.6f + RandomDir()*0.35f);
            p.gravity = Random(3.0f, 6.0f);
            AddParticle(p, Random(0.7f, 1.6f));
        }
    }
}

bool CParticleSystemRetro::GetDecal(decal_t* decal) const
{
    decal->type = decal_t::BLOOD;
    decal->normal = m_dir;
    decal->size = 3.2f;
    return true;
}

std::string CParticleSystemRetro::GetConfigString(const vec3_t& dir, const float length)
{
    return "dx=" + CLynx::FloatToString(dir.x, 3) +
           ",dy=" + CLynx::FloatToString(dir.y, 3) +
           ",dz=" + CLynx::FloatToString(dir.z, 3) +
           ",len=" + CLynx::FloatToString(length, 1);
}
