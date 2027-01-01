#include "KDTree.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <algorithm> // for std::sort
#include <unordered_map>
#include "math/mathconst.h"
#include "BSPBIN.h"

#define KDTREE_EPSILON                 0.01f // Plane offset for point classification (front or back)
#define KDTREE_MAX_TRIANGLES_PER_LEAF  5     // This is no hard limit, leafs can have more triangles, but at this point we don't go further down the tree.
#define KDTREE_MAX_RECURSION_DEPTH     35    // Tree depth

CKDTree::CKDTree(void)
{
    m_root = NULL;
    m_nodecount = 0;
    m_leafcount = 0;
    m_depth = 0;
    m_estimatedtexturecount = 0;
}

CKDTree::~CKDTree(void)
{
    Unload();
}

// We load this object file only to read the texture coordinates
bool CKDTree::LoadLightmapCoordinates(const std::string& lightmappath,
                                      std::vector<vec3_t>& lightcoords)
{
    char line[2048];
    vec3_t v;
    FILE* f = fopen(lightmappath.c_str(), "rt");
    if(!f)
        return false;

    while(fgets(line, sizeof(line), f))
    {
        v = vec3_t::origin;
        if(sscanf(line, "vt %f %f %f", &v.x, &v.y, &v.z) != 3)
        {
            if(sscanf(line, "vt %f %f", &v.x, &v.y) != 2)
                continue;
        }

        lightcoords.push_back(v);
    }
    fclose(f);

    return true;
}

bool CKDTree::Load(const std::string& file,
                   const std::string& lightmap) // reading a wavefront obj file
{
    bool success = false; // failed to read file
    const char* DELIM = " \t\r\n";
    FILE* f;
    char line[2048];
    char* tok;
    char* sv[3];
    int i;
    int vi, ti, ni; // vertex, texture and normal index
    kd_tri_t triangle;
    std::string texpath;
    std::vector<int> alltriangles; // indices of all triangles, used for the init of the root node
    std::vector<vec3_t> lightmapcoords;
    bool lightmaploaded;

    Unload();

    lightmaploaded = LoadLightmapCoordinates(lightmap, m_lightmapcoords);
    if(!lightmaploaded)
        fprintf(stderr, "Failed to open lightmap geometry file\n");

    f = fopen(file.c_str(), "rt");
    if(!f)
    {
        fprintf(stderr, "Failed to open file: %s\n", file.c_str());
        return false;
    }

    fprintf(stderr, "Reading file...\n");
    while(fgets(line, sizeof(line), f))
    {
        tok = strtok(line, DELIM);
        if(!tok) // empty line
            continue;

        if(strcmp(tok, "v")==0) // vertex
        {
            for(i=0;i<3;i++)
                sv[i] = strtok(NULL, DELIM);
            if(!sv[0] || !sv[1] || !sv[2])
                goto cleanup;
            m_vertices.push_back(vec3_t(atof(sv[0]), atof(sv[1]), atof(sv[2])));
        }
        //else if(strcmp(tok, "vn")==0) // normal
        //{
            //for(i=0;i<3;i++)
                //sv[i] = strtok(NULL, DELIM);
            //if(!sv[0] || !sv[1] || !sv[2])
                //goto cleanup;
            //m_normals.push_back(vec3_t(atof(sv[0]), atof(sv[1]), atof(sv[2])));
        //}
        else if(strcmp(tok, "vt")==0) // textures
        {
            for(i=0;i<3;i++)
                sv[i] = strtok(NULL, DELIM);
            if(!sv[0] || !sv[1])
                goto cleanup;
            if(!sv[2])
                sv[2] = (char*)"0.0";
            m_texcoords.push_back(vec3_t(atof(sv[0]), atof(sv[1]), atof(sv[2])));
        }
        else if(strcmp(tok, "usemtl")==0)
        {
            tok = strtok(NULL, DELIM);
            if(!tok)
                goto cleanup;
            if(strlen(tok) >= sizeof(bspbin_texture_t::name))
            {
                fprintf(stderr, "Texture path too long: %s\n", tok);
                goto cleanup;
            }
            texpath = tok;
            m_estimatedtexturecount++;
        }
        else if(strcmp(tok, "spawn")==0)
        {
            for(i=0;i<3;i++)
                sv[i] = strtok(NULL, DELIM);
            if(!sv[0] || !sv[1] || !sv[2])
                continue;
            spawn_point_t spawn;
            spawn.origin = vec3_t(atof(sv[0]), atof(sv[1]), atof(sv[2]));
            m_spawnpoints.push_back(spawn);
        }
        else if(strcmp(tok, "f")==0) // face
        {
            for(i=0;i<3;i++)
                sv[i] = strtok(NULL, DELIM);
            if(!sv[0] || !sv[1] || !sv[2])
                continue;

            triangle.texturepath = texpath;
            for(i=0;i<3;i++)
            {
                if(sscanf(sv[i], "%i/%i/%i", &vi, &ti, &ni) != 3)
                    goto cleanup;

                triangle.vertices[i] = (vi-1);
                triangle.texcoords[i] = (ti-1);
            }

            // the indices have to be valid before we can use them
            for(i=0;i<3;i++)
            {
                if(triangle.vertices[i] < 0 || triangle.vertices[i] >= (int)m_vertices.size() ||
                   triangle.texcoords[i] < 0 || triangle.texcoords[i] >= (int)m_texcoords.size())
                    goto cleanup;
            }

            triangle.GeneratePlane(this);
            m_triangles.push_back(triangle);
        }
    }

    fprintf(stderr, "Finished reading, building tree from %i vertices in %i triangles\n",
                    (int)m_vertices.size(),
                    (int)m_triangles.size());

    if(lightmaploaded)
    {
        if(m_lightmapcoords.size() != m_texcoords.size())
        {
            fprintf(stderr, "Lightmap does not match level geometry\n");
            goto cleanup;
        }
    }

    if(m_spawnpoints.size() < 1)
    {
        fprintf(stderr, "Warning: No spawn points found. Adding default spawn point at: 0.0 0.0 0.0\n");
        spawn_point_t spawn;
        spawn.origin = vec3_t(0.0f, 0.0f, 0.0f);
        m_spawnpoints.push_back(spawn);
    }

    // Vertices u. faces are loaded
    m_nodecount = 0;
    m_leafcount = 0;

    fprintf(stderr, "Creating triangle indices\n");
    alltriangles.reserve(m_triangles.size());
    for(i = 0; i < (int)m_triangles.size(); i++)
        if(GetGeometry(m_triangles[i].texturepath.c_str()) != GEOMETRY_DETAIL)
            alltriangles.push_back(i);

    fprintf(stderr, "Starting binary space partitioning...\n");
    m_root = new CKDNode(this, alltriangles, 0); // we begin with the x-axis (=0)

    fprintf(stderr, "KD-Tree tree generated: %i nodes from %i triangles. Leafs: %i. Depth: %i\n",
                    m_nodecount-m_leafcount, // leafs also count as nodes
                    (int)m_triangles.size(),
                    m_leafcount,
                    m_depth);
    m_filename = file;
    success = true;

cleanup:
    if(success == false)
        fprintf(stderr, "File parse error!\n");
    fclose(f);
    return success;
}

