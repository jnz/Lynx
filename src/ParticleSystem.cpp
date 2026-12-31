#include "ParticleSystem.h"
#include "ParticleSystemBlood.h"
#include "ParticleSystemDust.h"
#include "ParticleSystemExplosion.h"
#include "ParticleSystemGlow.h"
#include "ParticleSystemFire.h"
#include "ParticleSystemFlare.h"
#include "ParticleSystemRetro.h"
#include "ParticleSystemRocket.h"
#include "ParticleSystemMuzzle.h"
#include "ParticleSystemTrail.h"
#include "Draw.h"
#include "Gibs.h"
#include <sstream>
#include "math/mathconst.h"
#include <math.h>
#include <algorithm>

CParticleSystem::CParticleSystem(void)
{
    m_age = 0.0f;
    m_decaltaken = false;
    m_gibstaken = false;
    m_woundstaken = false;
}

CParticleSystem::~CParticleSystem(void)
{
}

bool CParticleSystem::TakeDecal(const vec3_t& ownerpos, decal_t* decal)
{
    if(m_decaltaken)
        return false;
    m_decaltaken = true;
    decal->pos = ownerpos;
    return GetDecal(decal);
}

bool CParticleSystem::TakeGibs(gibs_t* gibs)
{
    if(m_gibstaken)
        return false;
    m_gibstaken = true;
    return GetGibs(gibs);
}

bool CParticleSystem::TakeWounds(wounds_t* wounds)
{
    if(m_woundstaken)
        return false;
    m_woundstaken = true;
    return GetWounds(wounds);
}

int CParticleSystem::AddLayer(CResourceManager* resman, const std::string& texture, const bool additive, const float softdistance)
{
    particle_layer_t layer;
    layer.texture = resman->GetTexture(CLynx::GetBaseDirFX() + texture);
    layer.additive = additive;
    layer.softdistance = softdistance;
    layer.minsize = layer.maxsize = 0.0f;
    m_layers.push_back(layer);
    return (int)m_layers.size() - 1;
}

void CParticleSystem::SetSizeLimit(const int layer, const float minsize, const float maxsize)
{
    m_layers[layer].minsize = minsize;
    m_layers[layer].maxsize = maxsize;
}

void CParticleSystem::AddParticle(const particle_t& p, const float lifetime)
{
    m_particles.push_back(p);
    m_particles.back().lifetime = m_particles.back().totallifetime = lifetime;
}

float CParticleSystem::Random(const float min, const float max)
{
    return min + (max - min)*CLynx::randfabs();
}

vec3_t CParticleSystem::RandomDir()
{
    vec3_t v;
    do
        v = vec3_t::rand(1.0f, 1.0f, 1.0f);
    while(v.AbsSquared() > 1.0f || v.AbsSquared() < 0.01f);
    return v.Normalized();
}

void CParticleSystem::Render(const vec3_t& side, const vec3_t& up, const vec3_t& campos)
{
    for(size_t layer=0;layer<m_layers.size();layer++)
    {
        for(size_t i=0;i<m_particles.size();i++)
        {
            const particle_t& p = m_particles[i];
            if(p.layer != (int)layer)
                continue;

            const float f = 1.0f - p.lifetime/p.totallifetime; // 0..1
            float size = p.startsize + (p.endsize - p.startsize)*sqrtf(f); // fast at the beginning
            if(m_layers[layer].maxsize > 0.0f)
            {
                const float dist = (campos - p.origin).Abs();
                size = std::max(m_layers[layer].minsize*dist, std::min(size, m_layers[layer].maxsize*dist));
            }
            size *= 0.5f;
            const vec3_t c = vec3_t::Lerp(p.startcolor, p.endcolor, f);
            const float a = p.alpha * (f < p.fadein ? f/p.fadein : (1.0f - f)/(1.0f - p.fadein));

            vec3_t X, Y;
            const vec3_t across = (campos - p.origin) ^ p.vel; // the front side has to face the camera
            if(p.streak > 0.0f && across.AbsSquared() > 0.0001f)
            {
                X = p.vel*p.streak*0.5f + p.vel.Normalized()*size;
                Y = across.Normalized()*size;
            }
            else
            {
                const float s = sinf(p.rotation)*size;
                const float co = cosf(p.rotation)*size;
                X = co*side + s*up;
                Y = co*up - s*side;
            }

            const vec3_t& o = p.origin;
            const draw_vertex_t quad[4] = {
                { o + X + Y, 1.0f, 1.0f, {c.x, c.y, c.z, a} },
                { o - X + Y, 0.0f, 1.0f, {c.x, c.y, c.z, a} },
                { o - X - Y, 0.0f, 0.0f, {c.x, c.y, c.z, a} },
                { o + X - Y, 1.0f, 0.0f, {c.x, c.y, c.z, a} } };
            CDraw::AddQuad(quad);
        }
        CDraw::SetAdditive(m_layers[layer].additive);
        CDraw::SetSoftDistance(m_layers[layer].softdistance);
        CDraw::Flush(m_layers[layer].texture);
    }
}

