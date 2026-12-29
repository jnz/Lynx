#include <math.h>
#include <stdio.h>
#include <algorithm>
#include <queue>
#include "NavGrid.h"
#include "World.h"
#include "GameLogic.h"

#define NAV_STEP        (CWorld::StepHeight()) // a monster can walk over obstacles of this height
#define NAV_DROP        (20.0f) // and jumps up and down from this height, like the players
#define NAV_JUMP_COST   (10.0f) // a jump is as good as walking this distance (in m)
#define NAV_SAME_FLOOR  (1.0f)  // max. height difference inside of a cell

// The first four are straight, the others are diagonal
static const int g_dir[8][2] = { {1,0}, {0,1}, {-1,0}, {0,-1}, {1,1}, {-1,1}, {-1,-1}, {1,-1} };

int CNavGrid::GetCell(const float x)
{
    return (int)floorf(x/NAV_CELL);
}

uint64_t CNavGrid::GetKey(const int x, const int z)
{
    return ((uint64_t)(uint32_t)x << 32) | (uint32_t)z;
}

int CNavGrid::FindInCell(const int x, const int z, const float y, const float maxdiff) const
{
    const auto iter = m_cells.find(GetKey(x, z));
    if(iter == m_cells.end())
        return -1;
    int best = -1;
    float bestdiff = maxdiff;
    for(const int i : (*iter).second)
    {
        const float diff = fabsf(m_nodes[i].pos.y - y);
        if(diff <= bestdiff)
        {
            bestdiff = diff;
            best = i;
        }
    }
    return best;
}

// Nearest node. below: the node may be this far below pos (e.g. for a jumping player)
int CNavGrid::FindNode(const vec3_t& pos, const float below) const
{
    const int x = GetCell(pos.x), z = GetCell(pos.z);
    int best = -1;
    float bestdist = 1e9f;
    for(int dx=-1;dx<=1;dx++)
    {
        for(int dz=-1;dz<=1;dz++)
        {
            const auto iter = m_cells.find(GetKey(x+dx, z+dz));
            if(iter == m_cells.end())
                continue;
            for(const int i : (*iter).second)
            {
                const vec3_t diff = m_nodes[i].pos - pos;
                if(diff.y > 2.0f || diff.y < -below)
                    continue;
                const float dist = diff.x*diff.x + diff.z*diff.z + 4.0f*diff.y*diff.y;
                if(dist < bestdist)
                {
                    bestdist = dist;
                    best = i;
                }
            }
        }
    }
    return best;
}

// up, forward and down again
bool CNavGrid::WalkStep(const CWorld* world, const float radius, const vec3_t& from, const vec3_t& to,
                        const float step, vec3_t* result)
{
    bsp_sphere_trace_t trace;
    trace.radius = radius;
    trace.start = from;
    trace.dir = vec3_t(0.0f, step, 0.0f);
    world->GetBSP()->TraceSphere(&trace);
    trace.start += trace.dir*std::min(trace.f, 1.0f);

    trace.dir = vec3_t(to.x - from.x, 0.0f, to.z - from.z);
    world->GetBSP()->TraceSphere(&trace);
    if(trace.f < 1.0f)
        return false;
    trace.start += trace.dir;

    trace.dir = vec3_t(0.0f, -step - NAV_DROP, 0.0f);
    world->GetBSP()->TraceSphere(&trace);
    if(trace.f >= 1.0f || trace.p.m_n.y < 0.5f) // no floor, or too steep
        return false;
    *result = trace.start + trace.dir*trace.f;
    return true;
}

bool CNavGrid::Walk(const CWorld* world, const float radius, const vec3_t& from, const vec3_t& to, vec3_t* result)
{
    // The second try is for low doors
    for(const float step : { NAV_STEP, 0.3f })
    {
        if(WalkStep(world, radius, from, to, step, result))
            return true;
        // Two smaller steps: this is for stairs
        vec3_t middle;
        if(WalkStep(world, radius, from, (from + to)*0.5f, step, &middle) &&
           WalkStep(world, radius, middle, to, step, result))
            return true;
    }
    return false;
}

int CNavGrid::AddNode(const int x, const int z, const vec3_t& pos)
{
    node_t node;
    node.pos = pos;
    std::fill(node.link, node.link + 8, -1);
    node.dist = -1.0f;
    node.next = -1;
    node.jump = false;
    node.ladder = -1;
    m_nodes.push_back(node);
    m_cells[GetKey(x, z)].push_back((int)m_nodes.size()-1);
    return (int)m_nodes.size()-1;
}

