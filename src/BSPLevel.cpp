#include <algorithm>
#include <map>
#include <sstream>
#include "lynx.h"
#include <stdio.h>
#include "BSPLevel.h"
#include <GL/glew.h>
#include <memory>
#include <stddef.h>
#include "Shader.h"
#include "Draw.h"
#include "Frustum.h"
#include "Files.h"

#define BSP_EPSILON         (0.1f)

CBSPLevel::CBSPLevel(void)
{
    m_uselightmap = false;
    m_lightmap = 0;
    m_plane = NULL;
    m_tex = NULL;
    m_texid = NULL;
    m_node = NULL;
    m_leaf = NULL;
    m_triangle = NULL;
    m_vertex = NULL;
    m_indices = NULL;
    m_spawnpoint = NULL;

    m_planecount = 0;
    m_texcount = 0;
    m_nodecount = 0;
    m_leafcount = 0;
    m_trianglecount = 0;
    m_vertexcount = 0;
    m_spawnpointcount = 0;

    m_vao = 0;
    m_vbo = 0;
    m_vboindex = 0;
}

CBSPLevel::~CBSPLevel(void)
{
    Unload();
}

struct material_t
{
    std::string name; // folder in baselynx/material
    float scale;
    float emissive;
};

// "materials.txt" in the folder of the level replaces textures with PBR materials.
// Every line: texture name in the level, material, scale, brightness of lamps (optional)
static std::map<std::string, material_t> LoadMaterials(const std::string& path)
{
    std::map<std::string, material_t> materials;
    if(!CLynx::cfg.GetVarAsInt("pbr", 1))
        return materials;

    std::istringstream file(CLynx::ReadCompleteFile(path));
    std::string line;
    while(std::getline(file, line))
    {
        std::istringstream in(line);
        std::string texture;
        material_t material;
        if(in >> texture >> material.name >> material.scale && texture[0] != '#' && material.scale > 0.0f)
        {
            if(!(in >> material.emissive))
                material.emissive = 0.0f;
            materials[texture] = material;
        }
    }
    return materials;
}

static surface_t FindSurface(const std::string& material)
{
    for(const char* metal : { "metal", "Rust", "_vent", "_grate" })
        if(material.find(metal) != std::string::npos)
            return SURFACE_METAL;
    for(const char* wood : { "planks", "_crate" })
        if(material.find(wood) != std::string::npos)
            return SURFACE_WOOD;
    return SURFACE_STONE;
}

level_lights_t level_lights_t::Load(const std::string& path)
{
    level_lights_t result;
    std::istringstream file(CLynx::ReadCompleteFile(path));
    std::string line, key;
    result.active = CFiles::Exists(path) && CLynx::cfg.GetVarAsInt("dynamiclights", 1);
    while(result.active && std::getline(file, line))
    {
        std::istringstream in(line);
        dynlight_t light;
        if(!(in >> key))
            continue;
        if(key == "light" && in >> light.pos.x >> light.pos.y >> light.pos.z >> light.radius
                                >> light.color.x >> light.color.y >> light.color.z && light.radius > 0.1f)
            result.lights.push_back(light);
        else if(key == "ambient")
            in >> result.ambient;
        else if(key == "fog")
            in >> result.fogdensity >> result.fogcolor.x >> result.fogcolor.y >> result.fogcolor.z;
        else if(key == "groundfog")
            in >> result.groundfogheight >> result.groundfogdensity;
        else if(key == "glass" && in >> key)
            result.glass.push_back(key);
    }
    return result;
}

float ladder_t::GetDist(const vec3_t& pos) const
{
    const vec3_t center = (min + max)*0.5f, half = (max - min)*0.5f;
    return (center - pos)*dir - fabsf(half.x*dir.x + half.z*dir.z);
}

const ladder_t* CBSPLevel::FindLadder(const vec3_t& pos, const float radius, const float maxdist) const
{
    for(const ladder_t& ladder : m_ladders)
    {
        // The feet are allowed to be above the ladder, so we can get over the edge
        if(pos.y - radius > ladder.max.y + 0.3f || pos.y + radius < ladder.min.y)
            continue;
        const float dist = ladder.GetDist(pos);
        const vec3_t size = ladder.max - ladder.min;
        if(dist > radius + maxdist || dist < -0.5f*fabsf(size.x*ladder.dir.x + size.z*ladder.dir.z))
            continue;
        const vec3_t diff = pos - (ladder.min + ladder.max)*0.5f;
        if(fabsf(ladder.dir.x != 0.0f ? diff.z : diff.x) <= 0.5f*(ladder.dir.x != 0.0f ? size.z : size.x) + 0.3f)
            return &ladder;
    }
    return NULL;
}

void CBSPLevel::LoadLadders(const std::string& path)
{
    std::istringstream file(CLynx::ReadCompleteFile(path));
    std::string line, key;
    while(std::getline(file, line))
    {
        std::istringstream in(line);
        ladder_t ladder;
        if(in >> key >> ladder.min.x >> ladder.min.y >> ladder.min.z
                     >> ladder.max.x >> ladder.max.y >> ladder.max.z
                     >> ladder.dir.x >> ladder.dir.z && key == "ladder" &&
           fabsf(ladder.dir.x) + fabsf(ladder.dir.z) == 1.0f)
            m_ladders.push_back(ladder);
    }
}

