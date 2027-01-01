#pragma once

#include "math/vec3.h"
#include "math/quaternion.h"
#include "math/matrix.h"
#include "BSPBIN.h"
#include <map>

#include "Model.h"
#include "ResourceManager.h"

#define MD5_GL_VERTEXINDEX_TYPE  GL_UNSIGNED_INT
typedef uint32_t md5_vertexindex_t;
#define MD5_MAX_WEIGHTS     8 ///< per vertex, same value as in skin.txt
/// Vertex in the vertex buffer
struct md5_vbo_vertex_t // if you change this, you need to change the VBO code too
{
    vec3_t v; ///< everything in the bind pose, the vertex shader moves it
    vec3_t n;
    float tu, tv;
    vec3_t t; ///< tangent
    float w; ///< value to compute bitangent vector: Bitangent = w * (Normal x Tangent)
    uint8_t  joints[MD5_MAX_WEIGHTS]; ///< the vertex moves with these joints
    uint16_t weights[MD5_MAX_WEIGHTS]; ///< 65535 = 1.0
};

/* This code is based upon the great MD5 documentation
 * and source code by David Henry */

/// Joint of the skeleton
struct md5_joint_t
{
    char name[64]; ///< e.g. "head"
    int parent; ///< index of the parent, -1 = none

    vec3_t pos; ///< position, relative to the model and not to the parent
    quaternion_t orient; ///< rotation, also relative to the model
};

/// Vertex of the file: its position is the sum of its weights
struct md5_vertex_t
{
    float u, v; ///< texture coordinates
    int start; ///< start weight index
    int count; ///< weight count

    /// Store the vertex and the normal in the bind pose.
    /// This is used for a simple normal calculation.
    vec3_t vertex; ///< in bind pose
    vec3_t normal; ///< in bind pose
    vec3_t tangent; ///< in bind pose
    vec3_t bitangent; ///< in bind pose
    float w; ///< bitangent w component -1.0f or 1.0f
};

/// Triangle of a mesh
struct md5_triangle_t
{
    int index[3]; ///< indices of the vertices
};

/// Connection between a vertex and a joint
struct md5_weight_t
{
    int joint; ///< index of the joint
    float bias; ///< influence of the joint 0..1, the sum for a vertex is 1

    vec3_t pos; ///< position of the vertex, relative to the joint
    vec3_t normal;
    vec3_t tangent;
    vec3_t bitangent;
};

/// Bounding box of a frame
struct md5_bbox_t
{
    vec3_t min;
    vec3_t max;
};

/// Part of the model with its own material
struct md5_mesh_t
{
    std::vector<md5_vertex_t>   vertices;
    std::vector<md5_triangle_t> triangles;
    std::vector<md5_weight_t>   weights;

    int num_verts = 0;
    int num_tris = 0;
    int num_weights = 0;
    int first_index = 0; ///< in the index buffer of the model

    char shader[256] = ""; ///< path of the texture
    int tex = 0; ///< color
    int texnormal = 0; ///< normal map
    int texorm = 0; ///< PBR: ambient occlusion, roughness, metalness (_orm.jpg), 0 = none
};

/// One animation, from an .md5anim file
struct md5_anim_t
{
    int num_frames = 0; ///< number of frames
    int num_joints = 0;
    int frameRate = 0; ///< frames per second
    float movespeed = 0.0f; ///< of the object, from the commandline string "speed 10"

    std::vector< std::vector<md5_joint_t> > skelFrames; ///< complete skeleton for every frame
    std::vector<md5_bbox_t> bboxes; ///< for every frame
};

/// Makes the same model look different: 4 floats each, see CShader::SetDye
struct md5_look_t
{
    /// Always the same look for the same id, so every player sees the same zombie
    static md5_look_t Create(const int id, const std::string& resource);

    float skin[4]  = {};
    float shirt[4] = {};
    float pants[4] = {};
    float dirt[4]  = {};
    bool  mirror   = false; ///< left and right are swapped
};

/// Animation state and look of one object with an MD5 model
struct md5_state_t : public model_state_t
{
    md5_state_t()
    {
        animdata = NULL;
        blendtime = 0.0f;
        blend = 0.0f;
        blendrelative = false;
        headless = false;
        woundblood = 1.0f;
    }
    md5_anim_t* animdata; ///< md5 animation data

    /// skel holds the data of the interpolated
    /// skeleton between two frames
    std::vector<md5_joint_t> skel;

    /// Smooth change to the next animation: blendtime is set by the owner of
    /// the state (in seconds, 0 = off)
    float blendtime;
    float blend; ///< time left
    /// Blend every bone relative to its parent: arms and legs keep their length. Not for
    /// the weapons, there the hands would slip off. Set it together with blendtime
    bool blendrelative;
    std::vector<md5_joint_t> blendskel; ///< skeleton at the time of the change

    bool headless; ///< draw it without the head
    std::vector<float> wounds; ///< 4 floats for each bullet hole, see CShader::SetWounds
    float woundblood; ///< amount of blood around the wounds, 1 = normal
    md5_look_t look; ///< clothes and skin
    float burnt = 0.0f; ///< 0..1, how black the fire has made it
    float heat  = 0.0f; ///< 0..1, it still glows
    float redeyes = 0.0f; ///< 0..1, a strong zombie
    float barrelglow = 0.0f; ///< 0..1, only for a weapon
    float barrellength = 0.0f, barrelradius = 0.0f; ///< of the part that glows
    void Burn(const bool burning, const float dt); ///< once per frame
};

