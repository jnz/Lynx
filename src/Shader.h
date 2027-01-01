#pragma once

#include <functional>
#include <string>
#include "math/vec3.h"
#include "math/matrix.h"
#include "LevelLights.h"

// Vertex attribute locations, shared by every shader in baselynx/fx.
// If you change this, you need to change the layout(location=...) in the
// vertex shaders too.
enum
{
    SHADER_ATTRIB_POSITION = 0,
    SHADER_ATTRIB_NORMAL,
    SHADER_ATTRIB_TEXCOORD,
    SHADER_ATTRIB_TANGENT,  // xyz: tangent, w: direction of the bitangent
    SHADER_ATTRIB_LIGHTMAP, // lightmap texture coordinates
    SHADER_ATTRIB_COLOR = 6,
    SHADER_ATTRIB_JOINTS,   // MD5: 2 attributes with 4 joints each, see skin.txt
    SHADER_ATTRIB_WEIGHTS = SHADER_ATTRIB_JOINTS + 2
};

#define MAX_JOINTS          128 // same value as in skin.txt
#define MAX_WOUNDS          16  // same value as in fshader.txt
#define MAX_DYNLIGHTS       8 // same value as in dynlight.txt
#define MAX_DIMLAMPS        8  // same value as in fshader.txt
#define PUDDLE_DIRECTIONS   16  // same value as in puddlefshader.txt

// Texture units, OpenGL 3.3 guarantees 16
enum
{
    SHADER_TEXUNIT_DIFFUSE = 0,
    SHADER_TEXUNIT_NORMAL,
    SHADER_TEXUNIT_LIGHTMAP,
    SHADER_TEXUNIT_SHADOW,
    SHADER_TEXUNIT_DYNSHADOW, // one unit for each dynamic light
    SHADER_TEXUNIT_ORM = SHADER_TEXUNIT_DYNSHADOW + MAX_DYNLIGHTS, // PBR: ambient occlusion, roughness, metalness
    SHADER_TEXUNIT_RAINMAP,
    SHADER_TEXUNIT_MATERIALS, // close-up of the skin and cloth of a zombie

    // Post processing and particles, not used together with the ones above
    SHADER_TEXUNIT_BLOOM = SHADER_TEXUNIT_NORMAL,
    SHADER_TEXUNIT_SCENEDEPTH = SHADER_TEXUNIT_NORMAL,
    SHADER_TEXUNIT_SKY = SHADER_TEXUNIT_LIGHTMAP, // puddles
    SHADER_TEXUNIT_FOGFLOW = SHADER_TEXUNIT_LIGHTMAP
};

// Layers of the close-up materials, same order as in closeup.txt. Behind them are the normal maps
enum zombie_material_t
{
    ZOMBIE_SKIN = 0,
    ZOMBIE_FLESH,
    ZOMBIE_CLOTH,
    ZOMBIE_BURNT,
    ZOMBIE_MATERIALS
};

// A linked GLSL program. A shader doesn't need to have all of the uniforms,
// setting a missing one is silently ignored.
class CShader
{
public:
    CShader();
    ~CShader();

    bool Load(const std::string& vertexfile, const std::string& fragmentfile); // relative to the fx folder
    void Unload();

    // Activate the shader. The Set* functions below change the active shader.
    void Bind() const;
    unsigned int GetProgram() const { return m_program; } // for uniforms that only one class needs

