#include "ParticleSystemMuzzle.h"
#include "math/mathconst.h"

#define MUZZLE_LIGHT_TIME   0.09f

CParticleSystemMuzzle::CParticleSystemMuzzle(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos)
{
    vec3_t dir;
    GetProperty(properties, "dx", &dir.x, 0);
    GetProperty(properties, "dy", &dir.y, 0);
    GetProperty(properties, "dz", &dir.z, -1.0f);
    dir.Normalize();
    float shooter;
    GetProperty(properties, "id", &shooter, 0.0f);
    m_shooter = (int)shooter;
    m_pos = ownerpos;
    m_dir = dir;
    m_taken = false;

    const int fire = AddLayer(resman, "fire.tga", true, 0.2f);

    for(int i=0;i<6;i++)
    {
        particle_t p;
        p.layer = fire;
        p.origin = ownerpos + dir*(0.12f*i);
        p.vel = dir*3.0f;
        p.startsize = 0.7f - 0.08f*i;
        p.endsize = p.startsize*1.4f;
        p.startcolor = vec3_t(3.5f, 2.2f, 0.9f);
        p.endcolor = vec3_t(1.5f, 0.5f, 0.1f);
        p.fadein = 0.01f;
        p.rotation = Random(0.0f, lynxmath::PI*2.0f);
        AddParticle(p, Random(0.05f, 0.09f));
    }
}

CParticleSystemMuzzle::~CParticleSystemMuzzle(void)
{
}

void CParticleSystemMuzzle::MoveTo(const vec3_t& pos)
{
    for(particle_t& p : m_particles)
        p.origin += pos - m_pos;
    m_pos = pos;
}

bool CParticleSystemMuzzle::TakeShot(vec3_t* dir)
{
    if(m_taken)
        return false;
    m_taken = true;
    *dir = m_dir;
    return true;
}

bool CParticleSystemMuzzle::GetLight(const vec3_t& ownerpos, dynlight_t* light) const
{
    if(m_age >= MUZZLE_LIGHT_TIME)
        return false;

    light->pos = m_pos;
    light->color = vec3_t(1.3f, 0.9f, 0.5f) * (1.0f - m_age/MUZZLE_LIGHT_TIME);
    light->radius = 20.0f;
    return true;
}

std::string CParticleSystemMuzzle::GetConfigString(const vec3_t& dir, const int shooter)
{
    return "dx=" + CLynx::FloatToString(dir.x, 4) +
          ",dy=" + CLynx::FloatToString(dir.y, 4) +
          ",dz=" + CLynx::FloatToString(dir.z, 4) +
          ",id=" + std::to_string(shooter);
}
