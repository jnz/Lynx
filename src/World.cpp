#include <assert.h>
#include <limits.h>
#include <algorithm>
#include <stdio.h>
#include "math/mathconst.h"
#include "World.h"
#include <math.h>
#include <list>
#include "lynxsys.h"

#define GRAVITY                (120.0f) // the default value

CWorld::CWorld() : m_resman(this)
{
    state.worldid = 0;
    m_leveltimestart = CLynxSys::GetTicks();
    state.leveltime = 0;
    m_levelerror = false;
    m_gravity = m_oldgravity = GRAVITY;
    m_gravitytime = 0;
}

CWorld::~CWorld()
{
    Shutdown();
}

void CWorld::Shutdown()
{
    DeleteAllObjs();
    assert(m_objlist.size()==0);
    assert(m_addobj.size()==0);
    assert(m_removeobj.size()==0);
}

void CWorld::AddObj(CObj* obj, bool inthisframe)
{
    assert(obj && !GetObj(obj->GetID()));
    if(!obj)
        return;

    if(inthisframe)
        m_objlist[obj->GetID()] = obj;
    else
        m_addobj.push_back(obj);
}

void CWorld::DelObj(int objid)
{
    assert(GetObj(objid));
    if(GetObj(objid))
        m_removeobj.push_back(objid);
}

CObj* CWorld::GetObj(int objid)
{
    OBJITER iter;
    iter = m_objlist.find(objid);
    if(iter == m_objlist.end())
        return NULL;
    return (*iter).second;
}

void CWorld::DeleteAllObjs()
{
    OBJITER iter;

    UpdatePendingObjs(); // clear pending queues
    for(iter = ObjBegin();iter!=ObjEnd();iter++)
        delete (*iter).second;
    m_objlist.clear();
}

const std::vector<CObj*> CWorld::GetNearObj(const vec3_t& origin, const float radius, const int exclude, const int type) const
{
    // All objects one after the other: there are only some hundred
    std::vector<CObj*> objlist;
    const float radius2 = radius * radius;
    CObj* obj;
    OBJITERCONST iter;
    for(iter = m_objlist.begin();iter!=m_objlist.end();iter++)
    {
        obj = (*iter).second;
        if(obj->GetFlags() & OBJ_FLAGS_GHOST)
            continue;

        if(obj->GetID() != exclude && (obj->GetOrigin() - origin).AbsSquared() < radius2 &&
            ((obj->GetType() == type) || type < 0 ))
            objlist.push_back(obj);
    }
    return objlist;
}

// Returns objects within radius, where the obj type is in objtypes array
const std::vector<CObj*> CWorld::GetNearObjByTypeList(const vec3_t& origin,
                                                      const float radius,
                                                      const int exclude,
                                                      const std::vector<int>& objtypes) const
{
    std::vector<CObj*> objlist;
    OBJITERCONST iter;
    for(iter = m_objlist.begin(); iter != m_objlist.end(); iter++)
    {
        CObj* obj = (*iter).second;
        if(obj->GetFlags() & OBJ_FLAGS_GHOST) // ignore ghosts always
            continue;

        if( ( obj->GetID() == exclude ) ||
            ( (obj->GetOrigin() - origin).Abs() > radius + obj->GetRadius() ) )
        {
            continue;
        }

        // STL really sometimes creates an unreadable mess.
        // Check the objtypes vector, if the type is in the list.
        // If yes, the caller wants this obj in the return list.
        for(std::vector<int>::const_iterator typeiter = objtypes.begin();
            typeiter != objtypes.end(); typeiter++)
        {
            if(obj->GetType() == (*typeiter))
                objlist.push_back(obj);
        }
    }
    return objlist;
}

void CWorld::Update(const float dt, const uint32_t ticks)
{
    state.leveltime = ticks - m_leveltimestart;
    state.worldid++;

    UpdatePendingObjs();
}

void PM_ClipVelocity(const vec3_t& in, const vec3_t& normal, vec3_t& out, const float overbounce)
{
    float backoff;
    float change;
    int i;

    // Determine how far along plane to slide based on incoming direction.
    // Scale by overbounce factor.
    backoff = in*normal * overbounce;

    for(i=0; i<3; i++)
    {
        change = normal[i]*backoff;
        out[i] = in[i] - change;
    }
}


