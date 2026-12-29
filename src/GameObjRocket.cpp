#include "GameObjRocket.h"
#include "ParticleSystemRocket.h"

#define EXPLOSION_SIZE      8.0f

CGameObjRocket::CGameObjRocket(CWorld* world) : CGameObjProjectile(world)
{
    SetResource(CLynx::GetBaseDirModel() + "rocket/rocket.md5mesh");
    SetAnimation(ANIMATION_NONE);
    AddFlags(OBJ_FLAGS_NOGRAVITY); // move in a straight line through the world
    // attach a nice smoke trail particle system to the rocket
    SetParticleSystem("rock|" + CParticleSystemRocket::GetConfigString(vec3_t(0.0f, 0.0f, 0.0f)));
}

void CGameObjRocket::OnHitWall(const vec3_t& location, const vec3_t& normal)
{
    bsp_sphere_trace_t trace;
    trace.start = location;
    trace.dir = normal*(-2.0f*GetRadius());
    trace.radius = 0.01f;
    GetWorld()->GetBSP()->TraceSphere(&trace);
    if(trace.f < 1.0f && trace.sky) // it is gone
        FadeOut();
    else
        Explode(location, normal, EXPLOSION_SIZE);
}

void CGameObjRocket::OnHitObj(const vec3_t& location, CGameObj* obj)
{
    Explode(location, vec3_t::origin, EXPLOSION_SIZE);
}
