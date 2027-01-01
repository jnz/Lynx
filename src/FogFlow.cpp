#include "lynx.h"
#include <GL/glew.h>
#include <math.h>
#include <stdio.h>
#include <algorithm>
#include "BSPLevel.h"
#include "FogFlow.h"

#define GRID            256     // cells
#define AREA            96.0f   // size of the grid in the level
#define SNAP            8       // the grid moves in steps of so many cells
#define MAX_SPLATS      32      // same value as in fogflowfshader.txt
#define PRESSURE_STEPS  20
#define STEP_TIME       (1.0f/70.0f)
#define MAX_STEP_TIME   0.04f
#define SLICE_HEIGHT    0.9f    // walls are solid, but not a sidewalk
#define MAX_SPEED       150.0f  // faster is a respawn or another place

// Same values as in fogflowfshader.txt
enum { PASS_WALLS, PASS_VELOCITY, PASS_DIVERGENCE, PASS_PRESSURE, PASS_PROJECT, PASS_FOG };

CFogFlow::CFogFlow()
{
    m_vao = m_wallvao = m_wallvbo = 0;
    m_wallcount = 0;
    m_walls = {};
    for(int i=0;i<2;i++)
        m_velocity[i] = m_pressure[i] = m_fog[i] = {};
    m_height = 0.0f;
    m_origin[0] = m_origin[1] = 0.0f;
    m_time = 0.0f;
}

CFogFlow::~CFogFlow()
{
    Shutdown();
}

bool CFogFlow::CreateTarget(target_t* target)
{
    glGenTextures(1, &target->texture);
    glBindTexture(GL_TEXTURE_2D, target->texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER); // black: no wind outside
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, GRID, GRID, 0, GL_RGBA, GL_FLOAT, NULL);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenFramebuffers(1, &target->fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, target->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target->texture, 0);
    const bool success = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return success;
}

