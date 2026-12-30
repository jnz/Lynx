#include "ParticleSystemExplosion.h"
#include "math/mathconst.h"

CParticleSystemExplosion::CParticleSystemExplosion(const PROPERTYMAP& properties,
                                                   CResourceManager* resman,
                                                   const vec3_t& ownerpos)
{
    GetProperty(properties, "size", &m_size, 8.0f);
    const float scale = m_size/8.0f;

    const int smoke = AddLayer(resman, "smoke.tga", false);
    const int fire = AddLayer(resman, "fire.tga", true);
    const int glow = AddLayer(resman, "glow.tga", true);

    // Dark smoke, visible when the fire is gone
    for(int i=0;i<14;i++)
    {
        particle_t p;
        p.layer = smoke;
        const vec3_t dir = RandomDir();
        p.origin = ownerpos + dir*Random(0.3f, 1.2f)*scale;
        p.vel = dir*Random(2.0f, 7.0f)*scale;
        p.drag = 2.5f;
        p.gravity = -2.0f;
        p.startsize = Random(1.5f, 2.5f)*scale;
        p.endsize = Random(4.5f, 7.0f)*scale;
        p.startcolor = vec3_t(0.55f, 0.35f, 0.20f); // still lit by the fire
        p.endcolor = vec3_t(0.22f, 0.21f, 0.20f);
        p.alpha = Random(0.35f, 0.6f);
        p.fadein = 0.2f;
        p.rotation = Random(0.0f, lynxmath::PI*2.0f);
        p.rotationspeed = Random(-0.8f, 0.8f);
        AddParticle(p, Random(0.9f, 1.9f));
    }

    // Fireballs
    for(int i=0;i<18;i++)
    {
        particle_t p;
        p.layer = fire;
        const vec3_t dir = RandomDir();
        p.origin = ownerpos + dir*Random(0.0f, 0.8f)*scale;
        p.vel = dir*Random(4.0f, 14.0f)*scale;
        p.drag = 5.0f;
        p.gravity = -4.0f;
        p.startsize = Random(1.2f, 2.2f)*scale;
        p.endsize = Random(3.0f, 5.5f)*scale;
        p.startcolor = vec3_t(2.0f, 0.95f, 0.28f);
        p.endcolor = vec3_t(0.9f, 0.15f, 0.02f);
        p.alpha = 0.45f;
        p.fadein = 0.05f;
        p.rotation = Random(0.0f, lynxmath::PI*2.0f);
        p.rotationspeed = Random(-3.0f, 3.0f);
        AddParticle(p, Random(0.25f, 0.65f));
    }

    // Flash
    particle_t flash;
    flash.layer = glow;
    flash.origin = ownerpos;
    flash.startsize = 6.0f*scale;
    flash.endsize = 11.0f*scale;
    flash.startcolor = vec3_t(2.0f, 1.3f, 0.7f);
    flash.endcolor = vec3_t(1.5f, 0.6f, 0.2f);
    flash.alpha = 0.7f;
    flash.fadein = 0.01f;
    AddParticle(flash, 0.14f);

    // Sparks
    for(int i=0;i<36;i++)
    {
        particle_t p;
        p.layer = glow;
        const vec3_t dir = RandomDir();
        p.origin = ownerpos + dir*0.3f;
        p.vel = dir*Random(12.0f, 34.0f)*scale + vec3_t(0.0f, 5.0f, 0.0f);
        p.drag = 1.2f;
        p.gravity = 28.0f;
        p.startsize = p.endsize = Random(0.12f, 0.25f);
        p.startcolor = vec3_t(6.0f, 3.6f, 1.5f);
        p.endcolor = vec3_t(2.5f, 0.5f, 0.05f);
        p.fadein = 0.01f;
        p.streak = 0.045f;
        AddParticle(p, Random(0.35f, 1.0f));
    }
}

CParticleSystemExplosion::~CParticleSystemExplosion(void)
{

}

#define EXPL_WAVE_TIME      0.3f    // shock wave
#define EXPL_HOT_TIME       1.6f
#define EXPL_LIGHT_TIME     0.5f    // the light is visible a bit longer than the particle

bool CParticleSystemExplosion::GetDecal(decal_t* decal) const
{
    decal->type = decal_t::SCORCH;
    decal->normal = vec3_t::origin; // CDecals searches for the walls
    decal->size = m_size*0.75f;
    return true;
}

bool CParticleSystemExplosion::GetLight(const vec3_t& ownerpos, dynlight_t* light) const
{
    if(m_age >= EXPL_LIGHT_TIME)
        return false;

    // starts white-yellow, gets darker and more red
    const float f = 1.0f - m_age/EXPL_LIGHT_TIME;
    light->pos = ownerpos;
    light->color = vec3_t(2.2f*f, 1.5f*f*f, 0.8f*f*f*f);
    light->radius = m_size * 4.0f;
    return true;
}

void CParticleSystemExplosion::GetHaze(const vec3_t& ownerpos, std::vector<haze_t>& hazes) const
{
    const float wave = m_age/EXPL_WAVE_TIME;
    if(wave < 1.0f)
    {
        haze_t haze;
        haze.pos = ownerpos;
        haze.radius = haze.height = m_size*1.2f;
        haze.strength = 0.4f*(1.0f - wave);
        haze.front = 0.1f + 0.8f*sqrtf(wave);
        hazes.push_back(haze);
    }
    const float hot = m_age/EXPL_HOT_TIME;
    if(hot < 1.0f)
    {
        haze_t haze;
        haze.pos = ownerpos + vec3_t(0.0f, m_size*(0.1f + 0.25f*hot), 0.0f);
        haze.radius = haze.height = m_size*0.55f;
        haze.strength = 0.12f*(1.0f - hot);
        hazes.push_back(haze);
    }
}

std::string CParticleSystemExplosion::GetConfigString(const float size)
{
    std::string s = "";
    s += "size=";
    s += CLynx::FloatToString(size, 3);
    return s;
}

