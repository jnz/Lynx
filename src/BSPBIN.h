#pragma once

#include "lynx.h"
#include "math/plane.h"
#include "math/quaternion.h"
#include <string.h>
#include <vector>

#define BSPBIN_MAGIC                    0x12051982 ///< my birthday :)
#define BSPBIN_VERSION                  7
#define BSPBIN_HEADER_LEN               (sizeof(bspbin_header_t) + 7*sizeof(bspbin_direntry_t))
#define MAX_TRACE_DIST                  99999.999f

/// Data type of the VBO index buffer
typedef uint32_t vertexindex_t; ///< if you change this, change MY_GL_VERTEXINDEX_TYPE too
#define MY_GL_VERTEXINDEX_TYPE  GL_UNSIGNED_INT
#define BUFFER_OFFSET(i)    ((const void *)(uintptr_t)(i)) ///< VBO Index Access

#pragma pack(push, 1) // manual padding

/// Start of a .lbsp level file. It is followed by the directory: seven
/// bspbin_direntry_t in the order planes, textures, nodes, triangles, vertices,
/// spawn points and leafs.
struct bspbin_header_t
{
    uint32_t magic; ///< BSPBIN_MAGIC
    uint32_t version; ///< BSPBIN_VERSION, other versions can't be loaded
    uint8_t  lightmap; ///< > 0 lightmap included
};

/// Where is a part of the level in the file?
struct bspbin_direntry_t
{
    uint32_t offset; ///< from the start of the file, in bytes
    uint32_t length; ///< in bytes
};

/// Split plane of a node. It is always parallel to two axes, so the axis and the
/// distance are enough.
struct bspbin_plane_t
{
    //plane_t p;
    uint8_t type; ///< 0 = x, 1 = y, 2 = z
    float d; ///< see plane_t::m_d
};

/// Path of a texture, relative to the texture folder
struct bspbin_texture_t
{
    char name[64];
};

/// What is a triangle good for? The name of its texture starts with "detail_", "clip" or
/// "fence", everything else is solid. The level compiler doesn't put GEOMETRY_DETAIL into the tree, so the collision detection does not see the details.
enum geometry_t
{
    GEOMETRY_SOLID = 0, ///< a wall: you can see it, and it stops players and bullets
    GEOMETRY_DETAIL,    ///< you can see it, but everything goes through it, e.g. a cable
    GEOMETRY_CLIP,      ///< nobody can see it, but it stops players and bullets
    GEOMETRY_FENCE      ///< nobody can see it, it stops players, but no bullets: a fence or a railing made of details
};
inline geometry_t GetGeometry(const char* texture)
{
    return strncmp(texture, "detail_", 7) == 0 ? GEOMETRY_DETAIL :
           strncmp(texture, "clip", 4) == 0 ? GEOMETRY_CLIP :
           strncmp(texture, "fence", 5) == 0 ? GEOMETRY_FENCE : GEOMETRY_SOLID;
}
inline bool IsVisible(const geometry_t geometry) { return geometry == GEOMETRY_SOLID || geometry == GEOMETRY_DETAIL; }

/// Node of the KD tree. A node that is not a leaf splits the space into two parts.
struct bspbin_node_t
{
    uint32_t plane; ///< index of the split plane
    int32_t  children[2]; ///< front and back. >= 0: index of a node, < 0: leaf number -index-1.
                          ///< don't change this to uint32_t, the negative sign is essential!
    float    radius; ///< bounding sphere of everything below this node
    vec3_t   sphere_origin; ///< center of the bounding sphere
};

/// Triangle of the level geometry
struct bspbin_triangle_t
{
    uint32_t tex; ///< index of the texture
    uint32_t v[3]; ///< integer index to bspbin_vertex_t array
};

/// Vertex of the level geometry, also used for the vertex buffer
struct bspbin_vertex_t // if you change this, you need to change the VBO code (BSPLevel.cpp) too
{
    vec3_t v; ///< position
    vec3_t n; ///< normal
    float tu, tv; ///< texture coordinates
    vec3_t t; ///< tangent
    float w; ///< value to compute bitangent vector: Bitangent = w * (Normal x Tangent)
    float tlightu, tlightv; ///< lightmap coordinates
};

/// Place where a player or a zombie can enter the level
struct bspbin_spawn_t
{
    bspbin_spawn_t() : point(0,0,0), rot(0,0,0,1.0f) { }

    vec3_t point; ///< position
    quaternion_t rot; ///< view direction
};

#pragma pack(pop)

/// Leaf of the KD tree: the triangles in this part of the level.
/// bspbin_leaf_t is special, as we are not writing it directly to the file.
struct bspbin_leaf_t
{
    std::vector<uint32_t> triangles; ///< indices of the triangles. if you change this type, change the read/write functions too
};
// new in version 5: there is no fixed array of triangle indices
// triangle is a placeholder variable, and the triangles will
// be written after the trianglecount variable