bool CBSPLevel::Load(std::string file, CResourceManager* resman)
{
    static const vec3_t axis[3] = {vec3_t::xAxis,
                                   vec3_t::yAxis,
                                   vec3_t::zAxis};
    uint32_t i, j, k;
    CFile f(file);
    if(!f.IsOpen())
        return false;

    fprintf(stderr, "Loading level: %s\n", file.c_str());

    Unload();
    // This code has three sections:
    // Reading the header
    // Reading the file allocation table
    // Reading the actual data

    // Reading header
    bspbin_header_t header;

    if(f.Read(&header, sizeof(header), 1) != 1 || header.magic != BSPBIN_MAGIC)
    {
        fprintf(stderr, "BSP: Not a valid Lynx BSP file\n");
        return false;
    }
    if(header.version != BSPBIN_VERSION)
    {
        fprintf(stderr, "BSP: Wrong Lynx BSP file format version. Expecting: %i, got: %i\n", BSPBIN_VERSION, header.version);
        return false;
    }
    if(header.lightmap)
    {
        m_uselightmap = true;

        if(resman)
        {
            std::string lightmappath = CLynx::GetDirectory(file) + "lightmap.jpg";
            m_lightmap = resman->GetTexture(lightmappath);
            if(m_lightmap == 0)
            {
                fprintf(stderr, "No lightmap for level found: %s\n", lightmappath.c_str());
                return false;
            }
        }
    }
    else
    {
        m_uselightmap = false;
        fprintf(stderr, "Information: No lightmap in lbsp file\n");
    }

    // Reading file allocation table
    bspbin_direntry_t dirplane;
    bspbin_direntry_t dirtextures;
    bspbin_direntry_t dirnodes;
    bspbin_direntry_t dirtriangles;
    bspbin_direntry_t dirvertices;
    bspbin_direntry_t dirspawnpoints;
    bspbin_direntry_t dirleafs;

    if(f.Read(&dirplane, sizeof(dirplane), 1) != 1 ||
       f.Read(&dirtextures, sizeof(dirtextures), 1) != 1 ||
       f.Read(&dirnodes, sizeof(dirnodes), 1) != 1 ||
       f.Read(&dirtriangles, sizeof(dirtriangles), 1) != 1 ||
       f.Read(&dirvertices, sizeof(dirvertices), 1) != 1 ||
       f.Read(&dirspawnpoints, sizeof(dirspawnpoints), 1) != 1 ||
       f.Read(&dirleafs, sizeof(dirleafs), 1) != 1)
    {
        fprintf(stderr, "BSP: Error reading header\n");
        return false;
    }

    // The file size is the upper limit for every element count
    const uint32_t filesize = (uint32_t)f.GetSize();
    if(dirplane.length > filesize ||
       dirtextures.length > filesize ||
       dirnodes.length > filesize ||
       dirtriangles.length > filesize ||
       dirvertices.length > filesize ||
       dirspawnpoints.length > filesize ||
       dirleafs.length > filesize)
    {
        fprintf(stderr, "BSP: Corrupt header\n");
        return false;
    }

    m_planecount = dirplane.length / sizeof(bspbin_plane_t);
    m_texcount = dirtextures.length / sizeof(bspbin_texture_t);
    m_nodecount = dirnodes.length / sizeof(bspbin_node_t);
    m_trianglecount = dirtriangles.length / sizeof(bspbin_triangle_t);
    m_vertexcount = dirvertices.length / sizeof(bspbin_vertex_t);
    m_spawnpointcount = dirspawnpoints.length / sizeof(bspbin_spawn_t);
    m_leafcount = dirleafs.length; // special case for the leafs

    m_plane = new plane_t[ m_planecount ];
    m_tex = new bspbin_texture_t[ m_texcount ];
    m_texid = new int[ m_texcount ];
    m_node = new bspbin_node_t[ m_nodecount ];
    m_triangle = new bspbin_triangle_t[ m_trianglecount ];
    m_vertex = new bspbin_vertex_t[ m_vertexcount ];
    m_spawnpoint = new bspbin_spawn_t[ m_spawnpointcount ];
    m_leaf = new bspbin_leaf_t[ m_leafcount ];

    // Reading data

    bspbin_plane_t kdplane;
    f.Seek(dirplane.offset);
    for(i=0; i<m_planecount; i++) // reconstruct the planes
    {
        if(f.Read(&kdplane, sizeof(kdplane), 1) != 1 || kdplane.type > 2)
        {
            Unload();
            fprintf(stderr, "BSP: Unknown plane type\n");
            return false;
        }
        m_plane[i].m_d = kdplane.d;
        m_plane[i].m_n = axis[kdplane.type]; // lookup table
    }

    bool complete = true;
    f.Seek(dirtextures.offset);
    complete &= f.Read(m_tex, sizeof(bspbin_texture_t), m_texcount) == m_texcount;

    f.Seek(dirnodes.offset);
    complete &= f.Read(m_node, sizeof(bspbin_node_t), m_nodecount) == m_nodecount;

    f.Seek(dirtriangles.offset);
    complete &= f.Read(m_triangle, sizeof(bspbin_triangle_t), m_trianglecount) == m_trianglecount;

    f.Seek(dirvertices.offset);
    complete &= f.Read(m_vertex, sizeof(bspbin_vertex_t), m_vertexcount) == m_vertexcount;

    f.Seek(dirspawnpoints.offset);
    complete &= f.Read(m_spawnpoint, sizeof(bspbin_spawn_t), m_spawnpointcount) == m_spawnpointcount;

    // Reading the triangle indices of the leafs
    f.Seek(dirleafs.offset);

    uint32_t trianglecount, triangleindex;
    for(i = 0; i < m_leafcount && complete; i++)
    {
        complete = f.Read(&trianglecount, sizeof(trianglecount), 1) == 1 &&
                   trianglecount <= m_trianglecount;
        if(!complete)
            break;
        m_leaf[i].triangles.reserve(trianglecount);
        for(j=0; j<trianglecount; j++)
        {
            if(f.Read(&triangleindex, sizeof(triangleindex), 1) != 1 ||
               triangleindex >= m_trianglecount)
            {
                complete = false;
                break;
            }
            m_leaf[i].triangles.push_back(triangleindex);
        }
    }

    // integrity check, the last 4 bytes in a lbsp version >=5 file
    // is the magic pattern.
    uint32_t endmark;
    if(!complete ||
       f.Read(&endmark, sizeof(endmark), 1) != 1 ||
       endmark != BSPBIN_MAGIC)
    {
        Unload();
        fprintf(stderr, "BSP: Error reading lumps from BSP file\n");
        return false;
    }

    // Check if tree file indices are within a valid range
    for(i=0;i<m_nodecount;i++)
    {
        for(k=0;k<2;k++)
        {
            if(m_node[i].children[k] < 0) // leaf index
            {
                if(-m_node[i].children[k]-1 >= (int)m_leafcount)
                {
                    fprintf(stderr, "BSP: Invalid leaf pointer\n");
                    Unload();
                    return false;
                }
            }
            else
            {
                if(m_node[i].children[k] >= (int)m_nodecount)
                {
                    fprintf(stderr, "BSP: Invalid node pointer\n");
                    Unload();
                    return false;
                }
            }
        }
    }

    for(i=0;i<m_nodecount;i++)
        complete &= m_node[i].plane < m_planecount;
    for(i=0;i<m_trianglecount;i++)
    {
        complete &= m_triangle[i].tex < m_texcount;
        for(k=0;k<3;k++)
            complete &= m_triangle[i].v[k] < m_vertexcount;
    }
    for(i=0;i<m_texcount;i++)
        complete &= memchr(m_tex[i].name, 0, sizeof(m_tex[i].name)) != NULL;
    m_skytex.assign(m_texcount, false);
    for(i=0;complete && i<m_texcount;i++)
        m_skytex[i] = strstr(m_tex[i].name, "sky") != NULL;
    m_geometry.assign(m_texcount, GEOMETRY_SOLID);
    for(i=0;complete && i<m_texcount;i++)
        m_geometry[i] = GetGeometry(m_tex[i].name);
    if(!complete || m_nodecount < 1)
    {
        fprintf(stderr, "BSP: Invalid index in BSP file\n");
        Unload();
        return false;
    }

    m_blocks.clear();
    for(i=0;i<m_trianglecount;i++)
        for(k=0;k<3;k++)
        {
            const vec3_t& v = m_vertex[m_triangle[i].v[k]].v;
            if(i % TRIANGLES_PER_BLOCK == 0 && k == 0)
                m_blocks.push_back({ v, v });
            for(j=0;j<3;j++)
            {
                m_blocks.back().min[j] = std::min(m_blocks.back().min[j], v[j]);
                m_blocks.back().max[j] = std::max(m_blocks.back().max[j], v[j]);
            }
        }

    m_filename = file;
    LoadLadders(CLynx::GetDirectory(file) + "ladders.txt");
    const std::map<std::string, material_t> materials = LoadMaterials(CLynx::GetDirectory(file) + "materials.txt");
    m_surface.assign(m_texcount, SURFACE_STONE);
    m_plain.assign(m_texcount, false);
    for(i=0;i<m_texcount;i++)
        if(materials.count(m_tex[i].name))
        {
            const std::string& material = materials.at(m_tex[i].name).name;
            m_surface[i] = FindSurface(material);
            m_plain[i] = (m_surface[i] == SURFACE_STONE || material.find("Rust") != std::string::npos) &&
                         m_geometry[i] == GEOMETRY_SOLID && !m_skytex[i] && material.find("_window") == std::string::npos &&
                         material.find("_lamp") == std::string::npos && material.find("_sky") == std::string::npos;
        }

    // Rendering stuff, if we are running as a server,
    // we can return now.
    if(!resman)
        return true;

    // Setup indices
    const uint32_t indexcount = m_trianglecount*3;
    m_indices = new vertexindex_t[ indexcount ];

    // we use this normal map, if no texture_bump.jpg is available
    int texnormal_fallback = resman->GetTexture(CLynx::GetBaseDirTexture() + "normal.jpg");
    if(texnormal_fallback == 0)
    {
        Unload();
        fprintf(stderr, "Failed to load standard normal map\n");
        return false;
    }

    m_lights = level_lights_t::Load(CLynx::GetDirectory(file) + "lights.txt");

    uint32_t vertexindex = 0;
    for(i=0;i<m_texcount;i++)
    {
        if(!IsVisible(m_geometry[i])) // only for the collision detection
            continue;

        // loading all textures
        const std::string texpath = CLynx::GetDirectory(file) + m_tex[i].name;

        const std::string texpathnoext = CLynx::StripFileExtension(m_tex[i].name);
        const std::string texpathext = CLynx::GetFileExtension(m_tex[i].name);
        const std::string texpathnormal = CLynx::GetDirectory(file) + texpathnoext + "_bump" + texpathext;

        // we group all triangles with the same
        // texture in a complete batch of vertex indices
        bsp_texture_batch_t thisbatch;

        thisbatch.start = vertexindex;

        const auto material = materials.find(m_tex[i].name);
        // a level with PBR materials doesn't need the original texture
        m_texid[i] = resman->GetTexture(texpath, material != materials.end());
        thisbatch.texid = m_texid[i];
        thisbatch.texidnormal = resman->GetTexture(texpathnormal, true); // we only try to load the bump map
        if(thisbatch.texidnormal == 0)
            thisbatch.texidnormal = resman->GetGeneratedNormalMap(texpath, 1.0f, true);
        if(thisbatch.texidnormal == 0) // no texture found, use fall back texture
            thisbatch.texidnormal = texnormal_fallback;
        thisbatch.texidorm = 0;
        thisbatch.texscale = 1.0f;
        thisbatch.emissive = 0.0f;
        thisbatch.texidsky = 0;
        const bool glass = std::find(m_lights.glass.begin(), m_lights.glass.end(), m_tex[i].name) != m_lights.glass.end();
        thisbatch.shadow = !glass;

        if(material != materials.end())
        {
            const std::string path = CLynx::GetBaseDirMaterial() + material->second.name + "/";
            const int color = resman->GetTexture(path + "color.jpg");
            const int normal = resman->GetTexture(path + "normal.jpg");
            const int orm = resman->GetTexture(path + "orm.jpg");
            if(color && normal && orm)
            {
                thisbatch.texid = color;
                thisbatch.texidnormal = CLynx::cfg.GetVarAsInt("normalmaps", 1) ? normal : resman->GetFlatNormalMap();
                thisbatch.texidorm = orm;
                thisbatch.texscale = material->second.scale;
                thisbatch.emissive = material->second.emissive;
                thisbatch.shadow = !glass && thisbatch.emissive == 0.0f && !m_skytex[i];
                if(m_skytex[i])
                    thisbatch.texidsky = resman->GetTexture(path + "sky.jpg", true);
            }
        }

        for(j=0;j<m_trianglecount;j++)
        {
            if(m_triangle[j].tex == i) // this triangle is using the current texture
            {
                m_indices[vertexindex++] = m_triangle[j].v[0];
                m_indices[vertexindex++] = m_triangle[j].v[1];
                m_indices[vertexindex++] = m_triangle[j].v[2];
            }
        }
        thisbatch.count = vertexindex - thisbatch.start;
        AddChunks(&thisbatch);
        m_texturebatch.push_back(thisbatch);
    }
    assert(vertexindex <= indexcount);
    FindBrokenLamps();

    while(glGetError() != GL_NO_ERROR) {} // we only want to know about our own errors

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glGenBuffers(1, &m_vboindex);

    // The vertex array object remembers the index buffer and the layout
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(bspbin_vertex_t) * m_vertexcount, m_vertex, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_vboindex);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(vertexindex_t) * vertexindex, m_indices, GL_STATIC_DRAW);

    const int stride = sizeof(bspbin_vertex_t);
    glEnableVertexAttribArray(SHADER_ATTRIB_POSITION);
    glVertexAttribPointer(SHADER_ATTRIB_POSITION, 3, GL_FLOAT, GL_FALSE, stride,
                          BUFFER_OFFSET(offsetof(bspbin_vertex_t, v)));
    glEnableVertexAttribArray(SHADER_ATTRIB_NORMAL);
    glVertexAttribPointer(SHADER_ATTRIB_NORMAL, 3, GL_FLOAT, GL_FALSE, stride,
                          BUFFER_OFFSET(offsetof(bspbin_vertex_t, n)));
    glEnableVertexAttribArray(SHADER_ATTRIB_TEXCOORD);
    glVertexAttribPointer(SHADER_ATTRIB_TEXCOORD, 2, GL_FLOAT, GL_FALSE, stride,
                          BUFFER_OFFSET(offsetof(bspbin_vertex_t, tu)));
    glEnableVertexAttribArray(SHADER_ATTRIB_TANGENT); // tangent and w
    glVertexAttribPointer(SHADER_ATTRIB_TANGENT, 4, GL_FLOAT, GL_FALSE, stride,
                          BUFFER_OFFSET(offsetof(bspbin_vertex_t, t)));
    glEnableVertexAttribArray(SHADER_ATTRIB_LIGHTMAP);
    glVertexAttribPointer(SHADER_ATTRIB_LIGHTMAP, 2, GL_FLOAT, GL_FALSE, stride,
                          BUFFER_OFFSET(offsetof(bspbin_vertex_t, tlightu)));

    glBindVertexArray(0); // before the index buffer, otherwise the VAO would lose it
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

    const int errcode = glGetError();
    if(errcode != GL_NO_ERROR)
    {
        Unload();
        fprintf(stderr, "BSP: Failed to upload the level: %i\n", errcode);
        return false;
    }

    return true;
}

