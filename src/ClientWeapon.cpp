#include <algorithm>
#include "ClientWeapon.h"
#include "WorldClient.h"

CClientWeapon::CClientWeapon(CWorldClient* world) : m_world(world)
{
    Reset();
}

void CClientWeapon::Reset()
{
    m_trigger.Reset();
    m_blockseq = m_processedseq = 0;
    m_weapon = WEAPON_NONE;
    m_shotid = 0;
    m_shot = shot_input_t();
    m_oldcmds.clear();
    m_world->m_hud.SettleShots(0xffffffff);
}

shot_input_t CClientWeapon::TakeShot()
{
    const shot_input_t shot = m_shot;
    m_shot = shot_input_t();
    return shot;
}

void CClientWeapon::OnProcessed(const uint32_t inputseq)
{
    m_processedseq = inputseq;
    m_world->m_hud.SettleShots(inputseq);
}

bool CClientWeapon::Update(std::vector<std::string>& clcmdlist, const uint32_t inputseq, const uint32_t ticks)
{
    const auto has = [](const std::vector<std::string>& list, const std::string& cmd) {
        return std::find(list.begin(), list.end(), cmd) != list.end(); };
    CClientHUD& hud = m_world->m_hud;
    const weapon_t* weapon = hud.GetWeapon();
    if(hud.health <= 0)
    {
        m_trigger.Reset();
        m_weapon = WEAPON_NONE;
    }
    else if(hud.weapon != m_weapon)
    {
        m_trigger.Change(weapon_t::Get(m_weapon), weapon, ticks);
        m_weapon = hud.weapon;
    }

    // The server changes and reloads the weapon. Until it has done that, nobody knows if there
    // would be a shot
    for(const std::string& cmd : clcmdlist)
    {
        if(has(m_oldcmds, cmd)) // the key is still down
            continue;
        bool wait = cmd == "reload" || cmd == CMD_SIDEARM || cmd == CMD_NEXTWEAPON || cmd == CMD_PREVWEAPON;
        for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
            wait |= i != hud.weapon && cmd == weapon_t::Get(i)->cmd;
        for(int i=0;i<THROW_COUNT;i++)
            if(cmd == throwable_t::Get(i)->cmd && hud.throwables[i] > 0)
            {
                wait = true;
                m_trigger.Block(ticks + THROW_TIME);
            }
        if(wait)
            m_blockseq = inputseq;
    }
    m_oldcmds = clcmdlist;

    const bool fire = has(clcmdlist, "+fire"), zoom = has(clcmdlist, "+zoom");
    clcmdlist.erase(std::remove(clcmdlist.begin(), clcmdlist.end(), "+fire"), clcmdlist.end()); // the server gets the shots
    const bool ready = hud.health > 0 && hud.weapon != WEAPON_NONE && hud.revive == 0 && m_processedseq >= m_blockseq &&
                       hud.GetLoaded() >= weapon->pershot && (!hud.reloading || weapon->reloadsingle);
    const bool shot = m_trigger.Pull(weapon, fire, false, zoom, ready, ticks);
    if(weapon->IsSidearm() && m_trigger.IsSidearmAiming(ticks) && hud.health > 0) // it moves in front of the eyes before the shot
        hud.aimhold = std::max(hud.aimhold, 0.001f*SIDEARM_DRAW_TIME);
    if(!shot)
        return false;

    CObj* player = m_world->GetLocalController();
    const aim_t aim = zoom || m_trigger.IsSidearmAiming(ticks) ? AIM_SIGHTS : weapon_t::IsRunning(player->GetVel()) ? AIM_RUNNING : AIM_STANDING;
    if(weapon->IsSidearm())
        m_trigger.AimSidearm(ticks);
    m_shot.weapon = hud.weapon;
    m_shot.aim = (uint8_t)aim;
    m_shot.id = ++m_shotid;

    vec3_t dir, up, side;
    player->GetRot().GetVec3(&dir, &up, &side);
    hud.ownshot.weapon = hud.weapon;
    if(hud.weapon == WEAPON_ROCKET || hud.weapon == WEAPON_GRENADE) // only the server moves them
    {
        hud.ownshot.start = player->GetEyePos();
        hud.ownshot.bullets.clear();
    }
    else
        hud.ownshot.Trace(m_world->GetInterpWorld(), m_world->GetLocalObj()->GetID(), m_shotid, player->GetEyePos(), -dir, side, up, weapon->GetSpread(aim));
    hud.Shoot(inputseq);
    return true;
}
