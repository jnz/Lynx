#include "ParticleSystemBlood.h"
#include "Settings.h"
#include "math/mathconst.h"
#include <algorithm>

CParticleSystemBlood::CParticleSystemBlood(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos)
{
    vec3_t dir;
    float size;
    GetProperty(properties, "dx", &dir.x, 0);
    GetProperty(properties, "dy", &dir.y, 0);
    GetProperty(properties, "dz", &dir.z, -1.0f);
    GetProperty(properties, "size", &size, 4.8f);
    dir.Normalize(); // dir might be zero, this is ok
    const float scale = size/4.8f;

    float victim, bullets, headless, bits;
    GetProperty(properties, "bits", &bits, 0.0f);
    m_bits = (int)std::max(0.0f, std::min(bits, 8.0f));
    GetProperty(properties, "obj", &victim, 0.0f);
    GetProperty(properties, "n", &bullets, 0.0f);
    GetProperty(properties, "head", &headless, 0.0f);
    m_wounds.objid = (int)victim;
    m_wounds.dir = dir;
    m_wounds.count = (int)std::max(0.0f, std::min(bullets, (float)MAX_WOUNDS));
    m_wounds.headless = headless > 0.0f;
    m_wounds.blood = size;

    m_dir = dir;
    m_size = scale;

    const blood_t setting = CSettings::GetBlood();
    if(setting == BLOOD_NONE)
        return;
    const bool reduced = setting == BLOOD_REDUCED;

    const int blood = AddLayer(resman, "blood.tga", false, 0.7f); // not directly in front of the eye
    const int drop = AddLayer(resman, "drop.tga", false, 0.05f);
    SetSizeLimit(drop, 0.002f, 0.035f);

    for(int i=0;i<(reduced ? 3 : 8);i++) // mist
    {
        particle_t p;
        p.layer = blood;
        p.origin = ownerpos + RandomDir()*0.3f;
        p.vel = dir*Random(2.0f, 9.0f) + RandomDir()*2.0f;
        p.drag = 3.5f;
        p.gravity = 6.0f;
        p.startsize = 0.4f*scale;
        p.endsize = Random(1.0f, 2.1f)*scale;
        p.startcolor = vec3_t(0.8f, 0.7f, 0.7f);
        p.endcolor = vec3_t(0.35f, 0.3f, 0.3f);
        p.alpha = Random(0.25f, 0.5f);
        p.fadein = 0.03f;
        p.rotation = Random(0.0f, lynxmath::PI*2.0f);
        p.rotationspeed = Random(-1.5f, 1.5f);
        AddParticle(p, Random(0.3f, 0.7f));
    }

    // Squirts: many drops with nearly the same direction, the fast ones ahead
    const int squirts = reduced ? 1 : 2 + (int)(2.0f*scale);
    for(int i=0;i<squirts;i++)
    {
        const vec3_t vel = dir*Random(4.0f, 14.0f) + RandomDir()*4.5f + vec3_t(0.0f, Random(1.0f, 6.0f), 0.0f);
        const int drops = 8 + rand()%8;
        for(int j=0;j<drops;j++)
        {
            particle_t p;
            p.layer = drop;
            p.origin = ownerpos + RandomDir()*0.08f;
            p.vel = vel*(0.35f + 0.65f*(j + 1)/drops) + RandomDir()*0.5f;
            p.drag = 0.4f;
            p.gravity = 28.0f;
            p.startsize = Random(0.05f, 0.16f);
            p.endsize = 0.04f;
            const float shade = Random(0.12f, 0.42f);
            p.startcolor = p.endcolor = vec3_t(shade, 0.02f*shade, 0.02f*shade);
            p.fadein = 0.01f;
            p.streak = 0.025f;
            AddParticle(p, Random(0.4f, 1.0f));
        }
    }
}

bool CParticleSystemBlood::GetDecal(decal_t* decal) const
{
    if(m_dir.AbsSquared() < 0.5f || (m_size < 1.0f && rand()%2))
        return false; // not after every single hit
    decal->type = decal_t::BLOOD;
    decal->normal = m_dir;
    decal->size = 1.2f + 1.2f*m_size;
    return true;
}

bool CParticleSystemBlood::GetWounds(wounds_t* wounds) const
{
    *wounds = m_wounds;
    return m_wounds.objid != 0 && m_wounds.dir.AbsSquared() > 0.5f;
}

bool CParticleSystemBlood::GetGibs(gibs_t* gibs) const
{
    gibs->dir = m_dir;
    gibs->count = m_bits;
    gibs->bits = true;
    return m_bits > 0;
}

CParticleSystemBlood::~CParticleSystemBlood(void)
{
}

std::string CParticleSystemBlood::GetConfigString(const vec3_t& dir, const float size,
                                                  const int victim, const int bullets, const bool headless, const int bits)
{
    std::string s = "";
    s += "dx=";
    s += CLynx::FloatToString(dir.x, 3);
    s += ",dy=";
    s += CLynx::FloatToString(dir.y, 3);
    s += ",dz=";
    s += CLynx::FloatToString(dir.z, 3);
    s += ",size=";
    s += CLynx::FloatToString(size, 2);

    if(victim && (bullets > 0 || headless))
    {
        s += ",obj=" + std::to_string(victim) + ",n=" + std::to_string(bullets);
        if(headless)
            s += ",head=1";
    }
    if(bits > 0)
        s += ",bits=" + std::to_string(bits);

    return s;
}


