#include "lynx.h"
#include <GL/glew.h>
#include <algorithm>
#include <chrono>
#include <math.h>
#include "BSPLevel.h"
#include "Litter.h"
#include "Rain.h"
#include "Weapon.h"

#define SLOT_TIME       240.0   // in [s], there is at most one shower in this time
#define SHOWER_CHANCE   0.8f
#define SHOWER_MIN      60.0f   // in [s]
#define SHOWER_MAX      110.0f
#define FADE_IN         14.0f
#define FADE_OUT        18.0f
#define WET_TIME        25.0f   // until the floor is wet
#define DRY_TIME        70.0f

#define LIGHTNING_TIME   23.0    // in [s], there is at most one lightning in this time
#define LIGHTNING_CHANCE 0.6f
#define NEAR_CHANCE      0.7f    // during a shower

#define MAP_SIZE        2048
#define DROP_COUNT      7800    // both boxes in rainvshader.txt
#define SPLASH_COUNT    840
#define FALL_SPEED      (8.0f*UNITS_PER_METER) // in units/s
#define BOX             72.0f   // the way is repeated, same value as in rainvshader.txt

// 0..1, always the same one for a number
static float Random(const uint32_t n)
{
    uint32_t x = n*2654435761u + 1013904223u;
    x = (x ^ (x >> 16))*0x45d9f3bu;
    x = (x ^ (x >> 16))*0x45d9f3bu;
    return (float)((x ^ (x >> 16)) & 0xffffff)/16777216.0f;
}

CRain::weather_t CRain::GetWeather(const double time)
{
    weather_t weather = { 0.0f, 0.0f };
    const double current = floor(time/SLOT_TIME);
    for(int i=0;i<2;i++) // the floor can still be wet from the last one
    {
        const double slot = current - i;
        const uint32_t seed = 4*(uint32_t)(int64_t)slot;
        if(Random(seed) > SHOWER_CHANCE)
            continue;
        const float length = SHOWER_MIN + (SHOWER_MAX - SHOWER_MIN)*Random(seed + 1);
        const float start = ((float)SLOT_TIME - length)*Random(seed + 2);
        const float strength = 0.55f + 0.45f*Random(seed + 3);
        const float t = (float)(time - slot*SLOT_TIME) - start;
        if(t <= 0.0f)
            continue;
        const float f = std::max(0.0f, std::min(1.0f, std::min(t/FADE_IN, (length - t)/FADE_OUT)));
        weather.rain = std::max(weather.rain, strength*f*f*(3.0f - 2.0f*f));
        const float wet = std::min(1.0f, std::min(t, length)/WET_TIME);
        weather.wet = std::max(weather.wet, wet*std::max(0.0f, 1.0f - std::max(0.0f, t - length)/DRY_TIME));
    }
    return weather;
}

CRain::weather_t CRain::GetWeather(const CBSPLevel* level)
{
    const int mode = CLynx::cfg.GetVarAsInt("rain", SHOWERS);
    if(mode == OFF || !level->IsLoaded() || !level->HasSky())
        return { 0.0f, 0.0f };
    if(mode == ALWAYS)
        return { 0.9f, 1.0f };
    return GetWeather(GetClock());
}

