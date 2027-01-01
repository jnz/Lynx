#include "lynx.h"
#include <GL/glew.h>
#include <math.h>
#include <stddef.h>
#include <algorithm>
#include "BSPLevel.h"
#include "Frustum.h"
#include "Litter.h"
#include "ResourceManager.h"
#include "math/mathconst.h"

#define MAX_PIECES          5000
#define AREA_PER_TRY        12.0f   // 2.3 square meters
#define MAX_TRIES           20000
#define MAX_HEIGHT_DIFF     8.0f    // to the next spawn point: not on a roof
#define VISIBLE_DIST        75.0f
#define FADE_DIST           15.0f   // they get smaller
#define RESTORE_DIST        20.0f   // so far away from the old place
#define RESTORE_TIME        15.0f   // in s
#define GRAVITY             9.0f    // less than for everything else: the air carries them
#define RADIUS              0.05f
#define FLOOR_DIST          0.02f   // above the floor
#define WALL_DIST           4.0f    // the wind collects them at a wall
#define REST_TIME           0.25f   // until it lies flat
#define BURN_TIME           1.2f
#define BLAST_DIST          20.0f   // of the double shotgun, 9 m
#define BLAST_INNER         0.94f   // cosine: 20 degrees, the full strength
#define BLAST_OUTER         0.74f   // 42 degrees
#define PICTURES_X          4       // columns and rows in litter.png, see tools/fxtex.py
#define PICTURES_Y          2

CLitter::CLitter()
{
    m_seed = 88172645u;
    m_vao = m_vbo = 0;
}

CLitter::~CLitter()
{
    Shutdown();
}

void CLitter::Shutdown()
{
    if(m_vao)
        glDeleteVertexArrays(1, &m_vao);
    if(m_vbo)
        glDeleteBuffers(1, &m_vbo);
    m_vao = m_vbo = 0;
}

float CLitter::Random(const float a, const float b)
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return a + (b - a)*(float)(m_seed % 65536)/65535.0f;
}

vec3_t CLitter::GetWind(const vec3_t& pos, const float time)
{
    // The same direction as the ground fog most of the time. It turns slowly, or
    // everything would be at one end of the street after some minutes.
    const float angle = 1.1f*sinf(0.023f*time) + 0.5f*sinf(0.061f*time + 1.0f);
    const vec3_t base(-0.878f, 0.0f, -0.479f);
    const vec3_t dir(base.x*cosf(angle) - base.z*sinf(angle), 0.0f, base.x*sinf(angle) + base.z*cosf(angle));
    const float along = pos*dir, side = pos.x*dir.z - pos.z*dir.x;
    // The gusts move with the wind
    const float gust = sinf(0.055f*along - 0.60f*time + 0.8f*sinf(0.05f*side)) + sinf(0.021f*along + 0.034f*side - 0.33f*time);
    const float f = std::max(0.0f, std::min(1.0f, (gust - 0.7f)/1.1f));
    return dir*(1.0f + 9.0f*f*f*(3.0f - 2.0f*f));
}

void CLitter::Lie(piece_t& piece, const CBSPLevel* level, const vec3_t& normal)
{
    piece.state = LYING;
    piece.time = 0.0f;
    piece.vel = vec3_t::origin;
    // Flat on the floor, but it doesn't turn around the normal
    const vec3_t dir = piece.rot.Vec3Multiply(vec3_t::xAxis);
    const quaternion_t flat(vec3_t::yAxis, atan2f(-dir.z, dir.x));
    const vec3_t axis = vec3_t::yAxis ^ normal;
    const float sine = axis.Abs();
    piece.restrot = sine > 0.001f ? quaternion_t(axis*(1.0f/sine), asinf(std::min(sine, 1.0f)))*flat : flat;
    piece.restrot.Normalize();

    bsp_sphere_trace_t trace;
    trace.start = piece.pos + vec3_t(0.0f, 0.5f, 0.0f);
    trace.dir = vec3_t(0.0f, 200.0f, 0.0f);
    trace.radius = 0.01f;
    level->TraceSphere(&trace);
    piece.outside = trace.f >= 1.0f || trace.sky;
}