vec3_t CNavGrid::GetCenter(const int x, const int z)
{
    return vec3_t((x + 0.5f)*NAV_CELL, 0.0f, (z + 0.5f)*NAV_CELL);
}

// The center of the cell might be blocked, so also try the ones next to it
void CNavGrid::AddNodesAround(const CWorld* world, const float radius, const vec3_t& floor)
{
    for(int j=0;j<9;j++)
    {
        const int x = GetCell(floor.x) + j%3 - 1, z = GetCell(floor.z) + j/3 - 1;
        vec3_t pos;
        if(Walk(world, radius, floor, GetCenter(x, z), &pos) && FindInCell(x, z, pos.y, NAV_SAME_FLOOR) < 0)
            AddNode(x, z, pos);
    }
}

// Climb up like a monster would do it. Returns false if there is no way at one
// of the ends.
bool CNavGrid::AddLadder(const CWorld* world, const float radius, const ladder_t& ladder)
{
    const CBSPLevel* bsp = world->GetBSP();
    const vec3_t center = (ladder.min + ladder.max)*0.5f;
    const vec3_t side(ladder.dir.z, 0.0f, -ladder.dir.x);
    bsp_sphere_trace_t trace;
    trace.radius = radius;

    // There might be a wall next to the ladder, so the middle is not always free
    for(const float offset : { 0.0f, 0.8f, -0.8f, 1.6f, -1.6f })
    {
        trace.start = center + side*offset + ladder.dir*(ladder.GetDist(center) - radius - 0.15f);
        if(bsp->IsSphereStuck(trace.start, radius))
            continue;
        trace.dir = vec3_t(0.0f, ladder.min.y - trace.start.y - 6.0f, 0.0f);
        bsp->TraceSphere(&trace);
        if(trace.f >= 1.0f)
            continue;
        ladderway_t way;
        way.takeoff = trace.start + trace.dir*trace.f;
        way.from = FindNode(way.takeoff, 2.0f);
        if(way.from < 0) // maybe a balcony, the way to it is found from up here
        {
            AddNodesAround(world, radius, way.takeoff);
            way.from = FindNode(way.takeoff, 2.0f);
        }
        if(way.from < 0)
            continue;

        for(const float above : { 0.3f, 1.0f, 2.0f, 3.0f }) // the edge can be higher than the ladder
        {
            trace.start = way.takeoff;
            trace.dir = vec3_t(0.0f, ladder.max.y + radius + above - way.takeoff.y, 0.0f);
            bsp->TraceSphere(&trace);
            if(trace.f < 1.0f)
                break;
            // The roof is behind the ladder or next to it
            const vec3_t top = trace.start + trace.dir;
            for(const vec3_t& dir : { ladder.dir, side, side*-1.0f })
            {
                for(float dist=2.0f*radius;dist<4.0f*radius;dist+=1.0f)
                {
                    trace.start = top;
                    trace.dir = dir*dist;
                    bsp->TraceSphere(&trace);
                    if(trace.f < 1.0f)
                        break;
                    trace.start += trace.dir;
                    trace.dir = vec3_t(0.0f, -6.0f, 0.0f);
                    bsp->TraceSphere(&trace);
                    if(trace.f >= 1.0f || trace.p.m_n.y < 0.7f)
                        continue;
                    way.landing = trace.start + trace.dir*trace.f;
                    if(way.landing.y < way.takeoff.y + 2.0f)
                        continue;
                    AddNodesAround(world, radius, way.landing);
                    way.to = FindNode(way.landing, 1.0f);
                    way.landing.y = top.y;
                    if(way.to < 0 || way.to == way.from)
                        continue;
                    m_ladders.push_back(way);
                    return true;
                }
            }
        }
    }
    return false;
}