double CRain::GetClock()
{
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

CRain::lightning_t CRain::GetLightning(const double time, const bool raining)
{
    lightning_t lightning = { 0.0f, 0.0f, vec3_t::yAxis, 0.0f, 0.0 };
    const double slot = floor(time/LIGHTNING_TIME);
    const uint32_t seed = 8*(uint32_t)(int64_t)slot + 0x5bd1e995u;
    if(Random(seed) > LIGHTNING_CHANCE)
        return lightning;
    const double start = slot*LIGHTNING_TIME + 1.0 + 14.0*Random(seed + 1); // the thunder is in the same slot
    const float angle = 2.0f*lynxmath::PI*Random(seed + 2);
    lightning.dir = vec3_t(cosf(angle), 0.45f, sinf(angle)).Normalized();
    if((raining || GetWeather(start).rain > 0.3f) && Random(seed + 3) < NEAR_CHANCE)
        lightning.strength = 0.4f + 0.6f*Random(seed + 4);
    lightning.thunder = start + 4.5 - 3.0*lightning.strength; // a strong one is nearer

    const float t = (float)(time - start);
    if(t <= 0.0f || t > 1.5f)
        return lightning;
    // It flickers, but only twice on the street: this should not hurt the eyes
    const float first = std::min(1.0f, t/0.04f)*expf(-9.0f*t);
    const float second = t > 0.16f ? std::min(1.0f, (t - 0.16f)/0.05f)*expf(-5.0f*(t - 0.16f)) : 0.0f;
    const float last = t > 0.42f ? 0.4f*expf(-6.0f*(t - 0.42f)) : 0.0f;
    lightning.flash = (first + 0.8f*second + last)*(1.0f + 0.5f*lightning.strength);
    lightning.light = lightning.strength*std::min(1.0f, 0.7f*first + second);
    return lightning;
}

CRain::lightning_t CRain::GetLightning(const CBSPLevel* level)
{
    const int mode = CLynx::cfg.GetVarAsInt("lightning", 1);
    if(mode == 0 || !level->IsLoaded() || !level->HasSky())
        return { 0.0f, 0.0f, vec3_t::yAxis, 0.0f, 0.0 };
    const bool rain = GetVisibleWeather(level).rain > 0.0f || GetVisibleWeather(level).wet > 0.0f;
    if(mode == 2) // for tests and screenshots
        return { 1.0f, rain ? 1.0f : 0.0f, vec3_t(0.6f, 0.45f, 0.7f).Normalized(), 0.0f, 0.0 };
    lightning_t lightning = GetLightning(GetClock(), rain && CLynx::cfg.GetVarAsInt("rain", SHOWERS) == ALWAYS);
    if(!rain) // switched off, or no HDR
        lightning.light = lightning.strength = 0.0f;
    return lightning;
}

CRain::weather_t CRain::GetVisibleWeather(const CBSPLevel* level)
{
    if(!CLynx::cfg.GetVarAsInt("hdr", 1) || !level->GetLights().active)
        return { 0.0f, 0.0f };
    return GetWeather(level);
}

bool CRain::IsOpenSky(const CBSPLevel* level, const vec3_t& pos)
{
    bsp_sphere_trace_t trace;
    trace.start = pos;
    trace.dir = vec3_t(0.0f, 1000.0f, 0.0f);
    trace.radius = 0.05f;
    level->TraceSphere(&trace);
    return trace.f >= 1.0f || trace.sky;
}

CRain::CRain()
{
    m_usplash = m_urain = m_uvelocity = m_uway = -1;
    m_vao = m_map = m_fbo = 0;
    std::fill(m_area, m_area + 4, 1.0f);
    m_top = m_range = 1.0f;
    m_level = NULL;
    m_weather = { 0.0f, 0.0f };
    m_lightning = { 0.0f, 0.0f, vec3_t::yAxis, 0.0f, 0.0 };
}

CRain::~CRain()
{
    Shutdown();
}

bool CRain::Init()
{
    Shutdown();
    if(!m_shader.Load("rainvshader.txt", "rainfshader.txt"))
        return false;
    const unsigned int program = m_shader.GetProgram();
    m_usplash = glGetUniformLocation(program, "splash");
    m_urain = glGetUniformLocation(program, "rain");
    m_uvelocity = glGetUniformLocation(program, "velocity");
    m_uway = glGetUniformLocation(program, "way");

    glGenTextures(1, &m_map);
    glBindTexture(GL_TEXTURE_2D, m_map);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, MAP_SIZE, MAP_SIZE, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenFramebuffers(1, &m_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_map, 0);
    const bool success = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if(!success)
    {
        fprintf(stderr, "Failed to create the height map for the rain\n");
        return false;
    }
    glGenVertexArrays(1, &m_vao);
    return true;
}

void CRain::Shutdown()
{
    if(m_vao)
        glDeleteVertexArrays(1, &m_vao);
    if(m_fbo)
        glDeleteFramebuffers(1, &m_fbo);
    if(m_map)
        glDeleteTextures(1, &m_map);
    m_vao = m_fbo = m_map = 0;
    m_level = NULL;
    m_weather = { 0.0f, 0.0f };
    m_shader.Unload();
}

void CRain::CreateMap(const CBSPLevel* level, const CShader& depthshader)
{
    m_level = level->GetTriangleData();
    vec3_t min, max;
    bool first = true;
    for(uint32_t i=0;i<level->GetTriangleCount();i++)
    {
        vec3_t v[3];
        level->GetTriangle(i, v);
        for(int j=0;j<3 && !level->IsSky(i) && IsVisible(level->GetGeometryType(i));j++)
        {
            for(int k=0;k<3;k++)
            {
                min[k] = first ? v[j][k] : std::min(min[k], v[j][k]);
                max[k] = first ? v[j][k] : std::max(max[k], v[j][k]);
            }
            first = false;
        }
    }
    const vec3_t border(1.0f, 1.0f, 1.0f);
    min -= border;
    max += border;
    const vec3_t size = max - min;
    const float area[4] = { min.x, min.z, size.x, size.z };
    std::copy(area, area + 4, m_area);
    m_top = max.y;
    m_range = size.y;

    // From above, x and z are on the screen
    const matrix_t view(2.0f/size.x, 0.0f, 0.0f, -2.0f*min.x/size.x - 1.0f,
                        0.0f, 0.0f, 2.0f/size.z, -2.0f*min.z/size.z - 1.0f,
                        0.0f, -2.0f/size.y, 0.0f, 2.0f*max.y/size.y - 1.0f,
                        0.0f, 0.0f, 0.0f, 1.0f);
    matrix_t projection;
    projection.SetIdentity();
    render_pass_t pass;
    pass.shader = &depthshader;
    int viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    glViewport(0, 0, MAP_SIZE, MAP_SIZE);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_CULL_FACE); // a ceiling might have no roof above it
    depthshader.Bind();
    depthshader.SetProjection(projection);
    level->RenderDepth(pass, view);
    glEnable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
}