#define MAX_CLIP_PLANES      5
#define OVERCLIP            (1.01f)
#define F_SCALE             (0.98f)
#define BOUNCE_FRICTION     0.8f    // along the wall
#define BOUNCE_MIN_SPEED    5.0f
#define MAX_VELOCITY        (75.0f) // m/s, the zombies need this for the highest jumps (NAV_DROP)
#define STEP_HEIGHT         CWorld::StepHeight()
#define GROUND_DIST         (0.05f) // an object this close to the floor is standing on it

// Up, forward and down again, like in Quake. result is the position without
// the step. Returns false if there is no step or if it is of no use.
bool CWorld::StepUp(const vec3_t& start, const vec3_t& vel, const float radius, const float dt, vec3_t* result) const
{
    const vec3_t way(vel.x*dt, 0.0f, vel.z*dt);
    if(way.AbsSquared() < 1e-8f || vel.y > 1.0f) // standing or jumping
        return false;

    bsp_sphere_trace_t trace;
    trace.radius = radius;
    trace.start = start;
    trace.dir = vec3_t(0.0f, STEP_HEIGHT, 0.0f);
    GetBSP()->TraceBody(&trace);
    vec3_t pos = start + trace.dir*std::min(trace.f, 1.0f)*F_SCALE;

    // The way can be blocked by a wall next to the stairs, so slide along it
    trace.start = pos;
    trace.dir = way;
    GetBSP()->TraceBody(&trace);
    pos += trace.dir*std::min(trace.f, 1.0f)*F_SCALE;
    if(trace.f < 1.0f)
    {
        const vec3_t rest = way*(1.0f - trace.f);
        vec3_t wall(trace.p.m_n.x, 0.0f, trace.p.m_n.z);
        if(wall.AbsSquared() < 1e-6f)
            return false;
        wall.Normalize();
        trace.start = pos;
        trace.dir = rest - wall*(rest*wall)*OVERCLIP;
        GetBSP()->TraceBody(&trace);
        pos += trace.dir*std::min(trace.f, 1.0f)*F_SCALE;
    }

    const auto progress = [&](const vec3_t& p) { return (p - start)*way; };
    if(progress(pos) < 0.1f*way.AbsSquared()) // a wall
        return false;
    // Sliding over the edge of a step can be as fast as the step, but it
    // would throw the object into the air.
    if(progress(pos) < 0.8f*progress(*result))
        return false;

    const float up = pos.y - start.y;
    trace.start = pos;
    trace.dir = vec3_t(0.0f, -up, 0.0f);
    GetBSP()->TraceBody(&trace);
    if(trace.f >= 1.0f || trace.f < 0.0f) // nothing to stand on
        return false;
    pos += trace.dir*trace.f*F_SCALE;

    if(trace.p.m_n.y <= 0.7f)
    {
        // We are at the edge of the step. Is there a floor behind the edge, or
        // is this a steep slope? And is it low enough?
        vec3_t behind(-trace.p.m_n.x, 0.0f, -trace.p.m_n.z);
        behind.Normalize();
        const float width = std::min(radius, BODY_WIDTH); // the lower end of the body
        const vec3_t contact = pos - vec3_t(0.0f, radius - width, 0.0f) - trace.p.m_n*width;
        bsp_sphere_trace_t probe;
        probe.radius = 0.05f;
        probe.start = contact + behind*0.15f + vec3_t(0.0f, 0.3f, 0.0f);
        probe.dir = vec3_t(0.0f, -0.6f, 0.0f);
        GetBSP()->TraceSphere(&probe);
        if(probe.f >= 1.0f || probe.p.m_n.y <= 0.7f)
            return false;
        const float floor = probe.start.y + probe.dir.y*probe.f - probe.radius;
        if(floor - (start.y - radius) > STEP_HEIGHT)
            return false;
    }

    if(GetBSP()->IsBodyStuck(pos, radius))
        return false;
    *result = pos;
    return true;
}

