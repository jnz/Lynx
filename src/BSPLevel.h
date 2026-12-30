#pragma once

#include "LevelLights.h"
#include "BSPBIN.h"
#include "ResourceManager.h"
#include <string>
#include <vector>
#include "Frustum.h"

struct render_pass_t;
class matrix_t;

struct bsp_sphere_trace_t
{
    vec3_t  start; // start point
    vec3_t  dir; // end point = start + dir
    float   radius;
    float   f; // impact = start + f*dir
    plane_t p; // impact plane
    bool    sky; // is the impact plane the sky
};

// What is a wall made of? See materials.txt, everything is stone without it
enum surface_t { SURFACE_STONE = 0, SURFACE_METAL, SURFACE_WOOD };

struct bsp_texture_batch_t
{
    uint32_t start; // vertex index start
    uint32_t count; // vertex index count
    int texid;
    int texidnormal; // normal map
    int texidorm;    // ambient occlusion, roughness and metalness, 0 = no PBR material
    float texscale;  // see CShader::SetMaterial
    float emissive;
    bool shadow;     // is there a shadow behind these triangles
    int texidsky;    // panorama, 0 = this is not the sky
};

// "ladders.txt" in the folder of a level (optional). Every line is a box:
//   ladder minx miny minz maxx maxy maxz dirx dirz
// dir: from the player to the ladder, one of 1 0, -1 0, 0 1, 0 -1. A ladder that
// can be used from both sides needs two lines.
struct ladder_t
{
    vec3_t min, max;
    vec3_t dir;

    // Distance from pos to the front of the ladder, < 0: pos is behind it
    float  GetDist(const vec3_t& pos) const;
};

class CBSPLevel
{
public:
    CBSPLevel(void);
    ~CBSPLevel(void);

    bool        Load(std::string file, CResourceManager* resman);
    void        Unload();

    static std::vector<std::string> FindLevels(); // all levels we have, e.g. "urban/urban.lbsp"
    // urban/urban.lbsp -> urban, testlvl/level1.lbsp -> testlvl/level1
    static std::string GetLevelName(const std::string& path);

    bool        IsLoaded() const { return (m_trianglecount > 0); }

    // Cut all triangles that are inside of a box. The box is centered at pos,
    // axis are the directions (normalized) and half is half of the size.
    // Only triangles facing in the direction of axis[2] are used.
    // out: 3 vertices for each triangle
    void        GetTrianglesInBox(const vec3_t& pos, const vec3_t axis[3], const float half[3],
                                  std::vector<vec3_t>* out) const;

    // Surface at a point on a wall with this normal
    surface_t   GetSurface(const vec3_t& pos, const vec3_t& normal) const;

    // The sky is a surface with "sky" in the name of its texture
    bool        IsSky(const uint32_t triangle) const { return m_skytex[m_triangle[triangle].tex]; }

    // Concrete, bricks, asphalt or a rusty wall: dirt fits on it, unlike on a window or a lamp
    bool        IsPlain(const uint32_t triangle) const { return m_plain[m_triangle[triangle].tex]; }

    bool        HasSky() const; // also without textures, e.g. on a dedicated server
    unsigned int GetSkyTexture() const; // panorama, 0 = there is no sky
    uint32_t    GetTriangleCount() const { return m_trianglecount; }
    void        GetTriangle(const uint32_t triangle, vec3_t v[3]) const;

    std::string GetFilename() const { return m_filename; }
    int         GetLeafCount() const { return 0; }

    bspbin_spawn_t GetRandomSpawnPoint() const;
    void           RemoveSpawnPoints(const std::vector<bool>& remove);
    int            GetSpawnPointCount() const { return m_spawnpointcount; }
    const bspbin_spawn_t& GetSpawnPoint(int i) const { return m_spawnpoint[i]; }

    void        TraceSphere(bsp_sphere_trace_t* trace) const;
    // Thin wall: where does something that hits the level at the point hit, in the
    // direction dir (normalized), get out again? false: it is thicker than maxdepth
    // hitnormal: of the wall at this point
    bool        FindExit(const vec3_t& hit, const vec3_t& hitnormal, const vec3_t& dir,
                         const float maxdepth, vec3_t* exit, vec3_t* normal) const;
    // Is there something from the level inside of the sphere?
    bool        IsSphereStuck(const vec3_t& position, const float radius) const;
    // Same as IsSphereStuck, but push is the shortest way out of the triangle
    // that is the deepest one inside of the sphere.
    bool        GetPenetration(const vec3_t& position, const float radius, vec3_t* push) const;

    // Ladder next to an object, or NULL. maxdist: between the object and the ladder
    const ladder_t* FindLadder(const vec3_t& pos, const float radius, const float maxdist) const;
    const std::vector<ladder_t>& GetLadders() const { return m_ladders; }

    void        RenderGL(const render_pass_t& pass, const matrix_t& modelview) const;
    bool        HasLightmap() const { return m_uselightmap; }
    void        RenderDepth(const render_pass_t& pass, const matrix_t& modelview) const; // for shadow maps, without lamps and sky
    const void* GetTriangleData() const { return m_triangle; } // different for every level
    const level_lights_t& GetLights() const { return m_lights; }
    void        RenderNormals() const; // debug: vertex normals, tangents and bitangents

protected:

    void        TraceSphere(bsp_sphere_trace_t* trace, const int node, const float tmin, const float tmax) const;
    void        GetPenetration(const vec3_t& position, const float radius, vec3_t* push,
                               float* depth, const int node) const;

    bool                m_uselightmap;
    int                 m_lightmap; // lightmap texture id

    // Data
    plane_t*            m_plane;
    bspbin_texture_t*   m_tex;
    std::vector<bool>   m_skytex; // for every texture
    std::vector<surface_t> m_surface; // for every texture
    std::vector<bool>   m_plain;  // for every texture
    int*                m_texid;
    bspbin_node_t*      m_node;
    bspbin_triangle_t*  m_triangle;
    bspbin_vertex_t*    m_vertex;
    bspbin_spawn_t*     m_spawnpoint;
    bspbin_leaf_t*      m_leaf;

    vertexindex_t*      m_indices;
    std::vector<bsp_texture_batch_t> m_texturebatch;
    level_lights_t m_lights;
    void           FindBrokenLamps(); // some of the lamps flicker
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
