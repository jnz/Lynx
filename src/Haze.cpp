#include "lynx.h"
#include <GL/glew.h>
#include <stddef.h>
#include "BSPBIN.h" // BUFFER_OFFSET
#include "Draw.h"
#include "PostProcess.h"
#include "Haze.h"

CHaze::CHaze()
{
    m_vao = m_vbo = 0;
}

CHaze::~CHaze()
{
    Shutdown();
}

bool CHaze::Init()
{
    Shutdown();
    if(!m_shader.Load("hazevshader.txt", "hazefshader.txt"))
        return false;

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glEnableVertexAttribArray(SHADER_ATTRIB_POSITION);
    glVertexAttribPointer(SHADER_ATTRIB_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof(draw_vertex_t),
                          BUFFER_OFFSET(offsetof(draw_vertex_t, pos)));
    glEnableVertexAttribArray(SHADER_ATTRIB_TEXCOORD);
    glVertexAttribPointer(SHADER_ATTRIB_TEXCOORD, 2, GL_FLOAT, GL_FALSE, sizeof(draw_vertex_t),
                          BUFFER_OFFSET(offsetof(draw_vertex_t, u)));
    glEnableVertexAttribArray(SHADER_ATTRIB_COLOR);
    glVertexAttribPointer(SHADER_ATTRIB_COLOR, 4, GL_FLOAT, GL_FALSE, sizeof(draw_vertex_t),
                          BUFFER_OFFSET(offsetof(draw_vertex_t, color)));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

void CHaze::Shutdown()
{
    m_shader.Unload();
    if(m_vao)
        glDeleteVertexArrays(1, &m_vao);
    if(m_vbo)
        glDeleteBuffers(1, &m_vbo);
    m_vao = m_vbo = 0;
}

void CHaze::Render(const std::vector<haze_t>& hazes, const CPostProcess& post, const unsigned int depth,
                   const matrix_t& projection, const matrix_t& view,
                   const vec3_t& side, const vec3_t& up,
                   const float nearplane, const float farplane, const float time) const
{
    if(hazes.empty() || !IsActive())
        return;

    std::vector<draw_vertex_t> vertices;
    for(const haze_t& haze : hazes)
    {
        const vec3_t x = side*haze.radius, y = up*haze.height;
        const float c[4] = { haze.radius, haze.height, haze.strength, haze.front };
        const draw_vertex_t quad[4] = {
            { haze.pos - x - y, -1.0f, -1.0f, {c[0], c[1], c[2], c[3]} },
            { haze.pos + x - y,  1.0f, -1.0f, {c[0], c[1], c[2], c[3]} },
            { haze.pos + x + y,  1.0f,  1.0f, {c[0], c[1], c[2], c[3]} },
            { haze.pos - x + y, -1.0f,  1.0f, {c[0], c[1], c[2], c[3]} } };
        for(const int i : { 0, 1, 2, 0, 2, 3 })
            vertices.push_back(quad[i]);
    }

    const unsigned int scene = post.CopyScene();
    m_shader.Bind();
    m_shader.SetProjection(projection);
    m_shader.SetModelView(view);
    m_shader.SetSoftPlanes(nearplane, farplane, 1.0f);
    m_shader.SetFog(vec3_t::origin, 0.0f, 0, time, 0.0f); // only the time
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_SCENEDEPTH);
    glBindTexture(GL_TEXTURE_2D, depth);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DIFFUSE);
    glBindTexture(GL_TEXTURE_2D, scene);

    const GLboolean cull = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);
    glDepthMask(false);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size()*sizeof(draw_vertex_t), &vertices[0], GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)vertices.size());
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDepthMask(true);
    if(cull)
        glEnable(GL_CULL_FACE);

    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_SCENEDEPTH);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
}
