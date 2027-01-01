#include "lynx.h"
#include "math/vec3.h"
#include "ModelMD5.h"
#include <tuple>
#include <stdio.h>
#include <string.h>
#include <algorithm> // std::max
#include <GL/glew.h>
#include <stddef.h>
#include "Shader.h"
#include "Draw.h"
#include "Files.h"

#define SAMPLE_GLOW         0.45f
#define MD5_SCALE                (1.0f)   // scale while loading
#define MD5_SCALE_F              (0.055f) // scale while rendering
#define WOUND_RADIUS             (0.8f)   // of a bullet hole, 2 cm. Like the others in MD5 coordinates
#define WOUND_MAX_DIST           (25.0f)  // 60 cm between the bullet and the model
#define NECK_WOUND               (2.6f)
#define BURN_BLACK_TIME          (3.0f)   // in [s], a burning body gets black
#define BURN_COOL_TIME           (14.0f)
#define MD5_RESET_BASE_POSITION           // keep the model base position at
                                          // ( 0,0,0 ) during the animation

/* Animation Joint info */
struct joint_info_t
{
    char name[64];
    int parent;
    int flags;
    int startIndex;
};

/* Animation Base frame joint */
struct baseframe_joint_t
{
    vec3_t pos;
    quaternion_t orient;
};

CModelMD5::CModelMD5(void)
{
    m_num_joints = 0;
    m_num_meshes = 0;
    m_closeup = 0;
    m_vao = 0;
    m_vbo = 0;
    m_vboindex = 0;
}

CModelMD5::~CModelMD5(void)
{
    Unload();
}

void CModelMD5::Unload()
{
    DeallocVertexBuffer();

    m_meshes.clear();
    m_baseSkel.clear();

    m_num_joints = 0;
    m_num_meshes = 0;
    m_closeup = 0;

    // Delete animations
    std::map<animation_t, md5_anim_t*>::iterator animiter;
    for(animiter=m_animations.begin();animiter!=m_animations.end();++animiter)
        delete (*animiter).second;
    m_animations.clear();
}

// The strongest joints of a vertex, together they are exactly 1.0
void CModelMD5::GetSkinWeights(const md5_mesh_t& mesh, const md5_vertex_t& vertex, md5_vbo_vertex_t* v)
{
    std::vector<std::pair<float, int> > weights; // bias, joint
    for(int i=0;i<vertex.count;i++)
        weights.push_back(std::make_pair(mesh.weights[vertex.start + i].bias, mesh.weights[vertex.start + i].joint));
    std::sort(weights.rbegin(), weights.rend());
    if(weights.size() > MD5_MAX_WEIGHTS)
        weights.resize(MD5_MAX_WEIGHTS);
    float sum = 0.0f;
    for(const auto& weight : weights)
        sum += weight.first;

    int left = 65535;
    for(size_t i=0;i<MD5_MAX_WEIGHTS;i++)
    {
        const bool used = i < weights.size() && sum > 0.0f;
        v->joints[i] = used ? (uint8_t)weights[i].second : 0;
        v->weights[i] = used ? (uint16_t)std::max(0.0f, std::min(65535.0f*weights[i].first/sum + 0.5f, (float)left)) : 0;
        left -= v->weights[i];
    }
    v->weights[0] += (uint16_t)left; // rounding
}

bool CModelMD5::CreateVertexBuffer()
{
    if(m_num_joints > MAX_JOINTS)
    {
        fprintf(stderr, "MD5: too many joints: %i, maximum: %i\n", m_num_joints, MAX_JOINTS);
        return false;
    }

    std::vector<md5_vbo_vertex_t> vertices;
    std::vector<md5_vertexindex_t> indices;
    for(md5_mesh_t& mesh : m_meshes)
    {
        const md5_vertexindex_t first = (md5_vertexindex_t)vertices.size();
        mesh.first_index = (int)indices.size();
        for(const md5_triangle_t& triangle : mesh.triangles)
            for(const int index : triangle.index)
                indices.push_back(first + index);
        for(const md5_vertex_t& vertex : mesh.vertices)
        {
            md5_vbo_vertex_t v;
            v.v = vertex.vertex;
            v.n = vertex.normal;
            v.tu = vertex.u;
            v.tv = vertex.v;
            // Gram-Schmidt
            v.t = vertex.tangent - vertex.normal*(vertex.normal*vertex.tangent);
            v.t = v.t.IsNullEpsilon() ? vec3_t::yAxis : v.t.Normalized();
            v.w = vertex.w;
            GetSkinWeights(mesh, vertex, &v);
            vertices.push_back(v);
        }
    }

    while(glGetError() != GL_NO_ERROR) {} // we only want to know about our own errors

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glGenBuffers(1, &m_vboindex);

    // The vertex array object remembers the index buffer and the layout.
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_vboindex);

    glBufferData(GL_ARRAY_BUFFER, sizeof(md5_vbo_vertex_t)*vertices.size(), vertices.data(), GL_STATIC_DRAW);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(md5_vertexindex_t)*indices.size(), indices.data(), GL_STATIC_DRAW);

    const int stride = sizeof(md5_vbo_vertex_t);
    glEnableVertexAttribArray(SHADER_ATTRIB_POSITION);
    glVertexAttribPointer(SHADER_ATTRIB_POSITION, 3, GL_FLOAT, GL_FALSE, stride,
                          BUFFER_OFFSET(offsetof(md5_vbo_vertex_t, v)));
    glEnableVertexAttribArray(SHADER_ATTRIB_NORMAL);
    glVertexAttribPointer(SHADER_ATTRIB_NORMAL, 3, GL_FLOAT, GL_FALSE, stride,
                          BUFFER_OFFSET(offsetof(md5_vbo_vertex_t, n)));
    glEnableVertexAttribArray(SHADER_ATTRIB_TEXCOORD);
    glVertexAttribPointer(SHADER_ATTRIB_TEXCOORD, 2, GL_FLOAT, GL_FALSE, stride,
                          BUFFER_OFFSET(offsetof(md5_vbo_vertex_t, tu)));
    glEnableVertexAttribArray(SHADER_ATTRIB_TANGENT); // tangent and w
    glVertexAttribPointer(SHADER_ATTRIB_TANGENT, 4, GL_FLOAT, GL_FALSE, stride,
                          BUFFER_OFFSET(offsetof(md5_vbo_vertex_t, t)));
    for(int i=0;i<MD5_MAX_WEIGHTS/4;i++)
    {
        glEnableVertexAttribArray(SHADER_ATTRIB_JOINTS + i);
        glVertexAttribIPointer(SHADER_ATTRIB_JOINTS + i, 4, GL_UNSIGNED_BYTE, stride,
                               BUFFER_OFFSET(offsetof(md5_vbo_vertex_t, joints) + 4*i));
        glEnableVertexAttribArray(SHADER_ATTRIB_WEIGHTS + i);
        glVertexAttribPointer(SHADER_ATTRIB_WEIGHTS + i, 4, GL_UNSIGNED_SHORT, GL_TRUE, stride,
                              BUFFER_OFFSET(offsetof(md5_vbo_vertex_t, weights) + 4*sizeof(uint16_t)*i));
    }

    glBindVertexArray(0); // before the index buffer, otherwise the VAO would lose it
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

    const int errcode = glGetError();
    if(errcode != GL_NO_ERROR)
    {
        fprintf(stderr, "MD5: Failed to create the vertex buffer: %i\n", errcode);
        return false;
    }
    return true;
}

