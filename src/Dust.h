#pragma once

#include "Shader.h"

/*
    Dust in the air around the camera. It is only visible in the light of the
    lamps and the flashlight. Everything is calculated in dustvshader.txt.

    Usage: set the lights of the shader between Begin and End.
*/
class CDust
{
public:
    CDust();
    ~CDust();

    bool Init();
    void Shutdown();
    bool IsActive() const { return m_vao != 0; }

    const CShader& Begin(const matrix_t& projection, const matrix_t& view, const int width, const int height) const;
    void End() const;

private:
    CShader m_shader;
    unsigned int m_vao; // empty, but OpenGL needs one

    // Rule of three
    CDust(const CDust&);
    CDust& operator=(const CDust&);
};