void CParticleSystem::Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit)
{
    m_age += dt;

    size_t alive = 0;
    for(size_t i=0;i<m_particles.size();i++)
    {
        particle_t p = m_particles[i];
        p.lifetime -= dt;
        if(p.lifetime <= 0.0f)
            continue;

        p.vel.y -= p.gravity*dt;
        p.vel *= expf(-p.drag*dt);
        p.origin += p.vel*dt;
        if(p.bounce > 0.0f && p.origin.y < p.floor && p.vel.y < 0.0f)
        {
            p.origin.y = p.floor;
            p.vel = vec3_t(p.vel.x*0.7f, -p.vel.y*p.bounce, p.vel.z*0.7f);
        }
        p.rotation += p.rotationspeed*dt;
        m_particles[alive++] = p;
    }
    m_particles.resize(alive);
}

CParticleSystem* CParticleSystem::CreateSystem(std::string systemname,
                                               const PROPERTYMAP& properties,
                                               CResourceManager* resman,
                                               const vec3_t& ownerpos)
{
    if(systemname == "blood")
    {
        return new CParticleSystemBlood(properties, resman, ownerpos);
    }
    else if(systemname == "dust")
    {
        return new CParticleSystemDust(properties, resman, ownerpos);
    }
    else if(systemname == "expl")
    {
        return new CParticleSystemExplosion(properties, resman, ownerpos);
    }
    else if(systemname == "fire")
    {
        return new CParticleSystemFire(properties, resman, ownerpos);
    }
    else if(systemname == "flare")
    {
        return new CParticleSystemFlare(properties, resman, ownerpos);
    }
    else if(systemname == "glow")
    {
        return new CParticleSystemGlow(properties, resman, ownerpos);
    }
    else if(systemname == "rock")
    {
        return new CParticleSystemRocket(properties, resman, ownerpos);
    }
    else if(systemname == "retro")
    {
        return new CParticleSystemRetro(properties, resman, ownerpos);
    }
    else if(systemname == "gibs")
    {
        return new CParticleSystemGibs(properties, resman, ownerpos);
    }
    else if(systemname == "muzz")
    {
        return new CParticleSystemMuzzle(properties, resman, ownerpos);
    }
    else if(systemname == "trail")
    {
        return new CParticleSystemTrail(properties, resman, ownerpos);
    }
    fprintf(stderr, "Unknown particle system: %s\n", systemname.c_str());
    assert(0);
    return NULL;
}

bool CParticleSystem::GetProperty(const PROPERTYMAP& properties, std::string key, float* f, const float default_value)
{
    PROPERTYMAP::const_iterator iter = properties.find(key);
    if(iter == properties.end())
    {
        *f = default_value;
        return false;
    }
    *f = iter->second;
    return true;
}

void CParticleSystem::SetPropertyMap(const std::string& config, PROPERTYMAP& properties)
{
    if(config.size() < 1)
        return;

    std::istringstream iss(config);
    std::string token;
    while(getline(iss, token, ','))
    {
        std::istringstream iss2(token);
        std::string key;
        std::string value;
        if(getline(iss2, key, '=') && getline(iss2, value, '='))
        {
            std::stringstream floatconv(value);
            float f;
            if(floatconv >> f)
            {
                properties[key] = f;
            }
            else
            {
                assert(0); // something is wrong in the config string
            }
        }
        else
        {
            assert(0); // something is wrong in the config string
        }
    }
}

