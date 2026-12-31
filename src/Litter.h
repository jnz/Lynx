#pragma once

#include <string>
#include <vector>
#include "math/quaternion.h"
#include "BSPBIN.h"
#include "Shader.h"

class CBSPLevel;
class CResourceManager;
struct CFrustum;

/*
    Old paper and leaves on the streets. The wind takes them with it, and so do
    explosions, rockets, and everybody who walks through them. Fire burns them.
    They only exist on the client: every player sees other ones.
*/
class CLitter
{
public:
    enum type_t { LEAF = 0, NOTE, NEWSPAPER };
    enum state_t { LYING, FLYING, GONE };

    struct piece_t
    {
        type_t type;
        int    picture;     // in litter.png
        float  width, height; // half of the size
        float  curl;        // it is not flat
        float  weight;      // wind that is required to lift it, in m/s
        vec3_t home;        // it starts here
        quaternion_t homerot;

        state_t state;
        vec3_t pos, vel;
        quaternion_t rot;
        quaternion_t restrot; // on the floor
        vec3_t axis;        // rotation
        float  spin;        // in rad/s
        float  phase;       // of the swinging
        float  time;        // in this state, in s
        float  burnt;       // 0..1, there is nothing left at 1
        bool   outside;     // no wind in a building
    };

    CLitter();
    ~CLitter();
    void Shutdown();

    void Create(const CBSPLevel* level);
    // Only the ones next to the camera are moving. wet: 0..1, they stick to the floor after the rain
    void Move(const float dt, const float time, const CBSPLevel* level, const vec3_t& campos, const float wet=0.0f);
    void AddBurst(const vec3_t& pos, const float size);
    // The muzzle blast of a large shotgun. dir: normalized
    void AddBlast(const CBSPLevel* level, const vec3_t& pos, const vec3_t& dir, const float wet=0.0f);
    // Somebody walks, or a rocket flies. This and the fire only work next to the camera
    void AddMotion(const vec3_t& pos, const vec3_t& vel, const float radius, const float dt, const float wet=0.0f);
    void AddFire(const vec3_t& pos, const float amount, const float dt);
    // Nobody looks: some of them are back at their old place, or the streets would be empty after some time
    void Restore(const CFrustum& frustum, const vec3_t& campos);
    // Changes the material of the shader
    void Render(const CShader& shader, const matrix_t& view, const CFrustum& frustum, const vec3_t& campos, CResourceManager* resman);

    static vec3_t GetWind(const vec3_t& pos, const float time); // in m/s
    const std::vector<piece_t>& GetPieces() const { return m_pieces; }

private:
    float Random(const float a, const float b);
    bool  Add(const CBSPLevel* level, const type_t type, const vec3_t& pos);
    void  Fly(piece_t& piece, const vec3_t& vel);
    void  Lie(piece_t& piece, const CBSPLevel* level, const vec3_t& normal);
    void  AddVertices(const piece_t& piece, const float scale);

    std::vector<piece_t> m_pieces;
    std::vector<int> m_near; // pieces next to the camera, see Move
    std::string m_level; // the pieces belong to this level
    uint32_t    m_seed;  // not rand(), the game needs it
    std::vector<bspbin_vertex_t> m_vertices;
    unsigned int m_vao, m_vbo;

    // Rule of three
    CLitter(const CLitter&);
    CLitter& operator=(const CLitter&);
};