void CKDTree::Unload()
{
    if(m_root)
    {
        delete m_root;
        m_root = NULL;
    }
    m_filename = "";
    m_spawnpoints.clear();
    m_estimatedtexturecount = 0;
    m_depth = 0;
    m_vertices.clear();
    // m_normals.clear();
    m_texcoords.clear();
    m_lightmapcoords.clear();
    m_triangles.clear();

    m_nodecount = 0;
    m_leafcount = 0;
    m_depth = 0;
}

std::string CKDTree::GetFilename() const
{
    return m_filename;
}

/*
        Polygon/Plane relation:
        Split Polygon
        Back
        Front
        Coplanar
*/
polyplane_t CKDTree::TestTriangle(const int triindex, const plane_t& plane) const
{
    /*
        Check where the triangle is with respect to the plane.
        The polyplane_t return value is created with
        some bit combination.
        ALLFRNT ALLBACK     RESULT
        0       0           Split Polygon
        0       1           Back  (1)
        1       0           Front (2)
        1       1           Coplanar
        ----------------------------------
        Biwise: (allfront | allback)
    */
    int allfront = 2;
    int allback = 1;
    const int vindex[3] =  // index to the 3 triangle vertices
    {
        m_triangles[triindex].vertices[0],
        m_triangles[triindex].vertices[1],
        m_triangles[triindex].vertices[2]
    };

    for(int i=0;i<3;i++)
    {
        switch(plane.Classify(m_vertices[vindex[i]], KDTREE_EPSILON))
        {
        case POINTPLANE_FRONT:
            allback = 0;
            break;
        case POINTPLANE_BACK:
            allfront = 0;
            break;
        default:
            break;
        }
    }

    return (polyplane_t)(allfront | allback);
}

// WriteToBinary Helper Functions

