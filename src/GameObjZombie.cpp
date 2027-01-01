#include <algorithm>
#include "GameObjZombie.h"
#include "NavGrid.h"
#include "GameLogic.h"
#include "GameObjPlayer.h"
#include "GameObjThrown.h"
#include "ParticleSystemFire.h"

struct monster_t
{
    int basehealth;
    int damage; // per hit
    float speed;
    std::string modelpath;
    // Hit box in [m], measured from the visible model
    float width; // left to right
    float height;
    float front; // from the center
    float back;
    // Head: width, lower and upper end, front and back
    float headwidth, headbottom, headtop, headfront, headback;
};

static const monster_t g_monster_table[] =
{
    // They share the skeleton, see tools/zombie
    {60,  12, 8.5f,  "zombie/zombie.md5mesh",  1.6f, 3.9f, 1.3f, 0.8f,  1.0f, 2.9f, 4.0f, 1.3f, 0.2f},
    {60,  12, 8.5f,  "zombie/pale.md5mesh",    1.6f, 3.9f, 1.3f, 0.8f,  1.0f, 2.9f, 4.0f, 1.3f, 0.2f},
    {130, 18, 6.4f,  "zombie/fat.md5mesh",     2.0f, 3.9f, 1.5f, 1.0f,  1.1f, 2.9f, 4.0f, 1.4f, 0.2f},
    {40,  10, 10.6f, "zombie/burnt.md5mesh",   1.5f, 3.9f, 1.3f, 0.8f,  1.0f, 2.9f, 4.0f, 1.3f, 0.2f},
    {50,  9,  8.5f,  "zombie/armless.md5mesh", 1.6f, 3.9f, 1.3f, 0.8f,  1.0f, 2.9f, 4.0f, 1.3f, 0.2f},
    // On hands and feet: hard to hit, but the head is in front. A bit higher than it looks, because it rears up
    {75,  10, 9.8f,  "crawler/crawler.md5mesh", 2.0f, 2.2f, 1.2f, 1.0f, 0.9f, 0.9f, 2.2f, 1.4f, -0.4f}
};
#define MIN_SCALE           0.85f   // 1.45 m
#define MAX_SCALE           1.17f   // 2 m, this is as high as a door
#define LEG_HEIGHT          0.40f   // part of the hit box
#define GIB_HEALTH          -40     // a body with less health is torn apart
#define GIB_HEALTH_PELLETS  -250    // a shotgun: only the double one, and only at point-blank range
#define GIB_HEALTH_EXPLOSION -10
#define DEATH_PUSH          1.2f    // a dead body flies faster than weapon_t::push
#define DEATH_MIN_PUSH      11.0f
#define BITS_CHANCE         0.15f   // of a bullet from the pistol or the MP5, see GetBits
#define BITS_CHANCE_HEAD    0.50f
#define BITS_CHANCE_KILL    0.75f
#define MAX_SPIN            9.0f    // rad/s, see UpdateSpin
#define SPIN_CENTER         0.15f   // part of the width, a hit in the middle does not turn the body
#define BURN_TIME           3000    // ms, after it has left the fire
#define BURN_BODY_TIME      2500    // a dead body
#define BURN_INTERVAL       300
#define BURN_DAMAGE         8       // per interval
#define PUSH_ALIVE          0.65f   // part of the speed of a dead one
#define STAGGER_TIME        180     // ms
#define GIB_SPEED           16.0f   // of a body that is torn apart, explosion
#define ATTACK_DIST         6.5f    // m
#define ARC_NEAR            8.0f    // the end of an arc is straight
#define ARC_FULL            18.0f   // the full angle, if the player is not closer
#define ARC_FAR             60.0f   // nobody aims at something that is so far away
#define ARC_STEP            4.0f    // so much space is needed
#define ARC_BLOCKED_TIME    700     // ms
#define ATTACK_SLIP         1.0f
#define ATTACK_DELAY        500     // ms until the first hit. Gives the player a chance to escape
#define ATTACK_INTERVAL     1000    // ms between two hits

static const int g_monster_table_size = sizeof(g_monster_table)/sizeof(g_monster_table[0]);

