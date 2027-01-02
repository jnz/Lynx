#include <stdio.h>
#include "WorldClient.h"
#include "ServerClient.h"
#include "lynxsys.h"
#include <algorithm>

#define SMOOTH_TIME         50      // ms before and after rendertime. More is not known yet, see RENDER_DELAY
#define SMOOTH_STEP         10      // ms
#define SMOOTH_MAX_DIST     3.0f    // nobody is that fast, this is a teleport

CWorldClient::CWorldClient(void) : m_ghostobj(this)
{
    m_localobj = &m_ghostobj;
    m_localobjid = 0;
    m_teleportid = 0;
    m_ghostobj.SetOrigin(vec3_t(0,1000.0f,0));

    m_interpworld.m_pbsp = &m_bsptree; // a new level is loaded into the same object, so the pointer stays valid
    m_interpworld.m_presman = &m_resman;
    m_interpworld.state1.leveltime = m_interpworld.state1.worldid = 0;
    m_interpworld.state2.leveltime = m_interpworld.state2.worldid = 0;
    m_updatetime = SERVER_UPDATETIME;
    m_movetime = 0;
}

CWorldClient::~CWorldClient(void)
{
}

CObj* CWorldClient::GetLocalObj() const
{
    return m_localobj;
}

void CWorldClient::SetLocalObj(int id, uint8_t teleportid)
{
    // Don't touch the old m_localobj here: the object might have been deleted
    // by the latest snapshot.
    CObj* obj = (id != 0) ? GetObj(id) : NULL;
    if(!obj)
    {
        m_localobj = &m_ghostobj;
        m_localobjid = 0;
        return;
    }

    if(m_localobjid != id)
    {
        m_ghostobj.CopyObjStateFrom(obj);
    }
    else if(teleportid != m_teleportid)
    {
        m_ghostobj.SetOrigin(obj->GetOrigin());
        m_ghostobj.SetVel(obj->GetVel());
    }
    else if((m_ghostobj.GetOrigin()-obj->GetOrigin()).AbsSquared() >= MAX_SV_CL_POS_DIFF)
    {
        fprintf(stderr, "CL: Reset position\n");
        m_ghostobj.SetOrigin(obj->GetOrigin());
    }
    m_localobj = obj;
    m_localobjid = id;
    m_teleportid = teleportid;
}

void CWorldClient::Update(const float dt, const uint32_t ticks)
{
    // Don't call CWorld::Update: the leveltime and the worldid are set by the
    // snapshots from the server.
    UpdatePendingObjs();

    CObj* controller = GetLocalController();
    ObjMove(controller, dt);
    m_movetime += (uint32_t)(dt*1000.0f + 0.5f);

    if(!m_clock.IsValid())
        return;
    const uint32_t rendertime = m_clock.GetServerTime(ticks) - GetRenderDelay();
    if(m_interpworld.IsFinished(rendertime))
        CreateClientInterp(rendertime);
    m_interpworld.Interpolate(rendertime);
    SmoothPlayers(rendertime);
}

bool CWorldClient::GetPosition(const int id, const uint32_t time, vec3_t* pos, quaternion_t* rot) const
{
    const world_state_obj_t* next = NULL;
    uint32_t nexttime = 0;
    for(const world_state_t& world : m_history) // the latest one first
    {
        const world_state_obj_t* obj = world.FindObj(id);
        if(!obj)
            return false;
        const obj_movement_t movement = obj->state->GetMovement();
        const int32_t dt = (int32_t)(time - world.leveltime);
        if(dt >= 0)
        {
            if(next)
                obj_movement_t::Interpolate(movement, next->state->GetMovement(), (float)dt/(nexttime - world.leveltime), pos, rot);
            else
            {
                *pos = movement.origin + movement.vel*(0.001f*std::min(dt, SMOOTH_TIME));
                *rot = movement.rot;
            }
            return true;
        }
        next = obj;
        nexttime = world.leveltime;
    }
    return false;
}