void CLitter::Fly(piece_t& piece, const vec3_t& vel)
{
    if(piece.state != FLYING)
    {
        piece.state = FLYING;
        piece.time = 0.0f;
        piece.axis = vec3_t(Random(-1.0f, 1.0f), Random(-0.6f, 0.6f), Random(-1.0f, 1.0f)).Normalized();
        piece.spin = piece.type == LEAF ? Random(4.0f, 11.0f) : Random(2.0f, 6.0f);
    }
    piece.vel += vel;
    piece.vel.MaxLength(26.0f);
}

bool CLitter::Add(const CBSPLevel* level, const type_t type, const vec3_t& pos)
{
    if(m_pieces.size() >= MAX_PIECES)
        return false;
    bsp_sphere_trace_t trace;
    trace.start = pos + vec3_t(0.0f, 1.0f, 0.0f);
    trace.dir = vec3_t(0.0f, -3.0f, 0.0f);
    trace.radius = 0.01f;
    level->TraceSphere(&trace);
    if(trace.f <= 0.0f || trace.f >= 1.0f || trace.sky || trace.p.m_n.y < 0.8f)
        return false;

    piece_t piece = {};
    piece.type = type;
    if(type == LEAF)
    {
        piece.picture = PICTURES_X + std::min((int)Random(0.0f, 4.0f), 3);
        piece.height = Random(0.12f, 0.21f); // 11 - 18 cm
        piece.width = piece.height*Random(0.85f, 1.15f);
        piece.weight = Random(4.0f, 9.5f);
    }
    else
    {
        piece.picture = type == NEWSPAPER ? 0 : 1 + std::min((int)Random(0.0f, 3.0f), 2);
        piece.width = type == NEWSPAPER ? 0.42f : 0.24f; // 37 and 21 cm
        piece.height = type == NEWSPAPER ? 0.60f : 0.34f;
        piece.weight = Random(5.0f, 11.0f);
    }
    piece.curl = Random(0.05f, 0.35f);
    piece.phase = Random(0.0f, 2.0f*lynxmath::PI);
    piece.pos = trace.start + trace.dir*trace.f + vec3_t(0.0f, FLOOR_DIST, 0.0f);
    piece.rot = quaternion_t(vec3_t::yAxis, Random(0.0f, 2.0f*lynxmath::PI));
    Lie(piece, level, trace.p.m_n);
    if(!piece.outside)
        return false;
    piece.rot = piece.restrot;
    piece.time = REST_TIME;
    piece.home = piece.pos;
    piece.homerot = piece.rot;
    m_pieces.push_back(piece);
    return true;
}

