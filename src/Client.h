#pragma once

#include <enet/enet.h>
#include "Trigger.h"
#include "WorldClient.h"
#include "GameLogic.h"
#include "ClientInfo.h"
#include "NetStats.h"
#include <deque>

/**
    CClient is the network side of the client. It provides the data for
    CWorldClient.

    At the moment, CClient also takes care of the user input. This should be
    moved to a class of its own.
 */
class CClient
{
public:
    /// world and gamelogic have to live longer than the client
    CClient(CWorldClient* world, CGameLogic* gamelogic);
    ~CClient();

    /// password: NULL = use the setting "password"
    bool Connect(const char* server, const int port, const char* password=NULL);
    /// Close the connection
    void Shutdown();
    /// After the end of the connection, see disconnect_reason_t
    uint32_t GetDisconnectReason() const { return m_disconnectreason; }
    bool WasInGame() const { return m_wasingame; } ///< or was there never a connection?

    bool IsConnecting() { return m_isconnecting && m_server; } ///< are we trying to connect to a server?
    bool IsConnected() { return m_server && !m_isconnecting; } ///< do we have a network connection
    bool IsRunning() { return (m_server != NULL); } ///< if false, we are no longer connected
    bool IsInGame() { return IsConnected() && m_world->GetBSP()->IsLoaded(); } ///< we are connected and playing on the server

    /// Receive the packets, read the input and send it. Has to be called every frame
    void Update(const float dt, const uint32_t ticks);

    void SetInputActive(bool active) { m_inputactive = active; } ///< false: the keys are for someone else
    /// For the net graph
    const CNetStats& GetNetStats() const { return m_stats; }
    /// Time to the server and back in ms
    uint32_t GetPing() const { return m_server ? m_server->roundTripTime : 0; }
    /// How much the ping changes, in ms
    uint32_t GetPingVariance() const { return m_server ? m_server->roundTripTimeVariance : 0; }
    void AddCommand(const std::string& cmd) { m_consolecmds.push_back(cmd); } ///< for the server
    std::vector<std::string> TakeMessages(); ///< text from the server

    float GetLon() const { return m_lon; } ///< view direction to the side, in degree
    float GetLat() const { return m_lat; } ///< view direction up and down, in degree

protected:
    /// A packet from the server, see net_msg_t
    void OnReceive(CStream* stream);

    void InputMouseMove(); ///< update m_lat and m_lon
    void InputGetCmdList(std::vector<std::string>* clcmdlist, bool* forcesend); ///< forcesend: are there commands to be send immediately
    /// Send the input and the position. Not every frame, except for forcesend
    void SendClientState(const std::vector<std::string>& clcmdlist, bool forcesend, uint32_t ticks);
    /// Send a packet that must not get lost
    bool SendReliable(CStream& stream);
    void SendCommands(); ///< the lines from the console
    void SendChallenge(); ///< after connecting, we send a challenge message to the server
    CObj* GetLocalController(); ///< object that does only exist on the client side. a virtual camera.
    CObj* GetLocalObj(); ///< real game object connected to the player

private:
    ENetHost* m_client;
    ENetPeer* m_server;
    bool m_isconnecting;
    bool m_challenge_ok; ///< if this is true, the server accepted us for the game

    // Input
    int m_forward;
    int m_backward;
    int m_strafe_left;
    int m_strafe_right;
    int m_jump;
    float m_lat; ///< mouse dx
    float m_lon; ///< mouse dy

    CWorldClient* m_world;
    CGameLogic* m_gamelogic;

    bool m_inputactive;
    std::vector<std::string> m_consolecmds;
    std::vector<std::string> m_messages;
    std::string m_password;
    std::string m_playername; ///< the one that the server knows
    uint32_t m_disconnectreason;
    bool m_wasingame;
    CNetStats m_stats;
    std::vector<std::string> m_pendingcmds; ///< commands since the last update
    std::deque<client_input_t> m_inputs; ///< the last inputs, the oldest one first
    uint32_t m_inputseq; ///< see client_input_t::seq
    /// Fire our own weapon without waiting for the server. true: there was a shot in this frame
    bool UpdateTrigger(const std::vector<std::string>& clcmdlist, const uint32_t ticks);
    CTrigger m_trigger; ///< the same rules as on the server
    uint32_t m_blockseq; ///< the weapon waits until the server has processed this input, e.g. a reload
    uint32_t m_processedseq; ///< the server has processed this input
    uint8_t  m_weapon; ///< in the hand in the last frame, see CTrigger::Change
    uint16_t m_shotid; ///< see client_input_t
    client_input_t m_shot; ///< of this frame, only the values of the shot
    std::vector<std::string> m_oldcmds; ///< of the last frame
    bool m_zoomdown; ///< is the zoom key down?
    bool m_sidearmdown, m_nextdown, m_prevdown;
    bool            m_lightdown;
    uint32_t m_lastupdate; ///< last time we have sent the client state to the server

    /// Client input config settings
    cvar_t* m_cfg_mouse_sensitivity;
    cvar_t* m_cfg_mouse_invert;

    // Rule of three
    CClient(const CClient&);
    CClient& operator=(const CClient&);
};