CGameObjZombie::CGameObjZombie(CWorld* world, const int maxhealth, const float strength) : CGameObj(world)
{
    // sv_monster: only monsters with this name, e.g. "zombie". For tests
    const std::string only = CLynx::cfg.GetVarAsStr("sv_monster", "");
    std::vector<int> candidates;
    for(int i=0;i<g_monster_table_size;i++)
        if(g_monster_table[i].basehealth <= maxhealth &&
           g_monster_table[i].modelpath.find(only) != std::string::npos)
            candidates.push_back(i);
    int monsterindex = candidates.empty() ? 0 : candidates[rand()%candidates.size()];
    if(!candidates.empty() && CLynx::randfabs() < fabsf(strength)) // the better or the worse one of two
    {
        const int other = candidates[rand()%candidates.size()];
        const auto threat = [](const int i) { return g_monster_table[i].basehealth*g_monster_table[i].speed; };
        if((threat(other) > threat(monsterindex)) == (strength > 0.0f))
            monsterindex = other;
    }

    SetResource(CLynx::GetBaseDirModel() + g_monster_table[monsterindex].modelpath);
    const monster_t& monster = g_monster_table[monsterindex];
    // Nobody is like the others. The average of two numbers: very small and very tall ones are rare
    if(CLynx::cfg.GetVarAsInt("sv_zombiesizes", 1))
        SetScale(MIN_SCALE + (MAX_SCALE - MIN_SCALE)*0.5f*(CLynx::randfabs() + CLynx::randfabs()));
    const float scale = GetScale();
    SetBoxes(this);
    SetRadius(2.0f); // same size as the player: no safe place behind a small door
    m_basehealth = (int)(monster.basehealth*scale*sqrtf(scale) + 0.5f); // 78 % to 127 %
    m_legdamage = 0;
    m_bullets = 0;
    m_headshot = false;
    m_splatter = 1.0f;
    m_push = 0.0f;
    m_spin = 0.0f;
    m_staggerend = 0;
    m_nav = NULL;
    m_jumping = false;
    m_jumptime = 0;
    m_jumpmax = 0;
    m_blockedtime = 0;
    m_speed = monster.speed*(1.5f - 0.5f*scale); // the small ones are a bit faster
    m_arc = 0.0f;
    m_arcblocked = 0;
    m_replace = true;
    m_lastmoved = GetWorld()->GetLeveltime();
    SetHealth(m_basehealth);
    m_damage = g_monster_table[monsterindex].damage;
    m_nextattack = 0;
    m_deathtime = 0;
    m_sinktime = 0;
    m_burnend = 0;
    m_nextburn = 0;
    m_burnowner = 0;
    m_fearend = 0;
    m_fearid = 0;
    SetAnimation(ANIMATION_IDLE);
    m_think.AddFunc(new CThinkFuncZombie(GetWorld()->GetLeveltime() + 50, GetWorld(), this));
    currenttarget = -1;
}

void CGameObjZombie::SetBoxes(CObj* obj)
{
    for(const monster_t& monster : g_monster_table)
    {
        if(obj->GetResource() != CLynx::GetBaseDirModel() + monster.modelpath)
            continue;
        const float scale = obj->GetScale();
        obj->SetHitBox(scale*vec3_t(-0.5f*monster.width, 0.0f, -monster.front),
                       scale*vec3_t(0.5f*monster.width, monster.height, monster.back));
        obj->SetHeadBox(scale*vec3_t(-0.5f*monster.headwidth, monster.headbottom, -monster.headfront),
                        scale*vec3_t(0.5f*monster.headwidth, monster.headtop, monster.headback));
    }
}

CGameObjZombie::~CGameObjZombie(void)
{

}

void CGameObjZombie::Respawn(const vec3_t& location, const quaternion_t& rotation)
{
    CGameObj::Respawn(location, rotation);
    SetHealth(m_basehealth);
    m_legdamage = 0;
    GetWorld()->FindFreePosition(this);
}

bool CGameObjZombie::IsLeg(const vec3_t& hitpoint) const
{
    const float height = (ToLocal(hitpoint).y - m_hitboxmin.y)/(m_hitboxmax.y - m_hitboxmin.y);
    return height < LEG_HEIGHT;
}

void CGameObjZombie::DealBulletDamage(int damage,
                                      const vec3_t& hitpoint,
                                      const vec3_t& dir,
                                      CGameObj* dealer,
                                      bool& killed_me,
                                      const int bullets,
                                      const bool headshot,
                                      const float push,
                                      const float splatter)
{
    m_push = push;
    m_splatter = splatter;
    m_bullets = bullets;
    m_headshot = headshot;
    DealDamage(damage, hitpoint, dir, dealer, killed_me);
    m_bullets = 0;
    m_headshot = false;
    m_push = 0.0f;
    m_splatter = 1.0f;
}

int CGameObjZombie::GetBits(const bool killed, const bool headshot, const float random)
{
    const float chance = killed ? BITS_CHANCE_KILL : headshot ? BITS_CHANCE_HEAD : BITS_CHANCE;
    if(random >= chance)
        return 0;
    return (killed ? 3 : headshot ? 2 : 1) + (random < 0.5f*chance ? 1 : 0);
}

