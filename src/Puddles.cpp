#include "lynx.h"
#include <GL/glew.h>
#include <math.h>
#include <stddef.h>
#include <algorithm>
#include <random>
#include "BSPBIN.h" // BUFFER_OFFSET
#include "BSPLevel.h"
#include "Draw.h"
#include "PostProcess.h"
#include "Puddles.h"
#include "Rain.h"
#include "math/mathconst.h"

#define MAX_PUDDLES         24
#define PUDDLE_TRIES        6000
#define PUDDLE_MIN_RADIUS   2.0f
#define PUDDLE_MAX_RADIUS   6.0f
#define PUDDLE_GAP          12.0f   // free space between two puddles
#define MAX_INDOOR          3       // with a roof above them
#define PUDDLE_FLATNESS     0.04f
#define FUEL_RADIUS         5.0f
#define FUEL_FLATNESS       0.12f
#define PUDDLE_MAX_HEIGHT   3.0f    // above the highest spawn point, nobody gets to the roofs there

// Is there a flat floor at this position, and a free way to it from the center?
static bool IsFloor(const CBSPLevel* level, const vec3_t& center, const vec3_t& pos)
{
    const vec3_t up(0.0f, 0.5f, 0.0f);
    bsp_sphere_trace_t trace;
    trace.radius = 0.01f;
    trace.start = center + up;
    trace.dir = pos - center;
    if(trace.dir.Abs() > 0.01f)
    {
        level->TraceSphere(&trace);
        if(trace.f < 1.0f)
            return false;
    }
    trace.start = pos + up;
    trace.dir = vec3_t(0.0f, -1.0f, 0.0f);
    level->TraceSphere(&trace);
    return trace.f < 1.0f && !trace.sky && trace.p.m_n.y > 0.99f &&
           fabsf(trace.start.y - trace.f - pos.y) < PUDDLE_FLATNESS;
}

std::vector<CPuddles::puddle_t> CPuddles::FindPlaces(const CBSPLevel* level)
{
    std::vector<puddle_t> puddles;
    float maxheight = level->GetSpawnPointCount() > 0 ? -1.0e6f : 1.0e6f;
    for(int i=0;i<level->GetSpawnPointCount();i++)
        maxheight = std::max(maxheight, level->GetSpawnPoint(i).point.y + PUDDLE_MAX_HEIGHT);
    std::vector<uint32_t> floors;
    std::vector<float> areas; // sum of all areas up to this triangle
    float area = 0.0f;
    vec3_t v[3];
    for(uint32_t i=0;i<level->GetTriangleCount();i++)
    {
        if(level->IsSky(i) || level->GetGeometryType(i) != GEOMETRY_SOLID)
            continue;
        level->GetTriangle(i, v);
        const vec3_t cross = (v[1]-v[0]) ^ (v[2]-v[0]);
        const float length = cross.Abs();
        if(length < 0.001f || cross.y < 0.99f*length || v[0].y > maxheight)
            continue;
        area += 0.5f*length;
        floors.push_back(i);
        areas.push_back(area);
    }
    if(floors.empty())
        return puddles;

    uint32_t hash = 2166136261u; // FNV-1a
    for(const char c : level->GetFilename())
        hash = (hash ^ (uint8_t)c)*16777619u;
    std::mt19937 generator(hash);
    const auto rnd = [&generator]() { return (float)(generator() >> 8)/16777216.0f; }; // 0 <= x < 1

    int indoor = 0;
    for(int i=0;i<PUDDLE_TRIES && puddles.size() < MAX_PUDDLES;i++)
    {
        const size_t index = std::upper_bound(areas.begin(), areas.end(), rnd()*area) - areas.begin();
        level->GetTriangle(floors[std::min(index, floors.size()-1)], v);
        float a = rnd(), b = rnd();
        if(a + b > 1.0f)
        {
            a = 1.0f - a;
            b = 1.0f - b;
        }
        puddle_t puddle;
        puddle.pos = v[0] + (v[1]-v[0])*a + (v[2]-v[0])*b;
        const float size = rnd();
        puddle.radius = PUDDLE_MIN_RADIUS + (PUDDLE_MAX_RADIUS-PUDDLE_MIN_RADIUS)*size*size;
        puddle.seed = 100.0f*rnd();

        bool free = true;
        for(const puddle_t& other : puddles)
            free = free && (other.pos - puddle.pos).Abs() > other.radius + puddle.radius + PUDDLE_GAP;
        if(!free || !IsFloor(level, puddle.pos, puddle.pos))
            continue;

        bsp_sphere_trace_t trace;
        trace.radius = 0.01f;
        trace.start = puddle.pos + vec3_t(0.0f, 0.5f, 0.0f);
        trace.dir = vec3_t(0.0f, 1000.0f, 0.0f);
        level->TraceSphere(&trace);
        puddle.outdoor = trace.f >= 1.0f || trace.sky;
        if(!puddle.outdoor && (indoor >= MAX_INDOOR || trace.f*1000.0f < 4.0f)) // nobody can stand there
            continue;

        for(int k=0;k<16 && free;k++)
        {
            const float angle = 2.0f*lynxmath::PI*k/16;
            const float dist = (k & 1 ? 0.9f : 0.5f)*puddle.radius;
            free = IsFloor(level, puddle.pos, puddle.pos + vec3_t(cosf(angle)*dist, 0.0f, sinf(angle)*dist));
        }
        if(!free)
            continue;
        puddles.push_back(puddle);
        if(!puddle.outdoor)
            indoor++;
    }
    return puddles;
}

