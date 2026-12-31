#pragma once

#include "lynx.h"
#include "math/vec3.h"
#include "math/plane.h"
#include "math/quaternion.h"
#include <vector>
#include "BSPBIN.h"

class CKDTree;

/// Spawn point of the level, "spawn x y z" in the .obj file
struct spawn_point_t
{
    vec3_t origin; ///< position
    quaternion_t rot; ///< view direction
};

/// Triangle of the .obj file
struct kd_tri_t // triangle for kd-tree
{
    int vertices[3]; ///< indices of CKDTree::m_vertices
    int texcoords[3]; ///< UV coordinates
    plane_t plane;    ///< triangle plane
    std::string texturepath; ///< "usemtl" of the .obj file

    /// Normal vector, calculated from the corners
    vec3_t GetNormal(CKDTree* tree);
    void GeneratePlane(CKDTree* tree); ///< Calculate triangle normal
};

/// Where is a triangle, seen from a plane?
enum polyplane_t {  POLYPLANE_SPLIT = 0,
                    POLYPLANE_BACK = 1,
                    POLYPLANE_FRONT = 2,
                    POLYPLANE_COPLANAR = 3
                    }; ///< if you change the order, change TestPolygon too

/// Level compiler, used by the tool kdcompile and by the tests.
///
/// Its basic job is to load a polygon soup from an .obj file, to sort the triangles
/// into a KD tree and to write an .lbsp file. CBSPLevel can then load this file in
/// the game and render it.
class CKDTree
{
public:
    CKDTree(void);
    ~CKDTree(void);

    /// lightmap is a .obj file with the same geometry, but texture coordinates are for the lightmap
    /// Read the .obj file and build the tree.
    /// @param file      path of the .obj file, extended by "spawn x y z" lines
    /// @param lightmap  path of a second .obj file, see below. The level has no lightmap if it is missing
    /// @return false if there is something wrong with the file
    bool        Load(const std::string& file,
                     const std::string& lightmap);

    void        Unload(); ///< delete the tree and all triangles
    std::string GetFilename() const; ///< Current filepath

    /// Node of the tree. It creates its children recursively
    class CKDNode
    {
    public:

        /// Build the tree below this node. All three axes are tried, and the one with the
        /// best balance is used. Triangles on the split plane belong to both sides.
        /// It gets a leaf, if there are only a few triangles left or no way to split them.
        CKDNode(CKDTree* tree, const std::vector<int>& trianglesIn, const int recursionDepth);
        ~CKDNode();

        union
        {
            struct
            {
                CKDNode* m_front; ///< in the direction of the normal of m_plane, NULL for a leaf
                CKDNode* m_back; ///< the other side
            };
            CKDNode* child[2]; ///< the same: 0 = front, 1 = back
        };

        /// Calculate bounding sphere for this node
        void               CalculateSphere(const CKDTree* tree, const std::vector<int>& trianglesIn);
        /// Leafs contain the triangles and have no children
        bool               IsLeaf() const { return !m_front && !m_back; }
        /// Try an axis (0 = x, 1 = y, 2 = z): find a plane and sort the triangles into the
        /// three lists. splitlist gets the ones that are on both sides
        void               SplitTrianglesAlongAxis(const CKDTree* tree,
                                                   const std::vector<int>& trianglesIn,
                                                   const int kdAxis,
                                                   std::vector<int>& front,
                                                   std::vector<int>& back,
                                                   std::vector<int>& splitlist,
                                                   plane_t& splitplane) const;
        /// Plane at the median of all corners, so outliers don't matter
        plane_t            FindSplittingPlane(const CKDTree* tree, const std::vector<int>& triangles, const int kdAxis) const;

        plane_t            m_plane;          ///< Split plane, not set for leafs
        float              m_sphere;         ///< Sphere radius
        vec3_t             m_sphere_origin;  ///< Sphere origin
        std::vector<int>   m_triangles;      ///< Only filled when node is a leaf
    };

    std::vector<vec3_t>    m_vertices;       ///< Vertices from obj file
    std::vector<vec3_t>    m_texcoords;      ///< vec2_t would be sufficient
    std::vector<vec3_t>    m_lightmapcoords; ///< vec2_t would be sufficient
    std::vector<kd_tri_t>  m_triangles;      ///< Triangles from obj file
    CKDNode*               m_root;           ///< Starting node
    int                    m_estimatedtexturecount; ///< how many textures are used in the obj file?

    /// Write the .lbsp file with normals and tangents, see bspbin_header_t
    bool                   WriteToBinary(const std::string filepath);

protected:
    /// Read only the texture coordinates of an .obj file
    bool                   LoadLightmapCoordinates(const std::string& lightmappath,
                                                   std::vector<vec3_t>& lightcoords);

private:
    int                    m_nodecount; ///< increased by every CKDNode constructor
    int                    m_leafcount; ///< increased by every CKNode that is a leaf node
    int                    m_depth;     ///< set by CKNode constructor
    std::string            m_filename;

    // Spawn Point
    std::vector<spawn_point_t> m_spawnpoints; ///< Spawnpoints from level


    /// Is a triangle in front or back of the plane?
    polyplane_t TestTriangle(const int triindex, const plane_t& plane) const;

    // Rule of three
    CKDTree(const CKDTree&);
    CKDTree& operator=(const CKDTree&);
};