void CGameObjZombie::DealDamage(int damage,
                                const vec3_t& hitpoint,
                                const vec3_t& dir,
                                CGameObj* dealer,
                                bool& killed_me)
{
    killed_me = false;
    if(GetFlags() & OBJ_FLAGS_BODY) // already dead
        return;

    CGameObj::DealDamage(damage, hitpoint, dir, dealer, killed_me);

    const int bits = m_splatter < 1.0f && m_bullets > 0 ? GetBits(killed_me, m_headshot, CLynx::randfabs()) : 0;
    const bool fire = dealer == this; // see UpdateFire. No blood, and it does not stop
    if(!killed_me && fire)
        return;
    if(!killed_me)
    {
        if(m_push > 0.0f && !m_jumping)
        {
            const vec3_t flat(dir.x, 0.0f, dir.z);
            if(flat.AbsSquared() > 0.0001f)
                SetVel(flat.Normalized()*(PUSH_ALIVE*m_push) + vec3_t(0.0f, GetVel().y, 0.0f));
            m_staggerend = GetWorld()->GetLeveltime() + STAGGER_TIME;
        }
        else
            SetVel(dir*5.0f);
        SpawnParticleBlood(hitpoint, dir, BLOOD_HIT*m_splatter, GetID(), m_bullets, false, bits);
        CreateSoundObj(hitpoint, CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("flesh%i.ogg", 3), 180);
        if(CLynx::randfabs() < 0.40f)
        {
            CreateSoundObj(GetOrigin(),
                      CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("zombiehit%i.ogg", 5),
                      180);
        }
        return;
    }

    if(fire || dealer)
        CGameObjPlayer::AddZombieKill(GetWorld(), fire ? m_burnowner : dealer->GetAttacker());

    const bool explosion = dealer && dealer->GetType() == GAME_OBJ_TYPE_PROJECTILE;
    // A single bullet in the head takes the head, and not the rest of the body
    const bool headonly = m_headshot && m_bullets == 1;
    const bool onlyhole = m_splatter < 1.0f;
    const int gibhealth = explosion ? GIB_HEALTH_EXPLOSION : m_bullets > 1 ? GIB_HEALTH_PELLETS : GIB_HEALTH;
    if(!headonly && !onlyhole && GetHealth() <= gibhealth) // that was too much
    {
        // One message is enough, the client creates the blood, too
        // The pieces fly with the body, that fades out on the client (CRenderer::UpdateGhosts)
        const float speed = explosion ? GIB_SPEED : m_push;
        SpawnGibs(GetOrigin(), dir, 7 + m_basehealth/30 + std::min(-GetHealth()/50, 6), speed);
        AddFlags(OBJ_FLAGS_GHOST); // there is nothing left of the body
        SetVel(dir.AbsSquared() > 0.0001f ? dir.Normalized()*speed : vec3_t::origin);
    }
    else if(!fire)
    {
        SpawnParticleBlood(hitpoint, dir, 9.0f*m_splatter, GetID(), m_bullets, m_headshot && !onlyhole, bits); // big splatter effect for death scene
        if(m_headshot && !onlyhole)
        {
            AddFlags(OBJ_FLAGS_HEADLESS);
            CreateSoundObj(hitpoint, CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("gib%i.ogg", 3), 200);
        }
    }
    AddFlags(OBJ_FLAGS_BODY);
    m_deathtime = GetWorld()->GetLeveltime();
    m_think.RemoveAll();
    m_think.AddFunc(new CThinkFuncRespawnZombie(
                    GetWorld()->GetLeveltime() + 500, // respawn time
                    GetWorld(),
                    this));

    // A hit from behind: on the face. From the front it can happen, too
    vec3_t push(dir.x, 0.0f, dir.z);
    push = push.AbsSquared() > 0.0001f ? push.Normalized() : vec3_t::origin;
    vec3_t back;
    GetRot().GetVec3(&back, NULL, NULL);
    const bool front = push*back < -0.2f || (!explosion && m_push <= 0.0f && CLynx::randfabs() < 0.25f);
    const animation_t animation = front ? ANIMATION_DEATH_FRONT : ANIMATION_DEATH;
    if(!(GetFlags() & OBJ_FLAGS_GHOST))
    {
        SetAnimation(animation);
        const float force = explosion ? 26.0f : (front && push*back > 0.0f ? 3.0f : std::max(DEATH_MIN_PUSH, DEATH_PUSH*m_push));
        SetVel(push*force + vec3_t(0.0f, explosion ? 16.0f : 3.0f + 0.25f*force, 0.0f));
        // Hit at the shoulder: the body turns around. Like a torque, the lever is the distance to the center
        if(explosion)
            m_spin = CLynx::randf()*MAX_SPIN;
        else
        {
            const vec3_t lever = hitpoint - GetOrigin();
            const float side = (lever.z*push.x - lever.x*push.z)/(0.5f*(m_hitboxmax.x - m_hitboxmin.x));
            const float turn = std::max(0.0f, std::min((fabsf(side) - SPIN_CENTER)/(1.0f - SPIN_CENTER), 1.0f));
            m_spin = (side < 0.0f ? -turn : turn)*MAX_SPIN*std::min(0.3f + force/30.0f, 1.0f);
        }
    }
    if(CLynx::randfabs() < 0.88f) // 88% change of sound playing
    {
        CreateSoundObj(hitpoint, CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("zombiedie%i.ogg", 4), 250);
    }
}

