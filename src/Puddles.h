#pragma once

#include <map>
#include <string>
#include <vector>
#include "Draw.h"
#include "ParticleSystem.h"
#include "Shader.h"

class CBSPLevel;
class CPostProcess;
class CRain;

/*
    Puddles on the floor, only the client knows them. The places are random, but
    always the same ones for a level. Most of them are under the open sky.

    The water reflects what is on the screen (zombies, lamps, fire). If the
    reflection is not on the screen, the water shows the sky of the level.
*/
class CPuddles
{
public:
    CPuddles();
    ~CPuddles();

    bool Init(); // requires an OpenGL context
    void Shutdown();

    struct puddle_t
    {
        vec3_t pos;
        float  radius;
        float  seed;    // for the shape
        bool   outdoor; // reflects the sky
    };
    static std::vector<puddle_t> FindPlaces(const CBSPLevel* level);

    // fuels: a burning Molotov cocktail leaves a puddle with the colors of oil
    // After the level and the objects. depth: see CPostProcess::CopyDepth
    void Render(const CBSPLevel* level, const CPostProcess& post, const unsigned int depth,
                const matrix_t& projection, const matrix_t& view, const matrix_t& viewinverse,
                const float nearplane, const float farplane, const float time,
                const vec3_t& skycolor, // for a level without a sky texture
                const std::vector<fuel_t>& fuels, const bool movingsky, const CRain& rain);

private:
    void Create(const CBSPLevel* level);
    struct fuelplace_t
    {
        vec3_t pos;
        float  reach[PUDDLE_DIRECTIONS]; // the fuel does not go through walls
        std::vector<draw_vertex_t> vertices;
    };
    static fuelplace_t FindFuelPlace(const CBSPLevel* level, const fuel_t& fuel);
    static void SetAttributes();

    CShader      m_shader;
    unsigned int m_vao, m_vbo;
    unsigned int m_fuelvao, m_fuelvbo;
    std::map<int, fuelplace_t> m_fuelplaces; // object id
    int          m_vertexcount;
    std::string  m_level; // the puddles belong to this level

    // Rule of three
    CPuddles(const CPuddles&);
    CPuddles& operator=(const CPuddles&);
};
