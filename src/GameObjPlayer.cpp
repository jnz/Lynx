#include <algorithm>
#include <math.h>
#include "GameObjPlayer.h"
#include "GameObjZombie.h"
#include "GameObjRocket.h"
#include "GameObjThrown.h"
#include "GameObjItem.h"

#define MEDKIT_HEALTH       50
#define PILLS_HEALTH        30
#define PILLS_STAY          10   // of it, the rest goes away
#define PILLS_INTERVAL      2000 // ms, then one point of it is gone
#define THROW_PAUSE         700     // ms
#define REVIVE_TIME         1500    // ms, the animation of the defibrillator has the same time
#define REVIVE_SHOW         350     // ms
#define REVIVE_HEALTH       50
#define REVIVE_PROTECT      2000    // ms, time to get away
#define REVIVE_DIST         5.5f    // m
#define SHOCK_DIST          8.0f    // m, zombies are thrown back
#define SHOCK_SPEED         16.0f
#define SHOCK_TIME          1200    // ms
#define MAX_DUST_PER_SHOT   8
#define RELOAD_SOUND_TIME   450     // ms before the end of the reload: the new magazine

CGameObjPlayer::CGameObjPlayer(CWorld* world) : CGameObj(world)
{
    m_shotdone = m_firedown = false;
    m_clickend = m_sidearmaim = m_holstertime = m_otherfire = 0;
    m_lastweapon = WEAPON_MP5;
    m_nextfire = 0;
    m_burststart = 0;
    m_reloadend = 0;
    m_reloadsounds = 0;
    m_zoom = false;
    m_nextthrow = 0;
    m_defib = m_usekey = m_usedone = false;
    m_temphealth = m_faded = 0;
    m_nextfade = 0;
    m_revivetarget = 0;
    m_revivestart = m_reviveshow = m_downend = m_helptime = m_protected = 0;
    for(int i=0;i<THROW_COUNT;i++)
        m_throwdone[i] = false;

    m_clientid = -1;
    m_reflected = false;
    m_gamelogic = NULL;
    m_weapon = WEAPON_NONE;
    m_godmode = false;
    ResetWeapons();
}

CGameObjPlayer::~CGameObjPlayer(void)
{

}

void CGameObjPlayer::SetClientID(CGameLogic* logic, int clientid)
{
    m_gamelogic = logic;
    m_clientid = clientid;
}

bool CGameObjPlayer::IsClient()
{
    return GetClientID() != -1;
}

CClientInfo* CGameObjPlayer::GetClient()
{
    if(!IsClient() || m_gamelogic == NULL)
        return NULL;

    assert(m_gamelogic->GetServer());
    CClientInfo* client = m_gamelogic->GetServer()->GetClient(GetClientID());
    assert(client);
    return client;
}

// Weapon stuff

void CGameObjPlayer::ActivateWeapon(weapon_type_t type)
{
    if(m_weapon == type || IsDead() || !HasWeapon(type))
        return;

    const uint32_t now = GetWorld()->GetLeveltime();
    const bool fromsidearm = GetWeapon()->IsSidearm();
    if(!fromsidearm)
        m_lastweapon = m_weapon;
    m_weapon = type;
    SetWeaponType(type); // the others can see it
    m_reloadend = 0;
    m_zoom = false;
    m_clickend = m_sidearmaim = 0;
    if(fromsidearm)
        m_holstertime = now;
    // Changing the weapon is not a way to shoot faster. Only the sidearm doesn't have
    // to wait, but the other weapon still has to when it comes back.
    if(GetWeapon()->IsSidearm())
    {
        m_otherfire = m_nextfire;
        m_nextfire = now + GetWeapon()->raisetime;
        if(now - m_holstertime >= SIDEARM_HOLSTER_TIME)
        {
            const int missing = GetWeapon()->clip - m_clip[type];
            int& reserve = m_reserve[weapon_t::GetAmmoType(type)];
            const int count = reserve < 0 ? missing : std::min(missing, reserve);
            m_clip[type] += count;
            if(reserve >= 0)
                reserve -= count;
        }
    }
    else
        m_nextfire = std::max(fromsidearm ? std::max(m_nextfire, m_otherfire) : m_nextfire, now + GetWeapon()->raisetime);
    UpdateHUD();
}

void CGameObjPlayer::SwitchWeapon(const int step)
{
    const int count = WEAPON_COUNT - 1; // without WEAPON_NONE
    int type = m_weapon;
    do
        type = (type - 1 + step + count) % count + 1;
    while(!HasWeapon(type) && type != m_weapon);
    ActivateWeapon((weapon_type_t)type);
}

void CGameObjPlayer::SwitchSidearm()
{
    if(!GetWeapon()->IsSidearm())
    {
        ActivateWeapon(WEAPON_PISTOL);
        return;
    }
    int type = m_lastweapon;
    for(int i=WEAPON_NONE+1;i<WEAPON_COUNT && !HasWeapon(type);i++) // we have lost it
        if(!weapon_t::Get(i)->IsSidearm())
            type = i;
    ActivateWeapon((weapon_type_t)type);
}

