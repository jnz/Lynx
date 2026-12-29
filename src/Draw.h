#pragma once

#include "math/vec3.h"
#include "math/matrix.h"

struct draw_vertex_t
{
    vec3_t pos;
    float  u, v;
    float  color[4]; // rgba
};

// Draw simple textured geometry without any lighting: menu, HUD, font and
// particles. The geometry is collected with AddQuad/AddLine and ends up on the
// screen when one of the Flush functions is called.
class CDraw
{
public:
    static bool Init(); // requires an OpenGL context
    static void Shutdown();

    static void SetMatrix(const matrix_t& mvp); // model view projection matrix

    // Fade out everything that is close to the scene. depthtexture = 0: off
    static void SetSoftDepth(const unsigned int depthtexture,
                             const float nearplane = 0.0f, const float farplane = 0.0f);
    static void SetSoftDistance(const float distance); // fade out range in [m]
    // true: add the color to the background (fire), false: normal blending
    static void SetAdditive(const bool additive);

    // true: multiply the background by 2*color (stains). Overrides SetAdditive
    static void SetModulate(const bool modulate);

    static void AddTriangle(const draw_vertex_t& a, const draw_vertex_t& b, const draw_vertex_t& c);
    static void AddQuad(const draw_vertex_t quad[4]); // counter-clockwise
    static void AddRect(const float x, const float y, // y is pointing down
                        const float width, const float height,
                        const float left = 0.0f, const float top = 1.0f, // texture coordinates
                        const float right = 1.0f, const float bottom = 0.0f);
    static void Flush(const unsigned int texture); // draw all quads with this texture, 0 = no texture

    static void AddLine(const vec3_t& from, const vec3_t& to, const vec3_t& color);
    static void FlushLines();
};
