#pragma once
#include <enet/enet.h>
#include <algorithm>
#include <vector>
#include <string>
#include "ClientHUD.h"
#include "MoveCheck.h"
#include "World.h"

#define MAX_CLIENT_NAME_LEN   32
#define MAX_CLIENT_ID_LEN     32

/// The keys and the mouse of a player at one point in time
struct client_input_t
{
    uint32_t    seq;        ///< increased for every input, starts with 1
    uint32_t    rendertime; ///< leveltime of the world on the screen of the player. 0 = unknown
    float       lat, lon;   ///< view direction
    std::vector<std::string> cmds; ///< e.g. "+mf"
    uint8_t     shotweapon = 0; ///< weapon_type_t: a shot was fired, 0 = no
    uint8_t     shotaim = 0;    ///< aim_t
    uint16_t    shotid = 0;     ///< increased for every shot, see CShotRandom
};

/// Everything the server knows about a connected player
class CClientInfo
{
public:
    /// peer is the ENet struct,
    /// hostname is a human readable address (e.g. "192.168.0.5")
    /// connecttime is the time in ms, when the client connected (e.g. from SDL_GetTicks())
    CClientInfo(ENetPeer* peer, const std::string hostname, uint32_t connecttime)
    {
        m_id          = ++m_idpool;
        m_peer        = peer;
        m_obj         = 0;
        worldidACK    = 0;
        teleportid    = 0;
        lat = lon     = 0.0f;
        rendertime    = 0;
        lastinput     = 0;
        inputtime     = 0;
        inputrendertime = 0;
        processedinput = 0;
        lastshot      = 0;
        deaths        = 0;
        zombiekills   = 0;
        playerkills   = 0;
        multikill     = 0;
        m_killrow     = 0;
        m_killtime    = 0;
        name          = "unnamed";
        got_challenge = false;
        disconnected  = false;
        admin         = false;
        admintries    = 0;
        commandtime   = 0;
        messagetime   = connecttime;
        messages      = 0;
        sequence      = 0;
        packets = lostpackets = 0;
        lossout       = 0;
        snapshotloss  = 0;
        m_hostname    = hostname;
        m_connecttime = connecttime;
    }

    /// Unique ID of the connection, not the one of the object
    int GetID() const { return m_id; }
    /// Connection of ENet
    ENetPeer* GetPeer() { return m_peer; }
    /// Human readable address
    const std::string& GetHostname() { return m_hostname; }
    /// Time of the connect event in ms
    uint32_t GetConnecttime() { return m_connecttime; }

    /// Count a kill for the multikill record, time is the leveltime in ms.
    /// The same rule as in CClientHUD, so it is the number on the screen of the player
    void AddMultikill(const uint32_t time)
    {
        m_killrow = m_killrow > 0 && time - m_killtime < (uint32_t)(KILL_TIME*1000.0f) ? m_killrow + 1 : 1;
        m_killtime = time;
        multikill = std::max(multikill, m_killrow);
    }
    /// Headshots in a row: a miss or a hit somewhere else ends it. heads, bodies: so many objects were hit by this shot
    void AddShot(const int heads, const int bodies)
    {
        hud.headrow = bodies > 0 || heads < 1 ? 0 : (uint8_t)std::min(hud.headrow + heads, 255);
    }
    /// A new game
    void ResetMultikill() { multikill = m_killrow = 0; }

    int         m_obj;         ///< ID of the player object in the world, 0 = none
    uint32_t    worldidACK;    ///< Last ACK'd world from client (for delta-compr.)
    /// What the client knows after a snapshot. Used for Q3 like delta
    /// compression. The key is the worldid.
    std::map<uint32_t, world_state_t> snapshots;
    uint8_t     teleportid;    ///< Changed every time the server moves the player (e.g. respawn).
                               ///< Until the client knows this id, its position is outdated.
    CMoveCheck  movecheck;     ///< Is the movement of the client possible?
    CClientHUD  hud; ///< sent with every snapshot
    int         deaths;        ///< for the scoreboard
    int         zombiekills;   ///< for the scoreboard
    int         playerkills;   ///< for the scoreboard, teammates too
    int         multikill;     ///< for the scoreboard, the most kills shortly after each other in this game
    std::string name;          ///< human readable name
    float       lat, lon;      ///< mouse lat and lon
    uint32_t    rendertime;    ///< see client_input_t
    bool        got_challenge; ///< do we have the challenge msg from this client
    bool        disconnected;  ///< is this client waiting for a disconnect?

    std::string clientid;      ///< to find the player again after a lost connection, can be empty
    bool        admin;         ///< is allowed to use kick, map, ...
    int         admintries;    ///< wrong passwords
    std::vector<std::string> commands; ///< from the console, not processed yet
    uint32_t    commandtime;   ///< leveltime, against too many commands

    uint32_t    messagetime;   ///< start of the current second in ms, against too many messages
    int         messages;      ///< in this second, see SV_MAX_MESSAGES

    // Statistics
    uint8_t     sequence;      ///< of the snapshots
    uint32_t    packets, lostpackets; ///< input of the client
    uint8_t     lossout;       ///< the same in %
    uint8_t     snapshotloss;  ///< % of our snapshots that were lost in the last seconds, from the client

    // Client Input
    std::vector<client_input_t> inputs; ///< not processed yet, the oldest one first
    uint32_t    lastinput;     ///< sequence number of the latest input we have
    uint32_t    inputtime;     ///< leveltime when the latest input was processed
    uint32_t    inputrendertime; ///< and its rendertime
    uint32_t    processedinput; ///< sequence number of the latest input that the game logic has processed
    uint16_t    lastshot;      ///< see client_input_t::shotid
private:
    int m_id;
    ENetPeer* m_peer;
    std::string m_hostname;     ///< human readable hostname
    uint32_t m_connecttime;     ///< time of connect event
    static int m_idpool;
    int m_killrow;              ///< kills of the current multikill
    uint32_t m_killtime;        ///< leveltime of the last one

    // Rule of three
    CClientInfo(const CClientInfo&);
    CClientInfo& operator=(const CClientInfo&);
};