void CGameObjPlayer::ResetWeapons()
{
    for(int i=0;i<WEAPON_COUNT;i++)
        m_owned[i] = i == WEAPON_PISTOL || i == WEAPON_MP5;
    if(m_weapon != WEAPON_NONE && !HasWeapon(m_weapon))
        m_weapon = WEAPON_MP5;
    SetWeaponType(m_weapon);
    m_defib = false;
    for(int i=0;i<THROW_COUNT;i++)
        m_throwables[i] = 0;
    RefillAmmo();
}

void CGameObjPlayer::GiveAllWeapons()
{
    for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
        m_owned[i] = true;
    RefillAmmo();
    for(int i=0;i<THROW_COUNT;i++)
        m_throwables[i] = throwable_t::Get(i)->max;
    m_defib = true;
    UpdateHUD();
}

void CGameObjPlayer::RefillAmmo()
{
    for(int i=0;i<WEAPON_COUNT;i++)
    {
        m_clip[i] = weapon_t::Get(i)->clip;
        m_reserve[i] = weapon_t::Get(i)->reserve;
    }
    for(int i=0;i<THROW_COUNT;i++)
        if(throwable_t::Get(i)->supply)
            m_throwables[i] = throwable_t::Get(i)->max;
    m_reloadend = 0;
}

bool CGameObjPlayer::UsesAmmo(const weapon_type_t type) const
{
    for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
        if(HasWeapon(i) && weapon_t::GetAmmoType(i) == type)
            return true;
    return false;
}

bool CGameObjPlayer::GiveAmmo(const weapon_type_t type, int& left)
{
    if(!UsesAmmo(type) || m_reserve[type] < 0)
        return false;
    const int count = std::min(weapon_t::Get(type)->reserve - m_reserve[type], left);
    if(count <= 0)
        return false;
    m_reserve[type] += count;
    left -= count;
    UpdateHUD();
    if(GetClient())
        GetClient()->hud.supplied++;
    return true;
}

bool CGameObjPlayer::GiveWeapon(const weapon_type_t type)
{
    if(HasWeapon(type)) // ammo is only in the boxes
        return false;
    const weapon_type_t ammo = weapon_t::GetAmmoType(type);
    const int max = weapon_t::Get(ammo)->reserve;
    m_reserve[ammo] = std::min(max, (UsesAmmo(ammo) ? m_reserve[ammo] : 0) + max/2);
    m_owned[type] = true;
    m_clip[type] = weapon_t::Get(type)->clip;
    UpdateHUD();
    if(GetClient())
        GetClient()->hud.supplied++;
    return true;
}

bool CGameObjPlayer::GiveThrowable(const throw_type_t type)
{
    if(IsDead() || m_throwables[type] >= throwable_t::Get(type)->max)
        return false;
    m_throwables[type]++;
    UpdateHUD();
    if(GetClient() && throwable_t::Get(type)->supply)
        GetClient()->hud.supplied++;
    return true;
}

bool CGameObjPlayer::GiveDefib()
{
    if(IsDead() || m_defib)
        return false;
    m_defib = true;
    UpdateHUD();
    return true;
}

bool CGameObjPlayer::GiveHealth()
{
    if(!Heal(MEDKIT_HEALTH))
        return false;
    UpdateHUD();
    if(GetClient())
        GetClient()->hud.healed++;
    return true;
}

bool CGameObjPlayer::Heal(const int amount)
{
    const int temp = GetTempHealth(), real = GetHealth() - temp;
    if(IsDead() || amount <= 0 || real >= GAME_OBJ_BASE_HEALTH)
        return false;
    const int healed = std::min(GAME_OBJ_BASE_HEALTH, real + amount);
    m_temphealth = std::min(temp, GAME_OBJ_BASE_HEALTH - healed);
    SetHealth(healed + m_temphealth);
    return true;
}

bool CGameObjPlayer::GivePainkillers()
{
    const int more = std::min(PILLS_HEALTH, GAME_OBJ_BASE_HEALTH - GetHealth());
    if(IsDead() || more <= 0)
        return false;
    const int temp = GetTempHealth();
    if(temp == 0)
        m_nextfade = GetWorld()->GetLeveltime() + PILLS_INTERVAL;
    SetHealth(GetHealth() + more);
    m_temphealth = temp + std::max(0, more - PILLS_STAY);
    UpdateHUD();
    return true;
}

void CGameObjPlayer::UpdatePainkillers()
{
    m_temphealth = GetTempHealth(); // 0 for dead players
    const uint32_t now = GetWorld()->GetLeveltime();
    if(m_temphealth == 0 || (int32_t)(now - m_nextfade) < 0)
        return;
    m_nextfade = now + PILLS_INTERVAL;
    m_temphealth--;
    SetHealth(GetHealth() - 1);
    m_faded++;
    if(GetClient())
        GetClient()->hud.faded++;
    UpdateHUD();
}

void CGameObjPlayer::CmdReload()
{
    const weapon_t* weapon = GetWeapon();
    if(IsReloading() || IsDead() || m_clip[m_weapon] >= weapon->clip || GetReserve() == 0)
        return;
    m_reloadend = std::max(GetWorld()->GetLeveltime(), m_nextfire) + weapon->reloadtime;
    m_reloadsounds = 0;
}