void CWorld::ObjMove(CObj* obj, const float dt) const
{
    if(obj->GetFlags() & OBJ_FLAGS_GHOST)
        return;
    if(dt > 0.03f) // slow computer: smaller steps are more accurate, e.g. on stairs
    {
        ObjMove(obj, 0.5f*dt);
        ObjMove(obj, 0.5f*dt);
        return;
    }

    bool groundhit = false; // obj on ground?
    bool wallhit = false; // contact with level geometry
    bool steephit = false; // contact with something that is not a floor
    bool falling = false; // stopped by a wall, but not by a floor
    plane_t wallplane;

    bsp_sphere_trace_t trace;
    trace.radius = obj->GetRadius();

    // quake style movement clipping
    vec3_t vel = obj->GetVel();
    vel.MaxLength(MAX_VELOCITY); // the velocity is too damn high
    const vec3_t startvel = vel;

    vec3_t planes[MAX_CLIP_PLANES];
    vec3_t pos = obj->GetOrigin();
    vec3_t dir;
    float d;
    int numbumps = 4; // bump up to 4 times
    int bumpcount;
    int numplanes = 0; // and not sliding anything
    vec3_t original_velocity = vel; // store original velocity
    vec3_t primal_velocity = vel;
    vec3_t new_velocity;
    float all_fraction = 0.0f;
    float time_left = dt;
    vec3_t end;
    float f; // trace.f: fraction of path along trace direction
    int i, j;

    for(bumpcount = 0; bumpcount < numbumps; bumpcount++)
    {
        if(vel == vec3_t::origin)
            break;

        // Assume we can move all the way from the current origin to the
        // end point.
        // See, if we can move along this path:
        trace.start = pos;
        trace.dir = time_left*vel;
        GetBSP()->TraceBody(&trace);
        f = trace.f;
        if(f > 1.0f)
            f = 1.0f;
        if(f < 0.0f)
            f = 0.0f;

        all_fraction += f;
        // If we moved some portion of the total distance, then
        //  copy the end position into pos and
        //  zero the plane counter.
        if(f > 0.0f)
        {
            pos += trace.dir*f*F_SCALE;
            original_velocity = vel;
            numplanes = 0;
        }

        // If we covered the entire distance, we are done
        //  and can return.
        if(f == 1.0f)
            break;

        wallplane = trace.p;
        wallhit = true;

        // Reduce amount of frametime (dt) left by total time left * fraction
        //  that we covered.
        time_left = time_left * (1-f);

        // If the plane we hit has a high y component in the normal, then
        //  it's probably a floor
        if(trace.p.m_n[1] > 0.7)
            groundhit = true;
        else if(trace.p.m_n[1] > -0.1f)
            steephit = true;

        // Did we run out of planes to clip against?
        if(numplanes >= MAX_CLIP_PLANES)
        {   // this shouldn't really happen
            //  Stop our movement if so.
            vel = vec3_t::origin;
            //fprintf(stderr, "Too many planes %i\n", MAX_CLIP_PLANES);
            break;
        }

        // Set up next clipping plane
        planes[numplanes] = trace.p.m_n;
        numplanes++;

        for(i=0; i<numplanes; i++)
        {
            PM_ClipVelocity(original_velocity, planes[i], new_velocity, OVERCLIP);
            for(j=0; j<numplanes; j++)
            {
                if(j != i && !(planes[i] == planes[j]))
                {
                    // Are we now moving against this plane?
                    if (new_velocity*planes[j] < 0)
                        break;  // not ok
                }
            }
            if(j == numplanes)  // Didn't have to clip, so we're ok
                break;
        }

        // Did we go all the way through plane set
        if(i != numplanes)
        {   // go along this plane
            vel = new_velocity;
        }
        else
        {   // go along the crease
            if(numplanes != 2)
            {
                vel = vec3_t::origin;
                //fprintf(stderr, "Trapped 4, clip velocity, numplanes == %i\n", numplanes);
                break;
            }
            dir = (planes[0] ^ planes[1]).Normalized();
            // dir = planes[1] ^ planes[0];
            d = dir * vel;
            vel = dir * d;
        }

        // if original velocity is against the original velocity, stop dead
        // to avoid tiny oscillations in sloping corners
        //
        if(vel*primal_velocity <= 0.0f)
        {
            // But don't stop the fall: because of OVERCLIP, running against a
            // wall is enough to get here, and the object would hang in the air.
            vel = vec3_t(0.0f, std::min(vel.y, 0.0f), 0.0f);
            falling = vel.y < 0.0f;
            break;
        }
    }

    if(all_fraction == 0.0f && !falling)
    {
        vel = vec3_t::origin;
    }

    const float bounce = obj->GetBounce();
    if(bounce > 0.0f && wallhit)
    {
        const vec3_t& normal = wallplane.m_n;
        const vec3_t into = normal*std::min(startvel*normal, 0.0f);
        // Only a small hop: stay on the floor
        groundhit = normal.y > 0.7f && into.Abs()*bounce < BOUNCE_MIN_SPEED;
        vel = (startvel - into)*(groundhit ? 1.0f : BOUNCE_FRICTION) - into*bounce;
    }

    if(!(obj->GetFlags() & OBJ_FLAGS_NOGRAVITY)) // Objekt reagiert auf Gravity
    {
        if(groundhit)
        {
            vel.y = 0.0f;
        }
        else if(obj->m_locLadder != CObj::LADDER_CLIMB)
        {
            vel.y -= m_gravity*obj->GetGravityScale()*dt;
        }
    }

    // Stairs. The state is from the last frame, so it is not possible to
    // climb something during a jump.
    if(wallhit && steephit && bounce <= 0.0f && obj->m_locIsOnGround && !(obj->GetFlags() & OBJ_FLAGS_NOGRAVITY) &&
       StepUp(obj->GetOrigin(), startvel, obj->GetRadius(), dt, &pos))
    {
        vel = vec3_t(startvel.x, 0.0f, startvel.z);
        groundhit = true;
        wallhit = false;
    }

    if(GetBSP()->IsBodyStuck(pos, obj->GetRadius()))
    {
        // OK something went wrong with our movement
        obj->SetOrigin(pos);
        if(TryUnstuck(obj))
        {
            fprintf(stderr, "Object successfully unstuck\n");
        }
        else
        {
            fprintf(stderr, "Failed to unstuck object\n");
            //assert(0); // uh oh, should not happen
        }
        pos = obj->GetOrigin(); // this is either the original position or some position from TryUnstuck()
    }

    // Gravity pulls a standing object only every other frame against the
    // floor. So if there was no contact, look if the floor is right below us.
    if(!groundhit && vel.y <= 0.0f && !(obj->GetFlags() & OBJ_FLAGS_NOGRAVITY))
    {
        trace.start = pos;
        trace.dir = vec3_t(0.0f, -GROUND_DIST, 0.0f);
        GetBSP()->TraceBody(&trace);
        groundhit = trace.f < 1.0f && trace.p.m_n.y > 0.7f;
    }

    obj->m_locIsOnGround = groundhit;
    obj->SetOrigin(pos);
    obj->SetVel(vel);

    // This has to be the last step, as the object might change its state
    if(wallhit)
        obj->OnHitWall(pos, wallplane.m_n);
}