void CGameObjZombie::UpdateSpin(const float dt)
{
    if(m_spin == 0.0f || (GetFlags() & OBJ_FLAGS_GHOST))
        return;
    SetRot(quaternion_t(vec3_t::yAxis, m_spin*dt)*GetRot());
    if(locGetIsOnGround())
        m_spin *= std::max(0.0f, 1.0f - 6.0f*dt);
    if(fabsf(m_spin) < 0.1f)
        m_spin = 0.0f;
}

void CGameObjZombie::Repel(const vec3_t& vel, const uint32_t time)
{
    if(GetHealth() <= 0)
        return;
    const uint32_t now = GetWorld()->GetLeveltime();
    m_jumping = false;
    SetVel(vel);
    StopAttack();
    m_staggerend = now + time/2;
    m_fearend = now + time;
}

bool CGameObjZombie::UpdateFear(const uint32_t leveltime)
{
    static const float RIM = 3.0f; // they are waiting here
    static const float CALM_DIST = 11.0f; // to a player, outside of the light
    const vec3_t pos = GetOrigin();
    const float radius = CGameObjFlare::GetFearRadius();
    CGameObjFlare* flare = NULL;
    vec3_t away;
    float dist = CGameObjFlare::GetSightRadius();
    for(CObj* obj : GetWorld()->GetNearObj(pos, dist, GetID(), GAME_OBJ_TYPE_PROJECTILE))
    {
        CGameObjFlare* other = dynamic_cast<CGameObjFlare*>((CGameObj*)obj);
        if(!other || !other->IsBurning())
            continue;
        vec3_t diff = pos - other->GetOrigin();
        const float height = fabsf(diff.y);
        diff.y = 0.0f;
        if(diff.Abs() >= dist || height > radius)
            continue;
        const vec3_t light = other->GetOrigin() + vec3_t(0.0f, 0.5f, 0.0f); // the head can look over a box
        if(m_fearid != other->GetID() && !GetWorld()->IsVisible(light, pos) && !GetWorld()->IsVisible(light, GetEyePos()))
            continue;
        dist = diff.Abs();
        away = diff;
        flare = other;
    }

    const auto wait = [&]() {
        SetVel(vec3_t(0.0f, GetVel().y, 0.0f) + GetSeparation());
        SetAnimation(ANIMATION_IDLE);
        StopAttack();
        m_lastmoved = leveltime; // it is not lost, see IsHelpless
        return true;
    };
    m_fearid = flare ? flare->GetID() : 0;
    if(!flare)
        return leveltime < m_fearend ? wait() : false;
    if(dist >= radius)
    {
        const CGameObj* target = (CGameObj*)GetWorld()->GetObj(currenttarget);
        const bool rim = dist < radius + RIM && target && (target->GetOrigin() - pos)*away < 0.0f;
        const std::vector<CObj*> players = GetWorld()->GetNearObj(pos, CALM_DIST, GetID(), GAME_OBJ_TYPE_PLAYER);
        if(!rim && std::none_of(players.begin(), players.end(), [](const CObj* obj) { return ((const CGameObj*)obj)->GetHealth() > 0; }))
            return false; // it can come closer
        SetRot(quaternion_t(GetRot(), TurnTo(flare->GetOrigin()), 0.5f));
        return wait();
    }

    m_fearend = leveltime + 500 + rand()%700;
    // Straight away from the light, or where the most space is
    const float angle = dist > 0.1f ? atan2f(away.x, away.z) : 2.4f*GetID();
    vec3_t best;
    float bestspace = 0.0f;
    for(const float turn : { 0.0f, 0.6f, -0.6f, 1.2f, -1.2f })
    {
        const vec3_t dir(sinf(angle + turn), 0.0f, cosf(angle + turn));
        bsp_sphere_trace_t trace;
        trace.start = pos + vec3_t(0.0f, CWorld::StepHeight(), 0.0f);
        trace.dir = dir*8.0f;
        trace.radius = 0.7f*GetRadius();
        GetWorld()->GetBSP()->TraceSphere(&trace);
        const float space = std::max(0.0f, std::min(trace.f, 1.0f))*(0.4f + 0.6f*cosf(turn));
        if(space > bestspace + 0.02f)
        {
            bestspace = space;
            best = dir;
        }
    }
    if(bestspace < 0.12f) // in a corner
    {
        SetRot(quaternion_t(GetRot(), TurnTo(flare->GetOrigin()), 0.5f));
        return wait();
    }
    SetRot(quaternion_t(GetRot(), TurnTo(pos + best*5.0f), 0.6f));
    SetVel(best*(1.15f*GetSpeed()) + GetSeparation() + vec3_t(0.0f, GetVel().y, 0.0f));
    SetAnimation(ANIMATION_RUN);
    StopAttack();
    m_lastmoved = leveltime;
    return true;
}