void CGameObjPlayer::WeaponSound(const char* suffix, const uint32_t lifetime)
{
    CreateSoundObj(GetOrigin(),
                   CLynx::GetBaseDirSound() + "weapon/" + GetWeapon()->sound + suffix + ".ogg",
                   lifetime);
}

void CGameObjPlayer::UpdateReload()
{
    const uint32_t now = GetWorld()->GetLeveltime();
    const weapon_t* weapon = GetWeapon();
    int& clip = m_clip[m_weapon];
    int& reserve = m_reserve[weapon_t::GetAmmoType(m_weapon)];

    if(!IsReloading())
    {
        if(clip < weapon->pershot && now >= m_nextfire)
            CmdReload(); // empty magazine
        return;
    }
    const int left = (int)(m_reloadend - now);
    const reloadsound_t* sounds = weapon->GetReloadSounds(clip == 0);
    if(sounds)
    {
        const reloadsound_t& sound = sounds[m_reloadsounds];
        if(sound.time > 0 && left <= (int)weapon->reloadtime - (int)sound.time)
        {
            m_reloadsounds++;
            WeaponSound(sound.suffix, 200);
        }
    }
    else if(m_reloadsounds == 0 && left <= (int)weapon->reloadtime)
    {
        m_reloadsounds = 1;
        if(!weapon->reloadsingle)
            WeaponSound("_out", 200);
    }
    if(!sounds && m_reloadsounds == 1 && left <= RELOAD_SOUND_TIME)
    {
        m_reloadsounds = 2;
        WeaponSound("_in", 200);
    }
    if(now < m_reloadend)
        return;

    int count = weapon->reloadsingle ? 1 : weapon->clip - clip;
    if(reserve >= 0)
    {
        count = std::min(count, reserve);
        reserve -= count;
    }
    clip += count;
    if(weapon->reloadsingle && clip < weapon->clip && reserve != 0)
    {
        m_reloadend = now + weapon->reloadtime; // next shell
        m_reloadsounds = 0;
    }
    else
        m_reloadend = 0;
}

void CGameObjPlayer::CmdFire(bool active, bool click)
{
    const uint32_t now = GetWorld()->GetLeveltime();
    const weapon_t* weapon = GetWeapon();

    if(IsDead() || m_weapon == WEAPON_NONE)
        return;
    if(!active || click)
        m_shotdone = false;
    if(click || (active && !m_firedown))
        m_clickend = now + CLICK_BUFFER;
    m_firedown = active;
    UpdateReload();

    // A short click with an automatic weapon is one shot
    const bool automatic = weapon->automatic && !(weapon->aimsingle && m_zoom) && (!m_shotdone || now - m_burststart >= SINGLE_SHOT_TIME);
    const bool wanted = (active && (automatic || !m_shotdone)) || now < m_clickend;
    if(wanted && weapon->IsSidearm() && !m_zoom && now >= m_sidearmaim && now >= m_nextfire &&
       m_clip[m_weapon] >= weapon->pershot && !IsReloading())
    {
        // From the hip: the weapon has to be in front of the eyes at first
        m_sidearmaim = now + SIDEARM_AIM_TIME;
        m_nextfire = now + SIDEARM_DRAW_TIME;
        m_clickend = m_nextfire + CLICK_BUFFER;
    }
    if(wanted && now >= m_nextfire &&
       m_clip[m_weapon] >= weapon->pershot &&
       (!IsReloading() || weapon->reloadsingle)) // you can shoot between two shells
    {
        m_reloadend = 0;
        m_clip[m_weapon] -= weapon->pershot;
        // The frame rate must not change the rate of fire
        const bool continuous = m_shotdone && now - m_nextfire < weapon->firespeed/2;
        m_nextfire = (continuous ? m_nextfire : now) + weapon->firespeed;
        if(!m_shotdone)
            m_burststart = now;
        m_shotdone = active; // the key might be up again
        m_clickend = 0;

        if(m_weapon == WEAPON_ROCKET)
            FireRocket();
        else if(m_weapon == WEAPON_GRENADE)
            FireGrenade();
        else
            FireBullets();
        CClientInfo* client = GetClient();
        if(client)
            client->hud.shots++;
    }
    UpdateHUD();
}

