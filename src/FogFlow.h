#pragma once

#include <map>
#include <string>
#include <vector>
#include "Shader.h"

class CBSPLevel;

/*
    The ground fog reacts to rockets, explosions, fire, and to everybody who
    walks through it. This is a small flow simulation on the graphics card. The
    fog is a flat layer, so a 2D grid around the player is enough: it has a
    velocity, a pressure that keeps the air together, and the walls of the level.
    The result is a texture that says how far the fog was moved at every place,
    see fogfshader.txt. Outside of the grid, the fog is as calm as without it.
*/
class CFogFlow
{
public:
    CFogFlow();
    ~CFogFlow();

    bool Init();
    void Shutdown();
    bool IsActive() const { return m_vao != 0; }

    // Something that moves through the fog
    struct body_t
    {
        int    id;
        vec3_t pos;      // the feet, or the center of a projectile
        float  radius;
        float  strength; // 0..1
        float  lift;     // of the fog beside it, 1 = twice as high as the fog
    };
    struct fire_t
    {
        vec3_t pos;
        float  amount;   // 0..1
    };
    // An explosion, only once
    void AddBurst(const vec3_t& pos, const float size);
    // height: of the street. Changes the framebuffer and the viewport
    void Update(const float dt, const CBSPLevel* level, const float height, const vec3_t& center,
                const std::vector<body_t>& bodies, const std::vector<fire_t>& fires);
    void Bind(const CShader& fog) const; // the active shader gets the result

    // Lines of the walls at this height: 2 points for each line
    static std::vector<vec3_t> Slice(const CBSPLevel* level, const float height);

private:
    struct target_t { unsigned int fbo, texture; };
    struct splat_t { float line[4], motion[4], effect[4]; }; // see fogflowfshader.txt

    static bool CreateTarget(target_t* target);
    void Pass(const int pass, const target_t& target, const unsigned int first, const unsigned int second) const;
    void Clear();
    void DrawWalls();
    void AddBody(const body_t& body, const float dt);

    CShader  m_shader;
    int      m_upass, m_uarea, m_ushift, m_udt, m_usplatcount, m_uline, m_umotion, m_ueffect; // uniforms
    unsigned int m_vao;      // empty
    unsigned int m_wallvao, m_wallvbo;
    int      m_wallcount;    // vertices
    target_t m_walls;
    target_t m_velocity[2];  // xy: m/s, z: source of air. The first one is the current one
    target_t m_pressure[2];  // x: pressure, y: divergence
    target_t m_fog[2];       // the result, xy: way in m, z: -1 = no fog, w: it is higher
    std::string m_level;
    float    m_height;
    float    m_origin[2];    // corner of the grid, xz
    float    m_time;         // since the last step
    std::vector<splat_t> m_bursts; // for the next step
    std::vector<splat_t> m_splats;
    std::map<int, vec3_t> m_lastpos; // of the bodies

    // Rule of three
    CFogFlow(const CFogFlow&);
    CFogFlow& operator=(const CFogFlow&);
};
