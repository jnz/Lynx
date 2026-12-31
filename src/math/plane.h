#pragma once

#include "vec3.h"
#include "mathconst.h"

/// Where is a point, seen from a plane? The front is the side of the normal
enum pointplane_t { POINTPLANE_BACK=0, POINT_ON_PLANE, POINTPLANE_FRONT }; // do not change order

/// Plane in space: all points p with m_n*p + m_d = 0
struct plane_t
{
    plane_t(void) : m_d(0.0f) {}
    /// See SetupPlane
    plane_t(vec3_t p1, vec3_t p2, vec3_t p3);
    /// See SetupPlane
    plane_t(vec3_t p, vec3_t n);
    /// See SetupPlane
    plane_t(float a, float b, float c, float d);
    /// Use these values directly, n has to be normalized
    plane_t(const vec3_t& n, const float d) : m_n(n), m_d(d) {}

    /// Plane through three points. The points are counter-clockwise, seen from the front
    void SetupPlane(const vec3_t& p1,
                    const vec3_t& p2,
                    const vec3_t& p3);
    /// Plane through the point p with the normal n (any length)
    void SetupPlane(vec3_t p, vec3_t n);
    /// Use these values directly, n has to be normalized
    void SetupPlane(vec3_t n, float d);
    /// Plane a*x + b*y + c*z + d = 0, the values get normalized
    void SetupPlane(float a, float b, float c, float d);

    /// Nearest point on the plane
    vec3_t Project(const vec3_t& point) const;

    /// Intersection with the line p + f*v. false: the line is parallel to the plane.
    /// f can have any value, so test if it is between 0 and 1 for a line segment
    bool GetIntersection(float *f, const vec3_t& p, const vec3_t& v) const;
    /// Distance to the plane, negative behind it
    float GetDistFromPlane(const vec3_t& p) const;
    /// In front, behind or on the plane? epsilon: thickness of the plane
    pointplane_t Classify(const vec3_t& p, const float epsilon = lynxmath::EPSILON) const;
    /// Does the line from a to b touch the plane? Always true if the line is parallel to it
    bool IsPlaneBetween(const vec3_t&a, const vec3_t& b) const;

    // Plane Data
    vec3_t m_n; ///< normal vector, length 1
    float m_d; ///< negative distance of the origin along the normal
};

bool operator==(plane_t const &a, plane_t const &b);
bool operator!=(plane_t const &a, plane_t const &b);