CPuddles::CPuddles()
{
    m_vao = m_vbo = m_fuelvao = m_fuelvbo = 0;
    m_vertexcount = 0;
}

CPuddles::~CPuddles()
{
    Shutdown();
}

void CPuddles::SetAttributes()
{
    glEnableVertexAttribArray(SHADER_ATTRIB_POSITION);
    glVertexAttribPointer(SHADER_ATTRIB_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof(draw_vertex_t),
                          BUFFER_OFFSET(offsetof(draw_vertex_t, pos)));
    glEnableVertexAttribArray(SHADER_ATTRIB_TEXCOORD);
    glVertexAttribPointer(SHADER_ATTRIB_TEXCOORD, 2, GL_FLOAT, GL_FALSE, sizeof(draw_vertex_t),
                          BUFFER_OFFSET(offsetof(draw_vertex_t, u)));
    glEnableVertexAttribArray(SHADER_ATTRIB_COLOR);
    glVertexAttribPointer(SHADER_ATTRIB_COLOR, 4, GL_FLOAT, GL_FALSE, sizeof(draw_vertex_t),
                          BUFFER_OFFSET(offsetof(draw_vertex_t, color)));
}

bool CPuddles::Init()
{
    Shutdown();
    if(!m_shader.Load("puddlevshader.txt", "puddlefshader.txt"))
        return false;

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glGenVertexArrays(1, &m_fuelvao);
    glGenBuffers(1, &m_fuelvbo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    SetAttributes();
    glBindVertexArray(m_fuelvao);
    glBindBuffer(GL_ARRAY_BUFFER, m_fuelvbo);
    SetAttributes();
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

void CPuddles::Shutdown()
{
    m_shader.Unload();
    if(m_vao)
        glDeleteVertexArrays(1, &m_vao);
    if(m_vbo)
        glDeleteBuffers(1, &m_vbo);
    if(m_fuelvao)
        glDeleteVertexArrays(1, &m_fuelvao);
    if(m_fuelvbo)
        glDeleteBuffers(1, &m_fuelvbo);
    m_fuelplaces.clear();
    m_vao = m_vbo = m_fuelvao = m_fuelvbo = 0;
    m_vertexcount = 0;
    m_level = "";
}

void CPuddles::Create(const CBSPLevel* level)
{
    m_level = level->GetFilename();
    m_fuelplaces.clear();
    std::vector<draw_vertex_t> vertices;
    const vec3_t axis[3] = { vec3_t(1.0f, 0.0f, 0.0f), vec3_t(0.0f, 0.0f, -1.0f), vec3_t(0.0f, 1.0f, 0.0f) };
    for(const puddle_t& puddle : FindPlaces(level))
    {
        const float half[3] = { puddle.radius, puddle.radius, 2.0f*PUDDLE_FLATNESS };
        std::vector<vec3_t> triangles;
        level->GetTrianglesInBox(puddle.pos, axis, half, &triangles);
        for(const vec3_t& pos : triangles)
        {
            const vec3_t diff = pos - puddle.pos;
            const draw_vertex_t v = { pos, diff.x/puddle.radius, diff.z/puddle.radius,
                                      { puddle.seed, puddle.outdoor ? 1.0f : 0.0f, 0.0f, 0.0f } };
            vertices.push_back(v);
        }
    }
    m_vertexcount = (int)vertices.size();
    if(vertices.empty())
        return;
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size()*sizeof(draw_vertex_t), &vertices[0], GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

CPuddles::fuelplace_t CPuddles::FindFuelPlace(const CBSPLevel* level, const fuel_t& fuel)
{
    fuelplace_t place;
    place.pos = fuel.pos;
    bsp_sphere_trace_t trace;
    trace.start = fuel.pos + vec3_t(0.0f, 0.8f, 0.0f);
    trace.radius = 0.1f;
    for(int i=0;i<PUDDLE_DIRECTIONS;i++)
    {
        const float angle = 2.0f*lynxmath::PI*i/PUDDLE_DIRECTIONS;
        trace.dir = vec3_t(cosf(angle), 0.0f, sinf(angle))*FUEL_RADIUS;
        level->TraceSphere(&trace);
        place.reach[i] = std::max(0.05f, std::min(trace.f, 1.0f));
    }
    trace.dir = vec3_t(0.0f, 1000.0f, 0.0f);
    level->TraceSphere(&trace);
    const float outdoor = trace.f >= 1.0f || trace.sky ? 1.0f : 0.0f;

    const vec3_t axis[3] = { vec3_t(1.0f, 0.0f, 0.0f), vec3_t(0.0f, 0.0f, -1.0f), vec3_t(0.0f, 1.0f, 0.0f) };
    const float half[3] = { FUEL_RADIUS, FUEL_RADIUS, FUEL_FLATNESS };
    std::vector<vec3_t> triangles;
    level->GetTrianglesInBox(fuel.pos, axis, half, &triangles);
    const float seed = fmodf(fabsf(fuel.pos.x*3.7f + fuel.pos.z*5.3f), 100.0f);
    for(const vec3_t& pos : triangles)
    {
        const vec3_t diff = pos - fuel.pos;
        const draw_vertex_t v = { pos, diff.x/FUEL_RADIUS, diff.z/FUEL_RADIUS, { seed, outdoor, 0.0f, 0.0f } };
        place.vertices.push_back(v);
    }
    return place;
}

void CPuddles::Render(const CBSPLevel* level, const CPostProcess& post, const unsigned int depth,
                      const matrix_t& projection, const matrix_t& view, const matrix_t& viewinverse,
                      const float nearplane, const float farplane, const float time,
                      const vec3_t& skycolor, const std::vector<fuel_t>& fuels, const bool movingsky,
                      const CRain& rain)
{
    if(!m_vao || !level->IsLoaded())
        return;
    if(m_level != level->GetFilename())
        Create(level);
    std::map<int, fuelplace_t> places;
    for(const fuel_t& fuel : fuels)
    {
        const auto old = m_fuelplaces.find(fuel.objid);
        if(old != m_fuelplaces.end() && (old->second.pos - fuel.pos).AbsSquared() < 0.01f)
            places[fuel.objid] = std::move(old->second);
        else
            places[fuel.objid] = FindFuelPlace(level, fuel);
    }
    m_fuelplaces.swap(places);
    if(m_vertexcount == 0 && fuels.empty())
        return;

    const unsigned int color = post.CopyColor();
    const unsigned int sky = level->GetSkyTexture();
    m_shader.Bind();
    m_shader.SetProjection(projection);
    m_shader.SetModelView(view);
    m_shader.SetDynLights(NULL, 0, viewinverse);
    m_shader.SetSoftPlanes(nearplane, farplane, 1.0f);
    m_shader.SetFog(skycolor, 0.0f, 0, time, 0.0f);
    m_shader.SetGlow(sky ? (movingsky ? 2.0f : 1.0f) : 0.0f); // is there a sky
    m_shader.SetRain(rain.GetRain(), rain.GetWet());
    rain.SetLightning(m_shader); // the clouds in the water

    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_SKY);
    glBindTexture(GL_TEXTURE_2D, sky);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_SCENEDEPTH);
    glBindTexture(GL_TEXTURE_2D, depth);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DIFFUSE);
    glBindTexture(GL_TEXTURE_2D, color);

    glDepthMask(false);
    glColorMask(true, true, true, false); // alpha marks the sky
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_POLYGON_OFFSET_FILL); // in front of the floor
    glPolygonOffset(-1.0f, -3.0f);
    if(m_vertexcount > 0)
    {
        m_shader.SetFuel(0.0f, NULL);
        glBindVertexArray(m_vao);
        glDrawArrays(GL_TRIANGLES, 0, m_vertexcount);
    }
    glBindVertexArray(m_fuelvao);
    glBindBuffer(GL_ARRAY_BUFFER, m_fuelvbo);
    for(const fuel_t& fuel : fuels)
    {
        const fuelplace_t& place = m_fuelplaces[fuel.objid];
        if(place.vertices.empty() || fuel.amount <= 0.0f)
            continue;
        m_shader.SetFuel(fuel.amount, place.reach);
        glBufferData(GL_ARRAY_BUFFER, place.vertices.size()*sizeof(draw_vertex_t), &place.vertices[0], GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, (int)place.vertices.size());
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColorMask(true, true, true, true);
    glDepthMask(true);

    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_SCENEDEPTH);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_SKY);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
}