void CWorld::FindFreePosition(CObj* obj) const
{
    const vec3_t start = obj->GetOrigin();
    const float radius = obj->GetRadius();

    for(int i=0; i<=10; i++)
    {
        const vec3_t offset(0.0f, 0.1f*i*radius, 0.0f);
        if(GetBSP()->IsBodyStuck(start + offset, radius))
            continue;

        // don't jump through the ceiling
        bsp_sphere_trace_t trace;
        trace.start = start;
        trace.dir = offset;
        trace.radius = 0.01f;
        if(i > 0)
            GetBSP()->TraceBody(&trace);
        if(i == 0 || trace.f >= 1.0f)
            obj->SetOrigin(start + offset);
        return;
    }
}

bool CWorld::TryUnstuck(CObj* obj) const
{
    static const vec3_t offset_table[] =
    {
        vec3_t( -1,  1, -1),
        vec3_t(  1,  1, -1),
        vec3_t(  1,  1,  1),
        vec3_t( -1,  1,  1),
        vec3_t( -1, -1, -1),
        vec3_t(  1, -1, -1),
        vec3_t(  1, -1,  1),
        vec3_t( -1, -1,  1)
    };
    static const int offset_table_size = sizeof(offset_table)/sizeof(offset_table[0]);
    const float radius = obj->GetRadius();
    const float radius_scale = radius * 0.1f;
    int i, j;

    // Push the object out of the walls, always out of the worst one
    vec3_t pos = obj->GetOrigin();
    vec3_t push;
    for(i=0; i<16; i++)
    {
        if(!GetBSP()->GetBodyPenetration(pos, radius, &push))
        {
            obj->SetOrigin(pos);
            return true;
        }
        pos += push + push.Normalized()*0.01f;
    }

    // That does not work, there is probably not enough space. Try something else.

    for(j=1; j<4; j++)
    {
        for(i=0;i<offset_table_size;i++)
        {
            const vec3_t try_pos = obj->GetOrigin() + j * radius_scale * offset_table[i];
            if(!GetBSP()->IsBodyStuck(try_pos, radius))
            {
                obj->SetOrigin(try_pos);
                return true;
            }
        }
    }

    return false;
}

