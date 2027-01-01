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
    ITEM_SAMPLE,    // hidden: a tube with the virus, the next wave has fewer zombies
    ITEM_PAINKILLERS, // some health, but only for a while
    ITEM_COUNT      // make this the last item
};

/// Color of a virus sample: the better, the rarer
enum sample_t
{
    SAMPLE_NONE = 0,
    SAMPLE_GREEN,
    SAMPLE_YELLOW,
    SAMPLE_RED,
    SAMPLE_COUNT    // make this the last one
};

// Something useful on the floor. CGameZombie decides where it appears, and
// who takes it.
class CGameObjItem :
    public CGameObj
{
public:
    CGameObjItem(CWorld* world, const item_type_t type, const weapon_type_t weapon=WEAPON_NONE,
                 const sample_t sample=SAMPLE_GREEN) : CGameObj(world), m_type(type), m_sample(type == ITEM_SAMPLE ? sample : SAMPLE_NONE)
    {
        SetRadius(Radius());
        SetResource(CLynx::GetBaseDirModel() + (type == ITEM_AMMO ? GetAmmoResource(weapon) :
                                                type == ITEM_HEALTH ? "medkit/medkit.md5mesh" :
                                                type == ITEM_MOLOTOV ? "molotov/molotov.md5mesh" :
                                                type == ITEM_FLARE ? "flare/flare.md5mesh" :
                                                type == ITEM_DEFIB ? "aed/aed.md5mesh" :
                                                type == ITEM_PAINKILLERS ? "painkillers/painkillers.md5mesh" :
                                                type == ITEM_SAMPLE ? GetSampleResource(sample) : weapon_t::Get(weapon)->resource));
        m_ammotype = type == ITEM_AMMO ? weapon_t::GetAmmoType(weapon) : WEAPON_NONE;
        Fill();
        if(type == ITEM_WEAPON) // it is visible, a box is not
            SetWeaponType(weapon);
        AddFlags(OBJ_FLAGS_ITEM | OBJ_FLAGS_NOGRAVITY); // it is placed on the floor
    }

    virtual int  GetType() const { return GAME_OBJ_TYPE_ITEM; }
    item_type_t  GetItemType() const { return m_type; }
    sample_t     GetSample() const { return m_sample; } ///< SAMPLE_NONE = this is something else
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

    /// The sample does not glow like the other items, only the liquid is a bit brighter, see CRenderer::DrawScene
    static std::string GetSampleResource(const sample_t sample)
    {
        const std::string name = sample == SAMPLE_RED ? "sample_red" : sample == SAMPLE_YELLOW ? "sample_yellow" : "sample";
        return name + "/" + name + ".md5mesh";
    }

    /// What the player can read after taking it, see CClientHUD::AddPickup
    static std::string GetPickupText(const int type, const int detail, const int count)
    {
        const std::string number = "+" + std::to_string(count);
        switch(type)
        {
        case ITEM_AMMO:        return number + " " + weapon_t::Get(detail)->name + " ammo";
        case ITEM_HEALTH:      return number + " health";
        case ITEM_PAINKILLERS: return number + " health for a while";
        case ITEM_WEAPON:      return weapon_t::Get(detail)->name;
        case ITEM_MOLOTOV:     return "Molotov cocktail";
        case ITEM_FLARE:       return "Flare";
        case ITEM_DEFIB:       return "Defibrillator";
        case ITEM_SAMPLE:      return std::string(detail == SAMPLE_RED ? "Red" : detail == SAMPLE_YELLOW ? "Yellow" : "Green") + " virus sample";
        default:               return "";
        }
    }

    int           m_ammo; ///< bullets that are left in the box

private:
    weapon_type_t m_ammotype;
    const item_type_t m_type;
    const sample_t m_sample;
};
