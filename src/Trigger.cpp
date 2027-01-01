#include <algorithm>
#include "Trigger.h"

#define SHOT_TOLERANCE      400     // ms, a shot can seem to be so much too early, see CTrigger::Accept

void CTrigger::Reset()
{
    m_shotdone = m_firedown = false;
    m_burststart = m_clickend = m_sidearmaim = m_nextfire = m_otherfire = 0;
}

bool CTrigger::Pull(const weapon_t* weapon, const bool active, const bool click, const bool aiming, const bool ready, const uint32_t now)
{
    if(!active || click)
        m_shotdone = false;
    if(click || (active && !m_firedown))
        m_clickend = now + CLICK_BUFFER;
    m_firedown = active;

    // A short click with an automatic weapon is one shot
    const bool automatic = weapon->automatic && !(weapon->aimsingle && aiming) && (!m_shotdone || now - m_burststart >= SINGLE_SHOT_TIME);
    const bool wanted = (active && (automatic || !m_shotdone)) || now < m_clickend;
    if(!wanted || !ready || now < m_nextfire)
        return false;
    if(weapon->IsSidearm() && !aiming && now >= m_sidearmaim)
    {
        // From the hip: the weapon has to be in front of the eyes at first
        m_sidearmaim = now + SIDEARM_AIM_TIME;
        m_nextfire = now + SIDEARM_DRAW_TIME;
        m_clickend = m_nextfire + CLICK_BUFFER;
        return false;
    }
    // The frame rate must not change the rate of fire
    const bool continuous = m_shotdone && now - m_nextfire < weapon->firespeed/2;
    m_nextfire = (continuous ? m_nextfire : now) + weapon->firespeed;
    if(!m_shotdone)
        m_burststart = now;
    m_shotdone = active; // the key might be up again
    m_clickend = 0;
    return true;
}

void CTrigger::Change(const weapon_t* from, const weapon_t* to, const uint32_t now)
{
    // Changing the weapon is not a way to shoot faster. Only the sidearm doesn't have
    // to wait, but the other weapon still has to when it comes back.
    m_clickend = m_sidearmaim = 0;
    if(to->IsSidearm())
    {
        m_otherfire = m_nextfire;
        m_nextfire = now + to->raisetime;
    }
    else
        m_nextfire = std::max(from->IsSidearm() ? std::max(m_nextfire, m_otherfire) : m_nextfire, now + to->raisetime);
}

void CTrigger::Block(const uint32_t until)
{
    m_nextfire = std::max(m_nextfire, until);
}

bool CTrigger::Accept(const weapon_t* weapon, const uint32_t now)
{
    if(m_nextfire > now + SHOT_TOLERANCE)
        return false;
    m_nextfire = std::max(m_nextfire, now) + weapon->firespeed;
    return true;
}