void CBSPLevel::AddChunks(bsp_texture_batch_t* batch)
{
    const uint32_t CHUNK_TRIANGLES = 192;
    const float CELL = 24.0f; // size of a chunk, if there are enough triangles

    struct triangle_t { vertexindex_t v[3]; uint32_t key; };
    std::vector<triangle_t> triangles;
    for(uint32_t i=batch->start;i<batch->start+batch->count;i+=3)
    {
        triangle_t t = { { m_indices[i], m_indices[i+1], m_indices[i+2] }, 0 };
        const vec3_t center = (m_vertex[t.v[0]].v + m_vertex[t.v[1]].v + m_vertex[t.v[2]].v)*(1.0f/3.0f);
        // Neighbors get similar numbers (Z-order curve)
        const int x = std::max(0, std::min((int)floorf(center.x/CELL) + 512, 1023));
        const int z = std::max(0, std::min((int)floorf(center.z/CELL) + 512, 1023));
        for(int bit=0;bit<10;bit++)
            t.key |= (uint32_t)((x >> bit) & 1) << (2*bit) | (uint32_t)((z >> bit) & 1) << (2*bit + 1);
        triangles.push_back(t);
    }
    std::stable_sort(triangles.begin(), triangles.end(), [](const triangle_t& a, const triangle_t& b) { return a.key < b.key; });

    batch->firstchunk = (uint32_t)m_chunks.size();
    for(size_t first=0,last;first<triangles.size();first=last)
    {
        vec3_t min = m_vertex[triangles[first].v[0]].v, max = min;
        for(last=first;last<triangles.size() && last-first<CHUNK_TRIANGLES && triangles[last].key == triangles[first].key;last++)
            for(int k=0;k<3;k++)
            {
                const vec3_t& v = m_vertex[triangles[last].v[k]].v;
                m_indices[batch->start + 3*last + k] = triangles[last].v[k];
                for(int j=0;j<3;j++)
                {
                    min[j] = std::min(min[j], v[j]);
                    max[j] = std::max(max[j], v[j]);
                }
            }
        m_chunks.push_back({ batch->start + 3*(uint32_t)first, 3*(uint32_t)(last - first), (min + max)*0.5f, (max - min).Abs()*0.5f });
    }
    batch->chunkcount = (uint32_t)m_chunks.size() - batch->firstchunk;
}

