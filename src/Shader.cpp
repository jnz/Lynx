#include "lynx.h"
#include <GL/glew.h>
#include <stdio.h>
#include <algorithm> // std::copy
#include "math/vec3.h"
#include "Shader.h"

#define SKELETON_BINDING    0
#define SKELETON_SIZE       (MAX_JOINTS*3*4*(int)sizeof(float))

// All shaders share one buffer: it has the skeleton of the model that is drawn next
static unsigned int g_skeletonbuffer = 0;

CShader::CShader()
{
    m_program = 0;
    m_projection = -1;
    m_modelview = -1;
    m_shadowmatrix = -1;
    m_lightpos = -1;
    m_skinned = -1;
    m_uselightmap = -1;
    m_specular = -1;
    m_modulate = -1;
    m_texelsize = -1;
    m_threshold = -1;
    m_softplanes = -1;
    m_softdistance = -1;
    m_dynlightcount = -1;
    m_dynlightpos = -1;
    m_dynlightcolor = -1;
    m_eyetoworld = -1;
}

CShader::~CShader()
{
    Unload();
}

static unsigned int LoadAndCompileShader(const unsigned int type, const std::string& path)
{
    std::string shadersrc = CLynx::ReadCompleteFile(path);
    if(shadersrc == "")
    {
        fprintf(stderr, "Failed to load shader: %s\n", path.c_str());
        return 0;
    }

    // GLSL has no include: replace  #include "file"  with the content of the file
    const std::string include = "#include \"";
    size_t pos;
    while((pos = shadersrc.find(include)) != std::string::npos)
    {
        const size_t namepos = pos + include.size();
        const size_t end = shadersrc.find('"', namepos);
        const std::string content = end == std::string::npos ? "" :
            CLynx::ReadCompleteFile(CLynx::GetDirectory(path) + shadersrc.substr(namepos, end-namepos));
        if(content == "" || content.find(include) != std::string::npos) // not recursive
        {
            fprintf(stderr, "Invalid include in shader: %s\n", path.c_str());
            return 0;
        }
        shadersrc.replace(pos, end+1-pos, content);
    }

    const unsigned int shader = glCreateShader(type);
    const char* src = shadersrc.c_str();
    glShaderSource(shader, 1, &src, NULL);
    glCompileShader(shader);

    int status;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if(status != GL_TRUE)
    {
        char logbuffer[1024] = "";
        glGetShaderInfoLog(shader, sizeof(logbuffer), NULL, logbuffer);
        fprintf(stderr, "GL compile shader error in %s:\n%s\n", path.c_str(), logbuffer);
        glDeleteShader(shader);
        return 0;
    }

    return shader;
}

