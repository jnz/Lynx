#include <algorithm>
#include <math.h>
#include "Shot.h"
#include "World.h"
#include "lynx.h"
#include "math/mathconst.h"

#define SHOT_BODY_WIDTH     0.7f    // in m from the middle, see CountBodies

CShotRandom::CShotRandom(const uint32_t shotid)
{
    m_state = shotid*2654435761u + 0x9e3779b9u;
    m_state ^= m_state >> 15;
    m_state *= 0x85ebca6bu;
    m_state ^= m_state >> 13;
}

float CShotRandom::Get()
{
    m_state = m_state*1664525u + 1013904223u;
    return (float)(m_state >> 8)/(float)0xffffff;
}

vec3_t CShotRandom::GetBulletDir(const vec3_t& dir, const vec3_t& side, const vec3_t& up, const float spread)
{
    const float angle = Get()*2.0f*lynxmath::PI;
    const float r = tanf(spread*lynxmath::DEGTORAD)*sqrtf(Get());
    return (dir + side*(r*cosf(angle)) + up*(r*sinf(angle))).Normalized();
}

// Does the bullet hit somebody on the way? The client does not know the hitboxes. If it is not
// sure, the bullet flies on: a hole behind a zombie is better than no hole at all.
static int CountBodies(CWorld* world, const int own, const vec3_t& start, const vec3_t& dir, const float length)
{
    int count = 0;
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
    {
        const CObj* obj = (*iter).second;
        if(obj->GetID() == own || (obj->GetFlags() & (OBJ_FLAGS_GHOST|OBJ_FLAGS_ITEM|OBJ_FLAGS_BODY)) ||
           (!obj->IsMonster() && obj->GetResource().find("player/") == std::string::npos))
            continue;
        const vec3_t diff = obj->GetOrigin() - start;
        const float flat = dir.x*dir.x + dir.z*dir.z;
        const float f = flat > 0.0001f ? (diff.x*dir.x + diff.z*dir.z)/flat : -1.0f;
        if(f <= 0.0f || f >= length)
            continue;
        const vec3_t miss = dir*f - diff;
        if(miss.x*miss.x + miss.z*miss.z < SHOT_BODY_WIDTH*SHOT_BODY_WIDTH && fabsf(miss.y) < 0.9f*obj->GetRadius())
            count++;
    }
    return count;
}

void ownshot_t::Trace(CWorld* world, const int own, const uint32_t shotid, const vec3_t& eye,
                      const vec3_t& dir, const vec3_t& side, const vec3_t& up, const float spread)
{
    const weapon_t* type = weapon_t::Get(weapon);
    const CBSPLevel* level = world->GetBSP();
    CShotRandom random(shotid);
    start = eye;
    bullets.clear();
    for(int i=0;i<type->bullets;i++)
    {
        // Through thin walls, like CGameObjPlayer::FireBullets
        const vec3_t way = random.GetBulletDir(dir, side, up, spread);
        bullet_t bullet;
        bsp_sphere_trace_t trace;
        trace.start = eye;
        trace.radius = 0.01f;
        float wall = type->GetWallDepth();
        for(;;)
        {
            vec3_t exit, normal;
            trace.dir = way*std::max(type->maxdist - (trace.start - eye).Abs(), 0.1f);
            trace.f = 1.0f;
            level->TraceSphere(&trace);
            bullet.end = trace.start + trace.dir*std::min(trace.f, 1.0f);
            if(trace.f >= 1.0f || trace.sky || CountBodies(world, own, eye, way, (bullet.end - eye).Abs()) >= type->pierce)
                break;
            bullet.walls.push_back(std::make_pair(bullet.end, trace.p.m_n));
            if(!level->FindExit(bullet.end, trace.p.m_n, way, wall, &exit, &normal))
                break;
            bullet.walls.push_back(std::make_pair(exit, normal));
            wall -= std::max((exit - bullet.end).Abs(), 0.02f*UNITS_PER_METER);
            trace.start = exit + way*0.02f;
        }
        bullets.push_back(bullet);
    }
}