void CGameObjZombie::Ignite(const int owner)
{
    if(GetHealth() <= 0)
        return;
    const uint32_t now = GetWorld()->GetLeveltime();
    if(!IsBurning())
    {
        const float height = m_hitboxmax.y - m_hitboxmin.y;
        SetParticleSystem("fire|" + CParticleSystemFire::GetConfigString(0.75f*height, 0.9f));
        m_nextburn = now;
    }
    m_burnend = now + BURN_TIME;
    m_burnowner = owner;
}

void CGameObjZombie::UpdateFire(const uint32_t leveltime)
{
    if(!IsBurning())
        return;
    if(leveltime >= m_burnend)
    {
        m_burnend = 0;
        SetParticleSystem("");
        return;
    }
    if(GetHealth() <= 0 || leveltime < m_nextburn)
        return;
    m_nextburn = leveltime + BURN_INTERVAL;
    bool killed = false;
    DealDamage(BURN_DAMAGE, GetOrigin(), vec3_t::origin, this, killed);
    if(killed)
    {
        m_burnend = leveltime + BURN_BODY_TIME;
    }
}

void CGameObjZombie::SpawnReplacement()
{
    const bspbin_spawn_t point = GetWorld()->GetBSP()->GetRandomSpawnPoint();
    CGameObjZombie* zombie = new CGameObjZombie(GetWorld());
    zombie->Respawn(point.point, point.rot*quaternion_t(vec3_t::yAxis, CLynx::randf()*lynxmath::PI));
    GetWorld()->AddObj(zombie);
}

void CGameObjZombie::Attack(CGameObj* target, uint32_t leveltime)
{
    if(m_nextattack == 0)
        m_nextattack = leveltime + ATTACK_DELAY;
    if(leveltime < m_nextattack || !GetWorld()->IsVisible(GetOrigin(), target->GetOrigin()))
        return;
    m_nextattack = leveltime + ATTACK_INTERVAL;

    CreateSoundObj(GetOrigin(),
              CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("zombieattack%i.ogg", 4),
              250);

    bool killed = false;
    const vec3_t dir = (target->GetOrigin() - GetOrigin()).Normalized();
    target->DealDamage(m_damage, target->GetOrigin(), dir, this, killed);
    if(killed)
        StopAttack(); // the target is respawning somewhere else
}

vec3_t CGameObjZombie::GetSeparation()
{
    std::vector<int> objtypes;
    objtypes.push_back(GAME_OBJ_TYPE_PLAYER);
    objtypes.push_back(GAME_OBJ_TYPE_ZOMBIE);
    const std::vector<CObj*> objlist =
        GetWorld()->GetNearObjByTypeList(GetOrigin(), 2.0f*GetBodyRadius(), GetID(), objtypes);

    vec3_t push;
    for(size_t i=0;i<objlist.size();i++)
    {
        const CGameObj* obj = (const CGameObj*)objlist[i];
        if(obj->GetHealth() <= 0)
            continue;

        vec3_t diff = GetOrigin() - obj->GetOrigin();
        diff.y = 0.0f;
        const float dist = diff.Abs();
        const float mindist = GetBodyRadius() + obj->GetBodyRadius();
        if(dist >= mindist)
            continue;
        if(dist < 0.05f) // exactly the same place: everyone needs a different direction
            diff = vec3_t(sinf(GetID()*2.4f), 0.0f, cosf(GetID()*2.4f));
        push += diff.Normalized() * (2.0f + 6.0f*(1.0f - dist/mindist));
    }
    push.MaxLength(8.0f);
    return push;
}