bool CShader::Load(const std::string& vertexfile, const std::string& fragmentfile)
{
    Unload();

    const unsigned int vshader = LoadAndCompileShader(GL_VERTEX_SHADER, CLynx::GetBaseDirFX() + vertexfile);
    const unsigned int fshader = LoadAndCompileShader(GL_FRAGMENT_SHADER, CLynx::GetBaseDirFX() + fragmentfile);
    if(!vshader || !fshader)
    {
        glDeleteShader(vshader); // zero is silently ignored
        glDeleteShader(fshader);
        return false;
    }

    m_program = glCreateProgram();
    glAttachShader(m_program, vshader);
    glAttachShader(m_program, fshader);
    glLinkProgram(m_program);
    // the shaders are deleted together with the program
    glDeleteShader(vshader);
    glDeleteShader(fshader);

    int status;
    glGetProgramiv(m_program, GL_LINK_STATUS, &status);
    if(status != GL_TRUE)
    {
        char logbuffer[1024] = "";
        glGetProgramInfoLog(m_program, sizeof(logbuffer), NULL, logbuffer);
        fprintf(stderr, "GL program link error (%s, %s):\n%s\n",
                vertexfile.c_str(), fragmentfile.c_str(), logbuffer);
        Unload();
        return false;
    }

    m_projection = glGetUniformLocation(m_program, "projection");
    m_modelview = glGetUniformLocation(m_program, "modelview");
    m_shadowmatrix = glGetUniformLocation(m_program, "shadowmatrix");
    m_lightpos = glGetUniformLocation(m_program, "lightpos");
    m_uselightmap = glGetUniformLocation(m_program, "uselightmap");
    m_specular = glGetUniformLocation(m_program, "specular");
    m_pbr = glGetUniformLocation(m_program, "pbr");
    m_texscale = glGetUniformLocation(m_program, "texscale");
    m_emissive = glGetUniformLocation(m_program, "emissive");
    m_glow = glGetUniformLocation(m_program, "glow");
    m_redeyes = glGetUniformLocation(m_program, "redeyes");
    m_fuel = glGetUniformLocation(m_program, "fuel");
    m_reach = glGetUniformLocation(m_program, "reach");
    m_modulate = glGetUniformLocation(m_program, "modulate");
    m_texelsize = glGetUniformLocation(m_program, "texelsize");
    m_threshold = glGetUniformLocation(m_program, "threshold");
    m_softplanes = glGetUniformLocation(m_program, "softplanes");
    m_softdistance = glGetUniformLocation(m_program, "softdistance");
    m_dynlightcount = glGetUniformLocation(m_program, "dynlightcount");
    m_dynlightpos = glGetUniformLocation(m_program, "dynlightpos");
    m_dynlightcolor = glGetUniformLocation(m_program, "dynlightcolor");
    m_eyetoworld = glGetUniformLocation(m_program, "eyetoworld");

    m_spotlight = glGetUniformLocation(m_program, "spotlight");
    m_spotpos = glGetUniformLocation(m_program, "spotpos");
    m_spotcolor = glGetUniformLocation(m_program, "spotcolor");
    m_spotradius = glGetUniformLocation(m_program, "spotradius");
    m_ambient = glGetUniformLocation(m_program, "ambient");
    m_fog = glGetUniformLocation(m_program, "fog");
    m_fogsteps = glGetUniformLocation(m_program, "fogsteps");
    m_groundfog = glGetUniformLocation(m_program, "groundfog");
    m_flowarea = glGetUniformLocation(m_program, "flowarea");
    m_rainarea = glGetUniformLocation(m_program, "rainarea");
    m_rain = glGetUniformLocation(m_program, "rainwater");
    m_rainheight = glGetUniformLocation(m_program, "rainheight");
    m_lightningdir = glGetUniformLocation(m_program, "lightningdir");
    m_lightning = glGetUniformLocation(m_program, "lightning");
    m_skyflash = glGetUniformLocation(m_program, "skyflash");
    m_time = glGetUniformLocation(m_program, "time");
    m_occlusion = glGetUniformLocation(m_program, "occlusion");
    m_viewscale = glGetUniformLocation(m_program, "viewscale");
    m_film = glGetUniformLocation(m_program, "film");
    m_dimlamps = glGetUniformLocation(m_program, "dimlamps");
    m_dimlampcount = glGetUniformLocation(m_program, "dimlampcount");

    m_fade = glGetUniformLocation(m_program, "fade");
    m_studio = glGetUniformLocation(m_program, "studio");
    m_closeup = glGetUniformLocation(m_program, "closeup");
    m_dye = glGetUniformLocation(m_program, "dye");
    m_dirt = glGetUniformLocation(m_program, "dirt");
    m_burnt = glGetUniformLocation(m_program, "burnt");
    m_barrel = glGetUniformLocation(m_program, "barrel");
    m_barrelsize = glGetUniformLocation(m_program, "barrelsize");
    m_wounds = glGetUniformLocation(m_program, "wounds");
    m_woundcount = glGetUniformLocation(m_program, "woundcount");
    m_woundblood = glGetUniformLocation(m_program, "woundblood");
    m_skinned = glGetUniformLocation(m_program, "skinned");
    const unsigned int skeleton = glGetUniformBlockIndex(m_program, "Skeleton");
    if(skeleton != GL_INVALID_INDEX)
    {
        glUniformBlockBinding(m_program, skeleton, SKELETON_BINDING);
        if(!g_skeletonbuffer) // there has to be a buffer, even if nothing is animated
        {
            glGenBuffers(1, &g_skeletonbuffer);
            glBindBuffer(GL_UNIFORM_BUFFER, g_skeletonbuffer);
            glBufferData(GL_UNIFORM_BUFFER, SKELETON_SIZE, NULL, GL_STREAM_DRAW);
            glBindBuffer(GL_UNIFORM_BUFFER, 0);
        }
        glBindBufferBase(GL_UNIFORM_BUFFER, SKELETON_BINDING, g_skeletonbuffer);
    }

    // The texture units never change
    glUseProgram(m_program);
    glUniform1i(glGetUniformLocation(m_program, "tex"), SHADER_TEXUNIT_DIFFUSE);
    glUniform1i(glGetUniformLocation(m_program, "normalmap"), SHADER_TEXUNIT_NORMAL);
    glUniform1i(glGetUniformLocation(m_program, "lightmap"), SHADER_TEXUNIT_LIGHTMAP);
    glUniform1i(glGetUniformLocation(m_program, "shadowmap"), SHADER_TEXUNIT_SHADOW);
    glUniform1i(glGetUniformLocation(m_program, "ormmap"), SHADER_TEXUNIT_ORM);
    glUniform1i(glGetUniformLocation(m_program, "rainmap"), SHADER_TEXUNIT_RAINMAP);
    glUniform1i(glGetUniformLocation(m_program, "materials"), SHADER_TEXUNIT_MATERIALS);
    glUniform1i(m_closeup, -1);
    glUniform1f(m_texscale, 1.0f);
    glUniform1i(glGetUniformLocation(m_program, "bloom"), SHADER_TEXUNIT_BLOOM);
    glUniform1i(glGetUniformLocation(m_program, "scenedepth"), SHADER_TEXUNIT_SCENEDEPTH);
    glUniform1i(glGetUniformLocation(m_program, "skymap"), SHADER_TEXUNIT_SKY);
    glUniform1i(glGetUniformLocation(m_program, "fogflow"), SHADER_TEXUNIT_FOGFLOW);
    for(int i=0;i<MAX_DYNLIGHTS;i++)
    {
        const std::string name = "dynshadow" + std::to_string(i);
        glUniform1i(glGetUniformLocation(m_program, name.c_str()), SHADER_TEXUNIT_DYNSHADOW + i);
    }
    glUseProgram(0);

    return true;
}