void CWorldClient::SmoothPlayers(const uint32_t rendertime)
{
    for(OBJITER iter=m_interpworld.ObjBegin();iter!=m_interpworld.ObjEnd();iter++)
    {
        CObj* obj = (*iter).second;
        if(obj->GetResource().find("player/") == std::string::npos)
            continue;
        vec3_t sum, pos;
        const quaternion_t center = obj->GetRot();
        quaternion_t rot;
        float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
        int count = 0;
        bool valid = true;
        for(int t=-SMOOTH_TIME;t<=SMOOTH_TIME && valid;t+=SMOOTH_STEP, count++)
        {
            valid = GetPosition(obj->GetID(), rendertime + t, &pos, &rot) &&
                    (pos - obj->GetOrigin()).AbsSquared() < SMOOTH_MAX_DIST*SMOOTH_MAX_DIST;
            sum += pos;
            // q and -q are the same direction
            const float sign = rot.x*center.x + rot.y*center.y + rot.z*center.z + rot.w*center.w < 0.0f ? -1.0f : 1.0f;
            x += sign*rot.x;
            y += sign*rot.y;
            z += sign*rot.z;
            w += sign*rot.w;
        }
        if(!valid)
            continue;
        obj->SetOrigin(sum*(1.0f/count));
        quaternion_t average(x, y, z, w);
        average.Normalize();
        obj->SetRot(average);
    }
}

uint32_t CWorldClient::GetRenderDelay() const
{
    return RENDER_DELAY(m_updatetime);
}

void CWorldClient::SetUpdateTime(const uint32_t updatetime)
{
    m_updatetime = std::max((uint32_t)SERVER_MIN_UPDATETIME, std::min(updatetime, (uint32_t)SERVER_MAX_UPDATETIME));
}

bool CWorldClient::Serialize(bool write, CStream* stream, const world_state_t* oldstate)
{
    const bool success = CWorld::Serialize(write, stream, oldstate);
    if(success && !write)
        AddWorldToHistory();

    return success;
}

void CWorldClient::AddWorldToHistory()
{
    FillGaps();
    m_history.push_front(GetWorldState());
    m_clock.AddSample(CLynxSys::GetTicks(), GetLeveltime());

    while(GetLeveltime() - m_history.back().leveltime > MAX_CLIENT_HISTORY)
        m_history.pop_back();
}

void CWorldClient::FillGaps()
{
    assert(!m_received.empty());
    const world_state_t& latest = m_received.rbegin()->second;
    const uint32_t now = latest.leveltime;
    std::map<int, last_movement_t> lastmovement;
    bool repaired = false;

    for(WORLD_STATE_OBJITERCONST iter=latest.ObjBegin();iter!=latest.ObjEnd();iter++)
    {
        const int id = (*iter).first;
        CObj* obj = GetObj(id);
        assert(obj);
        const auto last = m_lastmovement.find(id);
        const bool known = last != m_lastmovement.end();
        if((*iter).second.time == now || !known)
        {
            const obj_movement_t movement = obj->GetMovement();
            // Now we know the way between the two positions
            if(known)
            {
                const last_movement_t& from = (*last).second;
                for(world_state_t& world : m_history)
                {
                    if((int32_t)(world.leveltime - from.time) <= 0)
                        break;
                    obj_movement_t between = movement;
                    const float f = (float)(world.leveltime - from.time)/(float)(now - from.time);
                    between.vel = vec3_t::Lerp(from.movement.vel, movement.vel, f);
                    obj_movement_t::Interpolate(from.movement, movement, f, &between.origin, &between.rot);
                    world.SetMovement(id, between);
                    repaired = true;
                }
            }
            lastmovement[id] = { now, movement };
        }
        else
        {
            // Until then, it moves on with the last known speed
            const last_movement_t& from = (*last).second;
            const uint32_t dt = std::min(now - from.time, (uint32_t)MAX_CLIENT_EXTRAPOLATION);
            obj->SetOrigin(from.movement.origin + from.movement.vel*(0.001f*dt));
            obj->SetVel(from.movement.vel);
            obj->SetRot(from.movement.rot);
            lastmovement[id] = from;
        }
    }
    m_lastmovement.swap(lastmovement);

    if(!repaired)
        return;
    for(const world_state_t& world : m_history) // the renderer has a copy
    {
        if(world.worldid == m_interpworld.state1.worldid)
            m_interpworld.state1 = world;
        if(world.worldid == m_interpworld.state2.worldid)
            m_interpworld.state2 = world;
    }
}