void CGameObjPlayer::FireBullets()
{
    struct hit_t
    {
        int objid;
        float damage;
        vec3_t point; // relative to the object, sum of all bullets
        vec3_t dir;
        int bullets;
        int headbullets;
        bool headshot;
        float legdamage; // part of the damage
    };
    const weapon_t* weapon = GetWeapon();
    std::vector<hit_t> hits;
    std::vector<std::pair<vec3_t, vec3_t> > walls; // position, normal
    std::vector<vec3_t> ends; // of the bullet trails

    vec3_t dir, side, up;
    GetLookDir().GetVec3(&dir, &up, &side);
    dir = -dir;
    WeaponSound("", 200);
    SpawnParticleMuzzle(GetEyePos() + dir*1.9f + side*0.45f - up*0.45f, dir, GetID());

    const uint32_t now = GetWorld()->GetLeveltime();
    const float spread = GetSpread();
    if(weapon->IsSidearm())
        m_sidearmaim = now + SIDEARM_AIM_TIME;
    const float radius = tanf(spread*lynxmath::DEGTORAD);

    // Every bullet can hit several objects. The damage is dealt afterwards,
    // because now the other objects are at the place where the player has seen them.
    const auto shoot = [&]()
    {
        for(int i=0;i<weapon->bullets;i++)
        {
            // Same probability everywhere in the circle
            const float angle = CLynx::randfabs()*2.0f*lynxmath::PI;
            const float r = radius*sqrtf(CLynx::randfabs());
            std::vector<int> ignore;
            world_obj_trace_t trace;
            trace.start = GetEyePos();
            trace.dir = (dir + side*(r*cosf(angle)) + up*(r*sinf(angle))).Normalized();
            trace.excludeobj_id = GetID();
            trace.excludelist = &ignore;
            vec3_t end = trace.start + trace.dir*weapon->maxdist;
            int bodies = 0;
            float wall = weapon->GetWallDepth(); // what is left for the next walls
            float power = 1.0f;
            float left = weapon->maxdist;
            while(bodies < weapon->pierce && left > 0.0f && GetWorld()->TraceObj(&trace, left))
            {
                if(!trace.hitobj) // level geometry
                {
                    end = trace.hitpoint;
                    if(trace.sky)
                        break;
                    walls.push_back(std::make_pair(trace.hitpoint, trace.hitnormal));
                    vec3_t exit, normal;
                    if(!GetWorld()->GetBSP()->FindExit(trace.hitpoint, trace.hitnormal, trace.dir, wall, &exit, &normal))
                        break;
                    const float thickness = (exit - trace.hitpoint).Abs();
                    power *= weapon_t::GetWallFactor(thickness, weapon->GetWallDepth());
                    wall -= std::max(thickness, 0.02f*UNITS_PER_METER);
                    walls.push_back(std::make_pair(exit, normal));
                    trace.start = exit + trace.dir*0.02f;
                    left = weapon->maxdist - (trace.start - GetEyePos()).Abs();
                    end = trace.start + trace.dir*std::max(left, 0.0f);
                    continue;
                }
                ignore.push_back(trace.hitobj->GetID());
                // we have to check if this object is actually
                // a CGameObj* and not only a CObj*.
                if(trace.hitobj->GetType() <= GAME_OBJ_TYPE_NONE)
                    break;
                if(((CGameObj*)trace.hitobj)->GetHealth() <= 0)
                    continue; // the dead don't stop bullets
                bodies++;
                if(bodies == weapon->pierce)
                    end = trace.hitpoint;

                const int id = trace.hitobj->GetID();
                const float damage = power * weapon->GetDamage((trace.hitpoint - GetEyePos()).Abs()) * (trace.headshot ? HEADSHOT_FACTOR : 1);
                const float legdamage = !trace.headshot && ((CGameObj*)trace.hitobj)->IsLeg(trace.hitpoint) ? damage : 0.0f;
                const auto iter = std::find_if(hits.begin(), hits.end(),
                                               [id](const hit_t& hit) { return hit.objid == id; });
                if(iter == hits.end())
                    hits.push_back({ id, damage, trace.hitobj->ToLocal(trace.hitpoint), trace.dir, 1, trace.headshot ? 1 : 0, trace.headshot, legdamage });
                else
                {
                    (*iter).damage += damage;
                    (*iter).bullets++;
                    (*iter).headbullets += trace.headshot ? 1 : 0;
                    (*iter).point += trace.hitobj->ToLocal(trace.hitpoint);
                    (*iter).legdamage += legdamage;
                    (*iter).headshot |= trace.headshot;
                }
            }
            ends.push_back(end);
        }
    };
    CClientInfo* client = GetClient();
    if(client)
        m_gamelogic->GetServer()->RunInPast(client, shoot);
    else
        shoot();

    if(client)
        client->hud.straight = spread == 0.0f ? 1 : 0;
    if(weapon->trail > 0.0f)
        for(const vec3_t& end : ends)
            SpawnParticleTrail(GetEyePos(), end, weapon->trail, GetID(), spread == 0.0f);

    for(size_t i=0;i<walls.size() && i<MAX_DUST_PER_SHOT;i++)
        SpawnParticleDust(walls[i].first, walls[i].second);
    if(!walls.empty()) // one sound is enough for a shotgun
        CreateSoundObj(walls[0].first, CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("impact%i.ogg", 4), 200);

    int heads = 0, bodies = 0; // hits in the head and somewhere else
    for(const hit_t& hit : hits)
    {
        CGameObj* obj = (CGameObj*)GetWorld()->GetObj(hit.objid);
        bool killed = false;
        const int health = obj->GetHealth();
        const vec3_t point = obj->ToWorld(hit.point*(1.0f/hit.bullets)); // it has moved since then
        const bool head = 3*hit.headbullets >= hit.bullets; // a single pellet of a shotgun does not take the head off
        obj->DealBulletDamage((int)(hit.damage + 0.5f), point, hit.dir, this, killed, hit.bullets, head,
                              weapon->push*sqrtf((float)hit.bullets/weapon->bullets), weapon->splatter);
        if(obj->GetType() == GAME_OBJ_TYPE_PLAYER && !killed && obj->GetHealth() == health)
            continue; // no friendly fire
        if(!killed && hit.legdamage > 0.0f)
            obj->HurtLegs((int)(hit.legdamage + 0.5f));
        if(weapon->retroblood)
            SpawnParticleRetroBlood(point, hit.dir);
        if(!client)
            continue;
        client->hud.hits++;
        if(hit.headshot)
            client->hud.headshots++;
        (head ? heads : bodies)++;
    }
    if(client)
        client->AddShot(heads, bodies);
}