/// Doom 3 model with a skeleton. The vertices are moved by the graphics card, the
/// skeleton is calculated by Animate.
class CModelMD5 : public CModel
{
public:
    CModelMD5();
    virtual ~CModelMD5();

    bool    Load(const char *path, CResourceManager* resman, bool loadtexture=true);
    void    Unload();

    void    Render(const model_state_t* state, const render_pass_t& pass, const matrix_t& modelview);
    void    RenderNormals(const model_state_t* state, const matrix_t& mvp);
    void    Animate(model_state_t* state, const float dt) const;
    void    SetAnimation(model_state_t* state, const animation_t animation) const;
    float   GetAnimationTime(const animation_t animation) const; ///< time in sec. for the animation
    bool    HasAnimation(const animation_t animation) const { return m_animations.count(animation) > 0; }
    float   GetMoveSpeed(const animation_t animation) const;

    float   GetTime(const model_state_t* state) const;
    void    Seek(model_state_t* state, const float time) const;

    float   GetSphere() const { return 2.0f; } ///< the same for every model, see CObj::SetRadius for another value

    /// A bullet has hit the model: leave a hole. The ray is relative to the feet, like
    /// the hit box. If it just misses the model, the nearest place is used (force)
    /// or nothing happens.
    bool    AddWound(md5_state_t* state, const vec3_t& start, const vec3_t& dir, const bool force) const;

    int     FindJoint(const char* name) const; ///< -1: there is none
    /// Position of a joint. Returns false if there is no joint with this name
    bool    GetJoint(const md5_state_t* state, const char* name, vec3_t* pos) const;
    /// The models of the weapons are made for the first person: x is right, y up
    /// and -z forward, the eye is at the origin. In the hand of another player,
    /// only the weapon is drawn, without the arms.
    void    RenderWeapon(const render_pass_t& pass, const matrix_t& modelview);
    /// Size of the weapon without the arms
    void    GetWeaponBounds(vec3_t* min, vec3_t* max) const { *min = m_weaponmin; *max = m_weaponmax; }
    bool    GetGrip(vec3_t* pos) const; ///< the right hand
    /// Place and orientation of a joint in the first frame of the idle animation:
    /// from its own coordinates (before the animation) to the ones of the model.
    /// state: the current animation instead of the idle one
    bool    GetIdleMatrix(const char* joint, matrix_t* matrix, const md5_state_t* state=NULL) const;
    bool    GetMuzzle(const md5_state_t* state, vec3_t* pos) const; ///< state NULL: like RenderWeapon

private:
    bool    ReadAnimation(const animation_t animation, const std::string filepath); ///< animation = "run", "idle", "walk" etc.
    md5_anim_t* GetAnimation(const animation_t animation, bool createnew); ///< Get md5_anim_t associated with animation string or create a new one
    md5_anim_t* GetAnimation(const animation_t animation) const; ///< const version
    matrix_t GetLocalMatrix(const md5_state_t* state=NULL) const; ///< from the MD5 coordinate system to the lynx one
    void    PrepareBindPoseNormals(md5_mesh_t *mesh); ///< calculate normal vectors in model bind pose, so the can be used later
    /// Movement of every joint since the bind pose: three rows of 4 floats
    void    GetSkinMatrices(const std::vector<md5_joint_t>& skeleton, std::vector<float>* rows) const;
    /// Joints and weights of a vertex for the vertex buffer
    static void GetSkinWeights(const md5_mesh_t& mesh, const md5_vertex_t& vertex, md5_vbo_vertex_t* v);
    /// Draw the model with this skeleton
    void    RenderMeshes(const std::vector<md5_joint_t>& skeleton, const render_pass_t& pass,
                         const matrix_t& modelview, const bool weapononly, const md5_state_t* state=NULL);
    /// false: this mesh is an arm
    static bool IsWeaponMesh(const md5_mesh_t& mesh);
    /// First frame of the idle animation
    const std::vector<md5_joint_t>& GetIdleSkeleton() const;
    /// Position of a vertex for this skeleton
    vec3_t  GetVertex(const md5_mesh_t& mesh, const int vertex, const std::vector<md5_joint_t>& skeleton) const;
    void    FindMuzzle(); ///< and the bounds of the weapon
    /// Send all meshes to the graphics card
    bool    CreateVertexBuffer();
    void    DeallocVertexBuffer();

    std::vector<md5_joint_t> m_baseSkel; ///< skeleton of the bind pose
    std::vector<md5_mesh_t>  m_meshes; ///< all meshes
    int     m_num_joints;
    int     m_num_meshes;
    unsigned int m_closeup; ///< tiled materials of a zombie, see closeup.txt. 0 = none

    std::vector<std::pair<int, int> > m_muzzle; ///< vertices at the end of the barrel: mesh, index
    vec3_t m_bindmuzzle; ///< the same place before the animation

    vec3_t  m_weaponmin, m_weaponmax; ///< without the arms, see RenderWeapon

    /// Vertex buffer objects with all meshes. They never change
    unsigned int m_vao;
    unsigned int m_vbo;
    unsigned int m_vboindex;
    std::vector<float> m_skin; ///< for GetSkinMatrices, without a new allocation every time

    /// Animation map. Link between the lynx animation id and the raw animation
    /// data
    std::map<animation_t, md5_anim_t*> m_animations;


    // Rule of three
    CModelMD5(const CModelMD5&);
    CModelMD5& operator=(const CModelMD5&);
};