void CLitter::Create(const CBSPLevel* level)
{
    m_level = level->GetFilename();
    m_pieces.clear();
    m_near.clear();

    struct floor_t { vec3_t v[3]; float area; }; // area: of this one and all before
    std::vector<floor_t> floors;
    float area = 0.0f;
    for(uint32_t i=0;i<level->GetTriangleCount();i++)
    {
        floor_t floor;
        level->GetTriangle(i, floor.v);
        const vec3_t cross = (floor.v[1] - floor.v[0]) ^ (floor.v[2] - floor.v[0]);
        if(level->IsSky(i) || level->GetGeometryType(i) != GEOMETRY_SOLID || cross.Abs() < 0.001f || cross.Normalized().y < 0.9f)
            continue;
        area += 0.5f*cross.Abs();
        floor.area = area;
        floors.push_back(floor);
    }
    const int tries = floors.empty() ? 0 : std::min((int)(area/AREA_PER_TRY), MAX_TRIES);
    for(int i=0;i<tries;i++)
    {
        const float where = Random(0.0f, area);
        const auto floor = std::lower_bound(floors.begin(), floors.end() - 1, where,
                                            [](const floor_t& f, const float a) { return f.area < a; });
        float u = Random(0.0f, 1.0f), v = Random(0.0f, 1.0f);
        if(u + v > 1.0f)
        {
            u = 1.0f - u;
            v = 1.0f - v;
        }
        vec3_t pos = floor->v[0] + (floor->v[1] - floor->v[0])*u + (floor->v[2] - floor->v[0])*v;

        // Players start on the street
        float best = 1e20f, height = pos.y;
        for(int j=0;j<level->GetSpawnPointCount();j++)
        {
            const vec3_t diff = level->GetSpawnPoint(j).point - pos;
            if(diff.x*diff.x + diff.z*diff.z >= best)
                continue;
            best = diff.x*diff.x + diff.z*diff.z;
            height = level->GetSpawnPoint(j).point.y;
        }
        if(fabsf(height - pos.y) > MAX_HEIGHT_DIFF)
            continue;

        // Most of them are at a wall
        bool wall = false;
        for(int j=0;j<4 && !wall;j++)
        {
            bsp_sphere_trace_t trace;
            trace.start = pos + vec3_t(0.0f, 0.5f, 0.0f);
            trace.dir = vec3_t(j == 0 ? WALL_DIST : j == 1 ? -WALL_DIST : 0.0f, 0.0f, j == 2 ? WALL_DIST : j == 3 ? -WALL_DIST : 0.0f);
            trace.radius = 0.05f;
            level->TraceSphere(&trace);
            wall = trace.f < 1.0f;
        }
        if(!wall && Random(0.0f, 1.0f) > 0.5f)
            continue;
        const float kind = Random(0.0f, 1.0f);
        if(kind < 0.33f)
            Add(level, kind < 0.12f ? NEWSPAPER : NOTE, pos);
        else if(kind > 0.45f)
        {
            const int count = (int)Random(2.0f, 7.99f);
            for(int j=0;j<count;j++)
                Add(level, LEAF, pos + vec3_t(Random(-1.6f, 1.6f), 0.0f, Random(-1.6f, 1.6f)));
        }
    }
}

void CLitter::AddBurst(const vec3_t& pos, const float size)
{
    const float radius = 2.2f*size;
    for(piece_t& piece : m_pieces)
    {
        const vec3_t diff = piece.pos - pos;
        const float dist = diff.Abs();
        if(piece.state == GONE || dist >= radius)
            continue;
        const float f = 1.0f - dist/radius;
        vec3_t away(diff.x, 0.0f, diff.z);
        away.Normalize();
        Fly(piece, away*(Random(8.0f, 20.0f)*f) + vec3_t(0.0f, Random(7.0f, 17.0f)*f, 0.0f));
        if(dist < 0.35f*size && Random(0.0f, 1.0f) < 0.6f) // it burns in the air
            piece.burnt = std::max(piece.burnt, 0.01f);
    }
}

void CLitter::AddBlast(const CBSPLevel* level, const vec3_t& pos, const vec3_t& dir, const float wet)
{
    for(piece_t& piece : m_pieces)
    {
        const vec3_t diff = piece.pos - pos;
        const float dist = diff.Abs();
        if(piece.state == GONE || dist >= BLAST_DIST || dist < 0.01f)
            continue;
        const float side = std::max(0.0f, std::min(1.0f, (diff*dir/dist - BLAST_OUTER)/(BLAST_INNER - BLAST_OUTER)));
        const float f = side*(1.0f - dist/BLAST_DIST)*(piece.outside ? 1.0f - 0.6f*wet : 1.0f);
        if(f < 0.05f)
            continue;
        bsp_sphere_trace_t trace; // not through a wall
        trace.start = pos;
        trace.dir = diff + vec3_t(0.0f, 0.1f, 0.0f); // just above the floor
        trace.radius = 0.01f;
        level->TraceSphere(&trace);
        if(trace.f < 1.0f)
            continue;
        vec3_t away(diff.x + dir.x*dist, 0.0f, diff.z + dir.z*dist);
        if(away.Abs() < 0.1f*dist) // straight down: to all sides
            away = vec3_t(Random(-1.0f, 1.0f), 0.0f, Random(-1.0f, 1.0f));
        away.Normalize();
        Fly(piece, away*(Random(14.0f, 30.0f)*f) + vec3_t(0.0f, Random(5.0f, 14.0f)*f, 0.0f));
    }
}

