#include "lynx.h"
#include <GL/glew.h>
#include <math.h>
#include <algorithm>
#include "BSPLevel.h"
#include "Coals.h"
#include "Decals.h"
#include "math/mathconst.h"
#include "Rain.h"
#include "ResourceManager.h"

#define COAL_SIZE       3.4f    // of the glowing area around one flame
#define COAL_LIFE_MIN   9.0f    // in [s], after the last flame
#define COAL_LIFE_MAX   26.0f
#define HEAT_UP_TIME    1.5f
#define RAIN_LIFE       2.5f    // so much faster they go out
#define SMOKE_INTERVAL  1.6f    // for each coal
#define MAX_COALS       200     // more than 14 fires at the same time

void CCoals::Init(CResourceManager* resman)
{
    m_layers.clear();
    m_smoke = AddLayer(resman, "smoke.tga", false);
    m_sparks = AddLayer(resman, "glow.tga", true, 0.1f);
}

void CCoals::Add(const CBSPLevel* level, const decal_t& fire)
{
    if(!level->IsLoaded())
        return;
    for(const vec3_t& place : fire.places)
    {
        coal_t coal;
        coal.pos = fire.pos + place;
        coal.outside = CRain::IsOpenSky(level, coal.pos + vec3_t(0.0f, 0.3f, 0.0f));
        coal.age = 0.0f;
        coal.burntime = fire.time;
        coal.smoke = Random(0.0f, SMOKE_INTERVAL);
        const float life = Random(COAL_LIFE_MIN, COAL_LIFE_MAX);
        for(int i=0;i<LAYERS;i++)
        {
            coal.life[i] = life*(1.0f - 0.28f*i);
            coal.phase[i] = Random(0.0f, 2.0f*lynxmath::PI);
            CDecals::Project(level, coal.pos, vec3_t::yAxis, COAL_SIZE*Random(0.8f, 1.2f), &coal.vertices[i]);
            const int cell = std::min((int)Random(0.0f, 4.0f), 3); // fx/coals.png has 2x2 pictures
            for(draw_vertex_t& v : coal.vertices[i])
            {
                v.u = 0.5f*(v.u + (float)(cell%2));
                v.v = 0.5f*(v.v + (float)(cell/2));
            }
        }
        if(!coal.vertices[0].empty())
            m_coals.push_back(coal);
    }
    while(m_coals.size() > MAX_COALS)
        m_coals.pop_front();
}

float CCoals::GetHeat(const coal_t& coal, const int layer)
{
    if(coal.age < coal.burntime)
        return std::min(1.0f, coal.age/HEAT_UP_TIME);
    return std::max(0.0f, 1.0f - (coal.age - coal.burntime)/coal.life[layer]);
}

float CCoals::GetHeat() const
{
    float heat = 0.0f;
    for(const coal_t& coal : m_coals)
        heat = std::max(heat, GetHeat(coal, 0)); // the first layer glows longer than the others
    return heat;
}

void CCoals::Update(const float dt, const uint32_t ticks, const vec3_t& ownerpos, const bool emit)
{
    CParticleSystem::Update(dt, ticks, ownerpos, emit);
    for(std::list<coal_t>::iterator iter=m_coals.begin();iter!=m_coals.end();)
    {
        coal_t& coal = *iter;
        const float rain = coal.outside ? m_rain : 0.0f;
        coal.age += coal.age < coal.burntime ? dt : dt*(1.0f + RAIN_LIFE*rain);
        const float heat = GetHeat(coal, 0);
        if(coal.age > coal.burntime && heat <= 0.0f)
        {
            iter = m_coals.erase(iter);
            continue;
        }
        iter++;
        if(!emit || coal.age < coal.burntime) // the flames have their own smoke
            continue;
        coal.smoke -= dt;
        if(coal.smoke > 0.0f)
            continue;
        coal.smoke = SMOKE_INTERVAL*Random(0.6f, 1.4f)*(1.5f - 0.5f*heat)/(1.0f + 1.5f*rain); // with steam

        particle_t p;
        p.layer = m_smoke;
        p.origin = coal.pos + vec3_t(Random(-0.9f, 0.9f), 0.2f, Random(-0.9f, 0.9f));
        p.vel = vec3_t(Random(-0.25f, 0.25f), Random(0.9f, 1.6f), Random(-0.25f, 0.25f));
        p.gravity = -0.2f;
        p.drag = 0.3f;
        p.startsize = 0.5f;
        p.endsize = Random(2.0f, 3.2f);
        p.startcolor = vec3_t(0.20f, 0.18f, 0.17f) + vec3_t(0.18f, 0.20f, 0.21f)*rain;
        p.endcolor = vec3_t(0.13f, 0.13f, 0.13f) + vec3_t(0.12f, 0.13f, 0.14f)*rain;
        p.alpha = 0.10f + 0.12f*heat;
        p.fadein = 0.25f;
        p.rotation = Random(0.0f, 2.0f*lynxmath::PI);
        p.rotationspeed = Random(-0.4f, 0.4f);
        AddParticle(p, Random(2.2f, 3.6f));

        if(Random(0.0f, 1.0f) < 0.45f*heat)
        {
            p.layer = m_sparks;
            p.vel = vec3_t(Random(-0.8f, 0.8f), Random(1.5f, 3.5f), Random(-0.8f, 0.8f));
            p.gravity = 0.6f;
            p.startsize = p.endsize = 0.07f;
            p.startcolor = vec3_t(4.0f, 1.8f, 0.5f);
            p.endcolor = vec3_t(1.6f, 0.3f, 0.04f);
            p.alpha = 1.0f;
            p.fadein = 0.05f;
            AddParticle(p, Random(0.8f, 1.8f));
        }
    }
}

void CCoals::RenderGlow(const CBSPLevel* level, CResourceManager* resman)
{
    if(m_level != level->GetFilename())
    {
        m_coals.clear();
        m_particles.clear();
        m_level = level->GetFilename();
    }
    if(m_coals.empty())
        return;
    glDepthMask(false);
    glEnable(GL_POLYGON_OFFSET_FILL); // in front of the floor
    glPolygonOffset(-1.0f, -2.0f);
    CDraw::SetAdditive(true);
    for(const coal_t& coal : m_coals)
        for(int i=0;i<LAYERS;i++)
        {
            const float heat = GetHeat(coal, i);
            if(heat <= 0.0f)
                continue;
            // A light wind: brighter and darker again
            const float wind = 0.78f + 0.15f*sinf(1.3f*coal.age + coal.phase[i]) + 0.07f*sinf(4.1f*coal.age + 2.0f*coal.phase[i]);
            const float color[4] = { 0.5f + 1.7f*heat, 0.05f + 0.75f*heat*heat, 0.16f*heat*heat*heat, 0.62f*wind*sqrtf(heat) };
            const std::vector<draw_vertex_t>& vertices = coal.vertices[i];
            for(size_t j=0;j+2<vertices.size();j+=3)
            {
                draw_vertex_t v[3] = { vertices[j], vertices[j+1], vertices[j+2] };
                for(draw_vertex_t& corner : v)
                    std::copy(color, color + 4, corner.color);
                CDraw::AddTriangle(v[0], v[1], v[2]);
            }
        }
    CDraw::Flush(resman->GetTexture(CLynx::GetBaseDirFX() + "coals.png"));
    CDraw::SetAdditive(false);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(0.0f, 0.0f);
    glDepthMask(true);
}
