#include "ParticleSystemDust.h"
#include "math/mathconst.h"

CParticleSystemDust::CParticleSystemDust(const PROPERTYMAP& properties,
                                         CResourceManager* resman,
                                         const vec3_t& ownerpos)
{
    vec3_t dir; // away from the wall
    GetProperty(properties, "dx", &dir.x, 0);
    GetProperty(properties, "dy", &dir.y, 0);
    GetProperty(properties, "dz", &dir.z, -1.0f);
    dir.Normalize();
    m_dir = dir;

    m_dust = AddLayer(resman, "smoke.tga", false, 0.2f);
    m_splinter = AddLayer(resman, "dot.tga", false, 0.02f);
    m_glow = AddLayer(resman, "glow.tga", true, 0.05f);
    SetSizeLimit(m_glow, 0.003f, 1.0f); // a spark can be seen from far away
}

// Metal: a lot of sparks. Stone: dust and a few sparks. Wood: only splinters
void CParticleSystemDust::HitSurface(const vec3_t& ownerpos, const surface_t surface, const float floor)
{
    const bool metal = surface == SURFACE_METAL, wood = surface == SURFACE_WOOD;

    for(int i=0;i<(metal ? 3 : wood ? 6 : 9);i++)
    {
        particle_t p;
        p.layer = m_dust;
        p.origin = ownerpos + m_dir*0.1f;
        p.vel = m_dir*Random(1.5f, 9.0f) + RandomDir()*1.8f;
        p.drag = 5.0f;
        p.gravity = 1.0f;
        p.startsize = 0.25f;
        p.endsize = Random(1.2f, 2.4f)*(metal ? 0.6f : 1.0f);
        p.startcolor = wood ? vec3_t(0.85f, 0.68f, 0.48f) : vec3_t(1.25f, 1.18f, 1.05f);
        p.endcolor = wood ? vec3_t(0.70f, 0.58f, 0.44f) : vec3_t(1.0f, 0.95f, 0.88f);
        p.alpha = Random(0.5f, 0.8f)*(metal ? 0.6f : 1.0f);
        p.fadein = 0.05f;
        p.rotation = Random(0.0f, lynxmath::PI*2.0f);
        p.rotationspeed = Random(-1.5f, 1.5f);
        AddParticle(p, Random(0.4f, 1.0f));
    }

    for(int i=0;i<(wood ? 12 : 0);i++) // splinters
    {
        particle_t p;
        p.layer = m_splinter;
        p.origin = ownerpos + m_dir*0.05f;
        p.vel = (m_dir + RandomDir()*0.7f)*Random(3.0f, 9.0f);
        p.drag = 1.0f;
        p.gravity = 25.0f;
        p.startsize = p.endsize = Random(0.03f, 0.05f);
        p.startcolor = p.endcolor = vec3_t(0.50f, 0.36f, 0.22f)*Random(0.6f, 1.3f);
        p.fadein = 0.01f;
        p.streak = 0.02f;
        p.bounce = 0.25f;
        p.floor = floor + 0.03f;
        AddParticle(p, Random(0.5f, 1.0f));
    }

    for(int i=0;i<(metal ? 30 : wood ? 0 : 8);i++) // sparks
    {
        particle_t p;
        p.layer = m_glow;
        p.origin = ownerpos + m_dir*0.05f;
        p.vel = (m_dir + RandomDir()*0.9f)*Random(5.0f, metal ? 19.0f : 13.0f);
        p.drag = 1.5f;
        p.gravity = 25.0f;
        p.startsize = Random(0.09f, 0.18f);
        p.endsize = 0.05f;
        p.startcolor = vec3_t(6.0f, 4.0f, 2.0f); // it cools down
        p.endcolor = vec3_t(2.0f, 0.5f, 0.05f);
        p.fadein = 0.01f;
        p.streak = 0.035f;
        p.bounce = 0.45f;
        p.floor = floor + 0.04f;
        AddParticle(p, metal ? Random(0.25f, 0.95f) : Random(0.15f, 0.45f));
    }

    if(wood)
        return;
    particle_t flash;
    flash.layer = m_glow;
    flash.origin = ownerpos + m_dir*0.1f;
    flash.startsize = flash.endsize = metal ? 1.7f : 1.2f;
    flash.startcolor = flash.endcolor = vec3_t(2.5f, 1.8f, 1.0f);
    flash.fadein = 0.01f;
    AddParticle(flash, 0.08f);
}

CParticleSystemDust::~CParticleSystemDust(void)
{
}

bool CParticleSystemDust::GetDecal(decal_t* decal) const
{
    decal->type = decal_t::BULLETHOLE;
    decal->normal = m_dir;
    decal->size = 0.54f;
    return true;
}

std::string CParticleSystemDust::GetConfigString(const vec3_t& dir)
{
    std::string s = "";
    s += "dx=";
    s += CLynx::FloatToString(dir.x, 4);
    s += ",dy=";
    s += CLynx::FloatToString(dir.y, 4);
    s += ",dz=";
    s += CLynx::FloatToString(dir.z, 4);

    return s;
}


