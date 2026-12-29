#pragma once
#include <math.h>

#if defined(WIN32) || defined(_WIN32)
#define LYNX_INLINE    __forceinline
#else
#define LYNX_INLINE    inline
#endif

namespace lynxmath
{
    const float PI = 3.141592654f;
    const float PI_HALF = (PI*0.5f);
    const float SQRT_2_HALF = 0.707106781186547f;
    const float SQRT_2 = 1.4142135623730950488f;
    const float EPSILON = 0.00001f;
    const float DEGTORAD = PI / 180.0f;
    const float RADTODEG = 180.0f / PI;

    LYNX_INLINE float InvSqrt(float x) // 1/sqrt(x)
    {
        return 1.0f/sqrtf(x);
    }

    LYNX_INLINE float Sqrt(float x)
    {
        return sqrtf(x);
    }
}