void CNavGrid::Build(const CWorld* world, const float radius)
{
    m_nodes.clear();
    m_cells.clear();
    m_ladders.clear();

    for(int i=0;i<world->GetBSP()->GetSpawnPointCount();i++)
    {
        // Let an object fall down here
        bsp_sphere_trace_t trace;
        trace.start = world->GetBSP()->GetSpawnPoint(i).point;
        trace.dir = vec3_t(0.0f, -200.0f, 0.0f);
        trace.radius = radius;
        for(int j=0;j<20 && world->GetBSP()->IsSphereStuck(trace.start, radius);j++)
            trace.start.y += 0.2f;
        world->GetBSP()->TraceSphere(&trace);
        if(trace.f >= 1.0f)
            continue;
        const vec3_t floor = trace.start + trace.dir*trace.f;

        AddNodesAround(world, radius, floor);
    }

    // m_nodes is getting longer inside of the loop
    const std::vector<ladder_t>& ladders = world->GetBSP()->GetLadders();
    size_t ladder = 0;
    for(size_t i=0;i<=m_nodes.size();i++)
    {
        if(i == m_nodes.size())
        {
            // That's all without a ladder. Is there something new at the upper end?
            for(;ladder<ladders.size();ladder++)
                AddLadder(world, radius, ladders[ladder]);
            if(i == m_nodes.size())
                break;
        }
        const vec3_t from = m_nodes[i].pos;
        const int x = GetCell(from.x), z = GetCell(from.z);
        for(int j=0;j<8;j++)
        {
            // Don't cut corners: both ways around the corner have to be free
            if(j >= 4 && (m_nodes[i].link[j-4] < 0 || m_nodes[i].link[(j-3)%4] < 0))
                continue;
            const int tox = x + g_dir[j][0], toz = z + g_dir[j][1];
            vec3_t pos;
            if(!Walk(world, radius, from, GetCenter(tox, toz), &pos))
                continue;
            int to = FindInCell(tox, toz, pos.y, NAV_SAME_FLOOR);
            if(to < 0 && m_nodes.size() < NAV_MAX_NODES)
                to = AddNode(tox, toz, pos);
            m_nodes[i].link[j] = to;
        }
    }
    for(int i=0;i<(int)m_nodes.size();i++)
    {
        for(const int to : m_nodes[i].link)
        {
            if(to < 0)
                continue;
            m_nodes[to].from.push_back({ i, false, -1 });
            // The way down is free, so it is possible to jump up here
            const int* back = m_nodes[to].link;
            if(m_nodes[i].pos.y > m_nodes[to].pos.y + NAV_SAME_FLOOR && std::find(back, back + 8, i) == back + 8)
                m_nodes[i].from.push_back({ to, true, -1 });
        }
    }
    for(int i=0;i<(int)m_ladders.size();i++)
    {
        const ladderway_t& way = m_ladders[i];
        m_nodes[way.to].from.push_back({ way.from, true, i });
        if(way.landing.y - way.takeoff.y > NAV_DROP) // the way down, just let go
            m_nodes[way.from].from.push_back({ way.to, false, -1 });
    }
}

// Dijkstra, starting at the goals. maxjump: ignore ways with a higher jump
void CNavGrid::Update(const std::vector<vec3_t>& goals, const float maxjump)
{
    typedef std::pair<float, int> entry_t;
    std::priority_queue<entry_t, std::vector<entry_t>, std::greater<entry_t> > queue;

    for(node_t& node : m_nodes)
    {
        node.dist = -1.0f;
        node.next = -1;
        node.jump = false;
        node.ladder = -1;
    }
    for(const vec3_t& goal : goals)
    {
        const int i = FindNode(goal, 30.0f);
        if(i < 0)
            continue;
        m_nodes[i].dist = 0.0f;
        queue.push(entry_t(0.0f, i));
    }
    while(!queue.empty())
    {
        const entry_t entry = queue.top();
        queue.pop();
        const node_t& node = m_nodes[entry.second];
        if(entry.first > node.dist)
            continue; // we have found a shorter way
        for(const way_t& way : node.from)
        {
            const int i = way.node;
            if(way.jump && way.ladder < 0 && node.pos.y - m_nodes[i].pos.y > maxjump)
                continue;
            const float dist = node.dist + (m_nodes[i].pos - node.pos).Abs() + (way.jump && way.ladder < 0 ? NAV_JUMP_COST : 0.0f);
            if(m_nodes[i].dist >= 0.0f && m_nodes[i].dist <= dist)
                continue;
            m_nodes[i].dist = dist;
            m_nodes[i].next = entry.second;
            m_nodes[i].jump = way.jump;
            m_nodes[i].ladder = way.ladder;
            queue.push(entry_t(dist, i));
        }
    }
}