// Computation of the tangent according to Lengyel p. 186
// return vectors are not normalized
static void kdbin_calculate_tangent(const std::vector<bspbin_triangle_t>& triangles,
                                    const std::vector<bspbin_vertex_t>& vertices,
                                    const int triangleindex,
                                    vec3_t& facenormal,
                                    vec3_t& tangent,
                                    vec3_t& bitangent)
{
    const vec3_t& p0 = vertices[triangles[triangleindex].v[0]].v;
    const vec3_t& p1 = vertices[triangles[triangleindex].v[1]].v;
    const vec3_t& p2 = vertices[triangles[triangleindex].v[2]].v;
    const float s1 = vertices[triangles[triangleindex].v[1]].tu - vertices[triangles[triangleindex].v[0]].tu;
    const float s2 = vertices[triangles[triangleindex].v[2]].tu - vertices[triangles[triangleindex].v[0]].tu;
    const float t1 = vertices[triangles[triangleindex].v[1]].tv - vertices[triangles[triangleindex].v[0]].tv;
    const float t2 = vertices[triangles[triangleindex].v[2]].tv - vertices[triangles[triangleindex].v[0]].tv;
    const float det = s1*t2 - s2*t1;
    const vec3_t Q1(p1 - p0);
    const vec3_t Q2(p2 - p0);
    facenormal = Q1^Q2; // valid even without usable texture coordinates
    if(fabsf(det) <= lynxmath::EPSILON)
    {
        fprintf(stderr, "Warning: Unable to compute tangent + bitangent\n");
        tangent = vec3_t(1.0f, 0.0f, 0.0f);
        bitangent = vec3_t(0.0f, 1.0f, 0.0f);
        return;
    }
    const float idet = 1 / det;
    tangent = vec3_t(idet*(t2*Q1.x - t1*Q2.x),
                     idet*(t2*Q1.y - t1*Q2.y),
                     idet*(t2*Q1.z - t1*Q2.z));
    bitangent = vec3_t(idet*(-s2*Q1.x + s1*Q2.x),
                       idet*(-s2*Q1.y + s1*Q2.y),
                       idet*(-s2*Q1.z + s1*Q2.z));

    assert(tangent.Abs()>0.01f);
    assert(bitangent.Abs()>0.01f);
}

// Calculate the vertex normals and tangents.
// Lengyel's algorithm for tangents and bitangents is used here
static void kdbin_create_tangents(std::vector<bspbin_vertex_t>& vertices,
                                  const std::vector<bspbin_triangle_t>& triangles,
                                  const std::vector<int>& smoothgroups)
{
    const unsigned int vertexcount = (unsigned int)vertices.size();
    const unsigned int trianglecount = (unsigned int)triangles.size();
    std::vector<vec3_t> normals;
    std::vector<vec3_t> tangents;
    std::vector<vec3_t> bitangents;
    vec3_t normal, tangent, bitangent;
    unsigned int vindex;
    unsigned int tindex;
    unsigned int v0, v1, v2; // vertex indices

    normals.resize(vertexcount);
    tangents.resize(vertexcount);
    bitangents.resize(vertexcount);

    for(tindex = 0; tindex < trianglecount; tindex++)
    {
        kdbin_calculate_tangent(triangles,
                                vertices,
                                tindex,
                                normal,
                                tangent,
                                bitangent);

        v0 = smoothgroups[triangles[tindex].v[0]]; // vertex index 0
        v1 = smoothgroups[triangles[tindex].v[1]]; // vertex index 1
        v2 = smoothgroups[triangles[tindex].v[2]]; // vertex index 2

        normals[v0] += normal;
        normals[v1] += normal;
        normals[v2] += normal;
        tangents[v0] += tangent;
        tangents[v1] += tangent;
        tangents[v2] += tangent;
        bitangents[v0] += bitangent;
        bitangents[v1] += bitangent;
        bitangents[v2] += bitangent;
    }

    for(vindex = 0; vindex < vertexcount; vindex++)
    {
        normals[vindex] = normals[smoothgroups[vindex]];
        tangents[vindex] = tangents[smoothgroups[vindex]];
        bitangents[vindex] = bitangents[smoothgroups[vindex]];
        vertices[vindex].n = normals[vindex].Normalized();
        const vec3_t& n = vertices[vindex].n;
        vec3_t t = tangents[vindex];

        // tangent
        // Gram-Schmidt orthogonalize
        vertices[vindex].t = (t - n * (n*t)).Normalized();

        if(!vertices[vindex].t.IsNormalized())
        {
            fprintf(stderr, "Failed to calculate vertex tangent in vertex %i\n", vindex);
            fprintf(stderr, "V%i v: %3.2f %3.2f %3.2f n: %3.2f %3.2f %3.2f t: %3.2f %3.2f %3.2f t before Gram-Schmidt: %3.2f %3.2f %3.2f b: %3.2f %3.2f %3.2f\n",
                    vindex,
                    vertices[vindex].v.x, vertices[vindex].v.y, vertices[vindex].v.z,
                    vertices[vindex].n.x, vertices[vindex].n.y, vertices[vindex].n.z,
                    vertices[vindex].t.x, vertices[vindex].t.y, vertices[vindex].t.z,
                    t.x, t.y, t.z,
                    bitangents[vindex].x, bitangents[vindex].y, bitangents[vindex].z
                   );
            // The texture coordinates are broken, any direction is as good as this one
            vertices[vindex].t = vec3_t(1.0f, 0.0f, 0.0f);
            t = vertices[vindex].t;
        }

        // the bitangent is only stored by its handedness in the w component (-1 or 1)
        // Calculate handedness
        vertices[vindex].w = (((n^t) * bitangents[vindex]) < 0.0f) ? -1.0f : 1.0f;
    }
}

