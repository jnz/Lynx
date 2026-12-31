#include <assert.h>
#include <algorithm>
#include <math.h>
#include "GameLogic.h"

#define CROWD_DIST          3.0f    // from the center of the player to the one of the zombie
#define CROWD_HEIGHT        3.0f
#define CROWD_SLOWDOWN      0.35f

float CGameLogic::GetFriendlyFire()
{
    const float factor = CLynx::cfg.GetVarFloat("sv_friendlyfire", 0.0f)->value;
    return factor > 0.0f ? std::min(factor, 1.0f) : 0.0f; // also for nonsense like NaN
}

CGameLogic::CGameLogic(CWorld* world, CServer* server)
{
    m_world = world;
    m_server = server;
}

CGameLogic::~CGameLogic(void)
{
}

bool CGameLogic::InitGame(const char* level)
{
    assert(0);
    return true;
}

void CGameLogic::Notify(EventNewClientConnected e)
{
    assert(0);
}

void CGameLogic::Notify(EventClientDisconnected e)
{
    assert(0);
}

void CGameLogic::Update(const float dt, const uint32_t ticks)
{
    assert(0);
}

// Like in Quake 2: forward goes up, or down if you look down. There is no
// gravity, so without a key we just stay here.
bool CGameLogic::ClientClimb(CObj* obj, const vec3_t& look, const vec3_t& side,
                             const float forward, const float right, const bool jump)
{
    const vec3_t pos = obj->GetOrigin();
    const float radius = obj->GetRadius();
    const ladder_t* ladder = GetWorld()->GetBSP()->FindLadder(pos, radius, LADDER_DIST);
    // Someone who stands on the roof has to be able to walk to the edge
    if(!ladder || (obj->locGetIsOnGround() && pos.y - radius > ladder->max.y - 1.0f))
    {
        obj->locSetLadder(CObj::LADDER_NONE);
        return false;
    }

    const vec3_t ahead(side.z, 0.0f, -side.x); // also works if we look straight up
    const bool facing = ahead*ladder->dir > 0.3f;
    vec3_t vel = ahead*forward + side*right;
    if(obj->locGetLadder() == CObj::LADDER_JUMP)
    {
        if(obj->locGetIsOnGround())
            obj->locSetLadder(CObj::LADDER_NONE);
        else // away from the ladder
            obj->SetVel(ladder->dir*(-0.7f*PLAYER_SPEED) + vec3_t(0.0f, obj->GetVel().y, 0.0f));
        return !obj->locGetIsOnGround();
    }
    if(obj->locGetLadder() == CObj::LADDER_NONE && !facing)
        return false;

    // Up or down?
    float climb = 0.0f;
    if(facing)
        climb = look.y > -0.4f ? forward : -forward;
    if(obj->locGetIsOnGround() && (climb <= 0.0f || jump)) // walk away, or jump against the ladder
    {
        obj->locSetLadder(CObj::LADDER_NONE);
        return false;
    }
    if(!facing && vel.AbsSquared() > 0.1f) // it is possible to look around, but not to climb backwards
    {
        obj->locSetLadder(CObj::LADDER_NONE);
        return false;
    }
    if(jump)
    {
        obj->locSetLadder(CObj::LADDER_JUMP);
        obj->SetVel(ladder->dir*(-0.7f*PLAYER_SPEED) + vec3_t(0.0f, CLIMB_SPEED, 0.0f));
        return true;
    }
    const float inside = vel*ladder->dir;
    if(inside > 0.0f && pos.y - radius < ladder->max.y - 0.7f && ladder->GetDist(pos) < radius)
        vel -= ladder->dir*inside; // not every ladder is solid
    if(climb > 0.0f && pos.y - radius > ladder->max.y - 0.7f)
    {
        // Don't fall down on the other side, if there is no floor behind the
        // ladder. It is still possible to go sideways.
        bsp_sphere_trace_t trace;
        trace.start = pos;
        trace.dir = ladder->dir*(2.0f*radius + 1.0f);
        trace.radius = radius*0.9f;
        GetWorld()->GetBSP()->TraceSphere(&trace);
        if(trace.f >= 1.0f)
        {
            trace.start += trace.dir;
            trace.dir = vec3_t(0.0f, -6.0f, 0.0f);
            GetWorld()->GetBSP()->TraceSphere(&trace);
            if(trace.f >= 1.0f)
            {
                climb = 0.0f;
                vel -= ladder->dir*(vel*ladder->dir);
            }
        }
    }
    obj->locSetLadder(CObj::LADDER_CLIMB);
    vel -= ladder->dir*std::min(vel*ladder->dir, 0.0f); // the way back would be off the ladder
    vel.MaxLength(1.0f);
    vel = vel*(0.4f*CLIMB_SPEED);
    vel.y = climb*CLIMB_SPEED;
    obj->SetVel(vel);
    return true;
}

