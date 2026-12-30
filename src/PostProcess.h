#pragma once

#include "Shader.h"

#define BLOOM_LEVELS        6

/*
    The scene is rendered to a floating point texture, so colors can be
    brighter than 1.0 (explosions). Very bright parts are glowing (bloom), and
    at the end everything is mapped to the range of the screen.

    Usage: Begin(), draw the scene, End(). The HUD is drawn after End().
*/
class CPostProcess
{
public:
    CPostProcess();
    ~CPostProcess();

    bool Init(int width, int height);
    bool Resize(int width, int height);
    void Shutdown();
    bool IsActive() const { return m_fbo != 0; }

    void Begin() const;
    void End(const float filmlook, const float hurt, const float time, const float aim) const; // see CShader::SetFilm

    // Smooth the edges of the geometry. Has to be set before Init.
    void SetSamples(int samples) { m_samples = samples; }

    // Fog and ambient occlusion, half resolution. The caller sets the lights
    // of the shader between BeginFog and EndFog. Needs CopyDepth.
    const CShader& BeginFog(const float nearplane, const float farplane) const;
    void EndFog(const float nearplane, const float farplane) const;

    // Copy the depth of the current scene, required by the soft particles
    unsigned int CopyDepth() const;
    // Half resolution. Only valid until End, because the bloom uses the same texture
    unsigned int CopyColor() const;
    // Full resolution, for the haze
    unsigned int CopyScene() const;

private:
    bool CreateTextures();
    bool CreateMultisample();
    void DeleteTextures();
    void DeleteMultisample();

    CShader m_shaderdown;
    CShader m_shaderup;
    CShader m_shadertonemap;
    CShader m_shaderfog;
    CShader m_shaderfogadd;

    int m_width, m_height;
    unsigned int m_vao; // empty, but OpenGL needs one
    unsigned int m_fbo;
    unsigned int m_color;
    unsigned int m_depth;
    int m_samples; // 0 or 1: no antialiasing
    unsigned int m_msfbo; // the scene is drawn to this one, if antialiasing is active
    unsigned int m_mscolor;
    unsigned int m_msdepth;
    unsigned int m_depthcopyfbo;
    unsigned int m_depthcopy;
    unsigned int m_copyfbo;
    unsigned int m_copy;
    unsigned int m_fogfbo;
    unsigned int m_fog;
    unsigned int m_bloomfbo[BLOOM_LEVELS];
    unsigned int m_bloom[BLOOM_LEVELS];

    // Rule of three
    CPostProcess(const CPostProcess&);
    CPostProcess& operator=(const CPostProcess&);
};
