#include "lynx.h"
#include <GL/glew.h>
#include <math.h>
#include <algorithm>
#include "BSPLevel.h"
#include "Decals.h"
#include "Settings.h"
#include "math/mathconst.h"
#include "ResourceManager.h"

#define DECAL_LIFETIME      180.0f  // in [s]
#define DECAL_FADEOUT       10.0f   // in [s]
#define SEARCH_DIST         3.5f    // max. distance of an explosion to the wall
#define SPLATTER_DIST       9.0f
#define BLOOD_DIST          7.0f    // max. distance to the wall in [m]
#define SCORCH_GLOW_TIME    2.5f    // in [s]
#define HOLE_GLOW_TIME      0.6f
#define FLAME_SCORCH_SIZE   3.6f    // black floor below one flame in [m]

// An explosion blackens every wall, floor and ceiling around it
void CDecals::AddScorch(const CBSPLevel* level, const decal_t& decal)
{
    struct wall_t { vec3_t normal; float dist; };
    std::vector<wall_t> walls;
    for(int x=-1;x<=1;x++)
        for(int y=-1;y<=1;y++)
            for(int z=-1;z<=1;z++)
            {
                if(x == 0 && y == 0 && z == 0)
                    continue;
                bsp_sphere_trace_t trace;
                trace.start = decal.pos;
                trace.dir = vec3_t((float)x, (float)y, (float)z).Normalized() * SEARCH_DIST;
                trace.radius = 0.01f;
                level->TraceSphere(&trace);
                if(trace.f >= 1.0f)
                    continue;

                // distance to the plane of the wall
                const wall_t wall = { trace.p.m_n, -(trace.f*trace.dir * trace.p.m_n) };
                bool found = false;
                for(size_t i=0;i<walls.size() && !found;i++)
                {
                    if(walls[i].normal * wall.normal < 0.7f)
                        continue;
                    found = true; // the same wall or a curved one: only use the nearest part
                    if(wall.dist < walls[i].dist)
                        walls[i] = wall;
                }
                if(!found)
                    walls.push_back(wall);
            }

    for(size_t i=0;i<walls.size();i++)
    {
        decal_t part = decal;
        part.pos = decal.pos - walls[i].normal*walls[i].dist;
        part.normal = walls[i].normal;
        const float d = walls[i].dist/SEARCH_DIST;
        part.size = decal.size*sqrtf(std::max(0.0f, 1.0f - d*d)); // cross section of a sphere
        if(part.size > 0.2f*decal.size)
            AddToWall(level, part);
    }

    // A fire has the shape of the burning fuel
    instance_t floor;
    floor.type = decal.type;
    floor.age = 0.0f;
    floor.fadein = decal.time;
    for(const vec3_t& place : decal.places)
        Project(level, decal.pos + place, vec3_t::yAxis, FLAME_SCORCH_SIZE*(0.8f + 0.4f*CLynx::randfabs()), &floor.vertices);
    AddInstance(floor);
}

// The blood flies on, until there is a wall. Some of it falls on the floor
void CDecals::AddBlood(const CBSPLevel* level, const decal_t& decal)
{
    const vec3_t dir = decal.normal.Normalized();
    const vec3_t floordir(0.0f, -1.0f, 0.0f);
    float free = BLOOD_DIST; // way to the wall
    for(int i=0;i<2;i++)
    {
        const vec3_t& way = i == 0 ? dir : floordir;
        bsp_sphere_trace_t trace;
        trace.start = decal.pos;
        if(i == 1)
            trace.start += dir*std::min(1.0f + CLynx::randfabs(), 0.8f*free);
        trace.dir = way*BLOOD_DIST;
        trace.radius = 0.01f;
        level->TraceSphere(&trace);
        if(i == 0)
            free *= std::max(0.0f, std::min(trace.f, 1.0f));
        if(trace.f >= 1.0f)
            continue;
        decal_t part = decal;
        part.pos = trace.start + trace.dir*trace.f;
        part.normal = trace.p.m_n;
        part.size = decal.size*(1.0f - 0.5f*trace.f);
        AddToWall(level, part);
        if(way*floordir > 0.7f)
            break; // this was already the floor
    }
}

void CDecals::AddSplatter(const CBSPLevel* level, const vec3_t& pos, const vec3_t& dir, const int count)
{
    if(!level->IsLoaded() || CSettings::GetBlood() == BLOOD_NONE)
        return;
    const bool reduced = CSettings::GetBlood() == BLOOD_REDUCED;
    for(int i=0;i<(reduced ? count/4 : count);i++)
    {
        const vec3_t way = vec3_t(CLynx::randf(), 0.15f + 0.6f*CLynx::randf(), CLynx::randf()) + 0.6f*dir;
        if(way.AbsSquared() < 0.01f)
            continue;
        bsp_sphere_trace_t trace;
        trace.start = pos;
        trace.dir = way.Normalized()*SPLATTER_DIST;
        trace.radius = 0.01f;
        level->TraceSphere(&trace);
        if(trace.f >= 1.0f)
            continue;
        decal_t stain;
        stain.type = decal_t::BLOOD;
        stain.pos = trace.start + trace.dir*trace.f;
        stain.normal = trace.p.m_n;
        // Near the body everything is red, the far walls only get some drops
        stain.size = (reduced ? 0.6f : 1.0f)*(3.4f - 2.2f*trace.f)*(0.6f + 0.5f*CLynx::randfabs());
        AddToWall(level, stain);
    }
}