// returns true if something was hit (level or obj)
// maxdist: max distance in world units.
bool CWorld::TraceObj(world_obj_trace_t* trace, const float maxdist)
{
    const vec3_t dir = trace->dir.Normalized();
    float minf = maxdist;
    trace->hitobj = NULL;
    trace->headshot = false;
    trace->sky = false;

    // Every object in the world, see GetNearObj
    for(OBJITER iter = ObjBegin(); iter != ObjEnd(); iter++)
    {
        CObj* obj = (*iter).second;

        if(obj->GetID() == trace->excludeobj_id ||  // normally the player that shoots
           obj->GetFlags() & (OBJ_FLAGS_GHOST|OBJ_FLAGS_ITEM|OBJ_FLAGS_BODY) || // not traceable
           obj->GetRadius() == 0.0f)                // 0 radius objects too
            continue;
        if(trace->excludelist && std::find(trace->excludelist->begin(), trace->excludelist->end(),
                                           obj->GetID()) != trace->excludelist->end())
            continue;

        float f;
        vec3_t normal;
        if(!obj->TraceRay(trace->start, dir, trace->radius, &f, &normal) || f > minf)
            continue;

        minf = f;
        trace->hitobj = obj;
        trace->headshot = obj->TraceHead(trace->start, dir);
        trace->hitnormal = normal;
        trace->hitpoint = trace->start + f*dir;
    }

    // now check if there is something from the level in our way
    bsp_sphere_trace_t spheretrace;
    spheretrace.start = trace->start;
    spheretrace.dir = trace->dir.Normalized() * maxdist;
    spheretrace.radius = 0.01f; // small epsilon
    GetBSP()->TraceSphere(&spheretrace);
    if(spheretrace.f < 1.0f) // we have hit level geometry
    {
        const vec3_t hitpointlevel = spheretrace.start + spheretrace.f*spheretrace.dir;
        if(trace->hitobj) // we have hit an object earlier
        {
            if((trace->hitpoint - trace->start).Abs() <
               (hitpointlevel - trace->start).Abs())
            {
                return true; // the object is nearer than the level geometry
            }
        }

        trace->hitpoint = hitpointlevel;
        trace->hitnormal = spheretrace.p.m_n;
        trace->hitobj = NULL;
        trace->headshot = false;
        trace->sky = spheretrace.sky;

        return true;
    }
    else
    {
        return (trace->hitobj != NULL);
    }
}

float CWorld::MaxVelocity() { return MAX_VELOCITY; }
float CWorld::DefaultGravity() { return GRAVITY; }

void CWorld::SetGravity(const float gravity)
{
    if(gravity == m_gravity)
        return;
    m_oldgravity = GetRecentGravity();
    m_gravitytime = GetLeveltime();
    m_gravity = gravity;
}

float CWorld::GetRecentGravity() const
{
    return GetLeveltime() - m_gravitytime < 2000 ? std::min(m_gravity, m_oldgravity) : m_gravity;
}

bool CWorld::IsVisible(const vec3_t& from, const vec3_t& to) const
{
    bsp_sphere_trace_t trace;
    trace.start = from;
    trace.dir = to - from;
    trace.radius = 0.01f;
    if(trace.dir.AbsSquared() < 0.0001f)
        return true;
    GetBSP()->TraceSphere(&trace);
    return trace.f >= 1.0f;
}