// Nobody wants to eat the ones who are lying on the floor
static std::vector<CObj*> GetLivingPlayers(const CWorld* world, const vec3_t& pos, const float radius, const int exclude)
{
    std::vector<CObj*> players = world->GetNearObj(pos, radius, exclude, GAME_OBJ_TYPE_PLAYER);
    players.erase(std::remove_if(players.begin(), players.end(), [](const CObj* obj) { return ((const CGameObj*)obj)->GetHealth() <= 0; }), players.end());
    return players;
}

void CGameObjZombie::FindVictim()
{
    CObj* victim;
    const std::vector<CObj*> objlist =
        GetLivingPlayers(GetWorld(), GetOrigin(), m_nav ? 1e6f : 50.0f, GetID());
    if(m_nav && objlist.size() > 0) // a horde: always the nearest player
    {
        const vec3_t pos = GetOrigin();
        victim = *std::min_element(objlist.begin(), objlist.end(), [&pos](const CObj* a, const CObj* b) {
            return (a->GetOrigin()-pos).AbsSquared() < (b->GetOrigin()-pos).AbsSquared();
        });
        const bool isnew = currenttarget != victim->GetID();
        currenttarget = victim->GetID();
        if(isnew && CLynx::randfabs() < 0.15f)
        {
            CreateSoundObj(GetOrigin(),
                      CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("zombiestartle%i.ogg", 4),
                      250);
        }
        return;
    }
    if(objlist.size() > 0)
    {
        int randid = rand()%(objlist.size());
        victim = objlist[randid];
        currenttarget = victim->GetID();
        if(CLynx::randfabs() < 0.8f) // 80% change of sound playing
        {
            CreateSoundObj(GetOrigin(),
                      CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("zombiestartle%i.ogg", 4),
                      250);
        }
    }
}

void CGameObjZombie::ChangeVictim()
{
    if(m_nav)
        FindVictim();
}

vec3_t CGameObjZombie::GetWayTo(const CGameObj* target)
{
    const vec3_t goal = target->GetOrigin();
    CNavGrid::step_t next;

    // It is not safe to stay on a ladder
    const ladder_t* ladder = GetWorld()->GetBSP()->FindLadder(goal, target->GetRadius(), LADDER_DIST);
    const float ladderdist = (vec3_t(goal.x, 0.0f, goal.z) - vec3_t(GetOrigin().x, 0.0f, GetOrigin().z)).Abs();
    bsp_sphere_trace_t floor; // someone who stands behind the ladder is not on it
    floor.start = goal;
    floor.dir = vec3_t(0.0f, -1.0f, 0.0f);
    floor.radius = target->GetRadius()*0.95f;
    floor.f = 1.0f;
    if(ladder)
        GetWorld()->GetBSP()->TraceBody(&floor);
    if(ladder && floor.f >= 1.0f && goal.y - GetOrigin().y > 4.0f && ladderdist < 8.0f)
    {
        if(ladderdist < 1.5f && GetWorld()->IsVisible(GetOrigin(), goal))
        {
            next.jump = next.ladder = true;
            next.takeoff = next.pos = next.landing = goal;
            next.pos.y = goal.y - 3.0f;
            StartJump(next);
        }
        return goal;
    }
    if(!m_nav || !m_nav->GetNext(GetOrigin(), &next))
        return goal;
    const vec3_t diff = goal - GetOrigin();
    if(diff.AbsSquared() < 12.0f*12.0f && fabsf(diff.y) < 2.0f && GetWorld()->IsVisible(GetOrigin(), goal))
        return goal;
    if(!next.jump || next.pos.y < GetOrigin().y)
    {
        // An edge can be a bit too high to walk over it: jump
        const uint32_t leveltime = GetWorld()->GetLeveltime();
        if((GetOrigin() - m_blockedpos).AbsSquared() > 0.5f*0.5f)
        {
            m_blockedpos = GetOrigin();
            m_blockedtime = leveltime;
        }
        else if(leveltime - m_blockedtime > 700 && locGetIsOnGround() && next.pos.y > GetOrigin().y + 0.5f)
        {
            m_blockedtime = leveltime;
            next.takeoff = GetOrigin();
            next.landing = next.pos;
            StartJump(next);
        }
        return next.pos;
    }

    const vec3_t way = next.takeoff - GetOrigin();
    if(locGetIsOnGround() && way.x*way.x + way.z*way.z < 1.0f)
    {
        StartJump(next);
    }
    return next.takeoff;
}

