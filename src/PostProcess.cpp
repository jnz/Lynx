#include "lynx.h"
#include <GL/glew.h>
#include <stdio.h>
#include <algorithm>
#include "PostProcess.h"

CPostProcess::CPostProcess()
{
    m_width = 0;
    m_height = 0;
    m_vao = 0;
    m_samples = 0;
    m_msfbo = m_mscolor = m_msdepth = 0;
    m_fbo = 0;
    m_color = 0;
    m_depth = 0;
    m_depthcopyfbo = 0;
    m_depthcopy = 0;
    m_copyfbo = m_copy = 0;
    m_fogfbo = m_fog = 0;
    for(int i=0;i<BLOOM_LEVELS;i++)
        m_bloomfbo[i] = m_bloom[i] = 0;
}

CPostProcess::~CPostProcess()
{
    Shutdown();
}

bool CPostProcess::Init(int width, int height)
{
    Shutdown();
    if(!m_shaderdown.Load("postvshader.txt", "bloomdownfshader.txt") ||
       !m_shaderup.Load("postvshader.txt", "bloomupfshader.txt") ||
       !m_shadertonemap.Load("postvshader.txt", "tonemapfshader.txt") ||
       !m_shaderfog.Load("postvshader.txt", "fogfshader.txt") ||
       !m_shaderfogadd.Load("postvshader.txt", "fogaddfshader.txt"))
        return false;

    glGenVertexArrays(1, &m_vao);
    return Resize(width, height);
}

void CPostProcess::Shutdown()
{
    DeleteTextures();
    if(m_vao)
        glDeleteVertexArrays(1, &m_vao);
    m_vao = 0;
    m_shaderdown.Unload();
    m_shaderup.Unload();
    m_shadertonemap.Unload();
    m_shaderfog.Unload();
    m_shaderfogadd.Unload();
}

bool CPostProcess::Resize(int width, int height)
{
    DeleteTextures();
    m_width = width;
    m_height = height;
    if(!CreateTextures())
    {
        fprintf(stderr, "Failed to create the HDR framebuffer\n");
        DeleteTextures();
        return false;
    }
    return true;
}

static int BloomSize(int size, int level)
{
    return std::max(size >> (level+1), 1);
}

static bool CreateTarget(unsigned int* fbo, unsigned int* texture,
                         int width, int height, bool depth, GLenum filter)
{
    glGenTextures(1, texture);
    glBindTexture(GL_TEXTURE_2D, *texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if(depth)
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    else
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, NULL);
    glBindTexture(GL_TEXTURE_2D, 0);

    if(!*fbo)
    {
        glGenFramebuffers(1, fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
        if(depth)
        {
            glDrawBuffer(GL_NONE);
            glReadBuffer(GL_NONE);
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, depth ? GL_DEPTH_ATTACHMENT : GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, *texture, 0);
    const bool success = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return success;
}

bool CPostProcess::CreateTextures()
{
    bool success = CreateTarget(&m_fbo, &m_color, m_width, m_height, false, GL_NEAREST) &&
                   CreateTarget(&m_fbo, &m_depth, m_width, m_height, true, GL_NEAREST) &&
                   CreateTarget(&m_depthcopyfbo, &m_depthcopy, m_width, m_height, true, GL_NEAREST) &&
                   CreateTarget(&m_copyfbo, &m_copy, m_width, m_height, false, GL_LINEAR) &&
                   CreateTarget(&m_fogfbo, &m_fog, BloomSize(m_width, 0), BloomSize(m_height, 0), false, GL_NEAREST);
    for(int i=0;i<BLOOM_LEVELS && success;i++)
        success = CreateTarget(&m_bloomfbo[i], &m_bloom[i],
                               BloomSize(m_width, i), BloomSize(m_height, i), false, GL_LINEAR);
    if(success && m_samples > 1 && !CreateMultisample())
    {
        fprintf(stderr, "No antialiasing\n"); // not critical
        DeleteMultisample();
    }
    return success;
}

bool CPostProcess::CreateMultisample()
{
    GLint maxsamples = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &maxsamples);
    const int samples = std::min(m_samples, (int)maxsamples);
    if(samples < 2)
        return false;

    glGenRenderbuffers(1, &m_mscolor);
    glBindRenderbuffer(GL_RENDERBUFFER, m_mscolor);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA16F, m_width, m_height);
    glGenRenderbuffers(1, &m_msdepth);
    glBindRenderbuffer(GL_RENDERBUFFER, m_msdepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, m_width, m_height);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);

    glGenFramebuffers(1, &m_msfbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_msfbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_mscolor);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_msdepth);
    const bool success = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return success;
}

void CPostProcess::DeleteMultisample()
{
    glDeleteFramebuffers(1, &m_msfbo);
    glDeleteRenderbuffers(1, &m_mscolor);
    glDeleteRenderbuffers(1, &m_msdepth);
    m_msfbo = m_mscolor = m_msdepth = 0;
}