bool CFogFlow::Init()
{
    Shutdown();
    if(!m_shader.Load("fogflowvshader.txt", "fogflowfshader.txt"))
        return false;
    const unsigned int program = m_shader.GetProgram();
    m_upass = glGetUniformLocation(program, "pass");
    m_uarea = glGetUniformLocation(program, "area");
    m_ushift = glGetUniformLocation(program, "shift");
    m_udt = glGetUniformLocation(program, "dt");
    m_usplatcount = glGetUniformLocation(program, "splatcount");
    m_uline = glGetUniformLocation(program, "splatline");
    m_umotion = glGetUniformLocation(program, "splatmotion");
    m_ueffect = glGetUniformLocation(program, "splateffect");
    m_shader.Bind();
    glUniform1i(glGetUniformLocation(program, "first"), 0);
    glUniform1i(glGetUniformLocation(program, "second"), 1);
    glUniform1i(glGetUniformLocation(program, "walls"), 2);
    glUseProgram(0);

    bool success = CreateTarget(&m_walls);
    for(int i=0;i<2;i++)
        success = CreateTarget(&m_velocity[i]) && CreateTarget(&m_pressure[i]) && CreateTarget(&m_fog[i]) && success;
    if(!success)
    {
        fprintf(stderr, "Failed to create the fog simulation\n");
        Shutdown();
        return false;
    }
    glGenVertexArrays(1, &m_vao);
    glGenVertexArrays(1, &m_wallvao);
    glGenBuffers(1, &m_wallvbo);
    glBindVertexArray(m_wallvao);
    glBindBuffer(GL_ARRAY_BUFFER, m_wallvbo);
    glEnableVertexAttribArray(SHADER_ATTRIB_POSITION);
    glVertexAttribPointer(SHADER_ATTRIB_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof(vec3_t), NULL);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

void CFogFlow::Shutdown()
{
    target_t* targets[] = { &m_walls, &m_velocity[0], &m_velocity[1], &m_pressure[0], &m_pressure[1], &m_fog[0], &m_fog[1] };
    for(target_t* target : targets)
    {
        if(target->fbo)
            glDeleteFramebuffers(1, &target->fbo);
        if(target->texture)
            glDeleteTextures(1, &target->texture);
        *target = {};
    }
    if(m_vao)
        glDeleteVertexArrays(1, &m_vao);
    if(m_wallvao)
        glDeleteVertexArrays(1, &m_wallvao);
    if(m_wallvbo)
        glDeleteBuffers(1, &m_wallvbo);
    m_vao = m_wallvao = m_wallvbo = 0;
    m_wallcount = 0;
    m_level = "";
    m_bursts.clear();
    m_lastpos.clear();
    m_shader.Unload();
}

std::vector<vec3_t> CFogFlow::Slice(const CBSPLevel* level, const float height)
{
    std::vector<vec3_t> lines;
    for(uint32_t i=0;i<level->GetTriangleCount();i++)
    {
        if(level->GetGeometryType(i) == GEOMETRY_DETAIL || level->GetGeometryType(i) == GEOMETRY_FENCE) // the air goes around a wall, but through a fence
            continue;
        vec3_t v[3];
        level->GetTriangle(i, v);
        vec3_t points[2];
        int count = 0;
        for(int j=0;j<3;j++)
        {
            const vec3_t& a = v[j];
            const vec3_t& b = v[(j+1)%3];
            if((a.y < height) != (b.y < height) && count < 2)
                points[count++] = a + (b - a)*((height - a.y)/(b.y - a.y));
        }
        if(count == 2)
            lines.insert(lines.end(), points, points + 2);
    }
    return lines;
}

void CFogFlow::Clear()
{
    const float zero[4] = {};
    for(int i=0;i<2;i++)
        for(const target_t* target : { &m_velocity[i], &m_pressure[i], &m_fog[i] })
        {
            glBindFramebuffer(GL_FRAMEBUFFER, target->fbo);
            glClearBufferfv(GL_COLOR, 0, zero);
        }
    m_lastpos.clear();
    m_bursts.clear();
}

void CFogFlow::DrawWalls()
{
    const float zero[4] = {};
    glBindFramebuffer(GL_FRAMEBUFFER, m_walls.fbo);
    glClearBufferfv(GL_COLOR, 0, zero);
    glUniform1i(m_upass, PASS_WALLS);
    glBindVertexArray(m_wallvao);
    for(int i=0;i<2;i++) // twice, or the air gets through between the cells of a diagonal wall
    {
        glUniform2f(m_ushift, (float)i/GRID, 0.0f);
        glDrawArrays(GL_LINES, 0, m_wallcount);
    }
    glBindVertexArray(m_vao);
}

void CFogFlow::Pass(const int pass, const target_t& target, const unsigned int first, const unsigned int second) const
{
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    glUniform1i(m_upass, pass);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, second);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, first);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void CFogFlow::AddBurst(const vec3_t& pos, const float size)
{
    const float height = pos.y - m_height;
    const float strength = expf(-std::max(0.0f, height - 1.0f)/4.0f);
    if(!IsActive() || strength < 0.1f || height < -4.0f || m_bursts.size() >= MAX_SPLATS)
        return;
    m_bursts.push_back({ { pos.x, pos.z, pos.x, pos.z }, { 0.0f, 0.0f, 0.85f*size, 0.0f },
                         { 10.0f*strength, 28.0f*strength, strength, 1.8f*strength } });
}

void CFogFlow::AddBody(const body_t& body, const float dt)
{
    const auto last = m_lastpos.find(body.id);
    if(last == m_lastpos.end())
        return;
    const vec3_t way(body.pos.x - last->second.x, 0.0f, body.pos.z - last->second.z);
    const float speed = way.Abs()/dt;
    if(speed < 0.5f || speed > MAX_SPEED || m_splats.size() >= MAX_SPLATS)
        return;
    vec3_t vel = way*(1.0f/dt);
    vel.MaxLength(9.0f);
    m_splats.push_back({ { last->second.x, last->second.z, body.pos.x, body.pos.z },
                         { vel.x, vel.z, body.radius, body.strength*(1.0f - expf(-14.0f*dt)) },
                         { 0.0f, 0.0f, body.strength*(1.0f - expf(-1.2f*speed*dt)), body.lift*body.strength*std::min(1.0f, speed/8.0f) } });
}