void CGameObjPlayer::FireRocket()
{
    WeaponSound("", 200);

    vec3_t dir, up, side;
    GetLookDir().GetVec3(&dir, &up, &side);
    dir = -dir;

    CGameObjRocket* rocket = new CGameObjRocket(GetWorld());
    Launch(rocket, dir*1.1f*GetRadius() + side*0.5f, dir*rocket->GetRocketSpeed());
}

void CGameObjPlayer::FireGrenade()
{
    WeaponSound("", 200);

    vec3_t dir, up, side;
    GetLookDir().GetVec3(&dir, &up, &side);
    dir = -dir;

    // A bit higher than the crosshair
    CGameObjGrenade* grenade = new CGameObjGrenade(GetWorld());
    Launch(grenade, dir*1.2f*GetRadius() + side*0.4f - up*0.25f, dir*CGameObjGrenade::GetLaunchSpeed() + up*7.0f);
}

void CGameObjPlayer::Launch(CGameObjProjectile* projectile, const vec3_t& offset, const vec3_t& vel)
{
    // If the player is standing in front of a wall, the start point could be
    // behind the wall.
    bsp_sphere_trace_t trace;
    trace.start = GetEyePos();
    trace.dir = offset;
    trace.radius = projectile->GetRadius();
    GetWorld()->GetBSP()->TraceSphere(&trace);

    const vec3_t path = offset*std::min(trace.f, 1.0f);
    projectile->SetOrigin(GetEyePos() + path);

    // The same for a monster directly in front of us: it has to start at the
    // monster and not behind it.
    world_obj_trace_t objtrace;
    objtrace.start = GetEyePos();
    objtrace.dir = path;
    objtrace.radius = projectile->GetRadius();
    objtrace.excludeobj_id = GetID();
    if(GetWorld()->TraceObj(&objtrace, path.Abs()) && objtrace.hitobj)
        projectile->SetOrigin(objtrace.hitpoint);

    projectile->SetVel(vel);
    projectile->SetRot(GetLookDir());
    projectile->SetOwner(GetID()); // set ownership to player entity
    GetWorld()->AddObj(projectile);
}

void CGameObjPlayer::CmdThrow(const throw_type_t type, const bool active)
{
    const uint32_t now = GetWorld()->GetLeveltime();
    if(!active)
        m_throwdone[type] = false;
    if(!active || m_throwdone[type] || IsDead() || now < m_nextthrow || m_throwables[type] <= 0)
        return;
    m_throwdone[type] = true;
    m_nextthrow = now + THROW_PAUSE;
    m_nextfire = std::max(m_nextfire, now + THROW_TIME); // the client lowers the weapon
    m_throwables[type]--;

    // With the left hand, a bit higher than the crosshair
    vec3_t dir, up, side;
    GetLookDir().GetVec3(&dir, &up, &side);
    const float speed = type == THROW_FLARE ? CGameObjFlare::GetThrowSpeed() : CGameObjMolotov::GetThrowSpeed();
    CGameObjProjectile* projectile;
    if(type == THROW_FLARE)
        projectile = new CGameObjFlare(GetWorld());
    else
        projectile = new CGameObjMolotov(GetWorld());
    Launch(projectile, -dir*1.2f - side*0.4f, -dir*speed + up*12.0f);
    CreateSoundObj(GetOrigin(), CLynx::GetBaseDirSound() + "throw.ogg", 200);
    UpdateHUD();
}

// Help for a dead player -------------------------------------------------------

int CGameObjPlayer::GetDownTime()
{
    return std::max(0, std::min(CLynx::cfg.GetVarAsInt("sv_revive", 20), 250));
}

bool CGameObjPlayer::CanRevive(const vec3_t& eye, const vec3_t& dir, const vec3_t& body)
{
    const vec3_t diff = body - vec3_t(0.0f, 1.2f, 0.0f) - eye; // the middle of the body on the floor
    const float dist2 = diff.x*diff.x + diff.z*diff.z;
    if(dist2 > REVIVE_DIST*REVIVE_DIST || fabsf(diff.y) > 6.0f)
        return false;
    return dist2 < 1.5f*1.5f || diff.Normalized()*dir > 0.6f;
}