bool CGameObjZombie::GetArcTo(const CGameObj* target, vec3_t* next)
{
    const uint32_t leveltime = GetWorld()->GetLeveltime();
    if(m_arc == 0.0f || !m_nav || IsLimping() || leveltime < m_arcblocked || !locGetIsOnGround())
        return false;
    const vec3_t pos = GetOrigin();
    vec3_t diff = target->GetOrigin() - pos;
    const float height = fabsf(diff.y);
    diff.y = 0.0f;
    const float dist = diff.Abs();
    if(dist < ARC_NEAR || dist > ARC_FAR || height > 3.0f || !GetWorld()->IsVisible(pos, target->GetOrigin()))
        return false;

    // Always a bit past the player: the closer it gets, the more it has to turn
    const float angle = atan2f(diff.x, diff.z) + m_arc*std::min(1.0f, (dist - ARC_NEAR)/(ARC_FULL - ARC_NEAR));
    const vec3_t dir(sinf(angle), 0.0f, cosf(angle));
    bsp_sphere_trace_t trace;
    trace.start = pos + vec3_t(0.0f, CWorld::StepHeight(), 0.0f);
    trace.dir = dir*ARC_STEP;
    trace.radius = 0.9f*GetRadius();
    trace.f = 1.0f;
    GetWorld()->GetBSP()->TraceSphere(&trace);
    bsp_sphere_trace_t floor;
    floor.start = pos + dir*ARC_STEP;
    floor.dir = vec3_t(0.0f, -GetRadius() - 1.5f, 0.0f);
    floor.radius = 0.3f;
    floor.f = 1.0f;
    GetWorld()->GetBSP()->TraceSphere(&floor);
    // Is there a floor, and is it closer to the player?
    const float way = m_nav->GetDistance(pos + dir*ARC_STEP);
    if(trace.f < 1.0f || floor.f >= 1.0f || way < 0.0f || way > m_nav->GetDistance(pos) + 0.5f)
    {
        m_arcblocked = leveltime + ARC_BLOCKED_TIME;
        m_arc = -m_arc; // maybe there is more space on the other side
        return false;
    }
    *next = pos + dir*ARC_STEP;
    return true;
}

void CGameObjZombie::StartJump(const CNavGrid::step_t& next)
{
    m_jumping = true;
    m_jump = next;
    m_jumptime = GetWorld()->GetLeveltime();
    const float height = next.pos.y - GetOrigin().y + 2.0f;
    m_jumpmax = 3000 + (next.ladder ? (uint32_t)(1000.0f*height/CLIMB_SPEED) : 0);
    SetVel(vec3_t(0.0f, next.ladder ? CLIMB_SPEED :
                  std::min(sqrtf(2.0f*GetWorld()->GetGravity()*height), CWorld::MaxVelocity()), 0.0f));
}

bool CGameObjZombie::UpdateJump(const uint32_t leveltime)
{
    const uint32_t airtime = leveltime - m_jumptime;
    if(!m_jumping || airtime > m_jumpmax || (airtime > 100 && locGetIsOnGround()))
    {
        m_jumping = false;
        return false;
    }
    // Straight up, over the edge, and then into the room. It doesn't matter
    // where the monster is looking at.
    vec3_t dir = m_jump.takeoff - GetOrigin();
    float speed = 4.0f;
    float up = m_jump.ladder ? CLIMB_SPEED : GetVel().y;
    if(GetOrigin().y > m_jump.pos.y - (m_jump.ladder ? 0.1f : 0.5f))
    {
        if(m_jump.ladder)
            up = 1.0f; // don't fall before we are over the edge
        dir = m_jump.pos - GetOrigin();
        if(dir.x*dir.x + dir.z*dir.z < 1.0f)
        {
            m_jump.pos = m_jump.landing;
            if(m_jump.ladder)
            {
                m_jumping = false;
                return false;
            }
        }
        speed = std::max(GetSpeed(), 14.0f);
    }
    dir.y = 0.0f;
    if(dir.AbsSquared() > 0.1f)
        dir.SetLength(speed);
    SetVel(vec3_t(dir.x, up, dir.z));
    return true;
}

bool CGameObjZombie::IsHelpless(const uint32_t leveltime)
{
    if((GetOrigin() - m_lastpos).AbsSquared() > 2.0f*2.0f || m_nextattack != 0)
    {
        m_lastpos = GetOrigin();
        m_lastmoved = leveltime;
    }
    return leveltime - m_lastmoved > 5000;
}