void CWorld::UpdatePendingObjs()
{
    if(m_removeobj.size() > 0)
    {
        // remove objects from queue
        std::list<int>::iterator remiter;
        OBJITER iter;
        for(remiter=m_removeobj.begin();remiter!=m_removeobj.end();remiter++)
        {
            iter = m_objlist.find((*remiter));
            if(iter == m_objlist.end())
                continue; // was more than once in the queue
            delete (*iter).second;
            m_objlist.erase(iter);
        }
        m_removeobj.clear();
    }

    if(m_addobj.size() > 0)
    {
        // add pending objects
        std::list<CObj*>::const_iterator additer;
        for(additer=m_addobj.begin();additer!=m_addobj.end();additer++)
        {
            assert(GetObj((*additer)->GetID()) == NULL);
            m_objlist[(*additer)->GetID()] = (*additer);
        }
        m_addobj.clear();
    }
}

bool CWorld::LoadLevel(const std::string path)
{
    bool success = m_bsptree.Load(path, IsClient() ? GetResourceManager() : NULL);
    if(success)
        state.level = m_bsptree.GetFilename();
    return success;
}

// DELTA COMPRESSION CODE ------------------------------------

#define WORLD_STATE_LEVEL           (1 <<  0)

#define WORLD_STATE_FULLUPDATE      ((1 <<  1)-1)

#define SNAPSHOT_MAX_LATER          500 // in ms, then a far object is sent with every snapshot
#define MAX_RECEIVED_SNAPSHOTS      512

bool CWorld::Serialize(bool write, CStream* stream, const world_state_t* oldstate)
{
    assert(stream);
    assert(write || !oldstate); // the snapshot knows its oldstate
    if(!stream)
        return false;
    if(!write)
        return ReadSnapshot(stream);

    WriteSnapshot(stream, GetNetState(), oldstate, NULL, NULL);
    return !stream->GetWriteOverflow();
}

// Format of a snapshot:
//  - flags, worldid of the oldstate, header
//  - IDs of the objects that are gone
//  - the objects with a change. All others are the same as in the oldstate.
// The IDs are sorted, only the difference to the ID before is written.
void CWorld::WriteSnapshot(CStream* stream, const world_state_t& current, const world_state_t* oldstate,
                           const snapshot_view_t* view, world_state_t* known)
{
    uint8_t updateflags = WORLD_STATE_FULLUPDATE;
    if(oldstate && oldstate->level == current.level)
        updateflags &= ~WORLD_STATE_LEVEL;
    stream->WriteBYTE(updateflags);
    stream->WriteDWORD(oldstate ? oldstate->worldid : 0); // 0 = full update
    stream->WriteVarUInt(current.worldid - (oldstate ? oldstate->worldid : 0));
    stream->WriteVarUInt(current.leveltime - (oldstate ? oldstate->leveltime : 0));
    if(updateflags & WORLD_STATE_LEVEL)
        stream->WriteString(current.level);
    // [NEW ATTRIBUTES HERE]

    if(known)
        *known = current;

    std::vector<int> removed;
    if(oldstate)
    {
        for(WORLD_STATE_OBJITERCONST iter=oldstate->ObjBegin();iter!=oldstate->ObjEnd();iter++)
        {
            if(!current.ObjStateExists((*iter).first))
                removed.push_back((*iter).first);
        }
    }
    int lastid = 0;
    stream->WriteVarUInt((uint32_t)removed.size());
    for(const int id : removed)
    {
        stream->WriteVarUInt((uint32_t)(id - lastid));
        lastid = id;
    }

    struct change_t
    {
        int id;
        const obj_state_t* state;
        const world_state_obj_t* old;
        uint32_t changes;
        bool exact, later;
    };
    std::vector<change_t> changed;
    std::shared_ptr<const obj_state_t> localstate;
    for(WORLD_STATE_OBJITERCONST iter=current.ObjBegin();iter!=current.ObjEnd();iter++)
    {
        const int id = (*iter).first;
        const CObj* hidden = view && view->localobj ? GetObj(id) : NULL;
        if(hidden && hidden->GetHiddenFor() == view->localobj)
        {
            if(known)
                known->DelObj(id);
            continue;
        }
        change_t c;
        c.id = id;
        c.state = (*iter).second.state.get();
        c.old = oldstate ? oldstate->FindObj(id) : NULL;
        c.exact = false;
        c.later = false;
        const CObj* localobj = view && id == view->localobj ? GetObj(id) : NULL;
        if(localobj)
        {
            // The client moves its player on its own and compares the result
            localstate = std::make_shared<const obj_state_t>(localobj->GetObjState());
            c.state = localstate.get();
            c.exact = true;
            if(known)
                known->SetObj(id, { localstate, current.leveltime });
        }
        c.changes = c.old ? CObj::GetChanges(*c.state, *c.old->state, c.exact) : 0;
        if(c.old && !c.changes)
            continue;

        // The client can wait for a far object, if it only moves. Half of
        // these objects are in every snapshot.
        if(view && c.old && !c.exact && ((view->sequence + (uint32_t)id) & 1) &&
           CObj::IsMovementOnly(c.changes) &&
           (c.state->origin - view->origin).AbsSquared() > view->fardist*view->fardist &&
           current.leveltime - c.old->time < SNAPSHOT_MAX_LATER)
        {
            c.later = true;
            if(known)
                known->SetObj(id, *c.old);
        }
        changed.push_back(c);
    }
    lastid = 0;
    stream->WriteVarUInt((uint32_t)changed.size());
    for(const change_t& c : changed)
    {
        stream->WriteVarUInt((uint32_t)(c.id - lastid));
        lastid = c.id;
        if(c.later)
            CObj::WriteLater(stream);
        else
            CObj::WriteState(stream, *c.state, c.old ? c.old->state.get() : NULL,
                             c.old ? current.leveltime - c.old->time : 0, c.changes, c.exact);
    }
}