void CGameObjPlayer::ShowRevive(const uint8_t progress)
{
    if(GetClient())
        GetClient()->hud.revive = progress;
}

void CGameObjPlayer::UpdateRevive()
{
    const uint32_t now = GetWorld()->GetLeveltime();
    if(!m_usekey)
        m_usedone = false;

    CGameObjPlayer* target = NULL;
    if(m_usekey && !m_usedone && m_defib && !IsDead())
    {
        vec3_t dir;
        GetLookDir().GetVec3(&dir, NULL, NULL);
        const auto possible = [&](CGameObjPlayer* player) {
            return player && player->IsDown() && (!m_gamelogic || m_gamelogic->IsTeammate(player, this)) &&
                   CanRevive(GetEyePos(), -dir, player->GetOrigin()) && GetWorld()->IsVisible(GetEyePos(), player->GetOrigin());
        };
        target = Find(GetWorld(), m_revivetarget);
        if(!possible(target))
        {
            target = NULL;
            float nearest = 1e6f;
            for(OBJITER iter=GetWorld()->ObjBegin();iter!=GetWorld()->ObjEnd();iter++)
            {
                CGameObjPlayer* player = (*iter).second->GetType() == GAME_OBJ_TYPE_PLAYER ? (CGameObjPlayer*)(*iter).second : NULL;
                const float dist = player ? (player->GetOrigin() - GetOrigin()).AbsSquared() : nearest;
                if(dist >= nearest || !possible(player))
                    continue;
                nearest = dist;
                target = player;
            }
        }
    }
    if(!target)
    {
        m_revivetarget = 0;
        if(!IsDown() && (int32_t)(now - m_reviveshow) >= 0)
            ShowRevive(0);
        return;
    }
    if(m_revivetarget != target->GetID())
    {
        m_revivetarget = target->GetID();
        m_revivestart = now;
        CreateSoundObj(GetOrigin(), CLynx::GetBaseDirSound() + "defib.ogg", 200);
    }

    // Both hands are busy
    m_reloadend = 0;
    m_clickend = 0;
    m_nextfire = std::max(m_nextfire, now + 250);
    m_nextthrow = std::max(m_nextthrow, now + 250);
    target->m_helptime = now + 300;
    const uint8_t progress = (uint8_t)std::max(1u, std::min(100*(now - m_revivestart)/REVIVE_TIME, 99u));
    ShowRevive(progress);
    target->ShowRevive(progress);
    if(now - m_revivestart < REVIVE_TIME)
        return;

    m_defib = false;
    m_usedone = true;
    m_revivetarget = 0;
    m_nextfire = std::max(m_nextfire, now + REVIVE_SHOW + 150);
    ShowRevive(100);
    m_reviveshow = now + REVIVE_SHOW;
    CreateSoundObj(target->GetOrigin(), CLynx::GetBaseDirSound() + "shock.ogg", 250);
    target->Revive();
    if(m_gamelogic)
        m_gamelogic->OnPlayerRevived(target, this);
    UpdateHUD();
}

void CGameObjPlayer::Revive()
{
    if(!IsDown())
        return;
    const uint32_t now = GetWorld()->GetLeveltime();
    m_downend = m_helptime = 0;
    RemoveFlags(OBJ_FLAGS_BODY | OBJ_FLAGS_GHOST);
    SetHealth(REVIVE_HEALTH);
    SetWeaponType(m_weapon);
    m_protected = now + REVIVE_PROTECT;
    m_nextfire = now + GetWeapon()->raisetime;
    m_shotdone = m_firedown = false;
    ShowRevive(0);
    OnTeleport();

    // Without this, the player is dead again in the next second
    for(CObj* obj : GetWorld()->GetNearObj(GetOrigin(), SHOCK_DIST, GetID(), GAME_OBJ_TYPE_ZOMBIE))
    {
        vec3_t dir = obj->GetOrigin() - GetOrigin();
        dir.y = 0.0f;
        dir = dir.AbsSquared() > 0.01f ? dir.Normalized() : vec3_t::xAxis;
        ((CGameObjZombie*)obj)->Repel(dir*SHOCK_SPEED + vec3_t(0.0f, 5.0f, 0.0f), SHOCK_TIME);
    }
}

void CGameObjPlayer::UpdateDown()
{
    if(!IsDown())
        return;
    const uint32_t now = GetWorld()->GetLeveltime();
    const bool help = (int32_t)(m_helptime - now) > 0;
    if(!help)
        ShowRevive(0);
    if(now >= m_downend && !help) // not in the last second
    {
        m_downend = 0;
        AddFlags(OBJ_FLAGS_GHOST);
        OnTeleport(); // the client can move again, but from here
    }
    UpdateHUD();
}

