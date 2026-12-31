#pragma once

#include "math/plane.h"

/// Index of CFrustum::planes
enum frustum_plane_t
{
    plane_near = 0, plane_left, plane_right, plane_up, plane_down, plane_far
};

/// The part of the world that the camera can see. Everything outside of it does not
/// have to be drawn.
struct CFrustum
{
    /// Has to be called whenever the camera has moved.
    /// @param origin          position of the camera
    /// @param dir, up, side   directions of the camera, normalized. side is right
    /// @param fovY            vertical field of view in degree
    /// @param ratio           width/height of the screen
    /// @param near, far       distance of the clipping planes
    void Setup(const vec3_t& origin,
               const vec3_t& dir,
               const vec3_t& up,
               const vec3_t& side,
               float fovY, float ratio,
               float near, float far);

    bool TestSphere(const vec3_t& point, const float radius) const; ///< Is a part of the sphere inside of the frustum? Sometimes true for a sphere next to an edge
    bool TestPlane(const plane_t& plane) const; ///< Is the plane visible to the frustum?

    plane_t planes[6]; ///< see frustum_plane_t
    vec3_t ftl, ftr, fbl, fbr; ///< corners of the far plane: top/bottom, left/right
    vec3_t ntl, ntr, nbl, nbr; ///< corners of the near plane
    vec3_t pos; ///< position of the camera
};
