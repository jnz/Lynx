#pragma once
#include "GameObj.h"
#include "Weapon.h"

enum item_type_t
{
    ITEM_AMMO = 0,  // for all weapons
    ITEM_HEALTH,
    ITEM_WEAPON,
    ITEM_COUNT      // make this the last item
};

// Something useful on the floor. CGameZombie decides where it appears, and
// who takes it.
class CGameObjItem :
    public CGameObj
{
public:
    CGameObjItem(CWorld* world, const item_type_t type, const weapon_type_t weapon=WEAPON_NONE) : CGameObj(world), m_type(type)
    {
        SetRadius(Radius());
        SetResource(CLynx::GetBaseDirModel() + (type == ITEM_AMMO ? "ammo/ammo.md5mesh" :
                                                type == ITEM_HEALTH ? "medkit/medkit.md5mesh" : weapon_t::Get(weapon)->resource));
        SetWeaponType(weapon);
        AddFlags(OBJ_FLAGS_ITEM | OBJ_FLAGS_NOGRAVITY); // it is placed on the floor
    }

    virtual int  GetType() const { return GAME_OBJ_TYPE_ITEM; }
    item_type_t  GetItemType() const { return m_type; }
    static float Radius() { return 0.6f; }

    // Is the player close enough to take it?
    bool         IsTouching(const CObj* player) const
    {
        const vec3_t diff = player->GetOrigin() - GetOrigin();
        const float feet = diff.y - player->GetRadius() + GetRadius();
        return diff.x*diff.x + diff.z*diff.z < 2.0f*2.0f && feet > -2.5f && feet < 1.5f;
    }

private:
    const item_type_t m_type;
};