bool CWorld::ReadSnapshot(CStream* stream)
{
    // First read the complete snapshot, before we touch the world.
    uint8_t updateflags;
    uint32_t baseid, worldid, leveltime;
    stream->ReadBYTE(&updateflags);
    stream->ReadDWORD(&baseid);
    stream->ReadVarUInt(&worldid);
    stream->ReadVarUInt(&leveltime);
    if(stream->GetReadOverflow() || (updateflags & ~WORLD_STATE_FULLUPDATE))
        return false;

    world_state_t newstate;
    newstate.worldid = 0;
    newstate.leveltime = 0;
    if(baseid != 0)
    {
        std::map<uint32_t, world_state_t>::const_iterator baseiter = m_received.find(baseid);
        if(baseiter == m_received.end())
        {
            fprintf(stderr, "Snapshot is based on an unknown world\n");
            return false; // the server will send a full update later
        }
        newstate = (*baseiter).second;
    }
    else if(updateflags != WORLD_STATE_FULLUPDATE)
        return false;

    newstate.worldid += worldid;
    newstate.leveltime += leveltime;
    if(updateflags & WORLD_STATE_LEVEL)
        stream->ReadString(&newstate.level);
    // [NEW ATTRIBUTES HERE]

    if(stream->GetReadOverflow() || newstate.worldid <= state.worldid) // invalid or outdated
        return false;

    uint32_t count, iddiff, objid = 0;
    stream->ReadVarUInt(&count);
    for(uint32_t i=0;i<count;i++)
    {
        stream->ReadVarUInt(&iddiff);
        objid += iddiff;
        if(stream->GetReadOverflow() || !newstate.ObjStateExists((int)objid))
        {
            fprintf(stderr, "Invalid world snapshot\n");
            return false;
        }
        newstate.DelObj((int)objid);
    }

    // Everything that is not mentioned was not changed
    std::map<int, uint32_t> oldtimes;
    for(WORLD_STATE_OBJITER iter=newstate.ObjBegin();iter!=newstate.ObjEnd();iter++)
    {
        oldtimes[(*iter).first] = (*iter).second.time;
        (*iter).second.time = newstate.leveltime;
    }

    objid = 0;
    stream->ReadVarUInt(&count);
    if(stream->GetReadOverflow()) // don't mistake this for a world without a change
        return false;
    for(uint32_t i=0;i<count;i++)
    {
        stream->ReadVarUInt(&iddiff);
        objid += iddiff;
        const world_state_obj_t* old = newstate.FindObj((int)objid);
        const uint32_t oldtime = old ? oldtimes[(int)objid] : newstate.leveltime;
        obj_state_t objstate = old ? *old->state : obj_state_t();
        bool later = false;
        if(iddiff == 0 || iddiff > INT_MAX || objid > INT_MAX ||
           !CObj::ReadState(stream, &objstate, newstate.leveltime - oldtime, !old, &later))
        {
            fprintf(stderr, "Invalid world snapshot\n");
            return false;
        }
        if(later)
            newstate.SetObj((int)objid, { old->state, oldtime });
        else
            newstate.SetObj((int)objid, { std::make_shared<const obj_state_t>(objstate), newstate.leveltime });
    }

    // The snapshot is fine, now apply it
    if(newstate.level != m_bsptree.GetFilename() && !LoadLevel(newstate.level))
    {
        fprintf(stderr, "Failed to load level: %s\n", newstate.level.c_str());
        m_levelerror = true;
        return false;
    }
    state.worldid = newstate.worldid;
    state.leveltime = newstate.leveltime;

    for(WORLD_STATE_OBJITER iter=newstate.ObjBegin();iter!=newstate.ObjEnd();iter++)
    {
        const int objid = (*iter).first;
        obj_state_t objstate;
        newstate.GetObjState(objid, objstate);

        CObj* obj = GetObj(objid);
        const bool isnew = !obj;
        if(isnew)
            obj = new CObj(this);
        objstate.rot.Normalize(); // the network has rounded it
        obj->SetObjState(&objstate, objid); // only updates the resources if there is a change
        if(isnew)
            AddObj(obj);
    }
    // Delete all objects that are not in the latest state
    for(OBJITER iter=m_objlist.begin();iter!=m_objlist.end();iter++)
    {
        if(!newstate.ObjStateExists((*iter).first))
            DelObj((*iter).first);
    }
    UpdatePendingObjs();

    // The server never goes back to a snapshot older than the current base
    m_received.erase(m_received.begin(), m_received.lower_bound(baseid));
    m_received[newstate.worldid] = newstate;
    if(m_received.size() > MAX_RECEIVED_SNAPSHOTS)
        m_received.erase(m_received.begin());

    return true;
}