static int kdbin_addtexture(std::vector<bspbin_texture_t>& textures, const char* texpath)
{
    int i=0;
    std::vector<bspbin_texture_t>::const_iterator iter;
    for(iter = textures.begin(); iter != textures.end(); iter++)
    {
        if(strcmp(iter->name, texpath) == 0)
        {
            return i;
        }
        i++;
    }
    bspbin_texture_t thistexture;
    memset(&thistexture, 0, sizeof(thistexture));
    strcpy(thistexture.name, texpath);
    textures.push_back(thistexture);
    return (int)textures.size()-1;
}

static int kdbin_pushleaf(const CKDTree& tree,
                   const CKDTree::CKDNode* leaf,
                   std::vector<bspbin_leaf_t>& leafs)
{
    bspbin_leaf_t thisleaf;
    // fill thisleaf with the right triangle indices:
    thisleaf.triangles.insert(thisleaf.triangles.begin(),
                              leaf->m_triangles.begin(),
                              leaf->m_triangles.end());

    leafs.push_back(thisleaf);

    return -(int)leafs.size(); // leaf indices are stored with a negative index
}

// returns true if the vertex position and uv coordinates are equal
static bool kdbin_compare_vertex_and_uv(const bspbin_vertex_t& vA,
                                 const bspbin_vertex_t& vB,
                                 const float epsilon)
{
    // return false;
    return vA.v.Equals(vB.v, epsilon) &&
           (fabsf(vA.tu-vB.tu) < epsilon) &&
           (fabsf(vA.tv-vB.tv) < epsilon);
}

// The same for the lightmap. A lightmap contains every triangle of the level,
// so small differences are important here.
static bool kdbin_compare_lightmap(const bspbin_vertex_t& vA, const bspbin_vertex_t& vB)
{
    const float epsilon = 0.00005f;
    return fabsf(vA.tlightu-vB.tlightu) < epsilon &&
           fabsf(vA.tlightv-vB.tlightv) < epsilon;
}

static int kdbin_getnodes(const CKDTree& tree,
                   const CKDTree::CKDNode* node,
                   std::vector<bspbin_plane_t>& planes,
                   std::vector<bspbin_node_t>& nodes,
                   std::vector<bspbin_leaf_t>& leafs)
{
    if(node->IsLeaf())
    {
        return kdbin_pushleaf(tree, node, leafs);
    }

    // we only save the m_d component and the axis type in the file
    bspbin_plane_t bspplane;
    bspplane.d = node->m_plane.m_d;
    for(int i=0;i<3;i++)
    {
        if(fabsf(node->m_plane.m_n[i]) > lynxmath::EPSILON)
        {
            bspplane.type = i;
            break;
        }
    }

    planes.push_back(bspplane);
    const int planeindex = (int)planes.size()-1;

    bspbin_node_t thisnode;
    const int curpos = (int)nodes.size();
    thisnode.plane = planeindex;
    thisnode.radius = node->m_sphere;
    thisnode.sphere_origin = node->m_sphere_origin;
    nodes.push_back(thisnode);

    assert(node->m_front && node->m_back);
    nodes[curpos].children[0] = kdbin_getnodes(tree,
                                               node->m_front,
                                               planes,
                                               nodes,
                                               leafs);
    nodes[curpos].children[1] = kdbin_getnodes(tree,
                                               node->m_back,
                                               planes,
                                               nodes,
                                               leafs);
    return curpos;
}

