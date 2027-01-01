#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include "Shot.h"
#include "Trigger.h"

class CWorldClient;

/// The weapon of our own player. It fires without waiting for the server, and the server gets every shot
/// with the next input. CClient does not know anything about weapons, it only sends this.
class CClientWeapon
{
public:
    explicit CClientWeapon(CWorldClient* world); ///< world has to live longer
    void Reset(); ///< the connection is closed

    /// Call this every frame.
    /// @param clcmdlist  pressed keys. "+fire" is removed, the server does not need it
    /// @param inputseq   sequence number of the next input, see client_input_t::seq
    /// @return true: there was a shot, send it now
    bool Update(std::vector<std::string>& clcmdlist, const uint32_t inputseq, const uint32_t ticks);
    shot_input_t TakeShot(); ///< the shot for the next input. Only once
    /// The server has processed our input up to inputseq. Call this before its HUD is read
    void OnProcessed(const uint32_t inputseq);

private:
    CWorldClient* m_world;
    CTrigger m_trigger;      ///< the same rules as on the server
    uint32_t m_blockseq;     ///< the weapon waits until the server has processed this input, e.g. a reload
    uint32_t m_processedseq; ///< the server has processed this input
    uint8_t  m_weapon;       ///< in the hand in the last frame, see CTrigger::Change
    uint16_t m_shotid;       ///< of the last shot
    shot_input_t m_shot;     ///< not sent yet
    std::vector<std::string> m_oldcmds; ///< of the last frame
};