void CGameObjPlayer::DropItems()
{
    const auto drop = [this](const item_type_t type, const float side) {
        CGameObjItem* item = new CGameObjItem(GetWorld(), type);
        vec3_t right;
        GetRot().GetVec3(NULL, NULL, &right);
        bsp_sphere_trace_t trace; // next to the body, but not behind a wall
        trace.start = GetOrigin();
        trace.dir = right*side;
        trace.radius = CGameObjItem::Radius();
        GetWorld()->GetBSP()->TraceSphere(&trace);
        trace.start += trace.dir*(0.95f*std::max(0.0f, std::min(trace.f, 1.0f)));
        trace.dir = vec3_t(0.0f, -200.0f, 0.0f);
        trace.f = 1.0f;
        GetWorld()->GetBSP()->TraceSphere(&trace);
        item->SetOrigin(trace.start + trace.dir*std::max(0.0f, std::min(trace.f, 1.0f)));
        item->SetRot(GetRot());
        GetWorld()->AddObj(item);
    };
    if(m_defib)
        drop(ITEM_DEFIB, 2.2f);
    if(m_throwables[THROW_FLARE] > 0)
        drop(ITEM_FLARE, -2.2f);
    m_defib = false;
    m_throwables[THROW_FLARE] = 0;
}

CGameObjPlayer* CGameObjPlayer::Find(CWorld* world, const int objid)
{
    CGameObj* obj = (CGameObj*)world->GetObj(objid);
    return obj && obj->GetType() == GAME_OBJ_TYPE_PLAYER ? (CGameObjPlayer*)obj : NULL;
}

void CGameObjPlayer::AddZombieKill(CWorld* world, const int playerid)
{
    CGameObjPlayer* player = Find(world, playerid);
    CClientInfo* client = player ? player->GetClient() : NULL;
    if(!client)
        return;
    client->hud.score++;
    client->zombiekills++;
    client->AddMultikill(world->GetLeveltime());
}

float CGameObjPlayer::GetSpread()
{
    const weapon_t* weapon = GetWeapon();
    if(m_zoom || GetWorld()->GetLeveltime() < m_sidearmaim)
        return weapon->aimspread;
    const vec3_t vel = GetVel();
    const bool running = vel.x*vel.x + vel.z*vel.z > 0.05f*PLAYER_SPEED*PLAYER_SPEED;
    return running && weapon->runspread > 0.0f ? weapon->runspread : weapon->spread;
}

const char* CGameObjPlayer::GetWeaponName() const
{
    return GetWeapon()->name;
}

bool CGameObjPlayer::CheckFriendlyFire(int* damage, const vec3_t& dir, CGameObj* dealer)
{
    if(!m_gamelogic || !dealer || !dealer->GetWeaponName() || dealer->GetAttacker() == GetID())
        return true;
    CGameObjPlayer* attacker = Find(GetWorld(), dealer->GetAttacker()); // NULL: has left the game
    if(!m_gamelogic->IsTeammate(this, attacker))
        return true;

    *damage = (int)(*damage*CGameLogic::GetFriendlyFire() + 0.5f);
    if(*damage < 1)
        return false;
    if(!CLynx::cfg.GetVarAsInt("sv_friendlyfire_reflect", 0))
        return true;
    if(attacker)
    {
        bool killed;
        attacker->m_reflected = true;
        attacker->DealDamage(*damage, attacker->GetOrigin(), -dir, dealer, killed);
        attacker->m_reflected = false;
    }
    return false;
}

void CGameObjPlayer::Respawn(const vec3_t& location,
                             const quaternion_t& rotation)
{
    CGameObj::Respawn(location, rotation);
    m_temphealth = 0;

    RemoveFlags(OBJ_FLAGS_GHOST | OBJ_FLAGS_BODY);
    m_downend = m_helptime = m_protected = m_reviveshow = 0;
    m_revivetarget = 0;
    ShowRevive(0);
    m_shotdone = m_firedown = false;
    m_clickend = m_sidearmaim = m_otherfire = 0;
    m_nextfire = 0;
    ResetWeapons();
    OnTeleport();
}

void CGameObjPlayer::OnTeleport()
{
    // The client controls its position. Without this, the next packet of the
    // client would move the player back to the old position.
    CClientInfo* client = GetClient();
    if(client)
    {
        client->teleportid++;
        client->movecheck.Reset(GetOrigin(), GetWorld()->GetLeveltime());
    }
    UpdateHUD();
}

void CGameObjPlayer::DealDamage(int damage, const vec3_t& hitpoint, const vec3_t& dir, CGameObj* dealer, bool& killed_me)
{
    killed_me = false;
    if(IsDead() || (m_godmode && CLynx::cfg.GetVarAsInt("sv_cheats", 0)))
        return;
    if((int32_t)(m_protected - GetWorld()->GetLeveltime()) > 0 && m_protected != 0)
        return;
    if(!CheckFriendlyFire(&damage, dir, dealer))
        return;

    const int temp = GetTempHealth();
    CGameObj::DealDamage(damage, hitpoint, dir, dealer, killed_me);
    m_temphealth = std::max(0, temp - std::max(0, damage));
    if(damage > 0 && !m_reflected && GetClient())
        GetClient()->hud.AddHurt(dir);

    if(damage > 0)
    {
        //SpawnParticleBlood(hitpoint, dir, killed_me ? 6.0f: 3.0f); // more blood, if killed
        // Experimental: spawn blood in front of player's face
        // to get visual feedback on damage
        // EyePos
        SpawnParticleBlood(GetEyePos(), dir, killed_me ? 6.0f: 3.0f); // more blood, if killed
    }

    if(killed_me)
    {
        CClientInfo* client = GetClient();
        if(client)
            client->deaths++;
        if(m_gamelogic)
            m_gamelogic->OnPlayerKilled(this, dealer, m_reflected);
        if(!m_gamelogic || m_gamelogic->IsInstantRespawn() || GetDownTime() == 0)
            SpawnGibs(GetOrigin(), dir, 9); // otherwise the body is still needed
        if(m_gamelogic && !m_gamelogic->IsInstantRespawn())
            Die();
        else
            Respawn();
    }

    UpdateHUD();
}

