#include "MoveCheck.h"
#include "GameLogic.h"
#include "World.h"
#include <algorithm>
#include <math.h>

#define MAX_AHEAD           0.3f    // The client clock can be this much ahead (jitter) in s ...
#define MAX_BEHIND          2.0f    // ... or behind (lag)
#define CLOCK_ADJUST        0.02f   // Forget 2 % of the time as difference between both clocks
#define SPEED_TOLERANCE     1.02f
#define DIST_TOLERANCE      3.0f    // in m
#define HEIGHT_TOLERANCE    7.0f    // in m
#define LADDER_TOLERANCE    0.3f    // in m
#define FLOOR_TOLERANCE     0.5f    // in m
#define WALL_TOLERANCE      0.3f    // in m
#define SLOW_FRAME          0.05f   // Players jump higher with a low framerate. Frame time in s

CMoveCheck::CMoveCheck()
{
    m_clockvalid = false;
    m_servertime = m_clienttime = 0;
    m_ahead = 0.0f;
    Reset(vec3_t::origin, 0);
}

void CMoveCheck::Reset(const vec3_t& pos, const uint32_t servertime)
{
    m_pos = pos;
    m_resettime = servertime;
    m_first = true;
    m_toofar = 0.0f;
    m_toohigh = 0.0f;
    m_floor = pos.y;
    m_airtime = 0.0f;
    m_airtimeerror = 0.0f;
}

const char* CMoveCheck::Move(const CWorld* world, const vec3_t& pos, const float radius, const vec3_t& midpos,
                             const uint32_t clienttime, const uint32_t servertime)
{
    // How much time does the player have for this movement?
    float dt = 0.0f;
    if(m_clockvalid)
    {
        const float svdt = 0.001f*(servertime - m_servertime);
        const int32_t diff = (int32_t)(clienttime - m_clienttime);
        if(diff < 0)
            return "time runs backwards";
        dt = 0.001f*diff;
        m_ahead += dt - svdt;
        m_servertime = servertime;
        m_clienttime = clienttime;
        if(m_ahead > MAX_AHEAD)
        {
            m_ahead = MAX_AHEAD;
            return "clock too fast";
        }
        if(m_ahead < -MAX_BEHIND) // a slow clock is no excuse for flying
        {
            dt += -MAX_BEHIND - m_ahead;
            m_ahead = -MAX_BEHIND;
        }
        const float adjust = CLOCK_ADJUST*svdt;
        m_ahead -= std::max(-adjust, std::min(m_ahead, adjust));
    }
    else
    {
        m_clockvalid = true;
        m_servertime = servertime;
        m_clienttime = clienttime;
        m_ahead = -2.0f*MAX_AHEAD; // this packet might be a late one
    }
    if(m_first) // We don't know when the client got the new position
    {
        dt = 0.001f*(servertime - m_resettime);
        m_airtimeerror = dt;
    }

    // Speed. Someone who slides down a steep wall is faster.
    const vec3_t way = pos - m_pos;
    const float dist = sqrtf(way.x*way.x + way.z*way.z);
    const float drop = std::max(0.0f, -way.y);
    const float toofar = std::max(0.0f, m_toofar + dist - drop - PLAYER_SPEED*SPEED_TOLERANCE*dt);
    if(toofar > DIST_TOLERANCE)
        return "too fast";

    // Height. The player might have touched the floor between the two positions.
    const float reach = CWorld::MaxVelocity()*dt + FLOOR_TOLERANCE;
    const float floornew = GetFloorDist(world, pos, radius, reach);
    const float floorold = GetFloorDist(world, m_pos, radius, reach);
    float floor = m_floor, airtime = m_airtime + dt, airtimeerror = m_airtimeerror;
    if(floornew <= FLOOR_TOLERANCE)
    {
        floor = pos.y - floornew;
        airtime = airtimeerror = 0.0f;
    }
    else if(floornew + floorold <= reach)
    {
        floor = std::max(pos.y - floornew, m_pos.y - floorold);
        airtime = airtimeerror = dt;
    }
    const float gravity = world->GetRecentGravity();
    const float jumptime = 2.0f*JUMP_SPEED/gravity;
    // GetMaxHeight has only one maximum, so we have to look at three points
    const float t0 = std::max(0.0f, airtime - airtimeerror);
    const float tmax = std::max(t0, std::min(airtime, jumptime*0.5f));
    const float height = std::max(GetMaxHeight(tmax, gravity), std::max(GetMaxHeight(t0, gravity), GetMaxHeight(airtime, gravity)));
    // Ladder. The player can hold it, so it counts like a floor. The way up
    // is limited by the speed.
    const bool ladder = world->GetBSP()->FindLadder(pos, radius, LADDER_DIST + LADDER_TOLERANCE) != NULL;
    const float toohigh = std::max(0.0f, m_toohigh + (ladder ? pos.y - m_pos.y : 0.0f) - CLIMB_SPEED*SPEED_TOLERANCE*dt);
    const bool climbing = ladder && toohigh <= DIST_TOLERANCE;
    if(pos.y > floor + height + HEIGHT_TOLERANCE && !climbing)
        return "flying";
    if(climbing)
    {
        floor = pos.y;
        airtime = airtimeerror = 0.0f;
    }
    // A wall can stop the fall. Then we start to fall again from here. But
    // never higher than before, or it would be possible to climb the wall.
    else if(airtime > jumptime*0.5f &&
       world->GetBSP()->IsSphereStuck(pos, radius + PLAYER_SPEED*std::min(dt, 0.1f) + WALL_TOLERANCE))
    {
        floor = std::min(pos.y, floor + height) - GetMaxHeight(jumptime*0.5f, gravity);
        airtime = jumptime*0.5f;
        airtimeerror = 0.0f;
    }

    if(!IsWayFree(world, m_pos, pos, midpos))
        return "wall";

    m_pos = pos;
    m_first = false;
    m_toofar = toofar;
    m_toohigh = std::min(toohigh, DIST_TOLERANCE);
    m_floor = floor;
    m_airtime = airtime;
    m_airtimeerror = airtimeerror;
    return NULL;
}