void CModelMD5::DeallocVertexBuffer()
{
    if(m_vao > 0)
    {
        glDeleteVertexArrays(1, &m_vao);
        m_vao = 0;
    }

    if(m_vbo > 0)
    {
        glDeleteBuffers(1, &m_vbo);
        m_vbo = 0;
    }

    if(m_vboindex > 0)
    {
        glDeleteBuffers(1, &m_vboindex);
        m_vboindex = 0;
    }

}

matrix_t CModelMD5::GetLocalMatrix(const md5_state_t* state) const
{
    matrix_t scale, roty, rotx;
    scale.SetScale(MD5_SCALE_F);
    roty.SetRotationY(90.0f);
    rotx.SetRotationX(-90.0f);
    if(state && state->look.mirror)
    {
        const matrix_t mirror(1.0f,  0.0f, 0.0f, 0.0f,
                              0.0f, -1.0f, 0.0f, 0.0f,
                              0.0f,  0.0f, 1.0f, 0.0f,
                              0.0f,  0.0f, 0.0f, 1.0f);
        return scale * roty * rotx * mirror;
    }
    return scale * roty * rotx;
}

void CModelMD5::Render(const model_state_t* mstate, const render_pass_t& pass, const matrix_t& modelview)
{
    const md5_state_t* state = (const md5_state_t*)mstate;
    // static md5s have no animation
    RenderMeshes(state->animdata ? state->skel : m_baseSkel, pass, modelview, false, state);
}

void CModelMD5::RenderWeapon(const render_pass_t& pass, const matrix_t& modelview)
{
    RenderMeshes(GetIdleSkeleton(), pass, modelview, true);
}

md5_look_t md5_look_t::Create(const int id, const std::string& resource)
{
    static const float skins[][3] = {
        {0.45f, 0.37f, 0.30f}, {0.42f, 0.45f, 0.37f}, {0.36f, 0.36f, 0.39f}, {0.43f, 0.39f, 0.32f},
        {0.27f, 0.19f, 0.14f}, {0.40f, 0.30f, 0.32f}, {0.33f, 0.39f, 0.36f} };
    static const float shirts[][3] = {
        {0.15f, 0.19f, 0.26f}, {0.40f, 0.34f, 0.20f}, {0.42f, 0.41f, 0.38f}, {0.24f, 0.10f, 0.06f}, {0.10f, 0.10f, 0.11f},
        {0.17f, 0.24f, 0.14f}, {0.28f, 0.29f, 0.31f}, {0.38f, 0.22f, 0.08f}, {0.16f, 0.23f, 0.22f}, {0.21f, 0.16f, 0.20f} };
    static const float pants[][3] = {
        {0.15f, 0.18f, 0.24f}, {0.09f, 0.09f, 0.10f}, {0.26f, 0.21f, 0.14f}, {0.20f, 0.20f, 0.21f}, {0.17f, 0.18f, 0.11f},
        {0.19f, 0.12f, 0.08f} };

    // The ids are consecutive numbers
    uint32_t seed = (uint32_t)id*2654435761u ^ 0x5bd1e995u;
    const auto next = [&seed]() { // xorshift
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return seed;
    };
    const auto random = [&next](const float a, const float b) { return a + (b - a)*(float)(next() % 1000)/999.0f; };
    const auto set = [&random](float* out, const float* color, const float strength) {
        const float bright = random(0.8f, 1.2f);
        for(int i=0;i<3;i++)
            out[i] = color[i]*bright;
        out[3] = strength;
    };
    next();
    md5_look_t look;
    const bool burnt = resource.find("burnt") != std::string::npos; // stays black
    set(look.skin, skins[next() % (sizeof(skins)/sizeof(skins[0]))], burnt ? 0.0f : 0.75f);
    set(look.shirt, shirts[next() % (sizeof(shirts)/sizeof(shirts[0]))], burnt ? 0.0f : 0.9f);
    set(look.pants, pants[next() % (sizeof(pants)/sizeof(pants[0]))], burnt ? 0.0f : 0.9f);
    for(int i=0;i<3;i++)
        look.dirt[i] = random(0.0f, 40.0f);
    look.dirt[3] = random(0.4f, 1.0f);
    look.mirror = next() % 2 == 1; // not every head hangs to the same side
    return look;
}

void md5_state_t::Burn(const bool burning, const float dt)
{
    if(burning)
        burnt = std::min(1.0f, burnt + dt/BURN_BLACK_TIME);
    heat = burning ? burnt : std::max(0.0f, heat - dt/BURN_COOL_TIME);
}

void CModelMD5::RenderMeshes(const std::vector<md5_joint_t>& skeleton, const render_pass_t& pass,
                             const matrix_t& modelview, const bool weapononly, const md5_state_t* state)
{
    pass.shader->Bind();
    pass.shader->SetModelView(modelview * GetLocalMatrix(state));
    if(state && state->look.mirror)
        glFrontFace(GL_CW); // the triangles are turned around too

    GetSkinMatrices(skeleton, &m_skin);
    if(state && (state->headless || !state->wounds.empty()))
    {
        std::vector<float> wounds = state->wounds;
        const int head = state->headless ? FindJoint("head") : -1;
        if(head >= 0)
        {
            // Everything that belongs to the head shrinks to a point in the neck.
            // Not to zero, or there is no normal vector any more.
            const vec3_t& joint = m_baseSkel[head].pos;
            for(int row=0;row<3;row++)
            {
                float* f = &m_skin[12*head + 4*row];
                const float pos = f[0]*joint.x + f[1]*joint.y + f[2]*joint.z + f[3];
                for(int i=0;i<3;i++)
                    f[i] *= 0.02f;
                f[3] = pos - (f[0]*joint.x + f[1]*joint.y + f[2]*joint.z);
            }
            wounds.insert(wounds.end(), { joint.x, joint.y, joint.z, NECK_WOUND });
        }
        pass.shader->SetWounds(wounds.data(), (int)wounds.size()/4, state->woundblood);
    }
    const bool dyed = state && state->look.dirt[3] > 0.0f;
    if(dyed)
        pass.shader->SetDirt(state->look.dirt);
    if(state && state->burnt > 0.0f)
        pass.shader->SetBurnt(state->burnt, state->heat);
    if(dyed && m_closeup)
    {
        glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_MATERIALS);
        glBindTexture(GL_TEXTURE_2D_ARRAY, m_closeup);
    }
    if(state && state->redeyes > 0.0f)
        pass.shader->SetRedEyes(state->redeyes);
    pass.shader->SetSkeleton(m_skin.data(), m_num_joints);
    glBindVertexArray(m_vao);

    /* Draw each mesh of the model */
    for(int i = 0; i < m_num_meshes; ++i)
    {
        if(weapononly && !IsWeaponMesh(m_meshes[i]))
            continue;
        glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_NORMAL);
        glBindTexture(GL_TEXTURE_2D, m_meshes[i].texnormal);

        glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DIFFUSE);
        glBindTexture(GL_TEXTURE_2D, m_meshes[i].tex);

        // The liquid of the virus sample is visible in the dark
        pass.shader->SetMaterial(m_meshes[i].texorm != 0, 1.0f, strstr(m_meshes[i].shader, "sample") ? SAMPLE_GLOW : 0.0f);
        if(state && state->barrelglow > 0.0f) // not the hands
            pass.shader->SetBarrel(m_bindmuzzle, IsWeaponMesh(m_meshes[i]) ? state->barrelglow : 0.0f,
                                   state->barrellength, state->barrelradius);
        if(dyed)
        {
            const bool cloth = strstr(m_meshes[i].shader, "outfit") != NULL;
            if(m_closeup)
            {
                const bool black = strstr(m_meshes[i].shader, "burnt") != NULL;
                pass.shader->SetCloseUp(black ? ZOMBIE_BURNT : (cloth ? ZOMBIE_CLOTH : ZOMBIE_SKIN));
            }
            pass.shader->SetDye(cloth ? state->look.shirt : state->look.skin, cloth ? state->look.pants : state->look.skin);
        }
        if(m_meshes[i].texorm)
        {
            glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_ORM);
            glBindTexture(GL_TEXTURE_2D, m_meshes[i].texorm);
        }

        glDrawElements(GL_TRIANGLES,
                       m_meshes[i].num_tris*3,
                       MD5_GL_VERTEXINDEX_TYPE,
                       BUFFER_OFFSET(m_meshes[i].first_index*sizeof(md5_vertexindex_t)));
    }
    glFrontFace(GL_CCW);
    pass.shader->SetSkeleton(NULL, 0);
    pass.shader->SetWounds(NULL, 0, 0.0f);
    if(dyed)
    {
        const md5_look_t none;
        pass.shader->SetCloseUp(-1);
        pass.shader->SetDye(none.skin, none.skin);
        pass.shader->SetDirt(none.dirt);
    }
    pass.shader->SetBurnt(0.0f, 0.0f);
    pass.shader->SetRedEyes(0.0f);
    pass.shader->SetBarrel(vec3_t::origin, 0.0f, 1.0f, 1.0f);
    pass.shader->SetMaterial(false, 1.0f, 0.0f);

    glBindVertexArray(0);
}

