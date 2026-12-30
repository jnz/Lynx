#include "lynx.h"
#include <GL/glew.h>
#include <math.h>
#include <algorithm>
#include "BSPLevel.h"
#include "Frustum.h"
#include "Grime.h"
#include "ResourceManager.h"
#include "Settings.h"
#include "math/mathconst.h"

#define AREA_PER_SPOT       60.0f   // 12 square meters
#define MAX_SPOTS           1600
#define VISIBLE_DIST        75.0f
#define FADE_DIST           15.0f
#define MAX_WALL_HEIGHT     14.0f   // 6 m above the floor
#define POSTER_WIDTH        1.7f    // 75 cm
#define POSTER_HEIGHT       2.3f
#define POSTER_CENTER       4.1f    // above the floor, as high as the eyes
#define PICTURES            4       // rows and columns in grime.png, see tools/fxtex.py

// Is the point on one of the triangles?
bool CGrime::IsWall(const vec3_t& pos, const vec3_t& normal) const
{
    for(const wall_t& wall : m_walls)
    {
        const vec3_t a = wall.v[0] - pos;
        if(fabsf(a*wall.normal) > 0.05f || wall.normal*normal < 0.95f)
            continue;
        const vec3_t b = wall.v[1] - pos, c = wall.v[2] - pos;
        if((a ^ b)*wall.normal >= 0.0f && (b ^ c)*wall.normal >= 0.0f && (c ^ a)*wall.normal >= 0.0f)
            return true;
    }
    return false;
}

bool CGrime::Add(const CBSPLevel* level, const type_t type, const int picture, const vec3_t& pos, const vec3_t axis[3],
                 const float width, const float height, const float alpha)
{
    const float part = type == POSTER ? 0.5f : 0.4f; // the others are transparent at the corners
    for(int i=0;i<4;i++)
        if(!IsWall(pos + axis[0]*(i & 1 ? part : -part)*width + axis[1]*(i & 2 ? part : -part)*height, axis[2]))
            return false;

    const float half[3] = { 0.5f*width, 0.5f*height, 0.1f };
    std::vector<vec3_t> triangles;
    level->GetTrianglesInBox(pos, axis, half, &triangles);
    if(triangles.empty())
        return false;
    spot_t spot;
    spot.type = type;
    spot.pos = pos;
    spot.normal = axis[2];
    spot.radius = 0.5f*sqrtf(width*width + height*height);
    const float left = (float)(picture % PICTURES), bottom = (float)(PICTURES - 1 - picture/PICTURES);
    for(const vec3_t& p : triangles)
    {
        const vec3_t diff = p - pos;
        const draw_vertex_t v = { p, (left + diff*axis[0]/width + 0.5f)/PICTURES, (bottom + diff*axis[1]/height + 0.5f)/PICTURES,
                                  {1.0f, 1.0f, 1.0f, alpha} };
        spot.vertices.push_back(v);
    }
    m_spots.push_back(spot);
    return true;
}