void CGameObjZombie::Sink()
{
    if(IsSinking())
        return;
    m_sinktime = GetWorld()->GetLeveltime() + BODY_SINK_TIME;
    AddFlags(OBJ_FLAGS_SINK);
}

bool CThinkFuncRespawnZombie::DoThink(uint32_t leveltime)
{
    CGameObjZombie* old = (CGameObjZombie*)GetObj();
    const bool body = !(old->GetFlags() & OBJ_FLAGS_GHOST);
    const bool replace = old->GetReplace();
    const bool done = !body || (old->IsSinking() && leveltime >= old->GetSinkTime());
    old->SetReplace(false);
    if(done)
        GetWorld()->DelObj(old->GetID());
    else
        SetThinktime(leveltime + 100);
    if(replace)
        old->SpawnReplacement();
    return done;
}

bool CThinkFuncZombie::DoThink(uint32_t leveltime)
{
    CGameObjZombie* zombie = (CGameObjZombie*)GetObj();
    if(zombie->GetHealth() < 1)
        return true;

    int currenttarget = zombie->currenttarget;
    CGameObj* target = (CGameObj*)GetWorld()->GetObj(currenttarget);
    if(target == NULL || target->GetHealth() <= 0)
    {
        zombie->StopAttack();
        zombie->FindVictim();
        SetThinktime(leveltime + 400 + rand()%400);
        zombie->SetVel(vec3_t::origin);
        return false;
    }

    if(zombie->IsStaggered(leveltime))
    {
        SetThinktime(leveltime + 30);
        return false;
    }

    if(zombie->UpdateJump(leveltime))
    {
        SetThinktime(leveltime + 30);
        return false;
    }

    if(zombie->UpdateFear(leveltime))
    {
        SetThinktime(leveltime + 40 + rand()%60);
        return false;
    }

    if(rand()%30 == 0)
        zombie->ChangeVictim(); // maybe someone else is nearer now

    vec3_t dir = target->GetOrigin() - GetObj()->GetOrigin();

    SetThinktime(leveltime + 50+rand()%100);
    // Around a corner it is not enough to be close: go on
    // It can slip back from an edge. Somebody who stands still is not safe there
    const float reach = ATTACK_DIST + (zombie->IsAttacking() && target->GetVel().AbsSquared() < 1.0f ? ATTACK_SLIP : 0.0f);
    const bool inrange = dir.AbsSquared() <= reach*reach && GetWorld()->IsVisible(zombie->GetOrigin(), target->GetOrigin());
    vec3_t next = target->GetOrigin();
    if(!inrange && !zombie->GetArcTo(target, &next))
        next = zombie->GetWayTo(target);
    quaternion_t qTo = zombie->TurnTo(next);
    quaternion_t qFrom = zombie->GetRot();

    zombie->SetRot(quaternion_t(qFrom, qTo, 0.5f));

    if(!inrange)
    {
        zombie->GetRot().GetVec3(&dir, NULL, NULL);

        vec3_t targetvel = dir*-zombie->GetSpeed() + zombie->GetSeparation();
        targetvel.y = zombie->GetVel().y; // preserve gravity
        zombie->SetVel(targetvel);
        zombie->SetAnimation(ANIMATION_RUN);
        zombie->StopAttack();
    }
    else
    {
        vec3_t vel = zombie->GetSeparation();
        vel.y = zombie->GetVel().y; // preserve gravity
        const CBSPLevel* bsp = GetWorld()->GetBSP();
        if(!zombie->locGetIsOnGround() && bsp->FindLadder(target->GetOrigin(), target->GetRadius(), LADDER_DIST) &&
           bsp->FindLadder(zombie->GetOrigin(), zombie->GetRadius(), 1.5f))
        {
            // Both are on a ladder: hold it with the next think (this is against the gravity)
            vel = vec3_t(0.0f, 0.5f*GetWorld()->GetGravity()*0.03f, 0.0f);
            SetThinktime(leveltime + 30);
        }
        else if(!zombie->locGetIsOnGround())
        {
            // E.g. at the end of a ladder or a jump: the victim must not push us
            // back over the edge
            dir.y = 0.0f;
            if(dir.AbsSquared() > 1.0f)
                dir.SetLength(zombie->GetSpeed());
            vel = vec3_t(dir.x, vel.y, dir.z);
            SetThinktime(leveltime + 30);
        }
        zombie->SetVel(vel);
        zombie->SetAnimation(ANIMATION_ATTACK);
        zombie->Attack(target, leveltime);
    }

    return false;
}

