#include "lynx.h"
#include <GL/glew.h>
#include <stddef.h>
#include <vector>
#include "BSPBIN.h" // BUFFER_OFFSET
#include "Shader.h"
#include "Draw.h"

static CShader* g_shader = NULL;
static unsigned int g_vao = 0;
static unsigned int g_vbo = 0;
static unsigned int g_whitetexture = 0; // for lines
static unsigned int g_depthtexture = 0; // for soft particles
static float g_softnear = 0.0f, g_softfar = 0.0f, g_softdistance = 1.0f;
static bool g_modulate = false;
static matrix_t g_matrix;
static std::vector<draw_vertex_t> g_triangles;
static std::vector<draw_vertex_t> g_lines;

bool CDraw::Init()
{
    Shutdown();

    g_matrix.SetIdentity();
    g_shader = new CShader;
    if(!g_shader->Load("drawvshader.txt", "drawfshader.txt"))
        return false;

    glGenVertexArrays(1, &g_vao);
    glGenBuffers(1, &g_vbo);
    glBindVertexArray(g_vao);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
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

    const uint8_t white[4] = { 255, 255, 255, 255 };
    glGenTextures(1, &g_whitetexture);
    glBindTexture(GL_TEXTURE_2D, g_whitetexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glBindTexture(GL_TEXTURE_2D, 0);

    return true;
}

void CDraw::Shutdown()
{
    if(!g_shader)
        return;

    SAFE_RELEASE(g_shader);
    if(g_vao)
        glDeleteVertexArrays(1, &g_vao);
    if(g_vbo)
        glDeleteBuffers(1, &g_vbo);
    if(g_whitetexture)
        glDeleteTextures(1, &g_whitetexture);
    g_vao = 0;
    g_vbo = 0;
    g_whitetexture = 0;
    g_triangles.clear();
    g_lines.clear();
}

void CDraw::SetMatrix(const matrix_t& mvp)
{
    g_matrix = mvp;
}

void CDraw::SetSoftDepth(const unsigned int depthtexture, const float nearplane, const float farplane)
{
    g_depthtexture = depthtexture;
    g_softnear = depthtexture ? nearplane : 0.0f;
    g_softfar = farplane;
}

void CDraw::SetSoftDistance(const float distance)
{
    g_softdistance = distance;
}

void CDraw::SetAdditive(const bool additive)
{
    glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
}

void CDraw::SetModulate(const bool modulate)
{
    g_modulate = modulate;
    if(modulate)
        glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR);
    else
        SetAdditive(false);
}

void CDraw::AddTriangle(const draw_vertex_t& a, const draw_vertex_t& b, const draw_vertex_t& c)
{
    g_triangles.push_back(a);
    g_triangles.push_back(b);
    g_triangles.push_back(c);
}

void CDraw::AddQuad(const draw_vertex_t quad[4])
{
    const int indices[6] = { 0, 1, 2, 0, 2, 3 };
    for(int i=0;i<6;i++)
        g_triangles.push_back(quad[indices[i]]);
}

void CDraw::AddRect(const float x, const float y,
                    const float width, const float height,
                    const float left, const float top,
                    const float right, const float bottom)
{
    const draw_vertex_t quad[4] = {
        { vec3_t(x,       y,        0.0f), left,  top,    {1,1,1,1} },
        { vec3_t(x,       y+height, 0.0f), left,  bottom, {1,1,1,1} },
        { vec3_t(x+width, y+height, 0.0f), right, bottom, {1,1,1,1} },
        { vec3_t(x+width, y,        0.0f), right, top,    {1,1,1,1} } };
    AddQuad(quad);
}

void CDraw::AddLine(const vec3_t& from, const vec3_t& to, const vec3_t& color)
{
    const draw_vertex_t v[2] = {
        { from, 0.0f, 0.0f, {color.x, color.y, color.z, 1.0f} },
        { to,   0.0f, 0.0f, {color.x, color.y, color.z, 1.0f} } };
    g_lines.push_back(v[0]);
    g_lines.push_back(v[1]);
}

static void DrawVertices(std::vector<draw_vertex_t>& vertices, const GLenum mode, const unsigned int texture)
{
    if(vertices.empty() || !g_shader)
        return;

    g_shader->Bind();
    g_shader->SetProjection(g_matrix);
    g_shader->SetModulate(g_modulate);
    g_shader->SetSoftPlanes(g_softnear, g_softfar, g_softdistance);

    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_SCENEDEPTH);
    glBindTexture(GL_TEXTURE_2D, g_depthtexture);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DIFFUSE);
    glBindTexture(GL_TEXTURE_2D, texture);

    glBindVertexArray(g_vao);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size()*sizeof(draw_vertex_t), &vertices[0], GL_STREAM_DRAW);
    glDrawArrays(mode, 0, (GLsizei)vertices.size());
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    vertices.clear();
}

void CDraw::Flush(const unsigned int texture)
{
    DrawVertices(g_triangles, GL_TRIANGLES, texture ? texture : g_whitetexture);
}

void CDraw::FlushLines()
{
    DrawVertices(g_lines, GL_LINES, g_whitetexture);
}