void CGrime::Create(const CBSPLevel* level)
{
    m_level = level->GetFilename();
    m_spots.clear();
    m_walls.clear();
    float area = 0.0f;
    for(uint32_t i=0;i<level->GetTriangleCount();i++)
    {
        if(!level->IsPlain(i))
            continue;
        wall_t wall;
        level->GetTriangle(i, wall.v);
        const vec3_t cross = (wall.v[1] - wall.v[0]) ^ (wall.v[2] - wall.v[0]);
        if(cross.Abs() < 0.001f)
            continue;
        wall.normal = cross.Normalized();
        area += 0.5f*cross.Abs();
        wall.area = area;
        m_walls.push_back(wall);
    }
    if(m_walls.empty())
        return;

    // Not rand(): every player has to see the same
    uint32_t seed = 2463534242u;
    const auto random = [&seed](const float a, const float b)
    {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return a + (b - a)*(float)(seed % 65536)/65535.0f;
    };

    const int count = std::min((int)(area/AREA_PER_SPOT), MAX_SPOTS);
    for(int i=0;i<8*count && (int)m_spots.size() < count;i++)
    {
        // The same chance for every square meter
        const float where = random(0.0f, area);
        const auto wall = std::lower_bound(m_walls.begin(), m_walls.end() - 1, where,
                                           [](const wall_t& w, const float a) { return w.area < a; });
        float u = random(0.0f, 1.0f), v = random(0.0f, 1.0f);
        if(u + v > 1.0f)
        {
            u = 1.0f - u;
            v = 1.0f - v;
        }
        vec3_t pos = wall->v[0] + (wall->v[1] - wall->v[0])*u + (wall->v[2] - wall->v[0])*v;
        vec3_t axis[3];
        axis[2] = wall->normal;
        const bool upright = fabsf(axis[2].y) < 0.3f;
        axis[0] = ((upright ? vec3_t::yAxis : vec3_t::zAxis) ^ axis[2]).Normalized();
        axis[1] = axis[2] ^ axis[0];
        const auto turn = [&axis](const float angle)
        {
            const vec3_t side = axis[0], up = axis[1];
            axis[0] = side*cosf(angle) + up*sinf(angle);
            axis[1] = up*cosf(angle) - side*sinf(angle);
        };
        const float kind = random(0.0f, 1.0f);
        const int variant = std::min((int)random(0.0f, 4.0f), 3);
        const float size = random(2.5f, 5.5f);
        float floor = 0.0f;
        if(upright)
        {
            bsp_sphere_trace_t trace;
            trace.start = pos + axis[2]*0.5f;
            trace.dir = vec3_t(0.0f, -MAX_WALL_HEIGHT, 0.0f);
            trace.radius = 0.05f;
            level->TraceSphere(&trace);
            if(trace.f >= 1.0f)
                continue; // nobody can see it from here
            floor = trace.start.y + trace.dir.y*trace.f;
        }
        if(upright && kind < 0.35f)
        {
            pos.y = floor + POSTER_CENTER + random(-0.3f, 0.3f);
            bool free = true;
            for(const spot_t& other : m_spots)
                free = free && (other.type != POSTER || (other.pos - pos).Abs() > 12.0f);
            // Sometimes there is more than one
            const int posters = 1 + (int)random(0.0f, 2.99f);
            const vec3_t right = axis[0];
            for(int j=0;j<posters && free;j++)
            {
                const float angle = random(-0.05f, 0.05f);
                turn(angle);
                free = Add(level, POSTER, 12 + (variant + (posters == 3 ? 0 : j)) % 4,
                           pos + right*((POSTER_WIDTH + 0.2f)*j), axis, POSTER_WIDTH, POSTER_HEIGHT, random(0.85f, 1.0f));
                turn(-angle);
            }
        }
        else if(upright && kind < 0.75f)
            Add(level, STREAK, 4 + variant, pos, axis, size, size*random(1.2f, 1.9f), random(0.6f, 1.0f));
        else
        {
            turn(random(0.0f, 2.0f*lynxmath::PI));
            if(upright || kind < 0.45f)
                Add(level, CRACK, variant, pos, axis, size, size, random(0.6f, 1.0f));
            else if(kind > 0.85f)
                Add(level, BLOOD, 10 + variant % 2, pos, axis, 0.7f*size, 0.7f*size, random(0.6f, 1.0f));
            else
                Add(level, STAIN, 8 + variant % 2, pos, axis, 1.2f*size, 1.2f*size, random(0.5f, 1.0f));
        }
    }
    m_walls.clear();
}

void CGrime::Render(const CBSPLevel* level, const CFrustum& frustum, const vec3_t& campos, CResourceManager* resman)
{
    if(m_level != level->GetFilename())
        Create(level);

    for(const spot_t& spot : m_spots)
    {
        const vec3_t diff = campos - spot.pos;
        const float strength = std::min((VISIBLE_DIST - diff.Abs())/FADE_DIST, 1.0f);
        if(strength <= 0.0f || diff*spot.normal <= 0.0f || !frustum.TestSphere(spot.pos, spot.radius) ||
           (spot.type == BLOOD && CSettings::GetBlood() == BLOOD_NONE))
            continue;
        for(size_t i=0;i+2<spot.vertices.size();i+=3)
        {
            draw_vertex_t v[3] = { spot.vertices[i], spot.vertices[i+1], spot.vertices[i+2] };
            for(draw_vertex_t& vertex : v)
                vertex.color[3] *= strength;
            CDraw::AddTriangle(v[0], v[1], v[2]);
        }
    }

    glDepthMask(false);
    glEnable(GL_POLYGON_OFFSET_FILL); // in front of the wall
    glPolygonOffset(-1.0f, -2.0f);
    CDraw::SetModulate(true);
    CDraw::Flush(resman->GetTexture(CLynx::GetBaseDirFX() + "grime.png"));
    CDraw::SetModulate(false);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(0.0f, 0.0f);
    glDepthMask(true);
}
