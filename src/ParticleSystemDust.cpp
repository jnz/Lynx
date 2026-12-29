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

    const int dust = AddLayer(resman, "smoke.tga", false, 0.2f);
    const int glow = AddLayer(resman, "glow.tga", true, 0.05f);

    for(int i=0;i<9;i++)
    {
        particle_t p;
        p.layer = dust;
        p.origin = ownerpos + dir*0.1f;
        p.vel = dir*Random(1.5f, 9.0f) + RandomDir()*1.8f;
        p.drag = 5.0f;
        p.gravity = 1.0f;
        p.startsize = 0.25f;
        p.endsize = Random(1.2f, 2.4f);
        p.startcolor = vec3_t(1.25f, 1.18f, 1.05f);
        p.endcolor = vec3_t(1.0f, 0.95f, 0.88f);
        p.alpha = Random(0.5f, 0.8f);
        p.fadein = 0.05f;
        p.rotation = Random(0.0f, lynxmath::PI*2.0f);
        p.rotationspeed = Random(-1.5f, 1.5f);
        AddParticle(p, Random(0.4f, 1.0f));
    }

    for(int i=0;i<16;i++) // sparks
    {
        particle_t p;
        p.layer = glow;
        p.origin = ownerpos + dir*0.05f;
        p.vel = (dir + RandomDir()*0.8f)*Random(6.0f, 16.0f);
        p.drag = 1.5f;
        p.gravity = 25.0f;
        p.startsize = p.endsize = Random(0.12f, 0.22f);
        p.startcolor = vec3_t(5.0f, 3.2f, 1.5f);
        p.endcolor = vec3_t(2.0f, 0.5f, 0.05f);
        p.fadein = 0.01f;
        p.streak = 0.04f;
        AddParticle(p, Random(0.15f, 0.45f));
    }

    particle_t flash;
    flash.layer = glow;
    flash.origin = ownerpos + dir*0.1f;
    flash.startsize = flash.endsize = 1.6f;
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
    decal->size = 0.9f;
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