// Not the arms
bool CModelMD5::IsWeaponMesh(const md5_mesh_t& mesh)
{
    return strstr(mesh.shader, "/arm") == NULL;
}

const std::vector<md5_joint_t>& CModelMD5::GetIdleSkeleton() const
{
    const auto iter = m_animations.find(ANIMATION_IDLE);
    return iter == m_animations.end() || (*iter).second->skelFrames.empty() ? m_baseSkel : (*iter).second->skelFrames[0];
}

vec3_t CModelMD5::GetVertex(const md5_mesh_t& mesh, const int vertex, const std::vector<md5_joint_t>& skeleton) const
{
    const md5_vertex_t& v = mesh.vertices[vertex];
    vec3_t pos;
    for(int i=0;i<v.count;i++)
    {
        const md5_weight_t& weight = mesh.weights[v.start + i];
        const md5_joint_t& joint = skeleton[weight.joint];
        pos += (joint.pos + joint.orient.Vec3Multiply(weight.pos)) * weight.bias;
    }
    return pos;
}

// The end of the barrel is the part that is the most distant one (x is forward)
void CModelMD5::FindMuzzle()
{
    const std::vector<md5_joint_t>& skeleton = GetIdleSkeleton();
    m_muzzle.clear();
    float front = -1e6f;
    bool first = true;
    for(int pass=0;pass<2;pass++)
        for(int i=0;i<m_num_meshes;i++)
            for(int j=0;j<m_meshes[i].num_verts && IsWeaponMesh(m_meshes[i]);j++)
            {
                const float x = GetVertex(m_meshes[i], j, skeleton).x;
                if(pass == 0)
                {
                    front = std::max(front, x);
                    vec3_t pos = GetVertex(m_meshes[i], j, skeleton);
                    GetLocalMatrix().MultiplyVec3Fast(&pos, &pos);
                    for(int k=0;k<3;k++)
                    {
                        m_weaponmin[k] = first ? pos[k] : std::min(m_weaponmin[k], pos[k]);
                        m_weaponmax[k] = first ? pos[k] : std::max(m_weaponmax[k], pos[k]);
                    }
                    first = false;
                }
                else if(x > front - 0.5f)
                    m_muzzle.push_back(std::make_pair(i, j));
            }
    m_bindmuzzle = vec3_t::origin;
    for(const auto& vertex : m_muzzle)
        m_bindmuzzle += GetVertex(m_meshes[vertex.first], vertex.second, m_baseSkel)*(1.0f/m_muzzle.size());
}

bool CModelMD5::GetMuzzle(const md5_state_t* state, vec3_t* pos) const
{
    const std::vector<md5_joint_t>& skeleton = state && state->animdata ? state->skel : GetIdleSkeleton();
    if(m_muzzle.empty())
        return false;
    vec3_t sum;
    for(const auto& vertex : m_muzzle)
        sum += GetVertex(m_meshes[vertex.first], vertex.second, skeleton);
    sum = sum * (1.0f/m_muzzle.size());
    GetLocalMatrix().MultiplyVec3Fast(pos, &sum);
    return true;
}

bool CModelMD5::GetIdleMatrix(const char* name, matrix_t* matrix, const md5_state_t* state) const
{
    const int index = FindJoint(name);
    const std::vector<md5_joint_t>& skeleton = state && !state->skel.empty() ? state->skel : GetIdleSkeleton();
    if(index < 0 || index >= (int)skeleton.size())
        return false;
    const md5_joint_t& joint = skeleton[index];
    const md5_joint_t& base = m_baseSkel[index];
    matrix_t pos, rot, tojoint;
    pos.SetTranslation(joint.pos.x, joint.pos.y, joint.pos.z);
    joint.orient.ToMatrix(rot);
    tojoint.SetTranslation(-base.pos.x, -base.pos.y, -base.pos.z);
    *matrix = GetLocalMatrix(state) * pos * rot * tojoint;
    return true;
}

// The names have quotes in the file
static bool IsJoint(const md5_joint_t& joint, const char* name)
{
    const char* start = joint.name + (joint.name[0] == '"');
    const size_t length = strlen(name);
    return strncmp(start, name, length) == 0 && (start[length] == 0 || start[length] == '"');
}

int CModelMD5::FindJoint(const char* name) const
{
    for(size_t i=0;i<m_baseSkel.size();i++)
        if(IsJoint(m_baseSkel[i], name))
            return (int)i;
    return -1;
}

bool CModelMD5::AddWound(md5_state_t* state, const vec3_t& start, const vec3_t& dir, const bool force) const
{
    // To the MD5 coordinate system. The matrix has a rotation and a scale factor
    vec3_t s, d;
    const vec3_t axes[3] = { vec3_t::xAxis, vec3_t::yAxis, vec3_t::zAxis };
    for(int i=0;i<3;i++)
    {
        vec3_t axis;
        GetLocalMatrix(state).MultiplyVec3Fast(&axis, &axes[i]);
        s[i] = (axis*start)/(MD5_SCALE_F*MD5_SCALE_F);
        d[i] = (axis*dir)/MD5_SCALE_F;
    }
    d.Normalize();

    const std::vector<md5_joint_t>& skeleton = state->animdata ? state->skel : m_baseSkel;
    float best = 1e6f, nearest = WOUND_MAX_DIST*WOUND_MAX_DIST;
    vec3_t wound, nearwound; // in the bind pose
    std::vector<vec3_t> pos;
    for(const md5_mesh_t& mesh : m_meshes)
    {
        pos.resize(mesh.num_verts);
        for(int i=0;i<mesh.num_verts;i++)
        {
            pos[i] = GetVertex(mesh, i, skeleton);
            const vec3_t diff = pos[i] - s;
            const float along = std::max(diff*d, 0.0f);
            const float dist = (diff - d*along).AbsSquared();
            if(dist < nearest)
            {
                nearest = dist;
                nearwound = mesh.vertices[i].vertex;
            }
        }
        for(const md5_triangle_t& triangle : mesh.triangles)
        {
            const vec3_t& a = pos[triangle.index[0]];
            const vec3_t ab = pos[triangle.index[1]] - a, ac = pos[triangle.index[2]] - a;
            const vec3_t p = d ^ ac;
            const float det = ab*p;
            if(fabsf(det) < 1e-9f)
                continue;
            const vec3_t sa = s - a;
            const float u = (sa*p)/det;
            const vec3_t q = sa ^ ab;
            const float v = (d*q)/det;
            const float t = (ac*q)/det;
            if(u < 0.0f || v < 0.0f || u + v > 1.0f || t < 0.0f || t >= best)
                continue;
            best = t;
            wound = mesh.vertices[triangle.index[0]].vertex*(1.0f - u - v) +
                    mesh.vertices[triangle.index[1]].vertex*u +
                    mesh.vertices[triangle.index[2]].vertex*v;
        }
    }
    if(best >= 1e6f)
    {
        if(!force || nearest >= WOUND_MAX_DIST*WOUND_MAX_DIST)
            return false;
        wound = nearwound;
    }
    if(state->wounds.size() >= 4*MAX_WOUNDS) // the oldest one
        state->wounds.erase(state->wounds.begin(), state->wounds.begin() + 4);
    state->wounds.insert(state->wounds.end(), { wound.x, wound.y, wound.z, WOUND_RADIUS });
    return true;
}

