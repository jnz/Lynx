#include "lynx.h"
#include <GL/glew.h>
#include "Dust.h"

#define DUST_COUNT      1100

CDust::CDust()
{
    m_vao = 0;
}

CDust::~CDust()
{
    Shutdown();
}

bool CDust::Init()
{
    Shutdown();
    if(!m_shader.Load("dustvshader.txt", "dustfshader.txt"))
        return false;
    glGenVertexArrays(1, &m_vao);
    return true;
}

void CDust::Shutdown()
{
    if(m_vao)
        glDeleteVertexArrays(1, &m_vao);
    m_vao = 0;
    m_shader.Unload();
}

const CShader& CDust::Begin(const matrix_t& projection, const matrix_t& view, const int width, const int height) const
{
    m_shader.Bind();
    m_shader.SetProjection(projection);
    m_shader.SetModelView(view);
    m_shader.SetTexelSize(1.0f/width, 1.0f/height);
    return m_shader;
}

void CDust::End() const
{
    glEnable(GL_PROGRAM_POINT_SIZE);
    glDepthMask(false);
    glBlendFunc(GL_ONE, GL_ONE);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_POINTS, 0, DUST_COUNT);
    glBindVertexArray(0);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(true);
    glDisable(GL_PROGRAM_POINT_SIZE);
}