// Draws the visible part of some chunks. Neighbors are drawn with one call
static void DrawChunks(const bsp_chunk_t* chunk, const uint32_t count, const CFrustum* frustum, level_stats_t* stats)
{
    uint32_t start = 0, size = 0;
    for(uint32_t i=0;i<=count;i++)
    {
        if(i < count && frustum && !frustum->TestSphere(chunk[i].center, chunk[i].radius))
            continue;
        if(i < count && stats)
        {
            stats->chunks++;
            stats->triangles += chunk[i].count/3;
        }
        if(i < count && size > 0 && chunk[i].start == start + size)
        {
            size += chunk[i].count;
            continue;
        }
        if(size > 0)
        {
            glDrawElements(GL_TRIANGLES, size, MY_GL_VERTEXINDEX_TYPE, BUFFER_OFFSET(start * sizeof(vertexindex_t)));
            if(stats)
                stats->calls++;
        }
        if(i < count)
        {
            start = chunk[i].start;
            size = chunk[i].count;
        }
    }
}

void CBSPLevel::FindBrokenLamps()
{
    for(dynlight_t& light : m_lights.lights)
    {
        // Always the same lamps, about every third one
        const float random = fabsf(sinf(light.pos.x*12.9898f + light.pos.y*37.719f + light.pos.z*78.233f))*437.585f;
        const float number = random - floorf(random);
        if(number > 0.35f)
            continue;
        // Without a lamp that we can see, nobody knows why it flickers
        for(const bsp_texture_batch_t& batch : m_texturebatch)
            for(uint32_t i=batch.start;i<batch.start+batch.count && batch.emissive > 0.0f && light.flicker == 0.0f;i++)
                if((m_vertex[m_indices[i]].v - light.pos).Abs() < LAMP_SIZE)
                    light.flicker = std::max(number/0.35f, 0.01f);
    }
}

void CBSPLevel::Unload()
{
    m_uselightmap = false;
    m_lightmap = 0;
    m_lights = level_lights_t();
    m_ladders.clear();

    SAFE_RELEASE_ARRAY(m_plane);
    SAFE_RELEASE_ARRAY(m_tex);
    SAFE_RELEASE_ARRAY(m_texid);
    SAFE_RELEASE_ARRAY(m_node);
    SAFE_RELEASE_ARRAY(m_leaf);
    SAFE_RELEASE_ARRAY(m_triangle);
    SAFE_RELEASE_ARRAY(m_vertex);
    SAFE_RELEASE_ARRAY(m_indices);
    SAFE_RELEASE_ARRAY(m_spawnpoint);

    m_texturebatch.clear();
    m_chunks.clear();

    m_filename = "";

    m_planecount = 0;
    m_texcount = 0;
    m_nodecount = 0;
    m_leafcount = 0;
    m_trianglecount = 0;
    m_vertexcount = 0;
    m_spawnpointcount = 0;

    if(m_vao > 0)
        glDeleteVertexArrays(1, &m_vao);
    if(m_vbo > 0)
        glDeleteBuffers(1, &m_vbo);
    if(m_vboindex > 0)
        glDeleteBuffers(1, &m_vboindex);

    m_vao = 0;
    m_vbo = 0;
    m_vboindex = 0;
}