bool CModelMD5::GetGrip(vec3_t* pos) const
{
    for(size_t i=0;i<m_baseSkel.size();i++)
        if(IsJoint(m_baseSkel[i], "RW"))
        {
            GetLocalMatrix().MultiplyVec3Fast(pos, &GetIdleSkeleton()[i].pos);
            return true;
        }
    return false;
}

bool CModelMD5::GetJoint(const md5_state_t* state, const char* name, vec3_t* pos) const
{
    const std::vector<md5_joint_t>& skeleton = state->animdata ? state->skel : m_baseSkel;
    for(size_t i=0;i<m_baseSkel.size();i++)
        if(IsJoint(m_baseSkel[i], name))
        {
            GetLocalMatrix(state).MultiplyVec3Fast(pos, &skeleton[i].pos);
            return true;
        }
    return false;
}

void CModelMD5::RenderNormals(const model_state_t* mstate, const matrix_t& mvp)
{
    const md5_state_t* state = (const md5_state_t*)mstate;
    const std::vector<md5_joint_t>& skeleton = state->animdata ? state->skel : m_baseSkel;
    const float nscale = 0.25f;

    for(const md5_mesh_t& mesh : m_meshes)
        for(int i=0;i<mesh.num_verts;i++)
        {
            const vec3_t pos = GetVertex(mesh, i, skeleton);
            vec3_t n, t;
            for(int j=0;j<mesh.vertices[i].count;j++)
            {
                const md5_weight_t& weight = mesh.weights[mesh.vertices[i].start + j];
                n += skeleton[weight.joint].orient.Vec3Multiply(weight.normal) * weight.bias;
                t += skeleton[weight.joint].orient.Vec3Multiply(weight.tangent) * weight.bias;
            }
            CDraw::AddLine(pos, pos + nscale*n, vec3_t(1.0f, 0.0f, 0.0f));
            CDraw::AddLine(pos, pos + nscale*t, vec3_t(0.0f, 1.0f, 0.0f));
            CDraw::AddLine(pos, pos + nscale*mesh.vertices[i].w*vec3_t::cross(n, t), vec3_t(1.0f, 0.0f, 1.0f));
        }
    CDraw::SetMatrix(mvp * GetLocalMatrix());
    CDraw::FlushLines();
}

/// Position and rotation of every joint relative to its parent
static void MakeRelative(std::vector<md5_joint_t>& skel)
{
    for(int i = (int)skel.size()-1; i >= 0; i--) // parents come before their children
    {
        if(skel[i].parent < 0)
            continue;
        const md5_joint_t& parent = skel[skel[i].parent];
        const quaternion_t inverse = parent.orient.Inverse();
        skel[i].pos = inverse.Vec3Multiply(skel[i].pos - parent.pos);
        skel[i].orient = inverse * skel[i].orient;
    }
}

void CModelMD5::Animate(model_state_t* mstate, const float dt) const
{
    md5_state_t* state = (md5_state_t*)mstate;

    if(state->animdata == NULL)
        return;

    const md5_joint_t* skelA = &(state->animdata->skelFrames[state->curr_frame])[0];
    const md5_joint_t* skelB = &(state->animdata->skelFrames[state->next_frame])[0];
    const int num_joints = state->animdata->num_joints;
    const float interp = state->time * state->animdata->frameRate;
    int i;
    assert(interp >= 0.0f && interp <= 1.0f);
    assert((int)state->skel.size() == num_joints);

    for(i = 0; i < num_joints; i++)
    {
        /* Copy parent index */
        state->skel[i].parent = skelA[i].parent;

        /* Linear interpolation for position */
        state->skel[i].pos.x = skelA[i].pos.x + interp * (skelB[i].pos.x - skelA[i].pos.x);
        state->skel[i].pos.y = skelA[i].pos.y + interp * (skelB[i].pos.y - skelA[i].pos.y);
        state->skel[i].pos.z = skelA[i].pos.z + interp * (skelB[i].pos.z - skelA[i].pos.z);

        /* Spherical linear interpolation for orientation */
        quaternion_t::Slerp(&state->skel[i].orient, skelA[i].orient, skelB[i].orient, interp);
    }

    if(state->blend > 0.0f && (int)state->blendskel.size() == num_joints)
    {
        float f = std::min(state->blend / state->blendtime, 1.0f); // 1 = old skeleton
        f = f*f*(3.0f - 2.0f*f);
        if(state->blendrelative)
            MakeRelative(state->skel);
        for(i = 0; i < num_joints; i++)
        {
            md5_joint_t& joint = state->skel[i];
            const quaternion_t orient = joint.orient;
            const quaternion_t& old = state->blendskel[i].orient;
            // More than 106 degrees apart: the drum of the grenade launcher, that has
            // turned to the next chamber. It must not turn back
            if(!state->blendrelative &&
               fabsf(orient.x*old.x + orient.y*old.y + orient.z*old.z + orient.w*old.w) < 0.6f)
                continue;
            joint.pos += f*(state->blendskel[i].pos - joint.pos);
            quaternion_t::Slerp(&joint.orient, orient, old, f);
            if(state->blendrelative && joint.parent >= 0) // the parent is always done before
            {
                const md5_joint_t& parent = state->skel[joint.parent];
                joint.pos = parent.pos + parent.orient.Vec3Multiply(joint.pos);
                joint.orient = parent.orient * joint.orient;
                joint.orient.Normalize();
            }
        }
        state->blend -= dt;
    }

    assert(state->animdata->frameRate > 0);

    const float frametime = 1.0f/state->animdata->frameRate;
    state->time += dt;
    while(state->time >= frametime)
    {
        state->time = state->time - frametime;
        assert(state->time >= 0.0f);

        if(CModel::GetNextAnimation(state->animation) == ANIMATION_NONE) // not a loop, stay at the end
        {
            state->curr_frame = state->next_frame;
            if(state->next_frame < state->animdata->num_frames-1)
            {
                state->next_frame++;
                continue;
            }
            state->time = 0.0f;
            state->play_count = 1;
            break;
        }

        // the last frame is the same as the first one
        const int maxFrames = std::max(state->animdata->num_frames-1, 1);
        state->curr_frame = ((state->curr_frame+1) % maxFrames);
        state->next_frame = ((state->next_frame+1) % maxFrames);
        if(state->next_frame < state->curr_frame) // one loop is finished
        {
            const animation_t next_anim = CModel::GetNextAnimation(state->animation);
            state->play_count++;
            if(next_anim != state->animation)
                SetAnimation(mstate, next_anim);
        }
    }
}