void CLitter::AddMotion(const vec3_t& pos, const vec3_t& vel, const float radius, const float dt, const float wet)
{
    const float speed = vel.Abs();
    if(speed < 2.0f)
        return;
    const float dry = 1.0f - expf(-0.9f*speed*dt); // for one step or two
    for(const int i : m_near)
    {
        piece_t& piece = m_pieces[i];
        const float chance = piece.outside ? dry*(1.0f - 0.9f*wet) : dry;
        const vec3_t diff = piece.pos - pos;
        if(piece.state != LYING || fabsf(diff.x) > radius || fabsf(diff.z) > radius || diff.AbsSquared() > radius*radius ||
           Random(0.0f, 1.0f) > chance)
            continue;
        const float strength = std::min(speed, 16.0f);
        Fly(piece, vel*(Random(0.2f, 0.6f)*strength/speed) +
                   vec3_t(Random(-0.15f, 0.15f), Random(0.15f, 0.4f), Random(-0.15f, 0.15f))*strength);
    }
}

void CLitter::AddFire(const vec3_t& pos, const float amount, const float dt)
{
    for(const int i : m_near)
    {
        piece_t& piece = m_pieces[i];
        const vec3_t diff = piece.pos - pos;
        if(piece.state == GONE || diff.x*diff.x + diff.z*diff.z > 3.2f*3.2f || diff.y < -1.0f || diff.y > 5.0f)
            continue;
        piece.burnt = std::max(piece.burnt, 0.01f);
        if(piece.state == FLYING || Random(0.0f, 1.0f) < 2.0f*dt) // the hot air
            Fly(piece, vec3_t(0.0f, piece.state == FLYING ? 22.0f*amount*dt : 3.0f, 0.0f));
    }
}

void CLitter::Move(const float dt, const float time, const CBSPLevel* level, const vec3_t& campos, const float wet)
{
    if(m_level != level->GetFilename())
        Create(level);

    m_near.clear();
    for(size_t i=0;i<m_pieces.size();i++)
    {
        piece_t& piece = m_pieces[i];
        piece.time += dt;
        if(piece.state == GONE || (piece.pos - campos).AbsSquared() > VISIBLE_DIST*VISIBLE_DIST)
            continue;
        m_near.push_back((int)i);
        if(piece.burnt > 0.0f)
        {
            piece.burnt += dt/BURN_TIME;
            if(piece.burnt >= 1.0f)
            {
                piece.state = GONE;
                piece.time = 0.0f;
                continue;
            }
        }
        const vec3_t wind = piece.outside ? GetWind(piece.pos, time) : vec3_t::origin;
        const float speed = wind.Abs();
        const float weight = piece.weight*(1.0f + 3.0f*wet);
        if(piece.state == LYING)
        {
            if(piece.rot != piece.restrot)
            {
                piece.rot = quaternion_t(piece.rot, piece.restrot, std::min(1.0f, dt/std::max(REST_TIME - piece.time + dt, dt)));
                piece.rot.Normalize();
            }
            // Not all at the same time
            if(speed > weight && Random(0.0f, 1.0f) < 1.5f*dt)
                Fly(piece, wind*Random(0.2f, 0.5f) + vec3_t(0.0f, Random(1.0f, 4.5f), 0.0f));
            continue;
        }

        // It sails to the left and to the right on its way down
        const float swing = piece.type == LEAF ? 3.2f : 2.2f;
        piece.phase += swing*dt;
        const vec3_t side(cosf(0.7f*piece.phase), 0.0f, sinf(0.9f*piece.phase));
        const vec3_t air = wind + side*(1.6f*sinf(piece.phase));
        const float drag = 1.0f - expf(-(piece.type == LEAF ? 2.4f : 2.0f)*dt);
        piece.vel += vec3_t(air.x - piece.vel.x, 0.4f*speed*sinf(1.3f*piece.phase) - piece.vel.y, air.z - piece.vel.z)*drag;
        piece.vel.y -= GRAVITY*dt;
        const float turn = piece.spin*(0.35f + 0.08f*piece.vel.Abs());
        piece.rot = quaternion_t(piece.axis, turn*dt)*piece.rot;
        piece.rot.Normalize();

        bsp_sphere_trace_t trace;
        trace.start = piece.pos;
        trace.dir = piece.vel*dt;
        trace.radius = RADIUS;
        level->TraceSphere(&trace);
        if(trace.f >= 1.0f)
            piece.pos += trace.dir;
        else
        {
            const vec3_t normal = trace.p.m_n;
            piece.pos += trace.dir*std::max(0.0f, trace.f);
            piece.vel -= normal*std::min(0.0f, piece.vel*normal);
            if(normal.y > 0.7f)
            {
                if(speed > 1.1f*weight && piece.time < 6.0f) // it jumps along the street
                {
                    piece.vel.y += Random(0.8f, 2.5f);
                    piece.vel *= 0.8f;
                }
                else
                {
                    piece.pos -= vec3_t(0.0f, RADIUS - FLOOR_DIST, 0.0f);
                    Lie(piece, level, normal);
                }
            }
            else
                piece.pos += normal*0.01f;
        }
        if(piece.pos.y < -500.0f) // out of the level
        {
            piece.state = GONE;
            piece.time = 0.0f;
        }
    }
}