static const bspbin_spawn_t s_spawn_default;
void CBSPLevel::RemoveSpawnPoints(const std::vector<bool>& remove)
{
    uint32_t count = 0;
    for(uint32_t i=0;i<m_spawnpointcount && i<remove.size();i++)
        if(!remove[i])
            m_spawnpoint[count++] = m_spawnpoint[i];
    m_spawnpointcount = count;
}

bspbin_spawn_t CBSPLevel::GetRandomSpawnPoint() const
{
    if(m_spawnpointcount < 1)
        return s_spawn_default;
    return m_spawnpoint[rand()%m_spawnpointcount];
}

surface_t CBSPLevel::GetSurface(const vec3_t& pos, const vec3_t& normal) const
{
    for(uint32_t i=0;i<m_trianglecount;i++)
    {
        if(GetGeometryType(i) == GEOMETRY_DETAIL)
            continue;
        const vec3_t a = m_vertex[m_triangle[i].v[0]].v - pos;
        const vec3_t b = m_vertex[m_triangle[i].v[1]].v - pos;
        const vec3_t c = m_vertex[m_triangle[i].v[2]].v - pos;
        const vec3_t n = ((b-a) ^ (c-a)).Normalized();
        if(n*normal < 0.7f || fabsf(a*n) > 0.15f)
            continue;
        if((a ^ b)*n >= 0.0f && (b ^ c)*n >= 0.0f && (c ^ a)*n >= 0.0f)
            return m_surface[m_triangle[i].tex];
    }
    return SURFACE_STONE;
}

void CBSPLevel::GetTrianglesInBox(const vec3_t& pos, const vec3_t axis[3], const float half[3],
                                  std::vector<vec3_t>* out) const
{
    out->clear();
    vec3_t size; // of a box around it, parallel to x, y and z
    for(int k=0;k<3;k++)
        for(int a=0;a<3;a++)
            size[k] += fabsf(axis[a][k])*half[a];
    for(uint32_t i=0;i<m_trianglecount;i++)
    {
        if(i % TRIANGLES_PER_BLOCK == 0)
        {
            const block_t& block = m_blocks[i/TRIANGLES_PER_BLOCK];
            bool outside = false;
            for(int k=0;k<3;k++)
                outside |= block.min[k] > pos[k] + size[k] || block.max[k] < pos[k] - size[k];
            if(outside)
            {
                i += TRIANGLES_PER_BLOCK - 1;
                continue;
            }
        }
        if(IsSky(i) || !IsVisible(GetGeometryType(i))) // no bullet holes in the sky
            continue;
        const vec3_t tri[3] = { m_vertex[m_triangle[i].v[0]].v - pos,
                                m_vertex[m_triangle[i].v[1]].v - pos,
                                m_vertex[m_triangle[i].v[2]].v - pos };

        // Quick test: is the triangle completely outside?
        bool outside = false;
        for(int a=0;a<3 && !outside;a++)
        {
            const float d[3] = { tri[0]*axis[a], tri[1]*axis[a], tri[2]*axis[a] };
            outside = (d[0] > half[a] && d[1] > half[a] && d[2] > half[a]) ||
                      (d[0] < -half[a] && d[1] < -half[a] && d[2] < -half[a]);
        }
        if(outside)
            continue;
        const vec3_t normal = ((tri[1]-tri[0]) ^ (tri[2]-tri[0])).Normalized();
        if(normal*axis[2] < 0.25f)
            continue;

        // Cut the polygon at the 6 sides of the box
        std::vector<vec3_t> poly(tri, tri+3);
        for(int side=0;side<6 && !poly.empty();side++)
        {
            const vec3_t n = (side & 1) ? -axis[side/2] : axis[side/2];
            const float dist = half[side/2];
            std::vector<vec3_t> cut;
            for(size_t j=0;j<poly.size();j++)
            {
                const vec3_t& p = poly[j];
                const vec3_t& q = poly[(j+1) % poly.size()];
                const float dp = p*n - dist;
                const float dq = q*n - dist;
                if(dp <= 0.0f)
                    cut.push_back(p);
                if((dp < 0.0f && dq > 0.0f) || (dp > 0.0f && dq < 0.0f))
                    cut.push_back(p + (q-p)*(dp/(dp-dq)));
            }
            poly.swap(cut);
        }
        for(size_t j=2;j<poly.size();j++)
        {
            out->push_back(pos + poly[0]);
            out->push_back(pos + poly[j-1]);
            out->push_back(pos + poly[j]);
        }
    }
}

std::string CBSPLevel::GetLevelName(const std::string& path)
{
    const std::string name = path.substr(0, path.rfind('.'));
    const size_t slash = name.find('/');
    return slash != std::string::npos && name.substr(0, slash) == name.substr(slash + 1) ? name.substr(0, slash) : name;
}

std::vector<std::string> CBSPLevel::FindLevels()
{
    std::vector<std::string> levels;
    for(const std::string& file : CFiles::Find(CLynx::GetBaseDirLevel(), ".lbsp"))
        if(std::count(file.begin(), file.end(), '/') == 1) // <folder>/<level>.lbsp
            levels.push_back(file);
    return levels;
}

bool CBSPLevel::HasSky() const
{
    return std::find(m_skytex.begin(), m_skytex.end(), true) != m_skytex.end();
}

unsigned int CBSPLevel::GetSkyTexture() const
{
    for(const bsp_texture_batch_t& batch : m_texturebatch)
        if(batch.texidsky)
            return batch.texidsky;
    return 0;
}

void CBSPLevel::GetTriangle(const uint32_t triangle, vec3_t v[3]) const
{
    for(int i=0;i<3;i++)
        v[i] = m_vertex[m_triangle[triangle].v[i]].v;
}

