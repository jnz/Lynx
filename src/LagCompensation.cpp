#include "LagCompensation.h"
#include "ServerClient.h"
#include <algorithm>

void CLagCompensation::Record(CWorld* world)
{
    const uint32_t now = world->GetLeveltime();

    m_history.emplace_back();
    entry_t& entry = m_history.back();
    entry.leveltime = now;
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();iter++)
        entry.objs[(*iter).first] = (*iter).second->GetMovement();

    // Keep one entry that is older than the limit
    while(m_history.size() > 2 && now - m_history[1].leveltime > SV_MAX_LAG_COMPENSATION)
        m_history.pop_front();
}

void CLagCompensation::RunInPast(CWorld* world, const int excludeid, uint32_t leveltime, const std::function<void()>& func) const
{
    const uint32_t now = world->GetLeveltime();
    if(leveltime == 0 || leveltime >= now) // the time comes from the client, so it can be anything
    {
        func();
        return;
    }
    if(now - leveltime > SV_MAX_LAG_COMPENSATION)
        leveltime = now - SV_MAX_LAG_COMPENSATION;

    // Find the two entries around leveltime
    const entry_t* before = NULL;
    const entry_t* after = NULL;
    for(size_t i=0;i<m_history.size();i++)
    {
        if(m_history[i].leveltime <= leveltime)
            before = &m_history[i];
        else
        {
            after = &m_history[i];
            break;
        }
    }
    if(!before)
    {
        func();
        return;
    }

    // Move the objects back in time
    std::vector<std::pair<CObj*, obj_movement_t> > moved;
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();iter++)
    {
        CObj* obj = (*iter).second;
        if(obj->GetID() == excludeid || (obj->GetFlags() & (OBJ_FLAGS_GHOST|OBJ_FLAGS_ITEM)))
            continue;
        const auto old1 = before->objs.find(obj->GetID());
        if(old1 == before->objs.end())
            continue; // it is new

        const obj_movement_t current = obj->GetMovement();
        const obj_movement_t* old2 = &current;
        uint32_t time2 = now;
        if(after)
        {
            const auto iter2 = after->objs.find(obj->GetID());
            if(iter2 == after->objs.end())
                continue;
            old2 = &(*iter2).second;
            time2 = after->leveltime;
        }

        const float f = (float)(leveltime - before->leveltime)/(float)(time2 - before->leveltime);
        vec3_t origin;
        quaternion_t rot;
        obj_movement_t::Interpolate((*old1).second, *old2, f, &origin, &rot);
        moved.push_back(std::make_pair(obj, current));
        obj->SetOrigin(origin);
        obj->SetRot(rot);
    }

    func();

    // And back to the future
    for(size_t i=0;i<moved.size();i++)
    {
        moved[i].first->SetOrigin(moved[i].second.origin);
        moved[i].first->SetRot(moved[i].second.rot);
    }
}

bool CLagCompensation::TraceObj(CWorld* world, world_obj_trace_t* trace, const float maxdist, uint32_t leveltime) const
{
    bool hit = false;
    RunInPast(world, trace->excludeobj_id, leveltime, [&]() { hit = world->TraceObj(trace, maxdist); });
    return hit;
}