    void SetProjection(const matrix_t& m) const;
    void SetModelView(const matrix_t& m) const;
    void SetShadowMatrix(const matrix_t& m) const;
    void SetLightPos(const vec3_t& pos) const;
    // MD5: three rows of 4 floats for every joint. NULL: not animated
    void SetSkeleton(const float* rows, const int joints) const;
    // Bullet holes: position in the bind pose and radius. The last MAX_WOUNDS are used.
    // blood: 0..1, how much is around the holes
    // Draw something half transparent, 0 = solid, 1 = invisible. The first pass is only for the
    // depth, so that the back and the inside of the model can't be seen through the front
    void DrawFaded(const float fade, const std::function<void()>& draw) const;
    void SetWounds(const float* wounds, const int count, const float blood) const;
    // Colors above and below the belt and the dirt of a zombie, 4 floats each: see fshader.txt
    void SetDye(const float* top, const float* bottom) const;
    void SetDirt(const float* dirt) const;
    // Layer in SHADER_TEXUNIT_MATERIALS, see zombie_material_t. -1: none
    void SetCloseUp(const int layer) const;
    // Skin and cloth after a fire. black: 0..1, heat: 0..1, glowing cracks
    void SetBurnt(const float black, const float heat) const;
    // Hot end of a barrel. muzzle: before the animation, x is forward. glow: 0..1
    // length and radius: of the hot part, in the units of the model
    void SetBarrel(const vec3_t& muzzle, const float glow, const float length, const float radius) const;
    void SetUseLightmap(const bool uselightmap) const;
    void SetSpecular(const float specular) const; // strength of the highlights
    // pbr: the surface is described by the texture in SHADER_TEXUNIT_ORM.
    // texscale: how often is the texture repeated, compared to the coordinates of the level
    // emissive: brightness of the bright parts of the texture without any light (lamps)
    void SetMaterial(const bool pbr, const float texscale, const float emissive) const;
    /// Brightness of the lamps that are reflected by the weapon in the hands. 0 = off
    void SetStudio(const vec3_t& color) const;
    void SetRedEyes(const float redeyes) const; // only for the models of tools/zombie, 0 = normal eyes
    void SetGlow(const float glow) const; // things to pick up can be seen in the dark
    // Burning fuel on the floor instead of water. amount: 0 = water. reach: how far it gets in
    // PUDDLE_DIRECTIONS directions, 0..1
    void SetFuel(const float amount, const float* reach) const;
    void SetModulate(const bool modulate) const;
    void SetTexelSize(const float x, const float y) const;
    void SetThreshold(const float threshold) const;
    void SetSoftPlanes(const float nearplane, const float farplane, const float distance) const;
    // Flashlight. The position is in eye space, the direction is the view direction
    void SetSpotLight(const bool active, const vec3_t& pos, const vec3_t& color, const float radius, const float ambient) const;
    void SetFog(const vec3_t& color, const float density, const int steps, const float time, const float occlusion) const;
    void SetGroundFog(const float floor, const float density) const; // see fogfshader.txt
    void SetFlowArea(const float x, const float z, const float size) const; // see CFogFlow
    // Height map of the level, see CRain. area: x, z of the corner and the size
    void SetRainMap(const float* area, const float top, const float range, const float wet) const;
    void SetRain(const float rain, const float wet) const; // puddles, 0..1
    void SetLightning(const vec3_t& dir, const float light, const float flash) const; // see CRain::GetLightning
    // look: strength of the film look, hurt and aim: 0..1. See tonemapfshader.txt
    void SetFilm(const float look, const float hurt, const float time, const float aim) const;
    // Lamps that are darker at the moment. xyz: position in eye space, w: brightness 0..1
    void SetDimLamps(const float* lamps, const int count) const;
    void SetViewScale(const float x, const float y) const;
    void SetDynLights(const dynlight_t* lights, const int count, const matrix_t& eyetoworld) const; // positions in eye space

private:
    unsigned int m_program;
    int m_projection;
    int m_modelview;
    int m_shadowmatrix;
    int m_lightpos;
    int m_skinned;
    int m_studio;
    int m_fade;
    int m_closeup;
    int m_dye, m_dirt, m_burnt, m_barrel, m_barrelsize;
    int m_wounds, m_woundcount, m_woundblood;
    int m_uselightmap;
    int m_specular;
    int m_pbr;
    int m_texscale;
    int m_emissive;
    int m_glow, m_redeyes;
    int m_fuel, m_reach;
    int m_modulate;
    int m_texelsize;
    int m_threshold;
    int m_softplanes;
    int m_softdistance;
    int m_dynlightcount;
    int m_dynlightpos;
    int m_dynlightcolor;
    int m_eyetoworld;
    int m_spotlight, m_spotpos, m_spotcolor, m_spotradius, m_ambient;
    int m_fog, m_fogsteps, m_groundfog, m_flowarea, m_rainarea, m_rainheight, m_rain, m_lightningdir, m_lightning, m_skyflash, m_time, m_occlusion, m_viewscale, m_film;
    int m_dimlamps, m_dimlampcount;

    // Rule of three
    CShader(const CShader&);
    CShader& operator=(const CShader&);
};

// How much of the level was drawn?
struct level_stats_t
{
    uint32_t chunks = 0, triangles = 0, calls = 0; // see bsp_chunk_t
};

// Everything a model has to know to draw itself. The scene is drawn more than
// once per frame (shadow map, camera), each time with different shaders.
struct render_pass_t
{
    const CShader* shader;    // level and MD5
    const CShader* shadersky = NULL; // sky of the level, not used for shadows
    level_stats_t* stats = NULL; // counts what is drawn
};