void CBSPLevel::RenderGL(const render_pass_t& pass, const matrix_t& modelview, const CFrustum& frustum) const
{
    if(!IsLoaded())
        return;

    pass.shader->Bind();
    pass.shader->SetModelView(modelview);

    glBindVertexArray(m_vao);

    if(m_uselightmap)
    {
        glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_LIGHTMAP);
        glBindTexture(GL_TEXTURE_2D, m_lightmap);
    }

    const uint32_t batchcount = (uint32_t)m_texturebatch.size();
    for(uint32_t i=0; i<batchcount; i++)
    {
        const uint32_t first = m_texturebatch[i].firstchunk;
        if(std::none_of(m_chunks.begin() + first, m_chunks.begin() + first + m_texturebatch[i].chunkcount,
                        [&frustum](const bsp_chunk_t& c) { return frustum.TestSphere(c.center, c.radius); }))
            continue;
        if(m_texturebatch[i].texidsky && pass.shadersky)
        {
            pass.shadersky->Bind();
            pass.shadersky->SetModelView(modelview);
            const bool blend = glIsEnabled(GL_BLEND); // alpha marks the sky
            glDisable(GL_BLEND);
            glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DIFFUSE);
            glBindTexture(GL_TEXTURE_2D, m_texturebatch[i].texidsky);
            glDrawElements(GL_TRIANGLES,
                           m_texturebatch[i].count,
                           MY_GL_VERTEXINDEX_TYPE,
                           BUFFER_OFFSET(m_texturebatch[i].start * sizeof(vertexindex_t)));
            if(blend)
                glEnable(GL_BLEND);
            pass.shader->Bind();
            continue;
        }
        glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_NORMAL);
        glBindTexture(GL_TEXTURE_2D, m_texturebatch[i].texidnormal);

        pass.shader->SetMaterial(m_texturebatch[i].texidorm != 0,
                                 m_texturebatch[i].texscale, m_texturebatch[i].emissive);
        if(m_texturebatch[i].texidorm)
        {
            glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_ORM);
            glBindTexture(GL_TEXTURE_2D, m_texturebatch[i].texidorm);
        }

        glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DIFFUSE);
        glBindTexture(GL_TEXTURE_2D, m_texturebatch[i].texid);

        DrawChunks(&m_chunks[first], m_texturebatch[i].chunkcount, &frustum, pass.stats);
    }
    pass.shader->SetMaterial(false, 1.0f, 0.0f); // the models are using the same shader

    glBindVertexArray(0);
}

void CBSPLevel::RenderDepth(const render_pass_t& pass, const matrix_t& modelview, const CFrustum* frustum) const
{
    if(!IsLoaded())
        return;
    pass.shader->Bind();
    pass.shader->SetModelView(modelview);
    glBindVertexArray(m_vao);
    // No textures, so all neighbours can be drawn at once
    for(size_t i=0;i<m_texturebatch.size();)
    {
        const uint32_t first = m_texturebatch[i].firstchunk;
        uint32_t count = 0;
        for(;i<m_texturebatch.size() && m_texturebatch[i].shadow;i++)
            count += m_texturebatch[i].chunkcount;
        if(count > 0)
            DrawChunks(&m_chunks[first], count, frustum, pass.stats);
        else
            i++;
    }
    glBindVertexArray(0);
}

void CBSPLevel::RenderNormals() const
{
    const vec3_t tanoff(0.06f); // offset for tangents
    const vec3_t bitanoff(-0.06f); // offset for bitangents
    const float nscale = 0.3f;

    for(uint32_t i = 0; i < m_vertexcount; i++)
    {
        const bspbin_vertex_t& v = m_vertex[i];
        const vec3_t bitangent = v.w * (v.n ^ v.t);

        CDraw::AddLine(v.v, v.v + nscale*v.n, vec3_t(1.0f, 0.0f, 0.0f));
        CDraw::AddLine(v.v + tanoff, v.v + nscale*v.t + tanoff, vec3_t(0.0f, 1.0f, 0.0f));
        CDraw::AddLine(v.v + bitanoff, v.v + nscale*bitangent + bitanoff, vec3_t(0.0f, 0.0f, 1.0f));
    }
}

// ---------------------------------------------------------------------------
// Collision detection
//
// The level is a set of triangles. An object is a sphere. The math uses double
// precision: with float, the error at the border of a large level is larger
// than the size of a bullet.

#define DIST_EPSILON    (0.02f)  // keep this distance to every triangle in m
#define MIN_FENCE_RADIUS (0.1f)  // everything smaller flies through a fence: bullets, but no grenades
#define MIN_MOVE        (0.001)  // ignore smaller movements in m

// An object that slides along a wall or over the edge between two floor
// triangles gets closer by a tiny bit, because of rounding errors. That must
// not stop it. So it may use a part of DIST_EPSILON, but never all of it:
#define GRAZE_DIST      (0.005)  // ignore a contact, if we only get closer by this distance in m
#define GRAZE_DEPTH     (0.010)  // but not, if we are already that far inside of DIST_EPSILON

struct dvec3_t
{
    dvec3_t() : x(0.0), y(0.0), z(0.0) {}
    dvec3_t(double ax, double ay, double az) : x(ax), y(ay), z(az) {}
    dvec3_t(const vec3_t& v) : x(v.x), y(v.y), z(v.z) {}
    dvec3_t operator+(const dvec3_t& b) const { return dvec3_t(x+b.x, y+b.y, z+b.z); }
    dvec3_t operator-(const dvec3_t& b) const { return dvec3_t(x-b.x, y-b.y, z-b.z); }
    dvec3_t operator*(const double f) const { return dvec3_t(x*f, y*f, z*f); }
    double  operator*(const dvec3_t& b) const { return x*b.x + y*b.y + z*b.z; }
    dvec3_t operator^(const dvec3_t& b) const { return dvec3_t(y*b.z-z*b.y, z*b.x-x*b.z, x*b.y-y*b.x); }
    double  Abs() const { return sqrt(x*x + y*y + z*z); }
    vec3_t  ToFloat() const { return vec3_t((float)x, (float)y, (float)z); }

    double x, y, z;
};

// The point of the triangle ABC with the smallest distance to P.
// See "Real-Time Collision Detection" by Christer Ericson, page 141.
static dvec3_t ClosestPoint(const dvec3_t& P, const dvec3_t& A, const dvec3_t& B, const dvec3_t& C)
{
    const dvec3_t AB = B - A, AC = C - A;
    const dvec3_t AP = P - A;
    const double d1 = AB*AP, d2 = AC*AP;
    if(d1 <= 0.0 && d2 <= 0.0)
        return A;
    const dvec3_t BP = P - B;
    const double d3 = AB*BP, d4 = AC*BP;
    if(d3 >= 0.0 && d4 <= d3)
        return B;
    const double vc = d1*d4 - d3*d2;
    if(vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0 && d1 > d3)
        return A + AB*(d1/(d1 - d3));
    const dvec3_t CP = P - C;
    const double d5 = AB*CP, d6 = AC*CP;
    if(d6 >= 0.0 && d5 <= d6)
        return C;
    const double vb = d5*d2 - d1*d6;
    if(vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0 && d2 > d6)
        return A + AC*(d2/(d2 - d6));
    const double va = d3*d6 - d5*d4;
    const double e1 = d4 - d3, e2 = d5 - d6;
    if(va <= 0.0 && e1 >= 0.0 && e2 >= 0.0 && e1 + e2 > 0.0)
        return B + (C - B)*(e1/(e1 + e2));
    const double sum = va + vb + vc;
    if(sum <= 0.0) // triangle without an area
        return A;
    return A + AB*(vb/sum) + AC*(vc/sum);
}