// Only the client calculates this, so it is not affected by the delay of the
// network. The server accepts everyone who is slower than possible.
float CGameLogic::GetCrowdFactor(const CObj* clientobj, const vec3_t& dir) const
{
    const vec3_t pos = clientobj->GetOrigin();
    const vec3_t way = dir.Normalized();
    float crowd = 0.0f;
    for(OBJITER iter=m_world->ObjBegin();iter!=m_world->ObjEnd();iter++)
    {
        const CObj* obj = (*iter).second;
        vec3_t diff = obj->GetOrigin() - pos;
        if(fabsf(diff.y) > CROWD_HEIGHT || diff.x*diff.x + diff.z*diff.z > CROWD_DIST*CROWD_DIST || !obj->IsMonster())
            continue;
        diff.y = 0.0f;
        const float dist = diff.Abs();
        // It is always possible to run away from them
        if(dist > 0.01f && diff*way < 0.0f)
            continue;
        crowd += 1.0f - dist/CROWD_DIST;
    }
    return 1.0f - CROWD_SLOWDOWN*std::min(1.5f*crowd, 1.0f);
}

void CGameLogic::ClientMove(CObj* clientobj, const std::vector<std::string>& clcmdlist)
{
    vec3_t velocity, dir, side;
    vec3_t newdir(0,0,0);
    vec3_t jump(0,0,0);
    quaternion_t rot;

    velocity = clientobj->GetVel();
    rot = clientobj->GetRot();
    rot.GetVec3(&dir, NULL, &side);
    dir = -dir;

    for(size_t i=0;i<clcmdlist.size();i++)
    {
        if(clcmdlist[i] == "+mf") // move forward
        {
            newdir += dir;
        }
        else if(clcmdlist[i] == "+mb") // move backward
        {
            newdir -= dir;
        }
        else if(clcmdlist[i] == "+ml") // move left
        {
            newdir -= side;
        }
        else if(clcmdlist[i] == "+mr") // move right
        {
            newdir += side;
        }
        else if(clcmdlist[i] == "+jmp") // jump
        {
            jump = vec3_t(0,1.0f,0);
        }
    }

    const auto pressed = [&clcmdlist](const char* cmd) {
        return std::find(clcmdlist.begin(), clcmdlist.end(), cmd) != clcmdlist.end() ? 1.0f : 0.0f;
    };
    const bool jumpkey = jump.y > 0.0f;
    const bool newjump = jumpkey && !clientobj->locGetJumpKey();
    clientobj->locSetJumpKey(jumpkey);
    if(ClientClimb(clientobj, dir, side, pressed("+mf") - pressed("+mb"), pressed("+mr") - pressed("+ml"), newjump))
        return;

    newdir.y = 0;
    if(newdir.AbsSquared() > 0.1f)
        newdir.SetLength(PLAYER_SPEED*GetCrowdFactor(clientobj, newdir)*(pressed("+zoom") > 0.0f ? AIM_SPEED : 1.0f)); // Speed
    newdir.y += velocity.y; // keep original y velocity
    if(clientobj->locGetIsOnGround())
        newdir += jump * JUMP_SPEED;
    clientobj->SetVel(newdir);
}

void CGameLogic::ClientMouse(CObj* clientobj, float lat, float lon)
{
    // Welt sichtbare Rotation nur entlang der y-Achse anhand von lat und lon berechnen
    //quaternion_t qlat(vec3_t::xAxis, lat*lynxmath::DEGTORAD);
    quaternion_t qlon(vec3_t::yAxis, lon*lynxmath::DEGTORAD);
    clientobj->SetRot(qlon/**qlat*/);
}