vec3_t CMoveCheck::LimitVelocity(vec3_t vel)
{
    vec3_t horizontal(vel.x, 0.0f, vel.z);
    horizontal.MaxLength(PLAYER_SPEED);
    vel = vec3_t(horizontal.x, vel.y, horizontal.z);
    vel.MaxLength(CWorld::MaxVelocity());
    return vel;
}

// Height of a jump after some time
float CMoveCheck::GetMaxHeight(const float airtime, const float gravity)
{
    const float v = JUMP_SPEED;
    const float g = gravity;
    const float t = std::min(airtime, 2.0f*v/g);
    const float height = v*t - 0.5f*g*t*(t - SLOW_FRAME);
    return height - 0.9f*v*(airtime - t); // from now on we are falling with a constant speed
}

float CMoveCheck::GetFloorDist(const CWorld* world, const vec3_t& pos, const float radius, const float maxdist)
{
    bsp_sphere_trace_t trace;
    trace.start = pos;
    trace.dir = vec3_t(0.0f, -maxdist, 0.0f);
    trace.radius = radius;
    world->GetBSP()->TraceSphere(&trace);
    if(trace.f >= 1.0f || trace.p.m_n.y < 0.1f) // you can climb a steep slope, but not a wall
        return 2.0f*maxdist;
    return std::max(0.0f, trace.f)*maxdist;
}

bool CMoveCheck::IsWayFree(const CWorld* world, const vec3_t& from, const vec3_t& to, const vec3_t& midpos)
{
    if(world->IsVisible(from, to))
        return true;

    // Maybe there is a corner. Did the player go around it?
    const vec3_t points[] = { midpos, vec3_t(from.x, to.y, from.z), vec3_t(to.x, from.y, to.z) };
    for(const vec3_t& point : points)
        if(world->IsVisible(from, point) && world->IsVisible(point, to))
            return true;
    return false;
}
