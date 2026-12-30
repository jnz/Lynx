#pragma once

#include <vector>
#include "Shader.h"
#include "ParticleSystem.h"

class CPostProcess;

/*
    Hot air above a fire and the shock wave of an explosion: the image behind
    them is distorted, see hazefshader.txt. The particle systems know where it
    is hot (CParticleSystem::GetHaze).
*/
class CHaze
{
public:
    CHaze();
    ~CHaze();

    bool Init(); // requires an OpenGL context
    void Shutdown();
    bool IsActive() const { return m_vao != 0; }

    // After the particles, before the weapon. depth: see CPostProcess::CopyDepth
    void Render(const std::vector<haze_t>& hazes, const CPostProcess& post, const unsigned int depth,
                const matrix_t& projection, const matrix_t& view,
                const vec3_t& side, const vec3_t& up,
                const float nearplane, const float farplane, const float time) const;

private:
    CShader      m_shader;
    unsigned int m_vao, m_vbo;

    // Rule of three
    CHaze(const CHaze&);
    CHaze& operator=(const CHaze&);
};
