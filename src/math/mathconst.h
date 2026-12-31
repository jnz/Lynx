#pragma once
#include <math.h>

#if defined(WIN32) || defined(_WIN32)
#define LYNX_INLINE    __forceinline
#else
#define LYNX_INLINE    inline
#endif

/// Constants and basic functions
namespace lynxmath
{
    const float PI = 3.141592654f; ///< 180 degree
    const float PI_HALF = (PI*0.5f); ///< 90 degree
    const float SQRT_2_HALF = 0.707106781186547f; ///< sqrt(2)/2
    const float SQRT_2 = 1.4142135623730950488f; ///< sqrt(2)
    const float EPSILON = 0.00001f; ///< smaller differences are not important
    const float DEGTORAD = PI / 180.0f; ///< degree*DEGTORAD = rad
    const float RADTODEG = 180.0f / PI; ///< rad*RADTODEG = degree

    LYNX_INLINE float InvSqrt(float x) // 1/sqrt(x)
    {
        return 1.0f/sqrtf(x);
    }

    /// Square root
    LYNX_INLINE float Sqrt(float x)
    {
        return sqrtf(x);
    }
}