// diff: from the obstacle to the sphere center, dist: length of diff.
// The distance to something convex is a convex function of the time, so the
// way in the direction of the obstacle at the start is the upper limit.
static bool IsGrazing(const dvec3_t& diff, const double dist, const dvec3_t& dir, const double radius)
{
    return dist > radius - GRAZE_DEPTH && diff*dir > -GRAZE_DIST*dist;
}

// Movement of a sphere (radius includes DIST_EPSILON) from start to start+dir.
// f: in: ignore everything after this fraction of the way, out: point of contact
// The faces are one-sided.
static bool SweepSphere(const dvec3_t& start, const dvec3_t& dir, const double radius,
                        const dvec3_t P[3], double* f, dvec3_t* normal, dvec3_t* contact)
{
    dvec3_t n = (P[1] - P[0]) ^ (P[2] - P[0]);
    const double nlen = n.Abs();
    const bool hasface = nlen > 1e-9; // otherwise all vertices are on a line
    bool infront = false;
    if(hasface)
    {
        n = n*(1.0/nlen);
        const double dist = n*(start - P[0]);
        const double speed = n*dir;
        infront = dist >= 0.0;

        if(infront && dist < radius)
        {
            const dvec3_t closest = ClosestPoint(start, P[0], P[1], P[2]);
            const dvec3_t diff = start - closest;
            const double d = diff.Abs();
            if(d < radius)
            {
                // Already in contact. We only have to stop, if we get closer:
                // a triangle is convex, so the distance won't get smaller later.
                const dvec3_t hitnormal = d > 1e-6 ? diff*(1.0/d) : n;
                if(hitnormal*dir >= 0.0 || IsGrazing(hitnormal, 1.0, dir, radius - d + 1.0))
                    return false;
                *f = 0.0;
                *normal = hitnormal;
                *contact = closest;
                return true;
            }
        }
        else if(infront)
        {
            if(speed >= 0.0)
                return false;
            const double t = (radius - dist)/speed;
            if(t >= *f)
                return false; // nothing of the triangle can be hit earlier

            const dvec3_t hit = start + dir*t - n*radius;
            if(((P[1]-P[0])^(hit-P[0]))*n >= 0.0 &&
               ((P[2]-P[1])^(hit-P[1]))*n >= 0.0 &&
               ((P[0]-P[2])^(hit-P[2]))*n >= 0.0)
            {
                *f = t;
                *normal = n;
                *contact = hit;
                return true;
            }
        }
        else if(dist <= -radius && speed <= 0.0)
            return false;
    }

    const double dirsqr = dir*dir;
    if(dirsqr <= 0.0)
        return false;

    bool found = false;
    for(int i=0;i<3;i++)
    {
        // Edge: cylinder with this radius
        const dvec3_t edge = P[(i+1)%3] - P[i];
        const dvec3_t s = start - P[i];
        const double edgesqr = edge*edge;
        if(edgesqr > 1e-12)
        {
            const dvec3_t sp = s - edge*((s*edge)/edgesqr); // perpendicular to the edge
            const dvec3_t dp = dir - edge*((dir*edge)/edgesqr);
            const double a = dp*dp, b = sp*dp, c = sp*sp - radius*radius;
            if(c >= 0.0 && b < 0.0 && b*b >= a*c && !IsGrazing(sp, sp.Abs(), dir, radius))
            {
                const double t = c/(-b + sqrt(b*b - a*c));
                const double pos = (s + dir*t)*edge;
                if(t < *f && pos >= 0.0 && pos <= edgesqr)
                {
                    *f = t;
                    *contact = P[i] + edge*(pos/edgesqr);
                    found = true;
                }
            }
        }
        // Vertex: sphere with this radius
        const double b = s*dir, c = s*s - radius*radius;
        if(c >= 0.0 && b < 0.0 && b*b >= dirsqr*c && !IsGrazing(s, s.Abs(), dir, radius))
        {
            const double t = c/(-b + sqrt(b*b - dirsqr*c));
            if(t < *f)
            {
                *f = t;
                *contact = P[i];
                found = true;
            }
        }
    }
    if(found)
        *normal = (start + dir*(*f) - *contact)*(1.0/radius);
    return found;
}

// Bounding box test: is the triangle too far away from the way from a to b?
static bool IsOutside(const vec3_t& a, const vec3_t& b, const float radius,
                      const vec3_t& p0, const vec3_t& p1, const vec3_t& p2)
{
    for(int i=0;i<3;i++)
    {
        if(std::min(a[i], b[i]) - radius > std::max(p0[i], std::max(p1[i], p2[i])) ||
           std::max(a[i], b[i]) + radius < std::min(p0[i], std::min(p1[i], p2[i])))
            return true;
    }
    return false;
}

// checking the movement of a sphere along a given path
void CBSPLevel::TraceSphere(bsp_sphere_trace_t* trace) const
{
    trace->f = MAX_TRACE_DIST;
    trace->sky = false;
    if(m_node == NULL)
    {
        fprintf(stderr, "Warning: Tracing in unloaded level\n");
        return;
    }
    TraceSphere(trace, 0, 0.0f, 1.0f);

    if(trace->f*trace->dir.Abs() < MIN_MOVE) // prevent small movements
        trace->f = 0.0f;
}

void CBSPLevel::TraceBody(bsp_sphere_trace_t* trace) const
{
    const vec3_t offset(0.0f, std::max(trace->radius - BODY_WIDTH, 0.0f), 0.0f);
    bsp_sphere_trace_t lower = *trace;
    lower.radius = std::min(trace->radius, BODY_WIDTH);
    lower.start = trace->start - offset;
    TraceSphere(&lower);
    if(offset.y > 0.0f)
    {
        bsp_sphere_trace_t upper = lower;
        upper.start = trace->start + offset;
        TraceSphere(&upper);
        if(upper.f < lower.f)
            lower = upper;
    }
    trace->f = lower.f;
    trace->p = lower.p;
    trace->sky = lower.sky;
}

bool CBSPLevel::IsBodyStuck(const vec3_t& position, const float radius) const
{
    return GetBodyPenetration(position, radius, NULL);
}

bool CBSPLevel::GetBodyPenetration(const vec3_t& position, const float radius, vec3_t* push) const
{
    const vec3_t offset(0.0f, std::max(radius - BODY_WIDTH, 0.0f), 0.0f);
    const float width = std::min(radius, BODY_WIDTH);
    return GetPenetration(position - offset, width, push) ||
           (offset.y > 0.0f && GetPenetration(position + offset, width, push));
}