void CPostProcess::DeleteTextures()
{
    DeleteMultisample();
    // zero is silently ignored
    glDeleteFramebuffers(1, &m_fbo);
    glDeleteFramebuffers(1, &m_depthcopyfbo);
    glDeleteFramebuffers(BLOOM_LEVELS, m_bloomfbo);
    glDeleteFramebuffers(1, &m_fogfbo);
    glDeleteTextures(1, &m_fog);
    m_fogfbo = m_fog = 0;
    glDeleteFramebuffers(1, &m_copyfbo);
    glDeleteTextures(1, &m_copy);
    m_copyfbo = m_copy = 0;
    glDeleteTextures(1, &m_color);
    glDeleteTextures(1, &m_depth);
    glDeleteTextures(1, &m_depthcopy);
    glDeleteTextures(BLOOM_LEVELS, m_bloom);
    m_fbo = m_depthcopyfbo = m_color = m_depth = m_depthcopy = 0;
    for(int i=0;i<BLOOM_LEVELS;i++)
        m_bloomfbo[i] = m_bloom[i] = 0;
}

void CPostProcess::Begin() const
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_msfbo ? m_msfbo : m_fbo);
    glViewport(0, 0, m_width, m_height);
}

unsigned int CPostProcess::CopyDepth() const
{
    const unsigned int scene = m_msfbo ? m_msfbo : m_fbo;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, scene);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_depthcopyfbo);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, scene);
    return m_depthcopy;
}

unsigned int CPostProcess::CopyColor() const
{
    const GLint width = m_width, height = m_height;
    if(m_msfbo) // it is not possible to mix the samples and to change the size at once
    {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_msfbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_fbo);
        glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_bloomfbo[0]);
    glBlitFramebuffer(0, 0, width, height, 0, 0, BloomSize(width, 0), BloomSize(height, 0),
                      GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, m_msfbo ? m_msfbo : m_fbo);
    return m_bloom[0];
}

unsigned int CPostProcess::CopyScene() const
{
    const unsigned int scene = m_msfbo ? m_msfbo : m_fbo;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, scene);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_copyfbo);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, scene);
    return m_copy;
}

const CShader& CPostProcess::BeginFog(const float nearplane, const float farplane) const
{
    if(m_msfbo) // alpha marks the sky
    {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_msfbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_fbo);
        glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, m_fogfbo);
    glViewport(0, 0, BloomSize(m_width, 0), BloomSize(m_height, 0));
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_SCENEDEPTH);
    glBindTexture(GL_TEXTURE_2D, m_depthcopy);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DIFFUSE);
    glBindTexture(GL_TEXTURE_2D, m_color);
    m_shaderfog.Bind();
    m_shaderfog.SetSoftPlanes(nearplane, farplane, 1.0f);
    return m_shaderfog;
}

void CPostProcess::EndFog(const float nearplane, const float farplane) const
{
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // scene*alpha + fog
    Begin();
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_SRC_ALPHA);
    m_shaderfogadd.Bind();
    m_shaderfogadd.SetSoftPlanes(nearplane, farplane, 1.0f);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DIFFUSE);
    glBindTexture(GL_TEXTURE_2D, m_fog);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_SCENEDEPTH);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(0);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
}

void CPostProcess::End(const float filmlook, const float hurt, const float time, const float aim) const
{
    if(m_msfbo) // mix the samples
    {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_msfbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_fbo);
        glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glBindVertexArray(m_vao);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DIFFUSE);

    // Bright parts of the image, each level has got half the size
    m_shaderdown.Bind();
    for(int i=0;i<BLOOM_LEVELS;i++)
    {
        const int srcwidth = i == 0 ? m_width : BloomSize(m_width, i-1);
        const int srcheight = i == 0 ? m_height : BloomSize(m_height, i-1);
        glBindFramebuffer(GL_FRAMEBUFFER, m_bloomfbo[i]);
        glViewport(0, 0, BloomSize(m_width, i), BloomSize(m_height, i));
        glBindTexture(GL_TEXTURE_2D, i == 0 ? m_color : m_bloom[i-1]);
        m_shaderdown.SetTexelSize(1.0f/srcwidth, 1.0f/srcheight);
        m_shaderdown.SetThreshold(i == 0 ? 1.0f : 0.0f);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    // Add the small levels to the larger ones
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    m_shaderup.Bind();
    for(int i=BLOOM_LEVELS-2;i>=0;i--)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, m_bloomfbo[i]);
        glViewport(0, 0, BloomSize(m_width, i), BloomSize(m_height, i));
        glBindTexture(GL_TEXTURE_2D, m_bloom[i+1]);
        m_shaderup.SetTexelSize(1.0f/BloomSize(m_width, i+1), 1.0f/BloomSize(m_height, i+1));
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // To the screen
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, m_width, m_height);
    m_shadertonemap.Bind();
    m_shadertonemap.SetFilm(filmlook, hurt, time, aim);
    glBindTexture(GL_TEXTURE_2D, m_color);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_BLOOM);
    glBindTexture(GL_TEXTURE_2D, m_bloom[0]);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DIFFUSE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glEnable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}
