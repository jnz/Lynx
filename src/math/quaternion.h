#pragma once

#include "vec3.h"
#include "matrix.h"

/// Rotation in space. A quaternion needs less memory than a matrix, and it is easy to
/// get a smooth movement between two of them (Slerp).
///
/// q1*q2 rotates first with q2 and then with q1. All rotations need a length of 1.
struct quaternion_t
{
    float x, y, z, w; ///< x, y, z: axis*sin(angle/2), w: cos(angle/2)
    static const quaternion_t identity; ///< no rotation

    quaternion_t()
    {
        *this = identity;
    }

    quaternion_t(float _x, float _y, float _z, float _w) : x(_x), y(_y), z(_z), w(_w) {}

    /// See RotationAxis. v = axis, a = angle (rad)
    quaternion_t(const vec3_t& v, float a)
    {
        RotationAxis(v, a);
    }

    /// Rotation between q1 (t=0) and q2 (t=1), see Slerp
    quaternion_t(const quaternion_t& q1, const quaternion_t& q2, const float t)
    {
        Slerp(this, q1, q2, t);
    }

    void FromMatrix(const matrix_t &mx); ///< construct from rotation matrix
    void ToMatrix(matrix_t& m) const; ///< convert to rotation matrix
    void GetVec3(vec3_t* dir, vec3_t* up, vec3_t* side) const; ///< get the 3 axis vectors of this quaternion, NULL is allowed. dir is +z: an object looks along -dir

    void RotationAxis(vec3_t v, float a); ///< v: rotation axis, a rotation angle in [rad]

    /// Opposite rotation, only valid with a length of 1
    void Invert();
    /// Copy with the opposite rotation
    quaternion_t Inverse() const;

    /// Set the length to 1, against small errors after many multiplications
    void Normalize();
    /// Copy with a length of 1
    quaternion_t Normalized() const;
    /// Is the length 1? (with epsilon test)
    bool IsNormalized() const;

    /// Combine two rotations, q is the first one
    quaternion_t operator *(const quaternion_t& q) const;

    /// Rotate a vector
    vec3_t Vec3Multiply(const vec3_t& vin) const;

    void ComputeW(); ///< compute w from x, y, z, assuming a normal quaternion with w <= 0 (MD5 files)

    /// Dot product: 1 or -1 for the same rotation
    static float ScalarMultiply(const quaternion_t &q1, const quaternion_t &q2);
    /// Spherical interpolation on the shortest way from q1 (t=0) to q2 (t=1)
    static void Slerp(quaternion_t *pDest, const quaternion_t& q1, const quaternion_t& q2, const float t);
};

bool operator == (const quaternion_t& a, const quaternion_t& b); ///< with epsilon test (lynxmath::EPSILON)
bool operator != (const quaternion_t& a, const quaternion_t& b); ///< with epsilon test (lynxmath::EPSILON)

LYNX_INLINE vec3_t quaternion_t::Vec3Multiply(const vec3_t& vin) const
{
    const float qx =  (w * vin.x) + (y * vin.z) - (z * vin.y);
    const float qy =  (w * vin.y) + (z * vin.x) - (x * vin.z);
    const float qz =  (w * vin.z) + (x * vin.y) - (y * vin.x);
    const float qw = -(x * vin.x) - (y * vin.y) - (z * vin.z);

    return vec3_t( (qx * w) + (qw * -x) + (qy * -z) - (qz * -y),
                   (qy * w) + (qw * -y) + (qz * -x) - (qx * -z),
                   (qz * w) + (qw * -z) + (qx * -y) - (qy * -x) );
}