void CLitter::Restore(const CFrustum& frustum, const vec3_t& campos)
{
    const auto visible = [&](const vec3_t& pos) {
        return (pos - campos).AbsSquared() < VISIBLE_DIST*VISIBLE_DIST && frustum.TestSphere(pos, 1.5f); };
    for(piece_t& piece : m_pieces)
    {
        if(piece.state == FLYING || piece.time < RESTORE_TIME || visible(piece.home) ||
           (piece.state == LYING && ((piece.pos - piece.home).AbsSquared() < RESTORE_DIST*RESTORE_DIST || visible(piece.pos))))
            continue;
        piece.state = LYING;
        piece.pos = piece.home;
        piece.rot = piece.restrot = piece.homerot;
        piece.time = REST_TIME;
        piece.burnt = 0.0f;
        piece.outside = true;
    }
}

void CLitter::AddVertices(const piece_t& piece, const float scale)
{
    // The shape is y = curl*x*x + bend*z*z. x and z are -1..1
    const bool flying = piece.state == FLYING;
    const float flutter = flying ? 0.22f*sinf(3.7f*piece.phase) : 0.0f;
    const float curl = 0.6f*piece.curl + (flying ? flutter : 0.0f), bend = piece.curl - flutter;
    const float w = piece.width*scale, h = piece.height*scale;
    const vec3_t xaxis = piece.rot.Vec3Multiply(vec3_t::xAxis);
    const vec3_t yaxis = piece.rot.Vec3Multiply(vec3_t::yAxis);
    const vec3_t zaxis = piece.rot.Vec3Multiply(vec3_t::zAxis);
    const float left = (float)(piece.picture % PICTURES_X), bottom = (float)(PICTURES_Y - 1 - piece.picture/PICTURES_X);
    const auto vertex = [&](const float x, const float z) {
        bspbin_vertex_t v = {};
        v.v = piece.pos + xaxis*(x*w) + zaxis*(z*h) + yaxis*(h*(curl*x*x + bend*z*z));
        v.n = (yaxis - xaxis*(2.0f*curl*x*h/w) - zaxis*(2.0f*bend*z)).Normalized();
        v.tu = (left + 0.5f + 0.48f*x)/PICTURES_X;
        v.tv = (bottom + 0.5f - 0.48f*z)/PICTURES_Y;
        v.t = xaxis;
        v.w = 1.0f;
        return v;
    };
    const auto triangle = [&](const bspbin_vertex_t& a, const bspbin_vertex_t& b, const bspbin_vertex_t& c) {
        for(const bspbin_vertex_t* v : { &a, &b, &c })
            m_vertices.push_back(*v);
        for(const bspbin_vertex_t* v : { &a, &c, &b }) // the other side
        {
            m_vertices.push_back(*v);
            m_vertices.back().n = -v->n;
            m_vertices.back().tu = (2.0f*left + 1.0f)/PICTURES_X - v->tu; // or the text would be mirrored
        }
    };

    if(piece.type == LEAF)
    {
        static const float outline[][2] = { {0.0f, -1.0f}, {-0.36f, -0.62f}, {-0.62f, -0.10f}, {-0.50f, 0.42f}, {-0.05f, 0.70f},
                                            {-0.04f, 1.0f}, {0.04f, 1.0f},
                                            {0.05f, 0.70f}, {0.50f, 0.42f}, {0.62f, -0.10f}, {0.36f, -0.62f} };
        const int count = sizeof(outline)/sizeof(outline[0]);
        const bspbin_vertex_t center = vertex(0.0f, 0.0f);
        for(int i=0;i<count;i++)
        {
            const float* a = outline[i];
            const float* b = outline[(i+1)%count];
            triangle(center, vertex(a[0], a[1]), vertex(b[0], b[1]));
        }
        return;
    }
    const int columns = 2, rows = 4;
    for(int i=0;i<columns;i++)
        for(int j=0;j<rows;j++)
        {
            const float x0 = -1.0f + 2.0f*i/columns, x1 = -1.0f + 2.0f*(i+1)/columns;
            const float z0 = -1.0f + 2.0f*j/rows, z1 = -1.0f + 2.0f*(j+1)/rows;
            const bspbin_vertex_t a = vertex(x0, z0), b = vertex(x1, z0), c = vertex(x0, z1), d = vertex(x1, z1);
            triangle(a, c, b);
            triangle(b, c, d);
        }
}

