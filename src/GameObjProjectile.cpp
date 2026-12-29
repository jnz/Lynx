#include <algorithm>
#include "GameObjProjectile.h"
#include "GameObjPlayer.h"

CGameObjProjectile::CGameObjProjectile(CWorld* world) : CGameObj(world)
{
    SetOwner(0); // someone should take later the ownership
    SetRadius(0.2f);

    // remove it after 14 seconds no matter what:
    m_think.AddFunc(new CThinkFuncRemoveMe(GetWorld()->GetLeveltime() + 14000, GetWorld(), this));
}

void CGameObjProjectile::Explode(const vec3_t& location, const vec3_t& normal, const float size)
{
    std::vector<int> objtypes;
    objtypes.push_back(GAME_OBJ_TYPE_PLAYER);
    objtypes.push_back(GAME_OBJ_TYPE_ZOMBIE);
    DealDamageToNearbyObjs(location, GetWorld()->GetNearObjByTypeList(location, GetSplashDamageRadius(), GetID(), objtypes));

    // Move the explosion away from the wall, so that its light can reach the wall
    vec3_t center = location + normal*1.5f;
    if(!GetWorld()->IsVisible(location, center))
        center = location;
    SpawnParticleExplosion(center, size);
    CreateSoundObj(center, CLynx::GetBaseDirSound() + CLynx::GetRandNumInStr("explosion%i.ogg", 2), 300);
    FadeOut();
}

void CGameObjProjectile::FadeOut()
{
    // The particle system would disappear, if we delete the object straight
    // away (it's linked to the object).
    // remove us in 1400 ms, give the particle system time to fade out
    // meanwhile the object is a ghost
    SetVel(vec3_t::origin); // no need to move anymore
    AddFlags(OBJ_FLAGS_GHOST); // this makes the object invisible, but not the particle system
    m_think.RemoveAll(); // remove the safety delete thinkfunc, which might interrupt our fadeout
    m_think.AddFunc(new CThinkFuncRemoveMe(GetWorld()->GetLeveltime() + 1400, GetWorld(), this));
}

void CGameObjProjectile::DealDamageToNearbyObjs(const vec3_t& location,
                                            const std::vector<CObj*>& nearobjs)
{
    bool killed_me = false;
    float damage;
    const float base_damage = GetDamage();
    CGameObjPlayer* player;
    CClientInfo* client = NULL; // to modify the client HUD

    // let's figure out who fired this
    player = (CGameObjPlayer*)GetWorld()->GetObj(GetOwner());
    if(player)
    {
        if(player->GetType() != GAME_OBJ_TYPE_PLAYER)
        {
            assert(0); // is this ok?
            player = NULL;
        }
        else
        {
            client = player->GetClient();
            if(!client)
                player = NULL;
        }
    }

    // for every hit object:
    for(std::vector<CObj*>::const_iterator hititer =
            nearobjs.begin();
            hititer != nearobjs.end();
            hititer++)
    {
        CGameObj* hitobj = (CGameObj*)(*hititer);
        assert(hitobj->GetType() > GAME_OBJ_TYPE_OBJ); // make sure we get valid types here
        // now we deal some damage to the object

        // Full damage for a direct hit, zero at the splash radius
        const vec3_t diff = hitobj->GetOrigin() - location;
        const float dist = std::max(diff.Abs() - hitobj->GetRadius(), 0.0f);
        damage = base_damage * (1.0f - dist/GetSplashDamageRadius());
        if(hitobj->GetID() == GetOwner())
            damage *= GetOwnerFactor();
        if(damage < 1.0f || !GetWorld()->IsVisible(location, hitobj->GetOrigin()))
            continue;

        hitobj->DealDamage((int)(damage+0.5f),
                           hitobj->GetOrigin(),
                           diff.Normalized()*35.0f, // away from the explosion
                           this,
                           killed_me);
        if(player && hitobj->GetID() != player->GetID())
            client->hud.hits++;
        if(!killed_me || !player) // object is not dead or no owner, continue
            continue;
        if(hitobj->GetID() == player->GetID())
        {
            client->hud.score--; // self kill, too bad
        }
        else
        {
            // we have killed someone, we should give the
            // original owner of the projectile some credit points
            client->hud.score++;
        }
    }
}
