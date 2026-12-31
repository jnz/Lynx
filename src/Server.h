#pragma once

#include <enet/enet.h>
#include <map>
#include <vector>
#include "World.h"
#include "ClientInfo.h"
#include "Subject.h"
#include "Events.h"
#include "Stream.h"
#include "NetMsg.h"
#include "LagCompensation.h"

/// Iterator for all clients, see CServer::GetClientBegin
#define CLIENTITER          std::map<int, CClientInfo*>::iterator

/// Network side of the server: connections, input of the clients, and the snapshots of the
/// world for them.
///
/// Every client gets only the difference to the last snapshot that it has confirmed. The
/// game logic gets an event for every new and every lost player (observer pattern).
class CServer : public CSubject<EventNewClientConnected>,
                public CSubject<EventClientDisconnected>
{
public:
    CServer(CWorld* world);
    ~CServer(void);

    bool            Create(int port); ///< Start server on port
    void            Shutdown(const uint32_t reason=DISCONNECT_QUIT); ///< Stop server

    // Server business
    /// Receive and send everything. Has to be called every frame
    /// @param dt     time since the last frame in s
    /// @param ticks  current time in ms
    void            Update(const float dt, const uint32_t ticks);

    /// Client with this ID, or NULL
    CClientInfo*    GetClient(int id);
    /// Number of connections
    int             GetClientCount() const;
    /// Iterator for all clients
    CLIENTITER      GetClientBegin() { return m_clientlist.begin(); }
    /// End of the iterator
    CLIENTITER      GetClientEnd() { return m_clientlist.end(); }

    void            Print(CClientInfo* client, const std::string& text); ///< to the console of a player. NULL = everyone

    /// Close the connection. The player can join again, but starts without points
    void            Kick(CClientInfo* client);

    /// Who knows this key is the admin. For the player who hosts the game
    void            SetHostKey(const std::string& key) { m_hostkey = key; }
    /// See SetHostKey
    const std::string& GetHostKey() const { return m_hostkey; }
    /// Not empty, not too long, and without control characters
    static bool     IsValidName(const std::string& name);
    /// Nobody else has this name: "name (2)"
    std::string     GetUniqueName(const CClientInfo* client, const std::string& name) const;

    /// Check a shot of this client against the world on the screen of the player
    bool            TraceObj(CClientInfo* client, world_obj_trace_t* trace, const float maxdist);
    /// The same for many traces: func is called while the objects are in the past
    void            RunInPast(CClientInfo* client, const std::function<void()>& func);

protected:
    /// Send a snapshot. current: result of CWorld::GetNetState
    bool SendWorldToClient(CClientInfo* client, const world_state_t& current);
    void SendScoreboard(); ///< to every client
    /// A packet has arrived. The data can be invalid, never trust it
    void OnReceive(CStream* stream, CClientInfo* client);
    /// Keys, mouse and position of a player
    void OnReceiveClientCtrl(CStream* stream, CClientInfo* client);
    /// The client wants to move its object
    void MoveClient(CClientInfo* client, CObj* obj, const vec3_t& origin, const vec3_t& vel, const uint32_t movetime);
    /// The oldest leveltime that can be on the screen of the client
    uint32_t GetMinRenderTime(CClientInfo* client) const;
    /// Login: version, password and name
    void OnReceiveChallenge(CStream* stream, CClientInfo* client);
    /// Line from the console
    void OnReceiveCommand(CStream* stream, CClientInfo* client);
    void Disconnect(CClientInfo* client, const uint32_t reason); ///< tell the client why
    /// Tell the observers and delete the client
    void RemoveClient(CClientInfo* client);
    /// The connection of this player was lost, and now there is a new one
    void RemoveOldConnection(CClientInfo* client);
    /// Close the connection now, without a message to the other side. Deletes the client
    void DropConnection(ENetPeer* peer);
    /// Connections without a login must not block the server for the players, see SV_FREE_CONNECTIONS
    void DropWaitingConnections(const uint32_t ticks);
    /// Like fprintf(stderr), but not more than SV_MAX_LOG_LINES per second
    void Log(const char* format, ...);

    /// Delete old history buffer entries if no client needs them any more, or
    /// they are so old, that the client probably is disconnected or has a huge lag.
    void UpdateHistoryBuffer();
    /// Client ACK of snapshot, used for delta compression
    void ClientHistoryACK(CClientInfo* client, uint32_t worldid);

private:
    ENetHost* m_server;
    std::map<int, CClientInfo*> m_clientlist;

    CLagCompensation m_lagcompensation;
    bool m_uselagcompensation; ///< setting sv_lagcompensation
    bool m_usemovecheck; ///< setting sv_movecheck
    std::string m_hostkey;

    /// A connection that is not logged in
    struct waiting_t
    {
        uint32_t connectid; ///< of ENet, 0 = none
        uint32_t since;     ///< time in ms
    };
    std::vector<waiting_t> m_waiting; ///< one for every peer of ENet

    uint32_t m_logtime; ///< start of the current second
    int m_loglines; ///< in this second

    uint32_t m_updatetime; ///< time between two snapshots in ms
    uint32_t m_lastupdate; ///< time of the last snapshot
    uint32_t m_lastscoreboard; ///< time of the last scoreboard
    CWorld* m_world;

    /// We make this stream a member variable so that the server can reuse it
    /// every frame. Otherwise we would have to new/delete 64k every frame.
    CStream m_stream;

    // Rule of three
    CServer(const CServer&);
    CServer& operator=(const CServer&);
};