void CLitter::Render(const CShader& shader, const matrix_t& view, const CFrustum& frustum, const vec3_t& campos, CResourceManager* resman)
{
    m_vertices.clear();
    for(const piece_t& piece : m_pieces)
    {
        const float dist = (piece.pos - campos).Abs();
        if(piece.state == GONE || dist >= VISIBLE_DIST || !frustum.TestSphere(piece.pos, 0.8f))
            continue;
        AddVertices(piece, std::min(1.0f, (VISIBLE_DIST - dist)/FADE_DIST)*(1.0f - piece.burnt*piece.burnt));
    }
    if(m_vertices.empty())
        return;

    if(!m_vao)
    {
        glGenVertexArrays(1, &m_vao);
        glGenBuffers(1, &m_vbo);
        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        const auto attribute = [](const int index, const int size, const size_t offset) {
            glEnableVertexAttribArray(index);
            glVertexAttribPointer(index, size, GL_FLOAT, GL_FALSE, sizeof(bspbin_vertex_t), (const void*)offset);
        };
        attribute(SHADER_ATTRIB_POSITION, 3, offsetof(bspbin_vertex_t, v));
        attribute(SHADER_ATTRIB_NORMAL, 3, offsetof(bspbin_vertex_t, n));
        attribute(SHADER_ATTRIB_TEXCOORD, 2, offsetof(bspbin_vertex_t, tu));
        attribute(SHADER_ATTRIB_TANGENT, 4, offsetof(bspbin_vertex_t, t));
    }
    shader.Bind();
    shader.SetModelView(view);
    shader.SetSkeleton(NULL, 0);
    shader.SetMaterial(false, 1.0f, 0.0f);
    shader.SetSpecular(0.0f);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_NORMAL);
    glBindTexture(GL_TEXTURE_2D, resman->GetTexture(CLynx::GetBaseDirTexture() + "normal.jpg"));
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DIFFUSE);
    glBindTexture(GL_TEXTURE_2D, resman->GetTexture(CLynx::GetBaseDirFX() + "litter.png"));
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, m_vertices.size()*sizeof(bspbin_vertex_t), m_vertices.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)m_vertices.size());
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}