void CShader::Unload()
{
    if(m_program)
        glDeleteProgram(m_program);
    m_program = 0;
}

void CShader::Bind() const
{
    glUseProgram(m_program);
}

void CShader::SetProjection(const matrix_t& m) const
{
    glUniformMatrix4fv(m_projection, 1, GL_FALSE, m.pm);
}

void CShader::SetModelView(const matrix_t& m) const
{
    glUniformMatrix4fv(m_modelview, 1, GL_FALSE, m.pm);
}

void CShader::SetShadowMatrix(const matrix_t& m) const
{
    glUniformMatrix4fv(m_shadowmatrix, 1, GL_FALSE, m.pm);
}

void CShader::SetLightPos(const vec3_t& pos) const
{
    glUniform3f(m_lightpos, pos.x, pos.y, pos.z);
}

void CShader::SetSkeleton(const float* rows, const int joints) const
{
    glUniform1i(m_skinned, rows ? 1 : 0);
    if(!rows)
        return;
    assert(joints <= MAX_JOINTS);
    glBindBuffer(GL_UNIFORM_BUFFER, g_skeletonbuffer);
    glBufferData(GL_UNIFORM_BUFFER, SKELETON_SIZE, NULL, GL_STREAM_DRAW); // don't wait for the last model
    glBufferSubData(GL_UNIFORM_BUFFER, 0, joints*3*4*sizeof(float), rows);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void CShader::DrawFaded(const float fade, const std::function<void()>& draw) const
{
    if(fade >= 1.0f)
        return;
    if(fade <= 0.0f)
    {
        draw();
        return;
    }
    glColorMask(false, false, false, false);
    draw();
    glColorMask(true, true, true, true);
    Bind();
    glUniform1f(m_fade, fade);
    draw();
    Bind();
    glUniform1f(m_fade, 0.0f);
}

void CShader::SetWounds(const float* wounds, const int count, const float blood) const
{
    const int used = count < MAX_WOUNDS ? count : MAX_WOUNDS;
    glUniform1i(m_woundcount, used);
    if(used < 1)
        return;
    glUniform4fv(m_wounds, used, wounds + 4*(count - used));
    glUniform1f(m_woundblood, blood);
}

void CShader::SetDye(const float* top, const float* bottom) const
{
    float dye[8];
    std::copy(top, top + 4, dye);
    std::copy(bottom, bottom + 4, dye + 4);
    glUniform4fv(m_dye, 2, dye);
}

void CShader::SetDirt(const float* dirt) const
{
    glUniform4fv(m_dirt, 1, dirt);
}

void CShader::SetCloseUp(const int layer) const
{
    glUniform1i(m_closeup, layer);
}

void CShader::SetBurnt(const float black, const float heat) const
{
    glUniform2f(m_burnt, black, heat);
}

void CShader::SetBarrel(const vec3_t& muzzle, const float glow, const float length, const float radius) const
{
    glUniform4f(m_barrel, muzzle.x, muzzle.y, muzzle.z, glow);
    glUniform2f(m_barrelsize, length, radius);
}

void CShader::SetUseLightmap(const bool uselightmap) const
{
    glUniform1i(m_uselightmap, uselightmap ? 1 : 0);
}

void CShader::SetFuel(const float amount, const float* reach) const
{
    glUniform1f(m_fuel, amount);
    if(reach)
        glUniform1fv(m_reach, PUDDLE_DIRECTIONS, reach);
}

void CShader::SetStudio(const vec3_t& color) const
{
    glUniform3f(m_studio, color.x, color.y, color.z);
}

void CShader::SetRedEyes(const float redeyes) const
{
    glUniform1f(m_redeyes, redeyes);
}

void CShader::SetGlow(const float glow) const
{
    glUniform1f(m_glow, glow);
}

void CShader::SetSpecular(const float specular) const
{
    glUniform1f(m_specular, specular);
}

void CShader::SetMaterial(const bool pbr, const float texscale, const float emissive) const
{
    glUniform1i(m_pbr, pbr ? 1 : 0);
    glUniform1f(m_texscale, texscale);
    glUniform1f(m_emissive, emissive);
}

void CShader::SetModulate(const bool modulate) const
{
    glUniform1i(m_modulate, modulate ? 1 : 0);
}

void CShader::SetTexelSize(const float x, const float y) const
{
    glUniform2f(m_texelsize, x, y);
}

void CShader::SetThreshold(const float threshold) const
{
    glUniform1f(m_threshold, threshold);
}

void CShader::SetSoftPlanes(const float nearplane, const float farplane, const float distance) const
{
    glUniform2f(m_softplanes, nearplane, farplane);
    glUniform1f(m_softdistance, distance);
}

void CShader::SetSpotLight(const bool active, const vec3_t& pos, const vec3_t& color,
                           const float radius, const float ambient) const
{
    glUniform1i(m_spotlight, active ? 1 : 0);
    glUniform3f(m_spotpos, pos.x, pos.y, pos.z);
    glUniform3f(m_spotcolor, color.x, color.y, color.z);
    glUniform1f(m_spotradius, radius);
    glUniform1f(m_ambient, ambient);
}

void CShader::SetFog(const vec3_t& color, const float density, const int steps, const float time, const float occlusion) const
{
    glUniform4f(m_fog, color.x, color.y, color.z, density);
    glUniform1i(m_fogsteps, steps);
    glUniform1f(m_time, time);
    glUniform1f(m_occlusion, occlusion);
}

void CShader::SetGroundFog(const float floor, const float density) const
{
    glUniform2f(m_groundfog, floor, density);
}

void CShader::SetFlowArea(const float x, const float z, const float size) const
{
    glUniform3f(m_flowarea, x, z, size);
}

void CShader::SetRainMap(const float* area, const float top, const float range, const float wet) const
{
    glUniform4fv(m_rainarea, 1, area);
    glUniform3f(m_rainheight, top, range, wet);
}

void CShader::SetRain(const float rain, const float wet) const
{
    glUniform2f(m_rain, rain, wet);
}

void CShader::SetLightning(const vec3_t& dir, const float light, const float flash) const
{
    glUniform3f(m_lightningdir, dir.x, dir.y, dir.z);
    glUniform1f(m_lightning, light);
    glUniform1f(m_skyflash, flash);
}

void CShader::SetFilm(const float look, const float hurt, const float time, const float aim) const
{
    glUniform4f(m_film, look, hurt, time, aim);
}

void CShader::SetDimLamps(const float* lamps, const int count) const
{
    assert(count <= MAX_DIMLAMPS);
    glUniform1i(m_dimlampcount, count);
    if(count > 0)
        glUniform4fv(m_dimlamps, count, lamps);
}

void CShader::SetViewScale(const float x, const float y) const
{
    glUniform2f(m_viewscale, x, y);
}

void CShader::SetDynLights(const dynlight_t* lights, const int count, const matrix_t& eyetoworld) const
{
    assert(count <= MAX_DYNLIGHTS);
    float pos[MAX_DYNLIGHTS*4], color[MAX_DYNLIGHTS*3];
    for(int i=0;i<count;i++)
    {
        for(int j=0;j<3;j++)
        {
            pos[i*4+j] = lights[i].pos[j];
            color[i*3+j] = lights[i].color[j];
        }
        pos[i*4+3] = lights[i].radius;
    }

    glUniform1i(m_dynlightcount, count);
    glUniformMatrix4fv(m_eyetoworld, 1, GL_FALSE, eyetoworld.pm);
    if(count > 0)
    {
        glUniform4fv(m_dynlightpos, count, pos);
        glUniform3fv(m_dynlightcolor, count, color);
    }
}
