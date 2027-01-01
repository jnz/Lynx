#include <algorithm>
#include <math.h>
#include "Shot.h"
#include "World.h"
#include "Stream.h"
#include "GameObjZombie.h"
#include "GameObjPlayer.h"
#include "lynx.h"
#include "math/mathconst.h"

void shot_input_t::Write(CStream* stream) const
{
    stream->WriteBYTE(weapon);
    if(!IsShot())
        return;
    stream->WriteBYTE(aim);
    stream->WriteWORD(id);
}

bool shot_input_t::Read(CStream* stream)
{
    stream->ReadBYTE(&weapon);
    if(IsShot())
    {
        stream->ReadBYTE(&aim);
        stream->ReadWORD(&id);
    }
    return !stream->GetReadOverflow() && weapon < WEAPON_COUNT && aim < AIM_COUNT;
}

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

void ownshot_t::Trace(CWorld* world, const int own, const uint32_t shotid, const vec3_t& eye,
                      const vec3_t& dir, const vec3_t& side, const vec3_t& up, const float spread)
{
    const weapon_t* type = weapon_t::Get(weapon);
    const CBSPLevel* level = world->GetBSP();
    CShotRandom random(shotid);
    start = eye;
    bullets.clear();
    victims.clear();

    std::vector<CObj*> bodies;
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
    {
        CObj* obj = (*iter).second;
        if(obj->IsMonster())
            CGameObjZombie::SetBoxes(obj);
        else if(obj->GetID() != own && !(obj->GetFlags() & (OBJ_FLAGS_GHOST|OBJ_FLAGS_BODY)) &&
                obj->GetResource().find("player/") != std::string::npos)
            CGameObjPlayer::SetBoxes(obj);
        else
            continue;
        bodies.push_back(obj);
    }
    for(int i=0;i<type->bullets;i++)
    {
        // Through thin walls, like CGameObjPlayer::FireBullets
        const vec3_t way = random.GetBulletDir(dir, side, up, spread);
        bullet_t bullet;
        std::vector<std::pair<float, const CObj*>> hits; // distance
        for(const CObj* obj : bodies)
        {
            float f;
            vec3_t normal;
            if(obj->TraceRay(eye, way, 0.0f, &f, &normal) && f < type->maxdist)
                hits.push_back(std::make_pair(f, obj));
        }
        std::sort(hits.begin(), hits.end());
        if((int)hits.size() > type->pierce)
            hits.resize(type->pierce);
        // The last one stops the bullet
        const float maxdist = (int)hits.size() == type->pierce ? hits.back().first : type->maxdist;
        bsp_sphere_trace_t trace;
        trace.start = eye;
        trace.radius = 0.01f;
        float wall = type->GetWallDepth();
        for(;;)
        {
            vec3_t exit, normal;
            trace.dir = way*std::max(maxdist - (trace.start - eye).Abs(), 0.01f);
            trace.f = 1.0f;
            level->TraceSphere(&trace);
            bullet.end = trace.start + trace.dir*std::min(trace.f, 1.0f);
            if(trace.f >= 1.0f || trace.sky)
                break;
            bullet.walls.push_back(std::make_pair(bullet.end, trace.p.m_n));
            if(!level->FindExit(bullet.end, trace.p.m_n, way, wall, &exit, &normal))
                break;
            bullet.walls.push_back(std::make_pair(exit, normal));
            wall -= std::max((exit - bullet.end).Abs(), 0.02f*UNITS_PER_METER);
            trace.start = exit + way*0.02f;
        }
        for(const auto& hit : hits)
            if(hit.first <= (bullet.end - eye).Abs() + 0.02f && hit.second->IsMonster() &&
               std::none_of(victims.begin(), victims.end(), [&](const victim_t& victim) { return victim.objid == hit.second->GetID(); }))
                victims.push_back({ hit.second->GetID(), eye + way*hit.first, way });
        bullets.push_back(bullet);
    }
}
