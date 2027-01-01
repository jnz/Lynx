#pragma once

#include "LevelLights.h"
#include "BSPBIN.h"
#include "ResourceManager.h"
#include <string>
#include <vector>
#include "Frustum.h"

struct render_pass_t;
class matrix_t;
struct CFrustum;

/// Moves a sphere through the level, see CBSPLevel::TraceSphere.
/// start, dir and radius are the input, the rest is the result.
#define BODY_WIDTH  (1.4f) ///< radius of a body (1.2 m wide), see CBSPLevel::TraceBody

struct bsp_sphere_trace_t
{
    vec3_t  start; ///< start point
    vec3_t  dir; ///< end point = start + dir
    float   radius; ///< size of the sphere, 0.01 for a ray
    float   f; ///< impact = start + f*dir. Nothing was hit, if f >= 1
    plane_t p; ///< impact plane
    bool    sky; ///< is the impact plane the sky
};

/// What is a wall made of? See materials.txt, everything is stone without it
enum surface_t { SURFACE_STONE = 0, SURFACE_METAL, SURFACE_WOOD };

/// All triangles with the same texture, they are drawn with one call
struct bsp_texture_batch_t
{
    uint32_t start; ///< vertex index start
    uint32_t count; ///< vertex index count
    uint32_t firstchunk; ///< see bsp_chunk_t
    uint32_t chunkcount;
    int texid; ///< color
    int texidnormal; ///< normal map
    int texidorm;    ///< ambient occlusion, roughness and metalness, 0 = no PBR material
    float texscale;  ///< see CShader::SetMaterial
    float emissive; ///< brightness of a material that glows, 0 = it does not
    bool shadow;     ///< is there a shadow behind these triangles
    int texidsky;    ///< panorama, 0 = this is not the sky
};

/// Some neighboring triangles of a batch. What the camera can't see is not drawn
struct bsp_chunk_t
{
    uint32_t start; ///< first index in the index buffer
    uint32_t count; ///< number of indices
    vec3_t   center; ///< bounding sphere
    float    radius;
};

/// "ladders.txt" in the folder of a level (optional). Every line is a box:
///   ladder minx miny minz maxx maxy maxz dirx dirz
/// dir: from the player to the ladder, one of 1 0, -1 0, 0 1, 0 -1. A ladder that
/// can be used from both sides needs two lines.
struct ladder_t
{
    vec3_t min, max; ///< the box
    vec3_t dir; ///< from the player to the ladder, normalized

    /// Distance from pos to the front of the ladder, < 0: pos is behind it
    float  GetDist(const vec3_t& pos) const;
};

/// A level: geometry, textures, lights, ladders and spawn points.
///
/// The tool kdcompile converts an .obj file to the .lbsp file that is loaded here
/// (see CKDTree). The triangles are stored in a KD tree, so collision tests
/// (TraceSphere) only have to look at a few of them.
class CBSPLevel
{
public:
    CBSPLevel(void);
    ~CBSPLevel(void);

    /// Load a level, the old one is removed.
    /// @param file    path of the .lbsp file
    /// @param resman  loads the textures. NULL: only the geometry, e.g. for a server
    /// @return false if the file is missing or invalid
    bool        Load(std::string file, CResourceManager* resman);
    void        Unload(); ///< free everything

    static std::vector<std::string> FindLevels(); ///< all levels we have, e.g. "urban/urban.lbsp"
    /// urban/urban.lbsp -> urban, testlvl/level1.lbsp -> testlvl/level1
    static std::string GetLevelName(const std::string& path);

    /// Is there a level that can be used?
    bool        IsLoaded() const { return (m_trianglecount > 0); }

    /// Cut all triangles that are inside of a box. The box is centered at pos,
    /// axis are the directions (normalized) and half is half of the size.
    /// Only visible triangles facing in the direction of axis[2] are used.
    /// out: 3 vertices for each triangle
    void        GetTrianglesInBox(const vec3_t& pos, const vec3_t axis[3], const float half[3],
                                  std::vector<vec3_t>* out) const;

    /// Surface at a point on a wall with this normal
    surface_t   GetSurface(const vec3_t& pos, const vec3_t& normal) const;

    /// The sky is a surface with "sky" in the name of its texture
    bool        IsSky(const uint32_t triangle) const { return m_skytex[m_triangle[triangle].tex]; }

    /// Concrete, bricks, asphalt or a rusty wall: dirt fits on it, unlike on a window or a lamp
    bool        IsPlain(const uint32_t triangle) const { return m_plain[m_triangle[triangle].tex]; }

    /// Is it a wall, or only something to look at, or an invisible wall?
    geometry_t  GetGeometryType(const uint32_t triangle) const { return m_geometry[m_triangle[triangle].tex]; }

    bool        HasSky() const; ///< also without textures, e.g. on a dedicated server
    unsigned int GetSkyTexture() const; ///< panorama, 0 = there is no sky
    /// Number of triangles, see GetTriangle
    uint32_t    GetTriangleCount() const { return m_trianglecount; }
    /// The three corners of a triangle
    void        GetTriangle(const uint32_t triangle, vec3_t v[3]) const;

    /// Path of the loaded .lbsp file
    std::string GetFilename() const { return m_filename; }
    /// Not implemented, always 0
    int         GetLeafCount() const { return 0; }

