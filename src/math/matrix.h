#pragma once

struct vec3_t;
struct quaternion_t;

/**
    4x4 matrix for the transformation of points, m1*m2 applies m2 first.

    All angles are in degree. The default constructor does not set any values.

    column-major order. 16 consecutive floats. as in OpenGL.

    @verbatim
    1 0 0 1
    0 1 0 2
    0 0 1 3
    0 0 0 1

    In memory:
    float m[] = { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  1, 2, 3, 1 };
    0  4  8 12
    1  5  9 13
    2  6 10 14
    3  7 11 15

    Access:
    m[3][0] = 1
    m[3][1] = 2
    m[3][2] = 3

    m[x][y] | m[column][row]
    i = column*4 + row
    pm[i] = 1
    @endverbatim
*/
class matrix_t
{
public:
    union
    {
        float m[4][4]; ///< m[column][row]
        float pm[16]; ///< the same values in the order of OpenGL
    };

    matrix_t();
    /// Copy
    matrix_t(matrix_t* src);
    /// The arguments are in the order of a matrix on paper: the first four are the first row
    matrix_t(float m11, float m21, float m31, float m41,
             float m12, float m22, float m32, float m42,
             float m13, float m23, float m33, float m43,
             float m14, float m24, float m34, float m44);
    /// Rotation matrix
    matrix_t(const quaternion_t& q);

    bool Inverse(matrix_t* out); ///< *out can be the matrix itself. false: there is no inverse matrix. this method is btw. not that expensive.
    /// Determinant
    float Det() const;

    /// Copy row 0..3 to f4[0..3]
    void GetRow(unsigned int row, float* f4) const;

    /// All values are 0
    void SetZeroMatrix();
    /// No transformation
    void SetIdentity();
    /// Movement, without a rotation
    void SetTranslation(float dx, float dy, float dz);
    /// The same factor for all directions
    void SetScale(float scale);

    /// Rotation around the x axis
    void SetRotationX(float wx);
    /// Rotation around the y axis
    void SetRotationY(float wy);
    /// Rotation around the z axis
    void SetRotationZ(float wz);
    void SetRotationZXY(const vec3_t* angles); ///< (x = pitch, y = yaw, z = roll)
    void SetRotationYXZ(const vec3_t* angles); ///< (x = pitch, y = yaw, z = roll)
    /// Rotation around an axis (normalized). Attention: the direction is the opposite one
    /// of SetRotationX/Y/Z
    void SetRotation(const vec3_t* axis, float angle);

    /// Projection matrix.
    /// @param fovy         vertical field of view
    /// @param aspect       width/height of the screen
    /// @param nearZ, farZ  distance of the clipping planes, > 0
    void Perspective(const float fovy, const float aspect, const float nearZ, const float farZ);
    /// Projection matrix from the size of the near plane, like glFrustum
    void Frustum(const float left, const float right, const float bottom, const float top, const float nearZ, const float farZ);
    /// Projection matrix without perspective, for the HUD and shadow maps. Like glOrtho
    void Ortho(const float left, const float right,
               const float bottom, const float top,
               const float nearZ, const float farZ);

    /// Object to world: YXZ rotation and position. position can be NULL
    void SetTransform(const vec3_t* position, const vec3_t* angles);
    void SetCamTransform(const vec3_t* position, const vec3_t* angles); ///< camera ZXY angle order (Inverse of SetTransform)
    /// World to camera, position and rotation are the ones of the camera
    void SetCamTransform(const vec3_t& position, const quaternion_t& quat);
    void GetVec3Cam(vec3_t* dir, vec3_t* up, vec3_t* side); ///< only useful after SetCamTransform. NULL is allowed, the camera looks along -dir

    void MultiplyVec3(vec3_t *pDest, const vec3_t* pV) const; ///< pDest = M * pV. pV can be pDest
    void MultiplyVec3Fast(vec3_t *pDest, const vec3_t* pV) const; ///< the same without the division by w: only for matrices without a projection
};

/// pDest = pMx1 * pMx2. pDest has to be another matrix than the two factors
void MatrixMultiply(matrix_t *pDest, const matrix_t *pMx1, const matrix_t *pMx2);

/// Matrix product, m2 is applied first
const matrix_t operator*(const matrix_t& m1, const matrix_t& m2);
