#pragma once

#include <enet/enet.h>
#include <map>
#include "World.h"
#include "ClientInfo.h"
#include "Subject.h"
#include "Events.h"
#include "Stream.h"
#include "NetMsg.h"
#include "LagCompensation.h"

#define CLIENTITER          std::map<int, CClientInfo*>::iterator

class CServer : public CSubject<EventNewClientConnected>,
                public CSubject<EventClientDisconnected>
{
public:
    CServer(CWorld* world);
    ~CServer(void);

    bool            Create(int port); // Start server on port
    void            Shutdown(const uint32_t reason=DISCONNECT_QUIT); // Stop server

    // Server business
    void            Update(const float dt, const uint32_t ticks);

    // Manage client information
    CClientInfo*    GetClient(int id);
    int             GetClientCount() const;
    CLIENTITER      GetClientBegin() { return m_clientlist.begin(); }
    CLIENTITER      GetClientEnd() { return m_clientlist.end(); }

    void            Print(CClientInfo* client, const std::string& text); // to the console of a player. NULL = everyone

    void            Kick(CClientInfo* client);

    // Who knows this key is the admin. For the player who hosts the game
    void            SetHostKey(const std::string& key) { m_hostkey = key; }
    const std::string& GetHostKey() const { return m_hostkey; }
    static bool     IsValidName(const std::string& name);
    // Nobody else has this name: "name (2)"
    std::string     GetUniqueName(const CClientInfo* client, const std::string& name) const;

    // Check a shot of this client against the world on the screen of the player
    bool            TraceObj(CClientInfo* client, world_obj_trace_t* trace, const float maxdist);
    // The same for many traces: func is called while the objects are in the past
    void            RunInPast(CClientInfo* client, const std::function<void()>& func);

protected:
    bool SendWorldToClient(CClientInfo* client, const world_state_t& current);
    void SendScoreboard(); // to every client
    void OnReceive(CStream* stream, CClientInfo* client);
    void OnReceiveClientCtrl(CStream* stream, CClientInfo* client);
    // The client wants to move its object
    void MoveClient(CClientInfo* client, CObj* obj, const vec3_t& origin, const vec3_t& vel, const uint32_t movetime);
    // The oldest leveltime that can be on the screen of the client
    uint32_t GetMinRenderTime(CClientInfo* client) const;
    void OnReceiveChallenge(CStream* stream, CClientInfo* client);
    void OnReceiveCommand(CStream* stream, CClientInfo* client);
    void Disconnect(CClientInfo* client, const uint32_t reason); // tell the client why
    void RemoveClient(CClientInfo* client);
    // The connection of this player was lost, and now there is a new one
    void RemoveOldConnection(CClientInfo* client);

    // Delete old history buffer entries if no client no longer needs them, or
    // they are so old, that the client probably is disconnected or has a huge lag.
    void UpdateHistoryBuffer();
    // Client ACK of snapshot, used for delta compression
    void ClientHistoryACK(CClientInfo* client, uint32_t worldid);

private:
    ENetHost* m_server;
    std::map<int, CClientInfo*> m_clientlist;

    CLagCompensation m_lagcompensation;
    bool m_uselagcompensation;
    bool m_usemovecheck;
    std::string m_hostkey;

    uint32_t m_updatetime; // time between two snapshots in ms
    uint32_t m_lastupdate;
    uint32_t m_lastscoreboard;
    CWorld* m_world;

    // We make this stream a member variable so that the server can reuse it
    // every frame. Otherwise we would have to new/delete 64k every frame.
    CStream m_stream;

    // Rule of three
    CServer(const CServer&);
    CServer& operator=(const CServer&);
};