/*
    Vorbereiten von Interpolierter Welt
 */
void CWorldClient::CreateClientInterp(const uint32_t rendertime)
{
    // Jetzt werden die beiden world_state_t Objekte gesucht, die um den Renderzeitpunkt liegen
    std::list<world_state_t>::iterator state1 = m_history.begin(); // worldstate vor rendertime
    std::list<world_state_t>::iterator state2 = m_history.begin(); // worldstate nach rendertime
    while(state1 != m_history.end() &&
          (state1 == m_history.begin() || (int32_t)(rendertime - (*state1).leveltime) <= 0))
    {
        state2 = state1;
        state1++;
    }
    // If there is no new snapshot, state2 is the latest one. The objects
    // move to their last known position and wait there.
    if(state1 == m_history.end() || (*state2).worldid == m_interpworld.state2.worldid)
        return;

    world_state_t& w1 = m_interpworld.state1;
    world_state_t& w2 = m_interpworld.state2;
    w1 = (*state1);
    w2 = (*state2);

    CObj* obj;
    WORLD_STATE_OBJITER objiter;
    for(objiter =  w1.ObjBegin();
        objiter != w1.ObjEnd(); objiter++)
    {
        int id = (*objiter).first;

        // Prüfen, ob Obj auch in w2 vorkommt
        if(!w2.ObjStateExists(id))
        {
            //assert(0); // OK soweit?
            // Könnte man hier gleich löschen und die Schleife am Ende sparen?
            continue;
        }

        obj_state_t objstate;
        w1.GetObjState(id, objstate);
        obj = m_interpworld.GetObj(id);
        if(!obj)
        {
            obj = new CObj(&m_interpworld);
            obj->SetObjState(&objstate, id);
            m_interpworld.AddObj(obj);
        }
        else
        {
            obj->SetObjState(&objstate, id);
        }
    }
    // Objekte löschen, die es jetzt nicht mehr gibt
    OBJITER deliter;
    for(deliter = m_interpworld.ObjBegin();deliter != m_interpworld.ObjEnd(); deliter++)
    {
        obj = (*deliter).second;
        if(!w1.ObjStateExists(obj->GetID()) ||
           !w2.ObjStateExists(obj->GetID()))
            m_interpworld.DelObj(obj->GetID());
    }

    m_interpworld.UpdatePendingObjs();
}

bool CWorldInterp::IsFinished(const uint32_t rendertime) const
{
    return (int32_t)(rendertime - state2.leveltime) > 0;
}

uint32_t CWorldInterp::GetRenderTime() const
{
    return state1.leveltime + (uint32_t)(f*(state2.leveltime - state1.leveltime));
}

void CWorldInterp::Interpolate(const uint32_t rendertime) // Interpoliert zwischen versch. world_state_t
{
    const uint32_t updategap = state2.leveltime - state1.leveltime;

    if(updategap < 1)
        return;

    f = (float)(int32_t)(rendertime - state1.leveltime)/updategap;

    // If there is no new snapshot, the objects wait at their last known position
    f = std::max(0.0f, std::min(f, 1.0f));

    for(OBJITER iter = ObjBegin();iter != ObjEnd(); iter++)
    {
        CObj* obj = (*iter).second;
        const world_state_obj_t* obj1 = state1.FindObj(obj->GetID());
        const world_state_obj_t* obj2 = state2.FindObj(obj->GetID());
        const bool exists = obj1 && obj2;
        assert(exists); // wenn das schief geht, muss geprüft werden, ob das objekt richtig in die interp world eingefügt wurde
        if(!exists)
            continue;

        vec3_t origin;
        quaternion_t rot;
        obj_movement_t::Interpolate(obj1->state->GetMovement(), obj2->state->GetMovement(), f, &origin, &rot);
        obj->SetOrigin(origin);
        obj->SetRot(rot);
    }
}