void CDecals::Add(const CBSPLevel* level, const decal_t& decal)
{
    if(!level->IsLoaded())
        return;
    if(decal.type == decal_t::SCORCH)
        AddScorch(level, decal);
    else if(decal.type == decal_t::BLOOD)
    {
        decal_t blood = decal;
        if(CSettings::GetBlood() == BLOOD_REDUCED)
            blood.size *= 0.5f;
        if(CSettings::GetBlood() != BLOOD_NONE)
            AddBlood(level, blood);
    }
    else
        AddToWall(level, decal);
}

void CDecals::Project(const CBSPLevel* level, const vec3_t& pos, const vec3_t& normal, const float size,
                      std::vector<draw_vertex_t>* vertices)
{
    // Coordinate system on the wall with a random rotation
    vec3_t axis[3];
    axis[2] = normal.Normalized();
    const vec3_t helper = fabsf(axis[2].y) < 0.9f ? vec3_t::yAxis : vec3_t::xAxis;
    const vec3_t side = (helper ^ axis[2]).Normalized();
    const vec3_t up = axis[2] ^ side;
    const float angle = CLynx::randfabs() * 2.0f*lynxmath::PI;
    axis[0] = cosf(angle)*side + sinf(angle)*up;
    axis[1] = axis[2] ^ axis[0];

    const float half[3] = { 0.5f*size, 0.5f*size, 0.35f*size };
    std::vector<vec3_t> triangles;
    level->GetTrianglesInBox(pos, axis, half, &triangles);
    vertices->reserve(vertices->size() + triangles.size());
    for(size_t i=0;i<triangles.size();i++)
    {
        const vec3_t diff = triangles[i] - pos;
        const draw_vertex_t v = { triangles[i], diff*axis[0]/size + 0.5f, diff*axis[1]/size + 0.5f,
                                  {1.0f, 1.0f, 1.0f, 1.0f} };
        vertices->push_back(v);
    }
}

void CDecals::AddToWall(const CBSPLevel* level, const decal_t& decal)
{
    instance_t instance;
    instance.type = decal.type;
    instance.age = 0.0f;
    instance.fadein = decal.time;
    Project(level, decal.pos, decal.normal, decal.size*(0.85f + 0.3f*CLynx::randfabs()), &instance.vertices);
    AddInstance(instance);
}

void CDecals::AddInstance(const instance_t& instance)
{
    const int maxdecals = CLynx::cfg.GetVarAsInt("decals", 400);
    if(maxdecals < 1 || instance.vertices.empty())
        return;
    m_decals.push_back(instance);
    while((int)m_decals.size() > maxdecals)
        m_decals.pop_front();
}

static void AddVertices(std::vector<draw_vertex_t>& vertices, const vec3_t& color, const float alpha)
{
    for(size_t i=0;i<vertices.size();i++)
    {
        vertices[i].color[0] = color.x;
        vertices[i].color[1] = color.y;
        vertices[i].color[2] = color.z;
        vertices[i].color[3] = alpha;
    }
    for(size_t i=0;i+2<vertices.size();i+=3)
        CDraw::AddTriangle(vertices[i], vertices[i+1], vertices[i+2]);
}

void CDecals::Render(const float dt, const CBSPLevel* level, CResourceManager* resman)
{
    if(m_level != level->GetFilename())
    {
        m_decals.clear();
        m_level = level->GetFilename();
    }
    if(m_decals.empty())
        return;

    glDepthMask(false);
    glEnable(GL_POLYGON_OFFSET_FILL); // in front of the wall
    glPolygonOffset(-1.0f, -2.0f);

    static const struct { int type; const char* texture; } types[] = {
        { decal_t::SCORCH, "scorch.tga" }, { decal_t::BLOOD, "bloodstain.tga" }, { decal_t::BULLETHOLE, "bullethole.tga" } };
    CDraw::SetModulate(true);
    for(const auto& type : types)
    {
        if(type.type == decal_t::BLOOD && CSettings::GetBlood() == BLOOD_NONE)
            continue;
        for(std::list<instance_t>::iterator iter=m_decals.begin();iter!=m_decals.end();iter++)
        {
            if(iter->type != type.type)
                continue;
            const float fadein = iter->fadein > 0.0f ? std::min(1.0f, iter->age/iter->fadein) : 1.0f;
            const float alpha = std::min(1.0f, (DECAL_LIFETIME - iter->age)/DECAL_FADEOUT)*fadein;
            AddVertices(iter->vertices, vec3_t(1.0f, 1.0f, 1.0f), alpha);
        }
        CDraw::Flush(resman->GetTexture(CLynx::GetBaseDirFX() + type.texture));
    }
    CDraw::SetModulate(false);

    // The wall is still hot
    CDraw::SetAdditive(true);
    for(std::list<instance_t>::iterator iter=m_decals.begin();iter!=m_decals.end();)
    {
        const float glowtime = iter->type == decal_t::SCORCH && iter->fadein <= 0.0f ? SCORCH_GLOW_TIME :
                               iter->type == decal_t::BULLETHOLE ? HOLE_GLOW_TIME : 0.0f;
        const float f = glowtime > 0.0f ? 1.0f - iter->age/glowtime : 0.0f;
        if(f > 0.0f)
            AddVertices(iter->vertices, vec3_t(2.2f, 0.9f*f, 0.25f*f*f), f*f);

        iter->age += dt;
        if(iter->age >= DECAL_LIFETIME)
            iter = m_decals.erase(iter);
        else
            iter++;
    }
    CDraw::Flush(resman->GetTexture(CLynx::GetBaseDirFX() + "embers.tga"));
    CDraw::SetAdditive(false);

    glDisable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(0.0f, 0.0f);
    glDepthMask(true);
}