world_state_t CWorld::GetWorldState()
{
    world_state_t worldstate = state;

    assert(worldstate.GetObjCount() == 0);

    OBJITER iter;
    for(iter = m_objlist.begin();iter!=m_objlist.end();iter++)
    {
        CObj* obj = (*iter).second;
        worldstate.AddObjState(obj->GetObjState(), obj->GetID());
    }

    return worldstate;
}

world_state_t CWorld::GetNetState()
{
    world_state_t worldstate = state;
    for(OBJITER iter = m_objlist.begin();iter!=m_objlist.end();iter++)
    {
        obj_state_t objstate = (*iter).second->GetObjState();
        const obj_movement_t movement = CObj::Quantize(objstate.GetMovement());
        objstate.origin = movement.origin;
        objstate.vel = movement.vel;
        objstate.rot = movement.rot;
        worldstate.AddObjState(objstate, (*iter).first);
    }
    return worldstate;
}

// world_state_t struct methods for managed and secure access

void world_state_t::AddObjState(const obj_state_t& objstate, const int id)
{
    assert(!ObjStateExists(id));
    objs[id] = { std::make_shared<const obj_state_t>(objstate), leveltime };
}

void world_state_t::SetMovement(const int id, const obj_movement_t& movement)
{
    WORLD_STATE_OBJITER iter = objs.find(id);
    if(iter == objs.end())
        return;
    std::shared_ptr<obj_state_t> objstate = std::make_shared<obj_state_t>(*(*iter).second.state);
    objstate->origin = movement.origin;
    objstate->vel = movement.vel;
    objstate->rot = movement.rot;
    (*iter).second.state = objstate;
}

const world_state_obj_t* world_state_t::FindObj(const int id) const
{
    WORLD_STATE_OBJITERCONST iter = objs.find(id);
    return iter == objs.end() ? NULL : &(*iter).second;
}

bool world_state_t::ObjStateExists(const int id) const
{
    return FindObj(id) != NULL;
}

bool world_state_t::GetObjState(const int id, obj_state_t& objstate) const
{
    const world_state_obj_t* obj = FindObj(id);
    if(!obj)
        return false;
    objstate = *obj->state;
    return true;
}