float CModelMD5::GetTime(const model_state_t* mstate) const
{
    const md5_state_t* state = (const md5_state_t*)mstate;
    return state->animdata ? (float)state->curr_frame/state->animdata->frameRate + state->time : 0.0f;
}

void CModelMD5::Seek(model_state_t* mstate, const float time) const
{
    md5_state_t* state = (md5_state_t*)mstate;
    if(!state->animdata)
        return;
    const float frame = std::max(0.0f, time*state->animdata->frameRate);
    const int last = state->animdata->num_frames - 1;
    state->curr_frame = std::min((int)frame, last);
    state->next_frame = std::min(state->curr_frame + 1, last);
    state->time = state->curr_frame < last ? (frame - state->curr_frame)/state->animdata->frameRate : 0.0f;
    Animate(state, 0.0f);
}

void CModelMD5::SetAnimation(model_state_t* mstate, const animation_t animation) const
{
    md5_state_t* state = (md5_state_t*)mstate;

    if(state->animation == animation)
        return;

    state->curr_frame = 0;
    state->next_frame = 1;
    state->animation = animation;
    state->animdata = GetAnimation(animation);
    state->time = 0.0f;
    state->play_count = 0;
    assert((animation != ANIMATION_NONE) ? (state->animdata!=NULL) : 1);
    if(!state->animdata)
        return;
    state->blend = 0.0f;
    if(state->skel.size() != (size_t)state->animdata->num_joints)
        state->skel.resize(state->animdata->num_joints);
    else if(state->blendtime > 0.0f)
    {
        state->blendskel = state->skel;
        if(state->blendrelative)
            MakeRelative(state->blendskel);
        state->blend = state->blendtime;
    }
    Animate(state, 0.0f);
}

float CModelMD5::GetMoveSpeed(const animation_t animation) const
{
    const auto iter = m_animations.find(animation);
    return iter == m_animations.end() ? 0.0f : (*iter).second->movespeed;
}

float CModelMD5::GetAnimationTime(const animation_t animation) const
{
    const md5_anim_t* anim = GetAnimation(animation);
    if(!anim)
    {
        assert(0);
        fprintf(stderr, "GetAnimationTime: Animation not found\n");
        return 0.0f;
    }

    if(anim->frameRate == 0.0f)
        return 0.0f;
    return (float)anim->num_frames / (float)anim->frameRate;
}

