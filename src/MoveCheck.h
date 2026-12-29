#pragma once

#include <stdint.h>
#include "math/vec3.h"

class CWorld;

/*
    The client tells the server its position. CMoveCheck decides if it is
    possible to get there: not too fast, not through a wall and not flying.

    The packets don't arrive in regular intervals, so the client also sends
    its movement time (the sum of all frame times). This clock must not be
    faster than the clock of the server.
 */
class CMoveCheck
{
public:
    CMoveCheck();

    // The server has moved the player
    void Reset(const vec3_t& pos, const uint32_t servertime);

    // clienttime: movement time of the client in ms.
    // radius: size of the player
    // midpos: a position that is probably on the way (used if there is something
    //         between the old and the new position, e.g. a corner)
    // Returns NULL if everything is fine, or the reason why this is not possible.
    // Then the player has to go back to GetPos().
    const char* Move(const CWorld* world, const vec3_t& pos, const float radius, const vec3_t& midpos,
                     const uint32_t clienttime, const uint32_t servertime);

    // The last position that was fine
    const vec3_t& GetPos() const { return m_pos; }

    // Limit the velocity to a possible value
    static vec3_t LimitVelocity(vec3_t vel);

private:
    static bool  IsWayFree(const CWorld* world, const vec3_t& from, const vec3_t& to, const vec3_t& midpos);
    static float GetFloorDist(const CWorld* world, const vec3_t& pos, const float radius, const float maxdist);
    static float GetMaxHeight(const float airtime, const float gravity);

    vec3_t   m_pos;
    uint32_t m_resettime;
    bool     m_first;       // no packet since Reset

    // Clock of the client. It is not affected by Reset
    bool     m_clockvalid;
    uint32_t m_servertime;  // time of the last packet in ms
    uint32_t m_clienttime;
    float    m_ahead;       // client clock compared to the server clock in s

    float    m_toofar;      // distance the player was too fast in m
    float    m_toohigh;     // the same for climbing a ladder

    // Last contact with the floor
    float    m_floor;       // height
    float    m_airtime;     // time since the contact in s
    float    m_airtimeerror;// the contact was up to x s later
};