// Write leaf writes all leafs of the KDTree to the
// file. This function can not be replaced by the generic
// WriteLump function, because the bspbin_leaf_t structure
// has a dynamic length.
static void WriteLeafs(FILE* f, const std::vector<bspbin_leaf_t>& leafs)
{
    uint32_t i;
    uint32_t trianglecount;
    uint32_t triangleindex;
    std::vector<bspbin_leaf_t>::const_iterator iter;
    for(iter = leafs.begin();iter != leafs.end();iter++)
    {
        trianglecount = (uint32_t)(*iter).triangles.size();
        fwrite(&trianglecount, sizeof(trianglecount), 1, f);
        for(i = 0; i < trianglecount; i++)
        {
            triangleindex = (*iter).triangles[i];
            fwrite(&triangleindex, sizeof(triangleindex), 1, f);
        }
    }
}

template<typename Lump>
static void WriteLump(FILE*f, const std::vector<Lump>& l)
{
    typename std::vector<Lump>::const_iterator iter;
    for(iter = l.begin();iter != l.end();iter++)
    {
        const Lump& tl = (*iter);
        fwrite(&tl, sizeof(tl), 1, f);
    }
}

/*
LBSP file layout

HEADER
bspbin_direntry_t dirplane; // offset and length in bytes
bspbin_direntry_t dirtextures; // offset and length in bytes
bspbin_direntry_t dirnodes; // offset and length in bytes
bspbin_direntry_t dirpoly; // offset and length in bytes
bspbin_direntry_t dirvertices; // offset and length in bytes
bspbin_direntry_t dirspawnpoints; // offset and length in bytes
bspbin_direntry_t dirleafs; // offset and count of leafs (!)
planes
textures
nodes
triangles
vertices
spawnpoints
leafs: for every leaf there is a trianglecount (uint32_t), followed
       by the triangle indices (uint32_t) of this leaf, then the next leaf
       follows with its trianglecount a.s.o.
*/
bool CKDTree::WriteToBinary(const std::string filepath)
{
    bool uselightmap = (m_lightmapcoords.size() > 0);
    unsigned int i, j;
    int k;
    FILE* f = fopen(filepath.c_str(), "wb");
    if(!f)
        return false;

    std::vector<bspbin_plane_t> planes;
    std::vector<bspbin_texture_t> textures;
    std::vector<bspbin_node_t> nodes;
    std::vector<bspbin_triangle_t> triangles;
    std::vector<bspbin_vertex_t> vertices;
    std::vector<int> smoothgroups; // vertices with the same number share their normal and tangent
    std::vector<bspbin_spawn_t> spawnpoints;
    std::vector<bspbin_leaf_t> leafs;

    planes.reserve(m_nodecount-m_leafcount);
    textures.reserve(m_estimatedtexturecount);
    nodes.reserve(m_nodecount-m_leafcount);
    triangles.reserve(m_triangles.size());
    vertices.reserve(triangles.size()*3);
    leafs.reserve(m_leafcount);

    // To find equal vertices: the vertices in every cell of a grid
    std::unordered_map<uint64_t, std::vector<int> > cells;
    const auto getcell = [](const vec3_t& v)
    {
        uint64_t key = 0;
        for(const float x : { v.x, v.y, v.z })
            key = (key << 21) | ((uint64_t)(int64_t)floorf(x*16.0f) & 0x1fffff);
        return key;
    };

    // add triangles from tree
    fprintf(stderr, "Building vertices\n");
    for(i = 0; i < m_triangles.size(); i++) // for each triangle
    {
        bspbin_triangle_t thistriangle;

        // if the texture is not yet in "textures", add it and
        // return the index to texturenum
        thistriangle.tex = kdbin_addtexture(textures, m_triangles[i].texturepath.c_str());

        // add vertices for this triangle to the file
        for(j=0; j<3; j++) // for every vertex
        {
            bspbin_vertex_t thisvertex;
            thisvertex.v = m_vertices[m_triangles[i].vertices[j]];
            // thisvertex.n = m_normals[m_triangles[i].vertices[j]];
            thisvertex.tu = m_texcoords[m_triangles[i].texcoords[j]].x;
            thisvertex.tv = m_texcoords[m_triangles[i].texcoords[j]].y;
            if(uselightmap) // should we add lightmap coordinates?
            {
                thisvertex.tlightu = m_lightmapcoords[m_triangles[i].texcoords[j]].x;
                thisvertex.tlightv = m_lightmapcoords[m_triangles[i].texcoords[j]].y;
            }
            else
            {
                thisvertex.tlightu = 0.0f;
                thisvertex.tlightv = 0.0f;
            }

            // try to reuse vertices for several faces
            int smooth = -1;
            const std::vector<int>& neighbours = cells[getcell(thisvertex.v)];
            int match = -1;
            for(size_t candidate = neighbours.size(); candidate-- > 0 && match < 0;)
            {
                k = neighbours[candidate];
                if(kdbin_compare_vertex_and_uv(vertices[k],
                                               thisvertex,
                                               lynxmath::EPSILON))
                {
                    if(smooth < 0)
                        smooth = smoothgroups[k];
                    if(kdbin_compare_lightmap(vertices[k], thisvertex))
                        match = k;
                }
            }
            if(match < 0) // no matching vertex found
            {
                match = (int)vertices.size();
                vertices.push_back(thisvertex);
                smoothgroups.push_back(smooth < 0 ? match : smooth);
                // At the border of a cell, it is also in the next one
                std::vector<uint64_t> keys;
                for(int corner=0;corner<8;corner++)
                {
                    const float e = 2.0f*lynxmath::EPSILON;
                    const uint64_t key = getcell(thisvertex.v + vec3_t(corner & 1 ? e : -e, corner & 2 ? e : -e, corner & 4 ? e : -e));
                    if(std::find(keys.begin(), keys.end(), key) == keys.end())
                        keys.push_back(key);
                }
                for(const uint64_t key : keys)
                    cells[key].push_back(match);
            }
            thistriangle.v[j] = match;
        }

        triangles.push_back(thistriangle);
        if(i%100==0)
            fprintf(stderr, ".");
    }
    fprintf(stderr, "\nVertices for file: %i\n", (int)vertices.size());
    if(vertices.size() > USHRT_MAX)
    {
        fprintf(stderr, "Information: file has more than %i vertices\n", USHRT_MAX);
    }

    // The tree is stored with pointers in memory.
    // Now we want to write this structure to the file.
    fprintf(stderr, "Building tree structure\n");
    kdbin_getnodes(*this,
                    m_root,
                    planes,
                    nodes,
                    leafs);
    // Get spawnpoints
    std::vector<spawn_point_t>::const_iterator iter;
    for(iter = m_spawnpoints.begin(); iter != m_spawnpoints.end(); iter++)
    {
        bspbin_spawn_t spawn;
        spawn.point = iter->origin;
        spawn.rot = iter->rot;
        spawnpoints.push_back(spawn);
    }

    // Create tangent vectors for each vertex
    fprintf(stderr, "Creating tangent vectors\n");
    kdbin_create_tangents(vertices, triangles, smoothgroups);

    if(leafs.size() < 1)
    {
        fprintf(stderr, "KD-Tree error: leaf count < 1\n");
        fclose(f);
        return false;
    }

    if(nodes.size() == 0)
    {
        bspbin_node_t nullnode;
        nullnode.children[0] = -1;
        nullnode.children[1] = -1;
        nullnode.radius = MAX_TRACE_DIST-1.0f;
        nullnode.sphere_origin = vec3_t::origin;
        nullnode.plane = 0;
        nodes.push_back(nullnode);
        bspbin_plane_t nullplane;
        nullplane.type = 0;
        nullplane.d = 0;
        planes.push_back(nullplane);
    }

    // Now we have all the required information to write the file.

    bspbin_direntry_t dirplane;
    bspbin_direntry_t dirtextures;
    bspbin_direntry_t dirnodes;
    bspbin_direntry_t dirpoly;
    bspbin_direntry_t dirvertices;
    bspbin_direntry_t dirspawnpoints;
    bspbin_direntry_t dirleafs;

    bspbin_header_t header;
    header.magic = BSPBIN_MAGIC;
    header.version = BSPBIN_VERSION;
    header.lightmap = uselightmap ? 1 : 0;

    unsigned int headeroffset = BSPBIN_HEADER_LEN;

    dirplane.offset = headeroffset;
    dirplane.length = (uint32_t)(planes.size() * sizeof(bspbin_plane_t));
    dirtextures.offset = dirplane.length + dirplane.offset;
    dirtextures.length = (uint32_t)(textures.size() * sizeof(bspbin_texture_t));
    dirnodes.offset = dirtextures.length + dirtextures.offset;
    dirnodes.length = (uint32_t)(nodes.size() * sizeof(bspbin_node_t));
    dirpoly.offset = dirnodes.length + dirnodes.offset;
    dirpoly.length = (uint32_t)(triangles.size() * sizeof(bspbin_triangle_t));
    dirvertices.offset = dirpoly.length + dirpoly.offset;
    dirvertices.length = (uint32_t)(vertices.size() * sizeof(bspbin_vertex_t));
    dirspawnpoints.offset = dirvertices.length + dirvertices.offset;
    dirspawnpoints.length = (uint32_t)(spawnpoints.size() * sizeof(bspbin_spawn_t));

    dirleafs.offset = dirspawnpoints.length + dirspawnpoints.offset;
    dirleafs.length = (uint32_t)leafs.size(); // this is not the length in bytes, but the leaf count

    // Header
    fwrite(&header, sizeof(header), 1, f);
    // Lump table
    fwrite(&dirplane, sizeof(dirplane), 1, f);
    fwrite(&dirtextures, sizeof(dirtextures), 1, f);
    fwrite(&dirnodes, sizeof(dirnodes), 1, f);
    fwrite(&dirpoly, sizeof(dirpoly), 1, f);
    fwrite(&dirvertices, sizeof(dirvertices), 1, f);
    fwrite(&dirspawnpoints, sizeof(dirspawnpoints), 1, f);
    fwrite(&dirleafs, sizeof(dirleafs), 1, f);

    // Lumps
    WriteLump(f, planes);
    WriteLump(f, textures);
    WriteLump(f, nodes);
    WriteLump(f, triangles);
    WriteLump(f, vertices);
    WriteLump(f, spawnpoints);
    WriteLeafs(f, leafs); // special function for leafs

    const uint32_t endmark = BSPBIN_MAGIC; // for the reader to check if the file is valid
    fwrite(&endmark, sizeof(endmark), 1, f);

    fclose(f);

    if(uselightmap)
        fprintf(stderr, "Lightmap coordinates included.\n");
    else
        fprintf(stderr, "NO lightmap coordinates included.\n");


    return true;
}

