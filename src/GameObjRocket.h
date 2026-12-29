#pragma once
#include "GameObjProjectile.h"

class CGameObjRocket :
    public CGameObjProjectile
{
public:
    CGameObjRocket(CWorld* world);

    // Wallhit notification
    virtual void     OnHitWall(const vec3_t& location, const vec3_t& normal);
    virtual void     OnHitObj(const vec3_t& location, CGameObj* obj);

    // Rocket speed
    static float     GetRocketSpeed() { return 35.0f; } // m/s
};