static void md5_calculate_tangent(const md5_vertex_t& v0,
                                  const md5_vertex_t& v1,
                                  const md5_vertex_t& v2,
                                  vec3_t& facenormal,
                                  vec3_t& tangent,
                                  vec3_t& bitangent)
{
    const vec3_t& p0 = v0.vertex;
    const vec3_t& p1 = v1.vertex;
    const vec3_t& p2 = v2.vertex;
    const float s1 = v1.u - v0.u;
    const float s2 = v2.u - v0.u;
    const float t1 = v1.v - v0.v;
    const float t2 = v2.v - v0.v;
    const float det = s1*t2 - s2*t1;
    const vec3_t Q1(p1 - p0);
    const vec3_t Q2(p2 - p0);
    facenormal = Q1^Q2; // valid even without usable texture coordinates
    if(fabsf(det) <= lynxmath::EPSILON)
    {
        //fprintf(stderr, "Warning: Unable to compute tangent + bitangent\n");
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

// Calculate the vertex position and the
// normals in the bind pose (baseSkel)
void CModelMD5::PrepareBindPoseNormals(md5_mesh_t *mesh)
{
    int i, j;
    vec3_t wv;

    /* Setup vertices */
    for(i = 0; i < mesh->num_verts; ++i)
    {
        vec3_t finalVertex(0.0f, 0.0f, 0.0f);

        /* Calculate final vertex to draw with weights */
        for(j = 0; j < mesh->vertices[i].count; ++j)
        {
            assert(mesh->vertices[i].start + j < (int)mesh->weights.size());
            const md5_weight_t *weight = &mesh->weights[mesh->vertices[i].start + j];
            assert(weight->joint < (int)m_baseSkel.size());
            const md5_joint_t *joint = &m_baseSkel[weight->joint];

            /* Calculate transformed vertex for this weight */
            wv = joint->orient.Vec3Multiply(weight->pos);

            /* The sum of all weight->bias should be 1.0 */
            finalVertex += (joint->pos + wv) * weight->bias;
        }

        mesh->vertices[i].vertex = finalVertex;
    }

    // Compute the vertex normals in the mesh's bind pose
    vec3_t normal, tangent, bitangent;
    for(i = 0; i < mesh->num_tris; ++i)
    {
        md5_vertex_t& v0 = mesh->vertices[mesh->triangles[i].index[0]];
        md5_vertex_t& v1 = mesh->vertices[mesh->triangles[i].index[1]];
        md5_vertex_t& v2 = mesh->vertices[mesh->triangles[i].index[2]];

        // cross product
        md5_calculate_tangent(v0, v1, v2, normal, tangent, bitangent);

        v0.normal += normal;
        v1.normal += normal;
        v2.normal += normal;
        v0.tangent += tangent;
        v1.tangent += tangent;
        v2.tangent += tangent;
        v0.bitangent += bitangent;
        v1.bitangent += bitangent;
        v2.bitangent += bitangent;
    }

    // Reset weight normal
    for(i = 0; i< mesh->num_weights; i++)
    {
        md5_weight_t *weight = &mesh->weights[i];
        weight->normal = vec3_t::origin;
        weight->tangent = vec3_t::origin;
        weight->bitangent = vec3_t::origin;
    }

    // There are several vertices at the same place, if the texture has a seam.
    // They need the same normal, or the seam is visible.
    std::map<std::tuple<float, float, float>, vec3_t> shared;
    for(const md5_vertex_t& v : mesh->vertices)
        shared[std::make_tuple(v.vertex.x, v.vertex.y, v.vertex.z)] += v.normal;
    for(md5_vertex_t& v : mesh->vertices)
        v.normal = shared[std::make_tuple(v.vertex.x, v.vertex.y, v.vertex.z)];

    // Normalize the normals
    for(i = 0; i < mesh->num_verts; ++i)
    {
        if(!mesh->vertices[i].normal.IsNull())
            mesh->vertices[i].normal.Normalize();
        if(!mesh->vertices[i].tangent.IsNull())
            mesh->vertices[i].tangent.Normalize();
        if(!mesh->vertices[i].bitangent.IsNull())
            mesh->vertices[i].bitangent.Normalize();
        const md5_vertex_t& v = mesh->vertices[i];
        mesh->vertices[i].w = ((v.normal^v.tangent) * v.bitangent < 0.0f) ? -1.0f : 1.0f;

        // Calculate the normal in joint-local space
        // so the animated normal can be computed faster later
        for(j = 0; j < mesh->vertices[i].count; ++j)
        {
            md5_weight_t *weight = &mesh->weights[mesh->vertices[i].start + j];
            const md5_joint_t *joint = &m_baseSkel[weight->joint];

            quaternion_t invq = joint->orient;
            invq.Invert();
            weight->normal += invq.Vec3Multiply(mesh->vertices[i].normal);
            weight->tangent += invq.Vec3Multiply(mesh->vertices[i].tangent);
            weight->bitangent += invq.Vec3Multiply(mesh->vertices[i].bitangent);
        }
    }

    // Normalize the normal in joint local space
    for(i = 0; i< mesh->num_weights; i++)
    {
        md5_weight_t *weight = &mesh->weights[i];
        if(!weight->normal.IsNullEpsilon())
            weight->normal.Normalize();
        if(!weight->tangent.IsNullEpsilon())
            weight->tangent.Normalize();
        if(!weight->bitangent.IsNullEpsilon())
            weight->bitangent.Normalize();

        const vec3_t& n = weight->normal;
        const vec3_t& t = weight->tangent;
        // Gram-Schmidt
        if(!n.IsNullEpsilon() && !t.IsNullEpsilon())
            weight->tangent = (t - n * (n*t)).Normalized();
        if(!weight->tangent.IsNormalized())
            weight->tangent = vec3_t::yAxis;
    }
}

void CModelMD5::GetSkinMatrices(const std::vector<md5_joint_t>& skeleton, std::vector<float>* rows) const
{
    rows->resize(m_num_joints*12);
    for(int i=0;i<m_num_joints;i++)
    {
        quaternion_t inverse = m_baseSkel[i].orient;
        inverse.Invert();
        const quaternion_t rot = skeleton[i].orient * inverse;
        const vec3_t x = rot.Vec3Multiply(vec3_t::xAxis);
        const vec3_t y = rot.Vec3Multiply(vec3_t::yAxis);
        const vec3_t z = rot.Vec3Multiply(vec3_t::zAxis);
        const vec3_t pos = skeleton[i].pos - rot.Vec3Multiply(m_baseSkel[i].pos);
        for(int row=0;row<3;row++)
        {
            float* f = &(*rows)[12*i + 4*row];
            f[0] = x[row];
            f[1] = y[row];
            f[2] = z[row];
            f[3] = pos[row];
        }
    }
}

bool CModelMD5::Load(const char *path, CResourceManager* resman, bool loadtexture)
{
    CFile f(path);
    char buff[1024];
    int version;
    int curr_mesh = 0;
    int i;


    if(!f.IsOpen())
    {
        fprintf(stderr, "MD5: Failed to open file: %s\n", path);
        goto loaderr;
    }

    Unload();

    while(f.Gets(buff, sizeof(buff))) /* Read whole line */
    {
        if(sscanf(buff, " MD5Version %d", &version) == 1)
        {
            if(version != 10)
            {
                /* Bad version */
                fprintf(stderr, "Error: bad model version\n");
                goto loaderr;
            }
        }
        else if(sscanf (buff, " numJoints %d", &m_num_joints) == 1)
        {
            if(m_num_joints > 0 && m_baseSkel.size() == 0)
            {
                /* Allocate memory for base skeleton joints */
                m_baseSkel.resize(m_num_joints);
            }
            else
            {
                fprintf(stderr, "%s\n", "MD5: Number of joints < 1\n");
                goto loaderr;
            }
        }
        else if(sscanf(buff, " numMeshes %d", &m_num_meshes) == 1)
        {
            if(m_num_meshes > 0 && m_meshes.size() == 0)
            {
                /* Allocate memory for meshes */
                m_meshes.resize(m_num_meshes);
            }
            else
            {
                fprintf(stderr, "%s\n", "MD5: Number of meshes < 1\n");
                goto loaderr;
            }
        }
        else if(strncmp (buff, "joints {", 8) == 0)
        {
            /* Read each joint */
            for(i = 0;i < m_num_joints;i++)
            {
                assert(i < (int)m_baseSkel.size());
                md5_joint_t *joint = &m_baseSkel[i];
                vec3_t tmppos;

                /* Read whole line */
                if(!f.Gets(buff, sizeof(buff)))
                    goto loaderr;

                if(sscanf(buff, "%63s %d ( %f %f %f ) ( %f %f %f )",
                          joint->name, &joint->parent, &tmppos.x,
                          &tmppos.y, &tmppos.z, &joint->orient.x,
                          &joint->orient.y, &joint->orient.z) == 8)
                {
                    // MD5 only stores x, y and z of the unit length quaternion
                    joint->orient.ComputeW(); // w = -sqrt(1 - x*x + y*y + z*z)
                    joint->pos.x =  tmppos.x * MD5_SCALE;
                    joint->pos.y =  tmppos.y * MD5_SCALE;
                    joint->pos.z =  tmppos.z * MD5_SCALE;
                    //joint->pos.x =  tmppos.y * MD5_SCALE;
                    //joint->pos.y =  tmppos.z * MD5_SCALE;
                    //joint->pos.z = -tmppos.x * MD5_SCALE;
                }
            }
        }
        else if(strncmp (buff, "mesh {", 6) == 0)
        {
            if(curr_mesh >= m_num_meshes)
            {
                fprintf(stderr, "%s\n", "MD5 Invalid mesh index!\n");
                goto loaderr;
            }

            md5_mesh_t *mesh = &m_meshes[curr_mesh];
            int vert_index = 0;
            int tri_index = 0;
            int weight_index = 0;
            float fdata[4];
            int idata[3];

            /* Read whole line */
            while((buff[0] != '}') && f.Gets(buff, sizeof(buff)))
            {
                if(strstr(buff, "shader "))
                {
                    int quote = 0, j = 0;

                    /* Copy the shader name whithout the quote marks */
                    for(i = 0; buff[i] && (quote < 2) && j < (int)sizeof(mesh->shader)-1; ++i)
                    {
                        if(buff[i] == '\"')
                            quote++;

                        if((quote == 1) && (buff[i] != '\"'))
                        {
                            mesh->shader[j] = buff[i];
                            j++;
                        }
                    }
                    mesh->shader[j] = 0;
                    if(loadtexture) // The server needs no texture
                    {
                        // disable error messages for the gettexture function
                        // The texture is in the directory of the model. "../name/name" is
                        // used, if several models have the same texture.
                        std::string texpath = CLynx::GetDirectory(path);
                        if(strncmp(mesh->shader, "../", 3) == 0)
                            texpath = CLynx::GetDirectory(texpath.substr(0, texpath.length()-1)) + (mesh->shader + 3);
                        else
                            texpath += CLynx::GetFilename(mesh->shader);
                        if(texpath.length() > 0)
                        {
                            mesh->tex = resman->GetTexture(CLynx::ChangeFileExtension(texpath, "jpg"), true);
                            if(mesh->tex == 0) // let's try: jpeg
                                mesh->tex = resman->GetTexture(CLynx::ChangeFileExtension(texpath, "jpeg"), true);
                            if(mesh->tex == 0) // let's try: tga
                                mesh->tex = resman->GetTexture(CLynx::ChangeFileExtension(texpath, "tga"), true);
                            if(mesh->tex == 0) // let's try: png
                                mesh->tex = resman->GetTexture(CLynx::ChangeFileExtension(texpath, "png"), true);
                            if(mesh->tex == 0)
                            {
                                fprintf(stderr, "MD5 warning: no texture found for model: %s\n", texpath.c_str());
                            }

                            // normal map: _local is the name in Doom 3
                            const std::string texbase = CLynx::StripFileExtension(texpath);
                            static const char* normalnames[] = { "_bump.jpg", "_bump.jpeg", "_bump.tga", "_bump.png", "_local.tga" };
                            mesh->texnormal = 0;
                            if(CLynx::cfg.GetVarAsInt("pbr", 1))
                                mesh->texorm = resman->GetTexture(texbase + "_orm.jpg", true);
                            for(const char* name : normalnames)
                            {
                                if(mesh->texnormal == 0)
                                    mesh->texnormal = resman->GetTexture(texbase + name, true);
                            }
                            static const char* extensions[] = { "jpg", "jpeg", "tga", "png" };
                            for(const char* ext : extensions)
                            {
                                if(mesh->texnormal == 0)
                                    mesh->texnormal = resman->GetGeneratedNormalMap(CLynx::ChangeFileExtension(texpath, ext), 0.6f);
                            }
                            if(mesh->texnormal == 0)
                            {
                                //fprintf(stderr, "MD5 warning: no normal texture found for model: %s\n", texpath.c_str());
                                mesh->texnormal = resman->GetTexture(CLynx::GetBaseDirTexture() + "normal.jpg");
                            }
                        }
                    }

                }
                else if(sscanf (buff, " numverts %d", &mesh->num_verts) == 1)
                {
                    if(mesh->num_verts > 0)
                    {
                        /* Allocate memory for vertices */
                        mesh->vertices.resize(mesh->num_verts);
                    }
                }
                else if(sscanf (buff, " numtris %d", &mesh->num_tris) == 1)
                {
                    if(mesh->num_tris > 0)
                    {
                        /* Allocate memory for triangles */
                        mesh->triangles.resize(mesh->num_tris);
                    }
                }
                else if(sscanf (buff, " numweights %d", &mesh->num_weights) == 1)
                {
                    if(mesh->num_weights > 0)
                    {
                        /* Allocate memory for vertex weights */
                        mesh->weights.resize(mesh->num_weights);
                    }
                }
                else if(sscanf (buff, " vert %d ( %f %f ) %d %d", &vert_index,
                            &fdata[0], &fdata[1], &idata[0], &idata[1]) == 5)
                {
                    /* Copy vertex data */
                    mesh->vertices[vert_index].u = fdata[0];
                    mesh->vertices[vert_index].v = 1.0f - fdata[1];
                    mesh->vertices[vert_index].start = idata[0];
                    mesh->vertices[vert_index].count = idata[1];
                }
                else if(sscanf (buff, " tri %d %d %d %d", &tri_index,
                            &idata[0], &idata[1], &idata[2]) == 4)
                {
                    /* Copy triangle data */
                    mesh->triangles[tri_index].index[0] = idata[2];
                    mesh->triangles[tri_index].index[1] = idata[1];
                    mesh->triangles[tri_index].index[2] = idata[0];
                }
                else if(sscanf (buff, " weight %d %d %f ( %f %f %f )",
                            &weight_index, &idata[0], &fdata[3],
                            &fdata[0], &fdata[1], &fdata[2]) == 6)
                {
                    /* Copy vertex data */
                    mesh->weights[weight_index].joint =  idata[0];
                    mesh->weights[weight_index].bias  =  fdata[3];
                    mesh->weights[weight_index].pos.x =  fdata[0] * MD5_SCALE;
                    mesh->weights[weight_index].pos.y =  fdata[1] * MD5_SCALE;
                    mesh->weights[weight_index].pos.z =  fdata[2] * MD5_SCALE;
                    //mesh->weights[weight_index].pos.x =  fdata[1] * MD5_SCALE;
                    //mesh->weights[weight_index].pos.y =  fdata[2] * MD5_SCALE;
                    //mesh->weights[weight_index].pos.z = -fdata[0] * MD5_SCALE;
                }
            }

            // Lets prepare the normals in the bind pose
            PrepareBindPoseNormals(mesh);
            curr_mesh++;
        }
    }

    // Only the client needs it
    if(loadtexture && !CreateVertexBuffer())
    {
        Unload();
        return false;
    }

    ReadAnimation(ANIMATION_IDLE,   CLynx::GetDirectory(path) + "idle.md5anim");
    ReadAnimation(ANIMATION_RUN,    CLynx::GetDirectory(path) + "run.md5anim");
    ReadAnimation(ANIMATION_ATTACK, CLynx::GetDirectory(path) + "attack.md5anim");
    ReadAnimation(ANIMATION_FIRE,   CLynx::GetDirectory(path) + "fire.md5anim");
    ReadAnimation(ANIMATION_RELOAD, CLynx::GetDirectory(path) + "reload.md5anim");
    ReadAnimation(ANIMATION_RAISE,  CLynx::GetDirectory(path) + "raise.md5anim");
    ReadAnimation(ANIMATION_DEATH,  CLynx::GetDirectory(path) + "death.md5anim");
    ReadAnimation(ANIMATION_DEATH_FRONT, CLynx::GetDirectory(path) + "deathfront.md5anim");
    ReadAnimation(ANIMATION_IDLE_PISTOL, CLynx::GetDirectory(path) + "idlepistol.md5anim");
    ReadAnimation(ANIMATION_RUN_PISTOL,  CLynx::GetDirectory(path) + "runpistol.md5anim");
    ReadAnimation(ANIMATION_FIRE_EMPTY,  CLynx::GetDirectory(path) + "fireempty.md5anim");
    ReadAnimation(ANIMATION_RELOAD_EMPTY, CLynx::GetDirectory(path) + "reloadempty.md5anim");
    FindMuzzle();

    if(resman && loadtexture && CLynx::cfg.GetVarAsInt("pbr", 1) &&
       (strstr(path, "zombie/") || strstr(path, "crawler/")))
    {
        std::vector<std::string> files;
        for(const char* suffix : { ".jpg", "_bump.jpg" })
            for(const char* name : { "skin", "flesh", "cloth", "burnt" }) // like zombie_material_t
                files.push_back(CLynx::GetBaseDirModel() + "zombie/material_" + name + suffix);
        m_closeup = resman->GetTextureArray("|zombie", files);
    }

    return true;

loaderr:
    Unload();
    return false;
}

static void BuildFrameSkeleton(const std::vector<joint_info_t>& jointInfos,
                               const std::vector<baseframe_joint_t>& baseFrame,
                               const std::vector<float>& animFrameData,
                               std::vector<md5_joint_t>& skelFrame,
                               int num_joints)
{
    int i;
    assert((int)skelFrame.size() == num_joints);

    for (i = 0; i < num_joints; ++i)
    {
        const baseframe_joint_t *baseJoint = &baseFrame[i];
        vec3_t animatedPos = baseJoint->pos;
        quaternion_t animatedOrient = baseJoint->orient;
        int j = 0;

        if (jointInfos[i].flags & 1) /* Tx */
        {
            animatedPos[0] = animFrameData[jointInfos[i].startIndex + j] * MD5_SCALE;
            ++j;
        }

        if (jointInfos[i].flags & 2) /* Ty */
        {
            animatedPos[1] = animFrameData[jointInfos[i].startIndex + j] * MD5_SCALE;
            ++j;
        }

        if (jointInfos[i].flags & 4) /* Tz */
        {
            animatedPos[2] = animFrameData[jointInfos[i].startIndex + j] * MD5_SCALE;
            ++j;
        }

        if (jointInfos[i].flags & 8) /* Qx */
        {
            animatedOrient.x = animFrameData[jointInfos[i].startIndex + j];
            ++j;
        }

        if (jointInfos[i].flags & 16) /* Qy */
        {
            animatedOrient.y = animFrameData[jointInfos[i].startIndex + j];
            ++j;
        }

        if (jointInfos[i].flags & 32) /* Qz */
        {
            animatedOrient.z = animFrameData[jointInfos[i].startIndex + j];
            ++j;
        }

        /* Compute orient quaternion's w value */
        animatedOrient.ComputeW();

        /* NOTE: we assume that this joint's parent has
           already been calculated, i.e. joint's ID should
           never be smaller than its parent ID. */
        md5_joint_t *thisJoint = &skelFrame[i];

        int parent = jointInfos[i].parent;
        thisJoint->parent = parent;
        strcpy (thisJoint->name, jointInfos[i].name);

        /* Has parent? */
        if (thisJoint->parent < 0)
        {
#ifdef MD5_RESET_BASE_POSITION   // prevent model from floating
            assert(baseFrame.size()>0);
            thisJoint->pos = baseFrame[0].pos;
#else
            thisJoint->pos = animatedPos;
#endif
            thisJoint->orient = animatedOrient;
        }
        else
        {
            md5_joint_t *parentJoint = &skelFrame[parent];
            vec3_t rpos; /* Rotated position */

            /* Add positions */
            rpos = parentJoint->orient.Vec3Multiply(animatedPos);
            thisJoint->pos[0] = rpos[0] + parentJoint->pos[0];
            thisJoint->pos[1] = rpos[1] + parentJoint->pos[1];
            thisJoint->pos[2] = rpos[2] + parentJoint->pos[2];

            /* Concatenate rotations */
            thisJoint->orient = parentJoint->orient * animatedOrient;
            //thisJoint->orient.Normalize();
        }
    }
}

md5_anim_t* CModelMD5::GetAnimation(const animation_t animation) const
{
    if(animation == ANIMATION_NONE)
        return NULL;

    const std::map<animation_t, md5_anim_t*>::const_iterator iter = m_animations.find(animation);
    if(iter == m_animations.end())
    {
        fprintf(stderr, "Animation not found: %s\n", CModel::GetStringFromAnimation(animation).c_str());
        return NULL;
    }
    return (*iter).second;
}

md5_anim_t* CModelMD5::GetAnimation(const animation_t animation, bool createnew)
{
    md5_anim_t* panim;
    if(animation == ANIMATION_NONE)
        return NULL;

    const std::map<animation_t, md5_anim_t*>::const_iterator iter = m_animations.find(animation);
    if(iter == m_animations.end())
    {
        if(createnew)
        {
            panim = new md5_anim_t;
            m_animations[animation] = panim;
        }
        else
        {
            fprintf(stderr, "Animation not found: %s\n", CModel::GetStringFromAnimation(animation).c_str());
            panim = NULL;
        }
    }
    else
    {
        if(createnew)
        {
            fprintf(stderr, "Animation already loaded: %s\n", CModel::GetStringFromAnimation(animation).c_str());
        }

        panim = (*iter).second;
    }

    return panim;
}

bool CModelMD5::ReadAnimation(const animation_t animation, const std::string filename)
{
    CFile f(filename);
    char buff[512];
    std::vector<joint_info_t> jointInfos;
    std::vector<baseframe_joint_t> baseFrame;
    std::vector<float> animFrameData;
    int version;
    int numAnimatedComponents = 0;
    int frame_index;
    int i;
    md5_anim_t* anim;

    if(!f.IsOpen())
    {
        //fprintf (stderr, "error: couldn't open \"%s\"!\n", filename.c_str());
        return false;
    }

    anim = GetAnimation(animation, true); // create a new animation
    if(anim == NULL)
    {
        assert(0);
        return false; // problem
    }

    while(f.Gets(buff, sizeof(buff))) /* Read whole line */
    {
        if(sscanf(buff, " MD5Version %d", &version) == 1)
        {
            if(version != 10)
            {
                /* Bad version */
                fprintf (stderr, "MD5 Error: bad animation version\n");
                return false;
            }
        }
        else if(sscanf (buff, " numFrames %d", &anim->num_frames) == 1)
        {
            /* Allocate memory for skeleton frames and bounding boxes */
            if(anim->num_frames > 0)
            {
                anim->skelFrames.resize(anim->num_frames);
                anim->bboxes.resize(anim->num_frames);
            }
        }
        else if(sscanf (buff, " numJoints %d", &anim->num_joints) == 1)
        {
            if(anim->num_joints > 0)
            {
                for (i = 0; i < anim->num_frames; ++i)
                {
                    /* Allocate memory for joints of each frame */
                    anim->skelFrames[i].resize(anim->num_joints);
                }

                /* Allocate temporary memory for building skeleton frames */
                jointInfos.resize(anim->num_joints);
                baseFrame.resize(anim->num_joints);
            }
        }
        else if(sscanf (buff, " commandline \"speed %f\"", &anim->movespeed) == 1)
        {
        }
        else if(sscanf (buff, " frameRate %d", &anim->frameRate) == 1)
        {
            //printf ("md5anim: animation's frame rate is %d\n", anim->frameRate);
        }
        else if(sscanf (buff, " numAnimatedComponents %d", &numAnimatedComponents) == 1)
        {
            if(numAnimatedComponents > 0)
            {
                /* Allocate memory for animation frame data */
                animFrameData.resize(numAnimatedComponents);
            }
        }
        else if(strncmp (buff, "hierarchy {", 11) == 0)
        {
            for (i = 0; i < anim->num_joints; ++i)
            {
                /* Read whole line */
                if(!f.Gets(buff, sizeof(buff)))
                    break;

                /* Read joint info */
                sscanf (buff, " %63s %d %d %d", jointInfos[i].name, &jointInfos[i].parent,
                        &jointInfos[i].flags, &jointInfos[i].startIndex);
            }
        }
        else if(strncmp (buff, "bounds {", 8) == 0)
        {
            for (i = 0; i < anim->num_frames; ++i)
            {
                /* Read whole line */
                if(!f.Gets(buff, sizeof(buff)))
                    break;

                /* Read bounding box */
                sscanf (buff, " ( %f %f %f ) ( %f %f %f )",
                        &anim->bboxes[i].min[0], &anim->bboxes[i].min[1],
                        &anim->bboxes[i].min[2], &anim->bboxes[i].max[0],
                        &anim->bboxes[i].max[1], &anim->bboxes[i].max[2]);
                anim->bboxes[i].min *= MD5_SCALE;
                anim->bboxes[i].max *= MD5_SCALE;
            }
        }
        else if(strncmp (buff, "baseframe {", 10) == 0)
        {
            for (i = 0; i < anim->num_joints; ++i)
            {
                /* Read whole line */
                if(!f.Gets(buff, sizeof(buff)))
                    break;

                /* Read base frame joint */
                if(sscanf (buff, " ( %f %f %f ) ( %f %f %f )",
                            &baseFrame[i].pos[0], &baseFrame[i].pos[1],
                            &baseFrame[i].pos[2], &baseFrame[i].orient.x,
                            &baseFrame[i].orient.y, &baseFrame[i].orient.z) == 6)
                {
                    /* Compute the w component */
                    baseFrame[i].pos *= MD5_SCALE;
                    baseFrame[i].orient.ComputeW();
                }
            }
        }
        else if(sscanf (buff, " frame %d", &frame_index) == 1)
        {
            /* Read frame data */
            for (i = 0; i < numAnimatedComponents; ++i)
            {
                if(!f.GetFloat(&animFrameData[i]))
                    break;
            }

            /* Build frame skeleton from the collected data */
            BuildFrameSkeleton(jointInfos, baseFrame, animFrameData,
                               anim->skelFrames[frame_index], anim->num_joints);
        }
    }

    return true;
}