CKDTree::CKDNode::~CKDNode()
{
    if(m_front)
        delete m_front;
    if(m_back)
        delete m_back;
}


// kdAxis = current KD-Tree axis (x, y or z)
CKDTree::CKDNode::CKDNode(CKDTree* tree, const std::vector<int>& trianglesIn, const int recursionDepth)
{
    int trianglecount = (int)trianglesIn.size(); // number of input triangles
    //const int kdAxis = recursionDepth%3; // keep axis between 0 and 2 (x, y, or z)

    if(recursionDepth > tree->m_depth)
        tree->m_depth = recursionDepth;
    if(recursionDepth > KDTREE_MAX_RECURSION_DEPTH)
    {
        fprintf(stderr, "Unable to compile polygon soup. Recursion depth too deep: %i.", recursionDepth);
        exit(EXIT_FAILURE);
    }

    tree->m_nodecount++; // even if this ends up as a leaf, we count it as a node
    CalculateSphere(tree, trianglesIn); // calculate node bounding sphere

    std::vector<int> flX, flY, flZ; // front list
    std::vector<int> blX, blY, blZ; // back list
    std::vector<int> slX, slY, slZ; // split list
    std::vector<int>* frontlist[] = {&flX, &flY, &flZ}; // every triangle in front of the plane will be stored here
    std::vector<int>* backlist[] = {&blX, &blY, &blZ}; // every triangle behind the plane will be stored here
    std::vector<int>* splitlist[] = {&slX, &slY, &slZ}; // every triangle on the splitting plane
    plane_t plane[3];
    float ratioFrontBack[3]; // ratio between the frontlist size and the backlist size or vice versa (always <= 1.0f)

    int i;
    int best=recursionDepth%3; // best plane (x, y, z)
    // we try to find out which splitting plane gives us
    // a good balanced node (x, y or z)
    for(i=0;i<3;i++)
    {
        SplitTrianglesAlongAxis(tree,
                                trianglesIn,
                                i,
                                *frontlist[i],
                                *backlist[i],
                                *splitlist[i],
                                plane[i]);

        const unsigned int flsize = (unsigned int)frontlist[i]->size();
        const unsigned int blsize = (unsigned int)backlist[i]->size();
        if(flsize > blsize)
            ratioFrontBack[i] = (float)blsize / (float)flsize;
        else
            ratioFrontBack[i] = (float)flsize / (float)blsize;
    }

    float bestratio = 0.0f;
    for(i=0;i<3;i++)
    {
        if(ratioFrontBack[i] > bestratio)
        {
            best = i;
            bestratio = ratioFrontBack[i];
        }
    }

    m_plane = plane[best];

    // if there are not many triangles left, we create a leaf
    // or we can't do any further subdivision
    if(frontlist[best]->size() < 1 ||
       backlist[best]->size() < 1 ||
       trianglecount <= KDTREE_MAX_TRIANGLES_PER_LEAF)
    {
        fprintf(stderr, "KD-Tree: subspace with %i polygons formed\n", trianglecount);

        // save remaining triangles from trianglesIn in this leaf
        m_triangles.insert(m_triangles.begin(),
                           trianglesIn.begin(),
                           trianglesIn.end());

        m_front = NULL;
        m_back = NULL;
        tree->m_leafcount++;
        return;
    }

    // add the split triangles to both sides of the plane
    frontlist[best]->insert(frontlist[best]->end(),
                           splitlist[best]->begin(),
                           splitlist[best]->end());
    backlist[best]->insert(backlist[best]->end(),
                          splitlist[best]->begin(),
                          splitlist[best]->end());

    m_front = new CKDNode(tree, *frontlist[best], recursionDepth+1);
    m_back = new CKDNode(tree, *backlist[best], recursionDepth+1);
}

