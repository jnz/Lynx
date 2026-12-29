#pragma once

#include <deque>
#include <functional>
#include <unordered_map>
#include "World.h"

/*
    A player sees the other objects with a delay: ping + interpolation time.
    CLagCompensation remembers where the objects were, so that the server can
    check a shot against the world the player has seen on the screen.
 */
class CLagCompensation
{
public:
    // Remember the current positions. Has to be called for every snapshot that
    // is sent, because the clients interpolate between the snapshots.
    void Record(CWorld* world);

    // Like CWorld::TraceObj, but all objects are at the position they had at
    // the time leveltime (in ms). 0 = use the current position.
    bool TraceObj(CWorld* world, world_obj_trace_t* trace, const float maxdist, uint32_t leveltime) const;

    // Call func while all objects are at this position. func must not change
    // the objects. excludeid: this object (the shooter) stays where it is.
    void RunInPast(CWorld* world, const int excludeid, uint32_t leveltime, const std::function<void()>& func) const;

private:
    struct entry_t
    {
        uint32_t leveltime;
        std::unordered_map<int, obj_movement_t> objs; // key = obj id
    };
    std::deque<entry_t> m_history; // the oldest one first
};
