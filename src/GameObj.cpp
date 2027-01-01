#include "GameObj.h"
#include <math.h> // atan2
#include <algorithm>
#include "ParticleSystemBlood.h"
#include "ParticleSystemDust.h"
#include "ParticleSystemExplosion.h"
#include "ParticleSystemMuzzle.h"
#include "ParticleSystemTrail.h"
#include "ParticleSystemRetro.h"
#include "ParticleSystemRocket.h"
#include "Gibs.h"

CGameObj::CGameObj(CWorld* world) : CObj(world)
{
    m_health = GAME_OBJ_BASE_HEALTH;
}

CGameObj::~CGameObj(void)
{
}

void CGameObj::DealDamage(int damage,
                          const vec3_t& hitpoint,
                          const vec3_t& dir,
                          CGameObj* dealer,
                          bool& killed_me)
{
    killed_me = (m_health > 0) && (m_health - damage <= 0);
    AddHealth(-damage);
}

quaternion_t CGameObj::TurnTo(const vec3_t& location) const
{
    const float dx = location.x - GetOrigin().x;
    const float dz = location.z - GetOrigin().z;
    const float riwi = atan2(dx, dz);
    return quaternion_t(vec3_t::yAxis, riwi+lynxmath::PI);
}

void CGameObj::Respawn(const vec3_t& location, const quaternion_t& rotation)
{
    SetOrigin(location);
    SetVel(vec3_t::origin);
    SetRot(rotation);
    SetHealth(GAME_OBJ_BASE_HEALTH);
}

void CGameObj::SpawnParticleBlood(const vec3_t& location, const vec3_t& dir, const float size,
                                  const int victim, const int bullets, const bool headless, const int bits)
{
    static const uint32_t BLOOD_LIFETIME = 1000; // ms

    CGameObj* blood = new CGameObj(GetWorld());
    blood->SetRadius(0.0f);
    blood->SetOrigin(location);
    blood->SetParticleSystem("blood|" + CParticleSystemBlood::GetConfigString(dir, size, victim, bullets, headless, bits));
    blood->m_think.AddFunc(new CThinkFuncRemoveMe(GetWorld()->GetLeveltime() + BLOOD_LIFETIME, GetWorld(), blood));
    blood->AddFlags(OBJ_FLAGS_NOGRAVITY);
    GetWorld()->AddObj(blood);
}

void CGameObj::SpawnParticleRetroBlood(const vec3_t& location, const vec3_t& dir)
{
    static const uint32_t RETRO_LIFETIME = 1700; // ms
    static const float RETRO_LENGTH = 14.0f; // m

    bsp_sphere_trace_t trace; // don't go through the wall
    trace.start = location;
    trace.dir = dir.Normalized()*RETRO_LENGTH;
    trace.radius = 0.01f;
    GetWorld()->GetBSP()->TraceSphere(&trace);

    CGameObj* blood = new CGameObj(GetWorld());
    blood->SetRadius(0.0f);
    blood->SetOrigin(location);
    blood->SetParticleSystem("retro|" + CParticleSystemRetro::GetConfigString(dir.Normalized(), RETRO_LENGTH*std::min(trace.f, 1.0f)));
    blood->m_think.AddFunc(new CThinkFuncRemoveMe(GetWorld()->GetLeveltime() + RETRO_LIFETIME, GetWorld(), blood));
    blood->AddFlags(OBJ_FLAGS_NOGRAVITY);
    GetWorld()->AddObj(blood);
}

void CGameObj::SpawnGibs(const vec3_t& location, const vec3_t& dir, const int count, const float speed)
{
    static const uint32_t GIBS_LIFETIME = 500; // ms, the client only needs to see it once

    CGameObj* gibs = new CGameObj(GetWorld());
    gibs->SetRadius(0.0f);
    gibs->SetOrigin(location);
    gibs->SetParticleSystem("gibs|" + CParticleSystemGibs::GetConfigString(dir.Normalized(), count, speed));
    gibs->m_think.AddFunc(new CThinkFuncRemoveMe(GetWorld()->GetLeveltime() + GIBS_LIFETIME, GetWorld(), gibs));
    gibs->AddFlags(OBJ_FLAGS_NOGRAVITY);
    GetWorld()->AddObj(gibs);
    CreateSoundObj(location, CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("gib%i.ogg", 3), 200);
}