void CKDTree::CKDNode::SplitTrianglesAlongAxis(const CKDTree* tree,
    const std::vector<int>& trianglesIn,
    const int kdAxis,
    std::vector<int>& frontlist,
    std::vector<int>& backlist,
    std::vector<int>& splitlist,
    plane_t& splitplane) const
{
    int trianglecount = (int)trianglesIn.size();
    // find a good (tm) splitting plane now
    // attention: don't write FindSpittingPlane
    splitplane = FindSplittingPlane(tree, trianglesIn, kdAxis);

    for(int i=0;i<trianglecount;i++) // for every triangle
    {
        switch(tree->TestTriangle(trianglesIn[i], splitplane))
        {
        case POLYPLANE_COPLANAR:
        case POLYPLANE_SPLIT:
            splitlist.push_back(trianglesIn[i]);
            break;
        case POLYPLANE_FRONT:
            frontlist.push_back(trianglesIn[i]);
            break;
        case POLYPLANE_BACK:
            backlist.push_back(trianglesIn[i]);
            break;
        }
    }
}

plane_t CKDTree::CKDNode::FindSplittingPlane(const CKDTree* tree, const std::vector<int>& trianglesIn, const int kdAxis) const
{
    static const vec3_t axis[3] = {vec3_t::xAxis,
                                   vec3_t::yAxis,
                                   vec3_t::zAxis};

    int i, j, k;
    int trianglecount = (int)trianglesIn.size();
    std::vector<float> coords(trianglecount*3); // every triangle has 3 vertices
    // we store every vertex component (x OR y OR z, depending on kdAxis)
    // in the coords array.
    // then the coords array gets sorted and we choose the median as splitting
    // plane.
    assert(kdAxis >= 0 && kdAxis <= 2);
    assert(trianglecount > 0);

    k = 0;
    for(i=0; i<trianglecount; i++) // for every triangleIn
    {
        for(j = 0; j<3; j++) // for every triangle vertex
        {
            const int vertexindex = tree->m_triangles[trianglesIn[i]].vertices[j];
            const vec3_t& v = tree->m_vertices[vertexindex];
            coords[k++] = v[kdAxis];
        }
    }

    // sort the coordinates for a L1 median estimation
    // this makes us robust against vertex outliers
    std::sort(coords.begin(), coords.end());
    const float split = coords[coords.size()/2]; // median like
    const vec3_t p(axis[kdAxis]*split); // point
    const vec3_t n(axis[kdAxis]); // normal vector
    return plane_t(p, n); // create plane from point and normal vector
}

