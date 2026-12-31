#pragma once
#include "GameObj.h"
#include "Weapon.h"
#include <algorithm>

enum item_type_t
{
    ITEM_AMMO = 0,  // a box with bullets for one weapon
    ITEM_HEALTH,
    ITEM_WEAPON,
    ITEM_MOLOTOV,
    ITEM_FLARE,
    ITEM_DEFIB,     // to revive a dead player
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
        SetResource(CLynx::GetBaseDirModel() + (type == ITEM_AMMO ? GetAmmoResource(weapon) :
                                                type == ITEM_HEALTH ? "medkit/medkit.md5mesh" :
                                                type == ITEM_MOLOTOV ? "molotov/molotov.md5mesh" :
                                                type == ITEM_FLARE ? "flare/flare.md5mesh" :
                                                type == ITEM_DEFIB ? "aed/aed.md5mesh" : weapon_t::Get(weapon)->resource));
        m_ammotype = type == ITEM_AMMO ? weapon_t::GetAmmoType(weapon) : WEAPON_NONE;
        Fill();
        if(type == ITEM_WEAPON) // it is visible, a box is not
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

    /// The box is as full as a new one: two thirds of the reserve, at least one magazine
    void          Fill()
    {
        const weapon_t* weapon = weapon_t::Get(m_ammotype);
        m_ammo = weapon->reserve > 0 ? std::max(weapon->clip, 2*weapon->reserve/3) : 0;
    }
    weapon_type_t GetAmmoType() const { return m_ammotype; } ///< see weapon_t::GetAmmoType. WEAPON_NONE = this is not a box
    /// Model of the box, relative to the model directory. The clients know from it what is inside
    static std::string GetAmmoResource(const int weapon)
    {
        const std::string name = std::string("ammo_") + (weapon_t::Get(weapon_t::GetAmmoType(weapon))->cmd + 2); // w_mp5
        return name + "/" + name + ".md5mesh";
    }

    int           m_ammo; ///< bullets that are left in the box

private:
    weapon_type_t m_ammotype;
    const item_type_t m_type;
};