void CGameObj::SpawnParticleDust(const vec3_t& location, const vec3_t& dir)
{
    static const uint32_t DUST_LIFETIME = 1100; // ms

    CGameObj* dust = new CGameObj(GetWorld());
    dust->SetRadius(0.0f);
    dust->SetOrigin(location);
    dust->SetParticleSystem("dust|" + CParticleSystemDust::GetConfigString(dir));
    dust->m_think.AddFunc(new CThinkFuncRemoveMe(GetWorld()->GetLeveltime() + DUST_LIFETIME, GetWorld(), dust));
    dust->AddFlags(OBJ_FLAGS_NOGRAVITY);
    dust->SetHiddenFor(m_effectowner);
    GetWorld()->AddObj(dust);
}

void CGameObj::SpawnParticleRocket(const vec3_t& location, const vec3_t& dir)
{
    static const uint32_t ROCKETTRAIL_LIFETIME = 500; // ms

    CGameObj* rockettrail = new CGameObj(GetWorld());
    rockettrail->SetRadius(0.0f);
    rockettrail->SetOrigin(location);
    rockettrail->SetParticleSystem("rock|" + CParticleSystemRocket::GetConfigString(dir));
    rockettrail->m_think.AddFunc(new CThinkFuncRemoveMe(GetWorld()->GetLeveltime() + ROCKETTRAIL_LIFETIME, GetWorld(), rockettrail));
    rockettrail->AddFlags(OBJ_FLAGS_NOGRAVITY);
    GetWorld()->AddObj(rockettrail);
}

void CGameObj::SpawnParticleMuzzle(const vec3_t& location, const vec3_t& dir, const int shooter)
{
    static const uint32_t MUZZLE_LIFETIME = 300; // ms

    CGameObj* muzzle = new CGameObj(GetWorld());
    muzzle->SetRadius(0.0f);
    muzzle->SetOrigin(location);
    muzzle->SetParticleSystem("muzz|" + CParticleSystemMuzzle::GetConfigString(dir, shooter));
    muzzle->m_think.AddFunc(new CThinkFuncRemoveMe(GetWorld()->GetLeveltime() + MUZZLE_LIFETIME, GetWorld(), muzzle));
    muzzle->AddFlags(OBJ_FLAGS_NOGRAVITY);
    muzzle->SetHiddenFor(m_effectowner);
    GetWorld()->AddObj(muzzle);
}

void CGameObj::SpawnParticleTrail(const vec3_t& start, const vec3_t& end, const float strength, const int shooter, const bool exact)
{
    static const uint32_t TRAIL_LIFETIME = 1500; // ms

    CGameObj* trail = new CGameObj(GetWorld());
    trail->SetRadius(0.0f);
    trail->SetOrigin(end);
    trail->SetParticleSystem("trail|" + CParticleSystemTrail::GetConfigString(end - start, strength, shooter, exact));
    trail->m_think.AddFunc(new CThinkFuncRemoveMe(GetWorld()->GetLeveltime() + TRAIL_LIFETIME, GetWorld(), trail));
    trail->AddFlags(OBJ_FLAGS_NOGRAVITY);
    trail->SetHiddenFor(m_effectowner);
    GetWorld()->AddObj(trail);
}

void CGameObj::SpawnParticleExplosion(const vec3_t& location, const float size)
{
    static const uint32_t EXPL_LIFETIME = 2000; // ms, as long as the smoke

    CGameObj* explosion = new CGameObj(GetWorld());
    explosion->SetRadius(0.0f);
    explosion->SetOrigin(location);
    explosion->SetParticleSystem("expl|" + CParticleSystemExplosion::GetConfigString(size));
    explosion->m_think.AddFunc(new CThinkFuncRemoveMe(GetWorld()->GetLeveltime() + EXPL_LIFETIME, GetWorld(), explosion));
    explosion->AddFlags(OBJ_FLAGS_NOGRAVITY);
    GetWorld()->AddObj(explosion);
}

int CGameObj::CreateSoundObj(const vec3_t& location, const std::string& soundpath, uint32_t lifetime)
{
    CGameObj* sound = new CGameObj(GetWorld());
    sound->SetRadius(0.0f);
    sound->SetOrigin(location);
    sound->m_think.AddFunc(new CThinkFuncRemoveMe(GetWorld()->GetLeveltime() + lifetime, GetWorld(), sound));
    sound->AddFlags(OBJ_FLAGS_GHOST | OBJ_FLAGS_NOGRAVITY);
    sound->SetResource(soundpath);
    sound->SetHiddenFor(m_effectowner);
    // Don't add it directly: we could be in the middle of a loop over all objects
    GetWorld()->AddObj(sound);
    return sound->GetID();
}