// Bounding sphere for this node
void CKDTree::CKDNode::CalculateSphere(const CKDTree* tree, const std::vector<int>& trianglesIn)
{
    vec3_t min(0.0f,0.0f,0.0f), max(0.0f,0.0f,0.0f);
    int i, j;
    const int tricount = (int)trianglesIn.size();
    int triindex; // triangle index
    int vertexindex; // vertex index

    for(i=0;i<tricount;i++) // for every triangle
    {
        triindex = trianglesIn[i];
        for(j=0;j<3;j++) // for every vertex in triangle
        {
            vertexindex = tree->m_triangles[triindex].vertices[j];
            const vec3_t* v = &tree->m_vertices[vertexindex];
            if(v->x < min.x)
                min.x = v->x;
            if(v->y < min.y)
                min.y = v->y;
            if(v->z < min.z)
                min.z = v->z;
            if(v->x > max.x)
                max.x = v->x;
            if(v->y > max.y)
                max.y = v->y;
            if(v->z > max.z)
                max.z = v->z;
        }
    }
    vec3_t maxmin = (max - min)*0.5f;
    m_sphere_origin = min + maxmin;
    m_sphere = maxmin.Abs();

    if(m_sphere > MAX_TRACE_DIST)
    {
        fprintf(stderr, "Level geometry too large. Scale down the level. Max. distance: %f\n", MAX_TRACE_DIST);
        exit(EXIT_FAILURE);
    }
}

vec3_t kd_tri_t::GetNormal(CKDTree* tree)
{
    if(plane.m_n.IsNull())
        GeneratePlane(tree);
    return plane.m_n;
}

void kd_tri_t::GeneratePlane(CKDTree* tree)
{
    plane.SetupPlane(tree->m_vertices[vertices[0]],
                     tree->m_vertices[vertices[1]],
                     tree->m_vertices[vertices[2]]);

}

