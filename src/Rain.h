#pragma once

#include <string>
#include "Shader.h"

class CBSPLevel;

/*
    Showers of rain, some minutes apart. The drops are only where the sky is open:
    a height map of the level, seen from above, is created once for every level. It
    is also used for the wet floor (fshader.txt).

    The time of a shower depends on the clock, so all players have rain at the same
    time without the network, and the server knows that a fire is burning in the rain.
*/
class CRain
{
public:
    enum mode_t { OFF = 0, SHOWERS, ALWAYS };

    struct weather_t
    {
        float rain; // 0..1, amount of drops
        float wet;  // 0..1, the floor needs some time to get wet, and to dry again
    };
    static weather_t GetWeather(const double time); // in s
    static weather_t GetWeather(const CBSPLevel* level); // now, with the setting "rain". Also for the server
    static weather_t GetVisibleWeather(const CBSPLevel* level); // for the client: nothing without hdr and lamps
    // Far away and only in the clouds, or near: this one lights up the street for a moment, and
    // there is thunder. The near ones are only in a shower
    struct lightning_t
    {
        float  flash;   // of the clouds, 0 = nothing
        float  light;   // 0..1, on the street
        vec3_t dir;     // to the bright place in the clouds
        float  strength; // 0..1, 0 = far away, without thunder
        double thunder; // time in s
    };
    static lightning_t GetLightning(const double time, const bool raining=false); // in s. raining: always
    static lightning_t GetLightning(const CBSPLevel* level); // now, with the settings. For the client
    static double GetClock(); // for the functions above, in s

    static bool IsOpenSky(const CBSPLevel* level, const vec3_t& pos);

    CRain();
    ~CRain();

    bool Init(); // requires an OpenGL context
    void Shutdown();
    bool IsActive() const { return m_vao != 0; }

    // Before the scene is drawn: changes the framebuffer and the viewport
    void Update(const CBSPLevel* level, const CShader& depthshader, const vec3_t& campos, const float time, const float dt);
    float GetRain() const { return m_weather.rain; }
    float GetWet() const { return m_weather.wet; }

    // Light of a lightning. For the street, the shader also needs the height map
    void SetLightning(const CShader& shader) const { shader.SetLightning(m_lightning.dir, m_map ? m_lightning.light : 0.0f, m_lightning.flash); }

    // Height map for a shader. wet: of the floor
    void Bind(const CShader& shader, const float wet) const;

    // Set the lights of the shader between Begin and End
    const CShader& Begin(const matrix_t& projection, const matrix_t& view, const int width, const int height) const;
    void End() const;

    enum { LAYERS = 4 }; // same value as in rainvshader.txt

private:
    void CreateMap(const CBSPLevel* level, const CShader& depthshader);

    CShader m_shader;
    int     m_usplash, m_urain, m_uvelocity, m_uway;
    unsigned int m_vao; // empty, but OpenGL needs one
    unsigned int m_map, m_fbo;
    float   m_area[4];   // x, z of the corner and the size
    float   m_top, m_range;
    const void* m_level; // the map belongs to this level
    weather_t m_weather;
    lightning_t m_lightning;
    vec3_t  m_velocity;
    vec3_t  m_way[LAYERS]; // of the drops until now

    // Rule of three
    CRain(const CRain&);
    CRain& operator=(const CRain&);
};