// Spawn points in a closed room, or at a place without a way back for the
// players: they can't jump as high as the monsters.
// Height of a player's jump, with some reserve
static float GetPlayerJump()
{
    return 0.9f*JUMP_SPEED*JUMP_SPEED/(2.0f*CWorld::DefaultGravity());
}

std::vector<bool> CNavGrid::FindPlayerArea(const CWorld* world)
{
    std::vector<bool> best(m_nodes.size(), false);
    int bestsize = 0;

    std::vector<std::vector<int> > next(m_nodes.size());
    for(int i=0;i<(int)m_nodes.size();i++)
        for(const way_t& way : m_nodes[i].from)
            if(!way.jump || way.ladder >= 0 || m_nodes[i].pos.y - m_nodes[way.node].pos.y <= GetPlayerJump())
                next[way.node].push_back(i);

    for(int k=0;k<world->GetBSP()->GetSpawnPointCount();k++)
    {
        const vec3_t spawn = world->GetBSP()->GetSpawnPoint(k).point;
        const int start = FindNode(spawn, 30.0f);
        if(start < 0 || best[start]) // same area as before
            continue;
        // Every node with a way to the spawn point, that can also be reached from there
        Update(std::vector<vec3_t>(1, spawn), GetPlayerJump());
        std::vector<bool> area(m_nodes.size(), false), reached(m_nodes.size(), false);
        std::vector<int> stack(1, start);
        reached[start] = true;
        int size = 0;
        while(!stack.empty())
        {
            const int i = stack.back();
            stack.pop_back();
            area[i] = m_nodes[i].dist >= 0.0f;
            size += area[i];
            for(const int to : next[i])
            {
                if(reached[to])
                    continue;
                reached[to] = true;
                stack.push_back(to);
            }
        }
        if(size > bestsize)
        {
            bestsize = size;
            best = area;
        }
    }
    return best;
}

std::vector<bool> CNavGrid::FindClosedSpawnPoints(const CWorld* world)
{
    const float maxjump = GetPlayerJump();
    const int count = world->GetBSP()->GetSpawnPointCount();
    std::vector<bool> closed(count, false);
    int best = 0;
    for(int i=0;i<count;i++)
    {
        // Everyone who can get to this point ...
        Update(std::vector<vec3_t>(1, world->GetBSP()->GetSpawnPoint(i).point), maxjump);
        int reach = 0;
        for(const node_t& node : m_nodes)
            reach += node.dist >= 0.0f;
        std::vector<bool> outside;
        for(int j=0;j<count;j++)
        {
            const int node = FindNode(world->GetBSP()->GetSpawnPoint(j).point, 30.0f); // it might be high above the floor
            outside.push_back(node < 0 || m_nodes[node].dist < 0.0f);
        }
        // ... the point with the most of them wins
        if(reach > best)
        {
            best = reach;
            closed = outside;
        }
    }
    return closed;
}

bool CNavGrid::GetNext(const vec3_t& pos, step_t* next) const
{
    int i = FindNode(pos, 4.0f);
    if(i < 0 || m_nodes[i].dist < 0.0f)
        return false;
    next->jump = m_nodes[i].jump;
    next->ladder = m_nodes[i].ladder >= 0;
    if(next->ladder)
    {
        const ladderway_t& way = m_ladders[m_nodes[i].ladder];
        next->takeoff = way.takeoff;
        next->pos = next->landing = way.landing;
        return true;
    }
    if(next->jump)
    {
        next->takeoff = m_nodes[i].pos;
        i = m_nodes[i].next;
        next->pos = m_nodes[i].pos;
        for(int j=0;j<2 && m_nodes[i].next >= 0 && !m_nodes[i].jump;j++)
            i = m_nodes[i].next;
        next->landing = m_nodes[i].pos;
        return true;
    }
    // Look two nodes ahead, otherwise the monsters would run back to the
    // center of their cell first.
    for(int j=0;j<2 && m_nodes[i].next >= 0 && !m_nodes[i].jump;j++)
        i = m_nodes[i].next;
    next->pos = m_nodes[i].pos;
    return true;
}

float CNavGrid::GetDistance(const vec3_t& pos) const
{
    const int i = FindNode(pos, 4.0f);
    return i < 0 ? -1.0f : m_nodes[i].dist;
}
