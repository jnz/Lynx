#include "lynx.h"
#include <algorithm>
#include <stdio.h>
#include "BSPLevel.h"
#include "Casings.h"
#include "Frustum.h"

#define CASING_MAX_COUNT    80
#define CASING_LIFETIME     7.0f    // in s
#define CASING_FADE_TIME    0.5f
#define CASING_GRAVITY      32.0f
#define CASING_RADIUS       0.03f

void CCasings::Init(CResourceManager* resman)
{
    static const char* names[CASING_COUNT] = { "casing", "riflecasing", "shellcasing" };
    for(int i=0;i<CASING_COUNT;i++)
    {
        m_models[i] = resman->GetModel(CLynx::GetBaseDirModel() + names[i] + "/" + names[i] + ".md5mesh");
        if(!m_models[i])
            fprintf(stderr, "Failed to load the cartridge case %s\n", names[i]);
    }
}

void CCasings::Add(const vec3_t& pos, const vec3_t& vel, const quaternion_t& rot, const casing_type_t type)
{
    if(GetCount() >= CASING_MAX_COUNT)
        m_casings.erase(m_casings.begin()); // the oldest one
    casing_t casing;
    casing.pos = pos;
    casing.vel = vel;
    casing.rot = rot;
    casing.axis = vec3_t(CLynx::randfabs() - 0.5f, 1.0f, CLynx::randfabs() - 0.5f).Normalized();
    casing.speed = 14.0f + 16.0f*CLynx::randfabs();
    casing.lifetime = CASING_LIFETIME;
    casing.resting = false;
    casing.type = type;
    m_casings.push_back(casing);
}

void CCasings::Move(const float dt, const CBSPLevel* level)
{
    for(casing_t& casing : m_casings)
    {
        casing.lifetime -= dt;
        if(casing.resting)
            continue;
        casing.vel.y -= CASING_GRAVITY*dt;
        casing.rot = quaternion_t(casing.axis, casing.speed*dt)*casing.rot;
        casing.rot.Normalize();

        float time = dt;
        for(int i=0;i<3 && time > 0.0f;i++) // there might be more than one wall
        {
            bsp_sphere_trace_t trace;
            trace.start = casing.pos;
            trace.dir = casing.vel*time;
            trace.radius = CASING_RADIUS;
            level->TraceSphere(&trace);
            const float f = std::max(0.0f, std::min(trace.f, 1.0f));
            casing.pos += trace.dir*f;
            if(trace.f >= 1.0f)
                break;
            time *= 1.0f - f;
            const vec3_t normal = trace.p.m_n;
            casing.vel += normal*(std::max(-(casing.vel*normal), 0.0f)*1.4f);
            casing.vel *= 0.7f;
            casing.speed *= 0.7f;
            if(normal.y > 0.7f && casing.vel.AbsSquared() < 1.5f*1.5f)
            {
                // It lies on its side, the axis of the model is x
                const vec3_t dir = casing.rot.Vec3Multiply(vec3_t::xAxis);
                casing.rot = quaternion_t(vec3_t::yAxis, atan2f(-dir.z, dir.x));
                casing.resting = true;
                break;
            }
        }
        if(casing.pos.y < -500.0f) // out of the level
            casing.lifetime = 0.0f;
    }
    m_casings.erase(std::remove_if(m_casings.begin(), m_casings.end(),
                                   [](const casing_t& casing) { return casing.lifetime <= 0.0f; }), m_casings.end());
}

int CCasings::GetRestingCount() const
{
    return (int)std::count_if(m_casings.begin(), m_casings.end(), [](const casing_t& casing) { return casing.resting; });
}

void CCasings::Render(const render_pass_t& pass, const matrix_t& view, const CFrustum& frustum)
{
    if(m_casings.empty())
        return;
    pass.shader->Bind();
    for(const casing_t& casing : m_casings)
    {
        if(!m_models[casing.type] || !frustum.TestSphere(casing.pos, 0.1f))
            continue;
        matrix_t translation, rotation;
        translation.SetTranslation(casing.pos.x, casing.pos.y, casing.pos.z);
        casing.rot.ToMatrix(rotation);
        pass.shader->SetFade(1.0f - std::min(1.0f, casing.lifetime/CASING_FADE_TIME));
        m_models[casing.type]->Render(&m_states[casing.type], pass, view * translation * rotation);
        pass.shader->Bind();
    }
    pass.shader->SetFade(0.0f);
}
