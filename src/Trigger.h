#pragma once
#include <stdint.h>
#include "Weapon.h"

/// When does a weapon fire? The client uses it for its own player and tells the server about
/// every shot. The server uses it for players without a client (see CGameObjPlayer::CmdFire),
/// and nextfire to check the shots of the clients. All times are in ms.
class CTrigger
{
public:
    CTrigger() { Reset(); }
    void     Reset();

    /// Call this every frame. true: fire a shot now
    /// @param active  the fire key is down
    /// @param click   it was pressed since the last call, even if it is already up again
    /// @param aiming  the player is looking through the sights or the scope
    /// @param ready   there is ammo in the magazine, and nobody is reloading
    bool     Pull(const weapon_t* weapon, const bool active, const bool click, const bool aiming, const bool ready, const uint32_t now);
    /// Another weapon is in the hand. Only the sidearm doesn't have to wait for the bolt of the other weapon
    void     Change(const weapon_t* from, const weapon_t* to, const uint32_t now);
    /// Not before this time
    void     Block(const uint32_t until);
    /// The sidearm stays in front of the eyes for a moment after a shot
    void     AimSidearm(const uint32_t now) { m_sidearmaim = now + SIDEARM_AIM_TIME; }
    bool     IsSidearmAiming(const uint32_t now) const { return now < m_sidearmaim; }

    /// The server gets a shot from a client. The network makes some of them late, so the next one can
    /// seem to be too early. On average, nobody is faster than the weapon. false: this is not possible
    bool     Accept(const weapon_t* weapon, const uint32_t now);

    uint32_t GetNextFire() const { return m_nextfire; } ///< the weapon is ready again

private:
    bool     m_shotdone;     ///< the weapon has already fired since the fire key is down
    bool     m_firedown;     ///< fire key in the last frame
    uint32_t m_burststart;   ///< time of the first shot since the fire key is down
    uint32_t m_clickend;     ///< until then the last click counts, 0 = it is done
    uint32_t m_sidearmaim;   ///< until then the sidearm is aiming after a shot
    uint32_t m_nextfire;
    uint32_t m_otherfire;    ///< m_nextfire of the weapon before the sidearm
};