void CRain::Update(const CBSPLevel* level, const CShader& depthshader, const vec3_t& campos, const float time, const float dt)
{
    m_weather = { 0.0f, 0.0f };
    m_lightning = GetLightning(level);
    if(!m_vao || !level->IsLoaded())
        return;
    m_weather = GetVisibleWeather(level);
    if(m_weather.rain <= 0.0f && m_weather.wet <= 0.0f)
        return;
    if(m_level != level->GetTriangleData())
        CreateMap(level, depthshader);

    // The wind takes the drops with it, but not at once
    const vec3_t wind = CLitter::GetWind(campos, time)*(0.5f*UNITS_PER_METER);
    m_velocity += (wind + vec3_t(0.0f, -FALL_SPEED, 0.0f) - m_velocity)*std::min(1.0f, 1.5f*dt);
    m_velocity.y = -FALL_SPEED;
    for(int i=0;i<LAYERS;i++)
    {
        m_way[i] += m_velocity*(dt*(0.85f + 0.1f*i)); // small drops are slower
        for(int k=0;k<3;k++)
            m_way[i][k] = fmodf(m_way[i][k], BOX);
    }
}

void CRain::Bind(const CShader& shader, const float wet) const
{
    shader.Bind();
    shader.SetRainMap(m_area, m_top, m_range, wet);
    if(!m_map)
        return;
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_RAINMAP);
    glBindTexture(GL_TEXTURE_2D, m_map);
    glActiveTexture(GL_TEXTURE0);
}

const CShader& CRain::Begin(const matrix_t& projection, const matrix_t& view, const int width, const int height) const
{
    Bind(m_shader, m_weather.wet);
    m_shader.SetProjection(projection);
    m_shader.SetModelView(view);
    m_shader.SetTexelSize(1.0f/width, 1.0f/height);
    glUniform1f(m_urain, m_weather.rain);
    glUniform3f(m_uvelocity, m_velocity.x, m_velocity.y, m_velocity.z);
    float way[3*LAYERS];
    for(int i=0;i<3*LAYERS;i++)
        way[i] = m_way[i/3][i%3];
    glUniform3fv(m_uway, LAYERS, way);
    return m_shader;
}

void CRain::End() const
{
    glDepthMask(false);
    glDisable(GL_CULL_FACE);
    glBlendFunc(GL_ONE, GL_ONE);
    glBindVertexArray(m_vao);
    glUniform1i(m_usplash, 0);
    glDrawArrays(GL_TRIANGLES, 0, 6*(int)(DROP_COUNT*m_weather.rain));
    glUniform1i(m_usplash, 1);
    glDrawArrays(GL_TRIANGLES, 0, 6*(int)(SPLASH_COUNT*m_weather.rain));
    glBindVertexArray(0);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_CULL_FACE);
    glDepthMask(true);
}