// At first the player is lying on the floor. After that, the player can move around
// and watch the others. As a ghost, nobody can see or hit the player.
void CGameObjPlayer::Die(const bool down)
{
    SetHealth(0);
    m_temphealth = 0;
    m_revivetarget = 0;
    ShowRevive(0);
    if(m_gamelogic && !m_gamelogic->IsInstantRespawn())
        DropItems();
    if(down && GetDownTime() > 0)
    {
        m_downend = GetWorld()->GetLeveltime() + 1000*GetDownTime();
        AddFlags(OBJ_FLAGS_BODY);
        SetWeaponType(WEAPON_NONE);
        SetAnimation(ANIMATION_DEATH);
        SetVel(vec3_t(0.0f, std::min(GetVel().y, 0.0f), 0.0f));
        CreateSoundObj(GetOrigin(), CLynx::GetBaseDirSound() + "death.ogg", 250);
    }
    else
        AddFlags(OBJ_FLAGS_GHOST);
    m_reloadend = 0;
    m_zoom = false;
}

void CGameObjPlayer::Respawn()
{
    const bspbin_spawn_t spawn = GetWorld()->GetBSP()->GetRandomSpawnPoint();
    Respawn(spawn.point, GetRot());
}

void CGameObjPlayer::Teleport(const vec3_t& location)
{
    SetOrigin(location);
    SetVel(vec3_t::origin);
    OnTeleport();
}

void CGameObjPlayer::UpdateHUD()
{
    CClientInfo* client = GetClient();
    if(!client)
        return;
    client->hud.health = (int8_t)std::max(0, std::min(GetHealth(), 127));
    client->hud.weapon = (uint8_t)m_weapon;
    client->hud.clip = (uint8_t)GetClip();
    client->hud.reserve = (int16_t)GetReserve();
    client->hud.reloading = IsReloading() ? 1 : 0;
    const uint32_t now = GetWorld()->GetLeveltime();
    client->hud.downtime = !IsDown() ? 0 : (uint8_t)std::max(1, std::min(((int32_t)(m_downend - now) + 999)/1000, 255));
    client->hud.defib = m_defib ? 1 : 0;
    for(int i=0;i<THROW_COUNT;i++)
        client->hud.throwables[i] = (uint8_t)m_throwables[i];
}

void CGameObjPlayer::InitHUD()
{
    CClientInfo* client = GetClient();
    assert(client);
    if(client)
    {
        client->hud.score = 0;
        client->hud.headshots = 0;
        client->hud.headrow = 0;
        UpdateHUD();
    }
}


player_state_t CGameObjPlayer::GetState() const
{
    player_state_t state;
    state.health = GetHealth();
    state.weapon = m_weapon;
    std::copy(m_owned, m_owned + WEAPON_COUNT, state.owned);
    std::copy(m_clip, m_clip + WEAPON_COUNT, state.clip);
    std::copy(m_reserve, m_reserve + WEAPON_COUNT, state.reserve);
    std::copy(m_throwables, m_throwables + THROW_COUNT, state.throwables);
    state.defib = m_defib;
    state.temphealth = GetTempHealth();
    return state;
}

void CGameObjPlayer::SetState(const player_state_t& state)
{
    std::copy(state.owned, state.owned + WEAPON_COUNT, m_owned);
    std::copy(state.clip, state.clip + WEAPON_COUNT, m_clip);
    std::copy(state.reserve, state.reserve + WEAPON_COUNT, m_reserve);
    std::copy(state.throwables, state.throwables + THROW_COUNT, m_throwables);
    m_defib = state.defib;
    ActivateWeapon(state.weapon);
    if(state.health > 0)
    {
        SetHealth(state.health);
        m_temphealth = state.temphealth;
        m_nextfade = GetWorld()->GetLeveltime() + PILLS_INTERVAL;
    }
    else
        Die(false);
    UpdateHUD();
}

void CGameObjPlayer::Kill()
{
    if(IsDead())
        return;
    CClientInfo* client = GetClient();
    if(client)
        client->deaths++;
    if(!m_gamelogic || m_gamelogic->IsInstantRespawn() || GetDownTime() == 0)
        SpawnGibs(GetOrigin(), vec3_t::yAxis, 9);
    if(m_gamelogic && !m_gamelogic->IsInstantRespawn())
        Die();
    else
        Respawn();
    UpdateHUD();
}