void CFogFlow::Update(const float dt, const CBSPLevel* level, const float height, const vec3_t& center,
                      const std::vector<body_t>& bodies, const std::vector<fire_t>& fires)
{
    if(!IsActive())
        return;
    const bool newlevel = m_level != level->GetFilename() || m_height != height;
    m_time += dt;
    if(m_time < STEP_TIME && !newlevel)
        return;
    const float step = std::min(m_time, MAX_STEP_TIME);
    m_time = 0.0f;

    // The grid follows the player, but always by whole cells
    const float cell = AREA/GRID;
    const float old[2] = { m_origin[0], m_origin[1] };
    m_origin[0] = SNAP*cell*floorf((center.x - 0.5f*AREA)/(SNAP*cell));
    m_origin[1] = SNAP*cell*floorf((center.z - 0.5f*AREA)/(SNAP*cell));
    const float shift[2] = { (m_origin[0] - old[0])/AREA, (m_origin[1] - old[1])/AREA };

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glViewport(0, 0, GRID, GRID);
    m_shader.Bind();
    glUniform3f(m_uarea, m_origin[0], m_origin[1], AREA);
    glUniform1f(m_udt, step);
    glBindVertexArray(m_vao);
    if(newlevel)
    {
        m_level = level->GetFilename();
        m_height = height;
        const std::vector<vec3_t> lines = Slice(level, height + SLICE_HEIGHT);
        m_wallcount = (int)lines.size();
        glBindBuffer(GL_ARRAY_BUFFER, m_wallvbo);
        glBufferData(GL_ARRAY_BUFFER, lines.size()*sizeof(vec3_t), lines.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        Clear();
    }
    if(newlevel || shift[0] != 0.0f || shift[1] != 0.0f)
        DrawWalls();

    m_splats.swap(m_bursts); // they are the most important ones
    m_bursts.clear();
    for(const fire_t& fire : fires) // the hot air rises, and sucks in the air around it
        if(m_splats.size() < MAX_SPLATS)
            m_splats.push_back({ { fire.pos.x, fire.pos.z, fire.pos.x, fire.pos.z }, { 0.0f, 0.0f, 3.6f, 0.0f },
                                 { 0.0f, -3.0f*fire.amount*step, 1.0f - expf(-2.0f*fire.amount*step), 0.0f } });
    for(const body_t& body : bodies)
        AddBody(body, step);
    m_lastpos.clear();
    for(const body_t& body : bodies)
        m_lastpos[body.id] = body.pos;

    glUniform1i(m_usplatcount, (int)m_splats.size());
    if(!m_splats.empty())
    {
        float line[4*MAX_SPLATS], motion[4*MAX_SPLATS], effect[4*MAX_SPLATS];
        for(size_t i=0;i<m_splats.size();i++)
        {
            std::copy(m_splats[i].line, m_splats[i].line + 4, line + 4*i);
            std::copy(m_splats[i].motion, m_splats[i].motion + 4, motion + 4*i);
            std::copy(m_splats[i].effect, m_splats[i].effect + 4, effect + 4*i);
        }
        glUniform4fv(m_uline, (GLsizei)m_splats.size(), line);
        glUniform4fv(m_umotion, (GLsizei)m_splats.size(), motion);
        glUniform4fv(m_ueffect, (GLsizei)m_splats.size(), effect);
    }
    m_splats.clear();

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_walls.texture);
    glUniform2f(m_ushift, shift[0], shift[1]); // the old textures are at another place
    Pass(PASS_VELOCITY, m_velocity[1], m_velocity[0].texture, 0);
    std::swap(m_velocity[0], m_velocity[1]);
    Pass(PASS_DIVERGENCE, m_pressure[1], m_velocity[0].texture, m_pressure[0].texture);
    std::swap(m_pressure[0], m_pressure[1]);
    for(int i=0;i<PRESSURE_STEPS;i++)
    {
        Pass(PASS_PRESSURE, m_pressure[1], m_pressure[0].texture, 0);
        std::swap(m_pressure[0], m_pressure[1]);
    }
    Pass(PASS_PROJECT, m_velocity[1], m_velocity[0].texture, m_pressure[0].texture);
    std::swap(m_velocity[0], m_velocity[1]);
    Pass(PASS_FOG, m_fog[1], m_velocity[0].texture, m_fog[0].texture);
    std::swap(m_fog[0], m_fog[1]);

    for(int i=2;i>=0;i--)
    {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glBindVertexArray(0);
    glEnable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

void CFogFlow::Bind(const CShader& fog) const
{
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_FOGFLOW);
    glBindTexture(GL_TEXTURE_2D, m_fog[0].texture); // 0: black, there is no wind
    glActiveTexture(GL_TEXTURE0);
    fog.SetFlowArea(m_origin[0], m_origin[1], AREA);
}