bool CBSPLevel::FindExit(const vec3_t& hit, const vec3_t& hitnormal, const vec3_t& dir,
                         const float maxdepth, vec3_t* exit, vec3_t* normal) const
{
    // The faces are one-sided: from the other side of the wall back to the hit,
    // we only see the back of the wall. The nearest one is the right one, further
    // away there can be another wall.
    const int steps = 10;
    // The traces stop a bit in front of the wall. This is the way to the inside of it
    const float skin = 3.0f*(0.01f + DIST_EPSILON)/std::max(-(hitnormal*dir), 0.05f);
    for(int i=1;i<=steps && maxdepth > 0.0f;i++)
    {
        const float depth = maxdepth*i/steps;
        bsp_sphere_trace_t back;
        back.start = hit + dir*depth;
        back.dir = dir*-depth;
        back.radius = 0.01f;
        TraceSphere(&back);
        if(back.f >= 1.0f || back.sky)
            continue;
        *exit = back.start + back.dir*back.f;
        *normal = back.p.m_n;

        // Is there another wall inside of this one? Then we are not outside
        bsp_sphere_trace_t inside;
        inside.start = hit + dir*skin;
        inside.dir = *exit - inside.start;
        inside.radius = 0.01f;
        if(inside.dir*dir <= 0.0f) // thin as paper
            return true;
        TraceSphere(&inside);
        if(inside.f >= 1.0f)
            return true;
    }
    return false;
}

// We only have to look at the part of the way from tmin to tmax
void CBSPLevel::TraceSphere(bsp_sphere_trace_t* trace, const int node, const float tmin, const float tmax) const
{
    const float radius = trace->radius + DIST_EPSILON;

    if(node < 0) // have we reached a leaf (leafs have a negative index)?
    {
        const std::vector<uint32_t>& triangles = m_leaf[-node-1].triangles; // convert negative node index to leaf index
        const vec3_t end = trace->start + trace->dir;
        for(size_t i=0;i<triangles.size();i++)
        {
            const vec3_t& p0 = m_vertex[m_triangle[triangles[i]].v[0]].v;
            const vec3_t& p1 = m_vertex[m_triangle[triangles[i]].v[1]].v;
            const vec3_t& p2 = m_vertex[m_triangle[triangles[i]].v[2]].v;
            if(IsOutside(trace->start, end, radius, p0, p1, p2) ||
               (trace->radius < MIN_FENCE_RADIUS && GetGeometryType(triangles[i]) == GEOMETRY_FENCE))
                continue;

            const dvec3_t P[3] = { p0, p1, p2 };
            double f = std::min(trace->f, 1.0f);
            dvec3_t normal, contact;
            if(!SweepSphere(trace->start, trace->dir, radius, P, &f, &normal, &contact))
                continue;
            trace->f = (float)f;
            trace->p.SetupPlane(contact.ToFloat(), normal.ToFloat());
            trace->sky = IsSky(triangles[i]);
        }
        return;
    }

    // Distance to the split plane: dist + t*speed.
    // Which part of the way is on which side? Near the plane it is on both sides.
    const plane_t& plane = m_plane[m_node[node].plane];
    const float dist = plane.GetDistFromPlane(trace->start);
    const float speed = plane.m_n * trace->dir;
    const float border = radius + BSP_EPSILON;
    float t0[2] = { tmin, tmin }, t1[2] = { tmax, tmax };
    bool visit[2];
    for(int i=0;i<2;i++) // 0 = front, 1 = back
    {
        const float d = i == 0 ? dist : -dist;
        const float v = i == 0 ? speed : -speed;
        // we need the part with d + t*v > -border
        if(fabsf(v) < 1e-6f)
            visit[i] = d > -border - 1e-3f;
        else
        {
            const float t = (-border - d)/v;
            if(v > 0.0f)
                t0[i] = std::max(t0[i], t);
            else
                t1[i] = std::min(t1[i], t);
            visit[i] = t0[i] <= t1[i];
        }
    }

    // Start with the side we reach first, so we can skip the rest after a hit
    const int first = (dist >= 0.0f) ? 0 : 1;
    for(int i=0;i<2;i++)
    {
        const int side = i == 0 ? first : 1-first;
        if(visit[side] && t0[side] <= trace->f)
            TraceSphere(trace, m_node[node].children[side], t0[side], t1[side]);
    }
}

bool CBSPLevel::IsSphereStuck(const vec3_t& position, const float radius) const
{
    return GetPenetration(position, radius, NULL);
}

bool CBSPLevel::GetPenetration(const vec3_t& position, const float radius, vec3_t* push) const
{
    if(m_node == NULL)
        return false;
    float depth = 0.0f;
    GetPenetration(position, radius, push, &depth, 0); // 0 = root node
    return depth > 0.0f;
}

void CBSPLevel::GetPenetration(const vec3_t& position, const float radius, vec3_t* push,
                               float* depth, const int node) const
{
    if(node < 0) // have we reached a leaf?
    {
        const std::vector<uint32_t>& triangles = m_leaf[-node-1].triangles;
        for(size_t i=0;i<triangles.size();i++)
        {
            const vec3_t& p0 = m_vertex[m_triangle[triangles[i]].v[0]].v;
            const vec3_t& p1 = m_vertex[m_triangle[triangles[i]].v[1]].v;
            const vec3_t& p2 = m_vertex[m_triangle[triangles[i]].v[2]].v;
            if(IsOutside(position, position, radius, p0, p1, p2))
                continue;

            const dvec3_t P(position);
            const dvec3_t diff = P - ClosestPoint(P, p0, p1, p2);
            const double dist = diff.Abs();
            if(dist >= radius)
                continue;
            if(!push)
            {
                *depth = 1.0f; // we don't need the details
                return;
            }

            // Out of the front side of the triangle, even if the center is behind it
            dvec3_t n = (dvec3_t(p1) - p0) ^ (dvec3_t(p2) - p0);
            const double nlen = n.Abs();
            if(nlen < 1e-9)
                continue;
            n = n*(1.0/nlen);
            const double planedist = n*(P - p0);
            const bool front = planedist >= 0.0 && dist > 1e-6;
            const double thisdepth = front ? radius - dist : radius - planedist;
            if(thisdepth <= *depth)
                continue;
            *depth = (float)thisdepth;
            *push = (front ? diff*(1.0/dist) : n).ToFloat() * (float)thisdepth;
        }
        return;
    }

    const float dist = m_plane[m_node[node].plane].GetDistFromPlane(position);
    if(dist > -radius - BSP_EPSILON)
        GetPenetration(position, radius, push, depth, m_node[node].children[0]);
    if(!push && *depth > 0.0f)
        return;
    if(dist < radius + BSP_EPSILON)
        GetPenetration(position, radius, push, depth, m_node[node].children[1]);
}
