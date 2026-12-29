#pragma once

#include <vector>
#include <unordered_map>
#include <stdint.h>
#include "math/vec3.h"

class CWorld;
struct ladder_t;

/*
    Path finding for the monsters.

    Build() walks from the spawn points through the level, with the same
    collision detection as the monsters, and remembers every place that can be
    reached (one node every NAV_CELL meter). Update() calculates the way from
    every node to the next goal. This has to be done only once for all monsters,
    so it doesn't matter how many there are.
 */
#define NAV_CELL        (2.0f)  // in m
#define NAV_MAX_NODES   50000

class CNavGrid
{
public:
    void    Build(const CWorld* world, const float radius);
    void    Update(const std::vector<vec3_t>& goals, const float maxjump=1e6f);

    // Which spawn points are in a small part of the level without a way out?
    std::vector<bool> FindClosedSpawnPoints(const CWorld* world);

    // The nodes a player can get to, and also away from again (monsters jump
    // higher). This replaces the result of Update().
    std::vector<bool> FindPlayerArea(const CWorld* world);

    // Next point on the way from pos to the goal. false: there is no way
    struct step_t
    {
        vec3_t  pos;
        bool    jump;       // it is too high, the monster has to jump ...
        vec3_t  takeoff;    // ... from here (straight up, there might be something above the way) ...
        vec3_t  landing;    // ... and to this place, behind the edge
        bool    ladder;     // climb instead of the jump (jump is also true)
    };
    bool    GetNext(const vec3_t& pos, step_t* next) const;
    // Length of the way to the goal in m. < 0: there is no way
    float   GetDistance(const vec3_t& pos) const;

    int     GetNodeCount() const { return (int)m_nodes.size(); }
    const vec3_t& GetNodePos(int i) const { return m_nodes[i].pos; }
    float   GetNodeDistance(int i) const { return m_nodes[i].dist; } // see GetDistance

private:
    struct way_t
    {
        int     node;
        bool    jump; // only with a jump
        int     ladder; // index of m_ladders, -1 = none
    };
    struct node_t
    {
        vec3_t  pos;    // center of an object that stands here
        int     link[8]; // nodes that can be reached from here, -1 = blocked
        std::vector<way_t> from; // nodes that can reach us
        float   dist;   // to the goal, < 0 = no way
        int     next;   // next node on the way to the goal, -1 = none
        bool    jump;   // jump up to the next node
        int     ladder; // or climb
    };
    struct ladderway_t
    {
        int     from, to; // node
        vec3_t  takeoff, landing;
    };
    bool        AddLadder(const CWorld* world, const float radius, const ladder_t& ladder);
    void        AddNodesAround(const CWorld* world, const float radius, const vec3_t& pos);
    int         AddNode(const int x, const int z, const vec3_t& pos);
    static vec3_t GetCenter(const int x, const int z);

    static int  GetCell(const float x);
    static uint64_t GetKey(const int x, const int z);
    int         FindInCell(const int x, const int z, const float y, const float maxdiff) const;
    int         FindNode(const vec3_t& pos, const float below) const;
    static bool Walk(const CWorld* world, const float radius, const vec3_t& from, const vec3_t& to, vec3_t* result);
    static bool WalkStep(const CWorld* world, const float radius, const vec3_t& from, const vec3_t& to, const float step, vec3_t* result);

    std::vector<node_t> m_nodes;
    std::vector<ladderway_t> m_ladders;
    std::unordered_map<uint64_t, std::vector<int> > m_cells;
};
