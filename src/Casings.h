#pragma once

#include "ParticleSystem.h"
#include "ModelMD5.h"
#include "Weapon.h"
#include <vector>

class CBSPLevel;
struct CFrustum;

// Empty cartridge cases of our own weapon. They only exist on the client.
class CCasings
{
public:
    CCasings() : m_models() {}
    void Init(CResourceManager* resman);
    void Add(const vec3_t& pos, const vec3_t& vel, const quaternion_t& rot, const casing_type_t type=CASING_PISTOL);
    void Move(const float dt, const CBSPLevel* level);
    void Render(const render_pass_t& pass, const matrix_t& view, const CFrustum& frustum);
    int  GetCount() const { return (int)m_casings.size(); }
    int  GetRestingCount() const;

private:
    struct casing_t
    {
        vec3_t  pos, vel;
        quaternion_t rot;
        vec3_t  axis;       // rotation
        float   speed;      // in rad/s
        float   lifetime;   // in s
        bool    resting;
        casing_type_t type;
    };
    std::vector<casing_t> m_casings;
    CModel*     m_models[CASING_COUNT];
    md5_state_t m_states[CASING_COUNT];
};