    /// A random spawn point. There is a default one for a level without any
    bspbin_spawn_t GetRandomSpawnPoint() const;
    /// Remove spawn points that can't be used, e.g. because nobody finds the way out.
    /// remove[i] = true removes the spawn point i
    void           RemoveSpawnPoints(const std::vector<bool>& remove);
    /// Number of spawn points, see GetSpawnPoint
    int            GetSpawnPointCount() const { return m_spawnpointcount; }
    /// Spawn point i, 0..GetSpawnPointCount()-1
    const bspbin_spawn_t& GetSpawnPoint(int i) const { return m_spawnpoint[i]; }

    /// Move a sphere along a line until it hits the level. This is the base of the
    /// collision detection, of bullets and of every visibility test.
    ///
    /// The faces are one-sided: a trace that starts behind a wall leaves it without a
    /// hit. Very short ways are treated as blocked (f = 0).
    void        TraceSphere(bsp_sphere_trace_t* trace) const;
    /// Thin wall: where does something that hits the level at the point hit, in the
    /// direction dir (normalized), get out again? false: it is thicker than maxdepth
    /// hitnormal: of the wall at this point
    bool        FindExit(const vec3_t& hit, const vec3_t& hitnormal, const vec3_t& dir,
                         const float maxdepth, vec3_t* exit, vec3_t* normal) const;
    /// Is there something from the level inside of the sphere?
    bool        IsSphereStuck(const vec3_t& position, const float radius) const;
    /// Same as IsSphereStuck, but push is the shortest way out of the triangle
    /// that is the deepest one inside of the sphere.
    bool        GetPenetration(const vec3_t& position, const float radius, vec3_t* push) const;

    /// The same for the body of a player or a zombie. It is thinner than a sphere: two small
    /// spheres, one above the other. radius: half of the height, see CObj::GetRadius.
    /// Everything that is smaller than BODY_WIDTH is a normal sphere
    void        TraceBody(bsp_sphere_trace_t* trace) const;
    bool        IsBodyStuck(const vec3_t& position, const float radius) const;
    bool        GetBodyPenetration(const vec3_t& position, const float radius, vec3_t* push) const;

    /// Ladder next to an object, or NULL. maxdist: between the object and the ladder
    const ladder_t* FindLadder(const vec3_t& pos, const float radius, const float maxdist) const;
    /// All ladders of the level
    const std::vector<ladder_t>& GetLadders() const { return m_ladders; }

    /// Draw the level with all materials
    /// @param frustum  what the camera can see, the rest is skipped
    void        RenderGL(const render_pass_t& pass, const matrix_t& modelview, const CFrustum& frustum) const;
    /// Does this level have precalculated light?
    bool        HasLightmap() const { return m_uselightmap; }
    void        RenderDepth(const render_pass_t& pass, const matrix_t& modelview, const CFrustum* frustum = NULL) const; ///< for shadow maps, without lamps and sky. No frustum: everything
    uint32_t    GetChunkCount() const { return (uint32_t)m_chunks.size(); } ///< see bsp_chunk_t
    const void* GetTriangleData() const { return m_triangle; } ///< different for every level
    /// Lamps of the level
    const level_lights_t& GetLights() const { return m_lights; }
    void        RenderNormals() const; ///< debug: vertex normals, tangents and bitangents

protected:

    /// Recursive part of TraceSphere. tmin..tmax is the part of the way (0..1) that is
    /// inside of this node. Leafs have a negative index
    void        TraceSphere(bsp_sphere_trace_t* trace, const int node, const float tmin, const float tmax) const;
    /// Recursive part of GetPenetration. depth: the largest one so far
    void        GetPenetration(const vec3_t& position, const float radius, vec3_t* push,
                               float* depth, const int node) const;

    bool                m_uselightmap;
    int                 m_lightmap; ///< lightmap texture id

    // Data
    plane_t*            m_plane;
    bspbin_texture_t*   m_tex;
    std::vector<bool>   m_skytex; ///< for every texture
    std::vector<surface_t> m_surface; ///< for every texture
    std::vector<bool>   m_plain;  ///< for every texture
    std::vector<geometry_t> m_geometry; ///< for every texture

    /// Bounding box of TRIANGLES_PER_BLOCK triangles, the next ones in the list. They are
    /// neighbours most of the time, so GetTrianglesInBox can skip nearly everything
    struct block_t
    {
        vec3_t min, max;
    };
    enum { TRIANGLES_PER_BLOCK = 32 };
    std::vector<block_t> m_blocks;
    int*                m_texid; ///< OpenGL textures, for every texture
    bspbin_node_t*      m_node;
    bspbin_triangle_t*  m_triangle;
    bspbin_vertex_t*    m_vertex;
    bspbin_spawn_t*     m_spawnpoint;
    bspbin_leaf_t*      m_leaf;

    vertexindex_t*      m_indices; ///< for the index buffer, sorted by texture
    std::vector<bsp_texture_batch_t> m_texturebatch;
    std::vector<bsp_chunk_t> m_chunks;
    void           AddChunks(bsp_texture_batch_t* batch); ///< sorts the triangles of the batch by their position
    level_lights_t m_lights;
    void           FindBrokenLamps(); ///< some of the lamps flicker
    std::vector<ladder_t> m_ladders;

    void        LoadLadders(const std::string& path);

    uint32_t m_planecount;
    uint32_t m_texcount;
    uint32_t m_nodecount;
    uint32_t m_leafcount;
    uint32_t m_trianglecount;
    uint32_t m_vertexcount;
    uint32_t m_spawnpointcount;

    std::string m_filename;

    unsigned int m_vao;
    unsigned int m_vbo;
    unsigned int m_vboindex;

private:
    // Rule of three
    CBSPLevel(const CBSPLevel&);
    CBSPLevel& operator=(const CBSPLevel&);
};
