#include <stdio.h>
#include <stdarg.h>
#include <float.h>
#include <enet/time.h>
#include "NetMsg.h"
#include "Server.h"
#include "Scoreboard.h"
#include "ServerClient.h"
#include <cmath> // isfinite
#include <algorithm>

CServer::CServer(CWorld* world)
{
    enet_initialize();
    m_server = NULL;
    m_lastupdate = 0;
    m_lastscoreboard = 0;
    m_logtime = 0;
    m_loglines = 0;
    m_updatetime = std::max(SERVER_MIN_UPDATETIME,
                            std::min(CLynx::cfg.GetVarAsInt("sv_updatetime", SERVER_UPDATETIME), SERVER_MAX_UPDATETIME));
    m_uselagcompensation = CLynx::cfg.GetVarAsInt("sv_lagcompensation", 1) != 0;
    m_usemovecheck = CLynx::cfg.GetVarAsInt("sv_movecheck", 1) != 0;
    m_world = world;
    m_stream.SetSize(MAX_SV_PACKETLEN);
}

CServer::~CServer(void)
{
    Shutdown();
    enet_deinitialize();
}

bool CServer::Create(int port)
{
    ENetAddress addr;

    addr.host = ENET_HOST_ANY;
    addr.port = port;

    // channel limit 2
    m_server = enet_host_create(&addr, SV_CONNECTIONS, 2, 0, 0);
    if(!m_server)
        return false;
    m_server->mtu = NET_MTU;
    m_server->duplicatePeers = SV_CONNECTIONS_PER_IP;
    // The default is 32 MB, from everybody. This is also the limit for our own packets
    m_server->maximumPacketSize = MAX_SV_PACKETLEN;
    m_server->maximumWaitingData = MAX_SV_PACKETLEN;
    m_waiting.assign(m_server->peerCount, waiting_t());
    for(size_t i=0;i<m_server->peerCount;i++)
        m_server->peers[i].mtu = NET_MTU;

#ifdef USE_RANGE_ENCODER
    enet_host_compress_with_range_coder(m_server);
#endif

    return true;
}

void CServer::Shutdown(const uint32_t reason)
{
    if(m_server)
    {
        // Tell the clients, otherwise they have to wait for a timeout
        for(CLIENTITER iter = m_clientlist.begin();iter!=m_clientlist.end();iter++)
            enet_peer_disconnect_now((*iter).second->GetPeer(), reason);

        enet_host_destroy(m_server);
        m_server = NULL;
    }

    std::map<int, CClientInfo*>::iterator iter;
    for(iter = m_clientlist.begin();iter!=m_clientlist.end();iter++)
        delete (*iter).second;
    m_clientlist.clear();
}

CClientInfo* CServer::GetClient(int id)
{
    CLIENTITER iter;
    iter = m_clientlist.find(id);
    if(iter == GetClientEnd())
        return NULL;
    return (*iter).second;
}

int CServer::GetClientCount() const
{
    return (int)m_clientlist.size();
}

void CServer::Update(const float dt, const uint32_t ticks)
{
    ENetEvent event;
    CClientInfo* clientinfo;
    CLIENTITER iter;
    CStream stream;

    // With a limit, or a flood of packets could stop the game
    for(int events=0;events<SV_MAX_EVENTS && enet_host_service(m_server, &event, 0) > 0;events++)
    {
        switch (event.type)
        {
        case ENET_EVENT_TYPE_CONNECT:
            {
            // first we get a human readable hostname
            char hostname[1024];
            enet_address_get_host_ip(&event.peer->address,
                                     hostname, sizeof(hostname));

            if(event.data != NET_VERSION)
            {
                Log("Client %s has a different network version (%u, we have %u)\n",
                    hostname, (unsigned int)event.data, NET_VERSION);
                enet_peer_disconnect_now(event.peer, DISCONNECT_VERSION);
                break;
            }

            // ENet drops unreliable packets on purpose, if the ping goes up. There are only a
            // few of them here, and a loading level or a bad WLAN would trigger this.
            enet_peer_throttle_configure(event.peer, ENET_PEER_PACKET_THROTTLE_INTERVAL, ENET_PEER_PACKET_THROTTLE_ACCELERATION, 0);

            enet_peer_timeout(event.peer, ENET_PEER_TIMEOUT_LIMIT, NET_TIMEOUT, ENET_PEER_TIMEOUT_MAXIMUM);

            // create client object
            clientinfo = new CClientInfo(event.peer, hostname, ticks);
            event.peer->data = clientinfo;
            m_clientlist[clientinfo->GetID()] = clientinfo;

            Log("A new client connected from %s:%u.\n",
                    hostname,
                    event.peer->address.port);
            }

            break;

        case ENET_EVENT_TYPE_RECEIVE:
            stream.SetBuffer(event.packet->data,
                             (unsigned int)event.packet->dataLength,
                             (unsigned int)event.packet->dataLength);
            clientinfo = (CClientInfo*)event.peer->data;
            if(ticks - clientinfo->messagetime >= 1000)
            {
                clientinfo->messagetime = ticks;
                clientinfo->messages = 0;
            }
            if(++clientinfo->messages <= SV_MAX_MESSAGES)
                OnReceive(&stream, clientinfo);
            else
            {
                Log("Too many messages from %s\n", clientinfo->GetHostname().c_str());
                DropConnection(event.peer);
            }
            enet_packet_destroy (event.packet);
            break;

        case ENET_EVENT_TYPE_DISCONNECT:
            clientinfo = (CClientInfo*)event.peer->data;
            assert(clientinfo);
            if(!clientinfo)
                break; // this should not happen
            RemoveClient(clientinfo);
            break;

        case ENET_EVENT_TYPE_NONE:
            break;
        }
    }

    DropWaitingConnections(ticks);

    if((ticks - m_lastscoreboard) >= SCOREBOARD_INTERVAL)
    {
        m_lastscoreboard = ticks;
        SendScoreboard();
    }

    if((ticks - m_lastupdate) >= m_updatetime)
    {
        // Keep the interval on average, even if the frames don't fit
        m_lastupdate += m_updatetime;
        if((ticks - m_lastupdate) >= m_updatetime)
            m_lastupdate = ticks;

        const world_state_t current = m_world->GetNetState();
        bool sent = false;
        for(iter = m_clientlist.begin();iter!=m_clientlist.end();iter++)
        {
            CClientInfo* client = (*iter).second;
            if(client->disconnected)
                continue;

            // check if we still need a client challenge msg.
            // if we have not received this message after a certain
            // time (SV_MAX_CHALLENGE_TIME in ms) we disconnect the client.
            if(!client->got_challenge &&
               (ticks - client->GetConnecttime() > SV_MAX_CHALLENGE_TIME))
            {
                Log("Client challenge timeout.\n");
                Disconnect(client, DISCONNECT_TIMEOUT);
                continue;
            }

            if(SendWorldToClient(client, current))
                sent = true;
        }

        if(sent)
        {
            m_lagcompensation.Record(m_world);
            enet_host_flush(m_server); // now, and not in the next frame
        }
        UpdateHistoryBuffer();
    }
}

bool CServer::TraceObj(CClientInfo* client, world_obj_trace_t* trace, const float maxdist)
{
    return m_lagcompensation.TraceObj(m_world, trace, maxdist, m_uselagcompensation ? client->rendertime : 0);
}

void CServer::RunInPast(CClientInfo* client, const std::function<void()>& func)
{
    m_lagcompensation.RunInPast(m_world, client->m_obj, m_uselagcompensation ? client->rendertime : 0, func);
}

void CServer::OnReceive(CStream* stream, CClientInfo* client)
{
    if(client->disconnected || stream->GetBytesToRead() > MAX_CL_PACKETLEN) // don't listen to this guy
        return;

    uint8_t type = CNetMsg::ReadHeader(stream);
    switch(type)
    {
    case NET_MSG_CLIENT_CTRL:
        OnReceiveClientCtrl(stream, client);
        break;
    case NET_MSG_CLIENT_CHALLENGE:
        OnReceiveChallenge(stream, client);
        break;
    case NET_MSG_COMMAND:
        OnReceiveCommand(stream, client);
        break;
    case NET_MSG_INVALID:
    default:
        Log("Invalid client message\n");
        break;
    }
}

void CServer::OnReceiveClientCtrl(CStream* stream, CClientInfo* client)
{
    if(!client->got_challenge) // don't accept this until we have a challenge msg
        return;

    // Read the complete message first, before we apply anything.
    // The data comes from the network, so don't trust the content.
    uint32_t worldid, movetime;
    vec3_t origin, vel;
    uint8_t inputcount;
    uint8_t teleportid;
    uint8_t snapshotloss;
    stream->ReadDWORD(&worldid);
    stream->ReadBYTE(&snapshotloss);
    stream->ReadBYTE(&teleportid);
    stream->ReadDWORD(&movetime);
    stream->ReadVec3(&origin);
    stream->ReadVec3(&vel);
    stream->ReadBYTE(&inputcount);

    bool valid = !stream->GetReadOverflow() && inputcount <= MAX_CL_SHOTINPUTS;
    std::vector<client_input_t> inputs;
    for(int i=0;i<inputcount && valid;i++)
    {
        client_input_t input;
        uint16_t cmdcount;
        stream->ReadDWORD(&input.seq);
        stream->ReadDWORD(&input.rendertime);
        stream->ReadFloat(&input.lat);
        stream->ReadFloat(&input.lon);
        stream->ReadWORD(&cmdcount);
        valid = !stream->GetReadOverflow() &&
                cmdcount <= MAX_CL_COMMANDS &&
                std::isfinite(input.lat) &&
                std::isfinite(input.lon);
        for(int j=0;j<cmdcount && valid;j++)
        {
            std::string cmd;
            stream->ReadString(&cmd);
            input.cmds.push_back(cmd);
            valid = !stream->GetReadOverflow();
        }
        stream->ReadBYTE(&input.shotweapon);
        if(input.shotweapon != 0)
        {
            stream->ReadBYTE(&input.shotaim);
            stream->ReadWORD(&input.shotid);
        }
        valid = valid && !stream->GetReadOverflow() && input.shotweapon < WEAPON_COUNT && input.shotaim < AIM_COUNT;
        inputs.push_back(input);
    }

    CObj* obj = m_world->GetObj(client->m_obj);
    if(!obj ||
       !valid ||
       worldid > m_world->GetWorldID() ||
       !std::isfinite(origin.AbsSquared()) ||
       !std::isfinite(vel.AbsSquared()))
    {
        Log("Invalid client message\n");
        return;
    }

    ClientHistoryACK(client, worldid);
    client->snapshotloss = snapshotloss;
    if(!inputs.empty() && inputs.back().seq > client->lastinput) // one new input per packet
    {
        const uint32_t lost = inputs.back().seq - client->lastinput - 1;
        client->packets += 1 + std::min(lost, 100u);
        client->lostpackets += std::min(lost, 100u);
        if(client->packets >= 100)
        {
            client->lossout = (uint8_t)(100*client->lostpackets/client->packets);
            client->packets = client->lostpackets = 0;
        }
    }
    for(size_t i=0;i<inputs.size();i++)
    {
        if(inputs[i].seq <= client->lastinput)
            continue; // we already have this one, it was repeated by the client
        client->lastinput = inputs[i].seq;

        // The client can't choose the time freely, or it would hit enemies
        // that are already gone.
        const uint32_t mintime = GetMinRenderTime(client);
        if(inputs[i].rendertime != 0 && inputs[i].rendertime < mintime)
            inputs[i].rendertime = mintime;
        client->inputs.push_back(inputs[i]);
    }
    // The game logic processes the inputs every frame, so there are only a few
    if(client->inputs.size() > MAX_CL_COMMANDS)
        client->inputs.erase(client->inputs.begin(), client->inputs.end() - MAX_CL_COMMANDS);

    if(teleportid != client->teleportid)
        return; // the client does not know its new position yet

    // Dead and lying on the floor. Only a ghost can move again
    if((obj->GetFlags() & (OBJ_FLAGS_BODY|OBJ_FLAGS_GHOST)) == OBJ_FLAGS_BODY)
        return;

    MoveClient(client, obj, origin, vel, movetime);
}

void CServer::MoveClient(CClientInfo* client, CObj* obj, const vec3_t& origin, const vec3_t& vel, const uint32_t movetime)
{
    if(!m_usemovecheck)
    {
        if((origin - obj->GetOrigin()).AbsSquared() < MAX_SV_CL_POS_DIFF)
            obj->SetOrigin(origin);
        obj->SetVel(vel);
        return;
    }

    const char* error = client->movecheck.Move(m_world, origin, obj->GetRadius(), obj->GetOrigin(),
                                               movetime, m_world->GetLeveltime());
    if(!error)
    {
        obj->SetOrigin(origin);
        obj->SetVel(CMoveCheck::LimitVelocity(vel));
        return;
    }

    // Back to the last good position
    Log("SV: Not accepting position of %s: %s\n", client->name.c_str(), error);
    obj->SetOrigin(client->movecheck.GetPos());
    obj->SetVel(vec3_t::origin);
    client->movecheck.Reset(obj->GetOrigin(), m_world->GetLeveltime());
    client->teleportid++;
}

uint32_t CServer::GetMinRenderTime(CClientInfo* client) const
{
    const ENetPeer* peer = client->GetPeer();
    const uint32_t maxage = peer->roundTripTime + 2*peer->roundTripTimeVariance +
                            RENDER_DELAY(m_updatetime) + SV_LAG_TOLERANCE;
    const uint32_t now = m_world->GetLeveltime();
    return now > maxage ? now - maxage : 0;
}

bool CServer::IsValidName(const std::string& name)
{
    return name.length() >= 1 && name.length() <= MAX_CLIENT_NAME_LEN &&
           name.find_first_not_of(' ') != std::string::npos &&
           !std::any_of(name.begin(), name.end(),
                        [](unsigned char c) { return c < 32 || c == 127; }); // control characters
}

std::string CServer::GetUniqueName(const CClientInfo* client, const std::string& name) const
{
    std::string unique = name;
    for(int i=2;i<=MAXCLIENTS+SV_EXTRA_CONNECTIONS+1;i++)
    {
        const bool used = std::any_of(m_clientlist.begin(), m_clientlist.end(), [&](const std::pair<const int, CClientInfo*>& iter) {
            return iter.second != client && iter.second->got_challenge && !iter.second->disconnected && iter.second->name == unique; });
        if(!used)
            break;
        const std::string suffix = " (" + std::to_string(i) + ")";
        size_t length = std::min(name.size(), MAX_CLIENT_NAME_LEN - suffix.size());
        while(length > 0 && length < name.size() && ((unsigned char)name[length] & 0xc0) == 0x80) // don't cut a UTF-8 character
            length--;
        unique = name.substr(0, length) + suffix;
    }
    return unique;
}

void CServer::Disconnect(CClientInfo* client, const uint32_t reason)
{
    if(client->disconnected)
        return;
    Log("SV: Disconnecting %s: %s\n", client->name.c_str(), GetDisconnectText(reason));
    enet_peer_disconnect_later(client->GetPeer(), reason);
    client->disconnected = true;
}

void CServer::Kick(CClientInfo* client)
{
    client->clientid = ""; // forget the player
    Disconnect(client, DISCONNECT_KICKED);
}

void CServer::RemoveClient(CClientInfo* client)
{
    Log("Client %i disconnected.\n", client->GetID());

    // Message to all observer
    EventClientDisconnected e;
    e.client = client;
    CSubject<EventClientDisconnected>::NotifyAll(e);

    client->GetPeer()->data = NULL;
    m_clientlist.erase(client->GetID());
    if(client->got_challenge)
        Print(NULL, client->name + " has left the game");
    delete client;
}

void CServer::DropConnection(ENetPeer* peer)
{
    if(peer->data)
        RemoveClient((CClientInfo*)peer->data);
    enet_peer_reset(peer);
}

void CServer::DropWaitingConnections(const uint32_t ticks)
{
    int available = 0;
    std::vector<size_t> waiting;
    for(size_t i=0;i<m_server->peerCount;i++)
    {
        const ENetPeer* peer = &m_server->peers[i];
        const CClientInfo* client = (const CClientInfo*)peer->data; // NULL: ENet has no answer yet
        if(peer->state == ENET_PEER_STATE_DISCONNECTED)
            available++;
        else if(!client || !client->got_challenge)
        {
            if(m_waiting[i].connectid != peer->connectID)
                m_waiting[i] = { peer->connectID, ticks };
            waiting.push_back(i);
            continue;
        }
        m_waiting[i].connectid = 0;
    }
    if(available >= SV_FREE_CONNECTIONS)
        return;
    std::stable_sort(waiting.begin(), waiting.end(), [&](const size_t a, const size_t b) {
        return ticks - m_waiting[a].since > ticks - m_waiting[b].since; }); // the oldest one first
    const size_t count = std::min(waiting.size(), (size_t)(SV_FREE_CONNECTIONS - available));
    for(size_t i=0;i<count;i++)
        DropConnection(&m_server->peers[waiting[i]]);
    Log("Too many connections without a login, closed %i\n", (int)count);
}

void CServer::Log(const char* format, ...)
{
    const uint32_t now = enet_time_get();
    if(now - m_logtime >= 1000)
    {
        if(m_loglines > SV_MAX_LOG_LINES)
            fprintf(stderr, "SV: %i more lines\n", m_loglines - SV_MAX_LOG_LINES);
        m_logtime = now;
        m_loglines = 0;
    }
    if(++m_loglines > SV_MAX_LOG_LINES)
        return;
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
}

void CServer::RemoveOldConnection(CClientInfo* client)
{
    if(client->clientid.empty())
        return;
    for(const auto& iter : m_clientlist)
    {
        CClientInfo* old = iter.second;
        if(old == client || old->clientid != client->clientid)
            continue;
        ENetPeer* peer = old->GetPeer();
        if(!old->disconnected && ENET_TIME_DIFFERENCE(m_server->serviceTime, peer->lastReceiveTime) < SV_DEAD_CONNECTION)
        {
            client->clientid = ""; // still alive: a copy of the game with the same settings
            return;
        }
        DropConnection(peer);
        return;
    }
}

void CServer::OnReceiveCommand(CStream* stream, CClientInfo* client)
{
    if(!client->got_challenge)
        return;
    std::string line;
    stream->ReadString(&line);
    if(stream->GetReadOverflow() || line.empty() || line.size() > MAX_COMMAND_LEN ||
       std::any_of(line.begin(), line.end(), [](unsigned char c) { return c < 32 || c == 127; }))
        return;

    // Not more than two per second on average, but a few at once are fine
    const uint32_t now = m_world->GetLeveltime();
    client->commandtime = std::max(client->commandtime, now) + 500;
    if(client->commandtime - now > 500*MAX_COMMAND_QUEUE || client->commands.size() >= MAX_COMMAND_QUEUE)
    {
        client->commandtime -= 500;
        Print(client, "Too many commands, wait a moment");
        return;
    }
    client->commands.push_back(line);
}

void CServer::OnReceiveChallenge(CStream* stream, CClientInfo* client)
{
    if(client->got_challenge) // we already know this client
        return;

    std::string clientname, password, clientid;
    stream->ReadString(&clientname);
    stream->ReadString(&password);
    stream->ReadString(&clientid);

    if(stream->GetReadOverflow() || !IsValidName(clientname) || clientid.size() > MAX_CLIENT_ID_LEN)
    {
        Disconnect(client, DISCONNECT_NAME);
        return;
    }
    const std::string svpassword = CLynx::cfg.GetVarAsStr("sv_password", "");
    if(svpassword != "" && password != svpassword && (m_hostkey == "" || password != m_hostkey))
    {
        Disconnect(client, DISCONNECT_PASSWORD);
        return;
    }
    client->clientid = clientid;
    RemoveOldConnection(client);
    int players = 0;
    for(const auto& iter : m_clientlist)
        players += iter.second->got_challenge && !iter.second->disconnected ? 1 : 0;
    if(players >= MAXCLIENTS)
    {
        client->clientid = "";
        Disconnect(client, DISCONNECT_FULL);
        return;
    }
    client->name = GetUniqueName(client, clientname);
    client->admin = m_hostkey != "" && password == m_hostkey;
    client->got_challenge = true;

    Log("SV: Accepting new player: %s.\n", client->name.c_str());

    // Now there is a player in the world
    EventNewClientConnected e;
    e.client = client;
    CSubject<EventNewClientConnected>::NotifyAll(e);

    // OK, so we like this client, now we send him the
    // CHALLENGE_OK msg, so he knows, he is in the game
    CStream responsestream;
    responsestream.SetSize(128); // 128 bytes for challenge_ok

    CNetMsg::WriteHeader(&responsestream, NET_MSG_CLIENT_CHALLENGE_OK);
    responsestream.WriteWORD(0);

    ENetPacket* packet;
    const uint32_t packetflags = ENET_PACKET_FLAG_RELIABLE;
    packet = enet_packet_create(responsestream.GetBuffer(),
                                responsestream.GetBytesWritten(),
                                packetflags);
    assert(packet);
    if(!packet)
        return;

    if(enet_peer_send(client->GetPeer(), 0, packet) != 0)
    {
        Log("SV: Failed to send packet\n");
        enet_packet_destroy(packet);
    }
    Print(NULL, client->name + " has joined the game");
}

void CServer::UpdateHistoryBuffer()
{
    const uint32_t curtime = m_world->GetLeveltime();
    for(const auto& clientiter : m_clientlist)
    {
        CClientInfo* client = clientiter.second;
        std::map<uint32_t, world_state_t>& snapshots = client->snapshots;

        if(client->worldidACK != 0) // otherwise the client has no world yet
        {
            const auto known = snapshots.find(client->worldidACK);
            if(known == snapshots.end())
            {
                client->worldidACK = 0;
                Log("Client last known world is not in history buffer\n");
            }
            else if(curtime - (*known).second.leveltime > SERVER_MAX_WORLD_AGE)
            {
                Log("Client world is too old (%i ms)\n", (int)(curtime - (*known).second.leveltime));
                client->worldidACK = 0;
            }
            else
                snapshots.erase(snapshots.begin(), known); // we never go back to an older one
        }

        // A client that needs one of these gets a full update
        while(!snapshots.empty() &&
              (snapshots.size() > (size_t)MAX_WORLD_BACKLOG(m_updatetime) ||
               curtime - (*snapshots.begin()).second.leveltime > SERVER_MAX_WORLD_AGE))
            snapshots.erase(snapshots.begin());
    }
}

void CServer::ClientHistoryACK(CClientInfo* client, uint32_t worldid)
{
    if(client->worldidACK < worldid)
        client->worldidACK = worldid;
}

void CServer::SendScoreboard()
{
    CScoreboard board;
    for(const auto& iter : m_clientlist)
    {
        CClientInfo* client = iter.second;
        if(!client->got_challenge || client->disconnected)
            continue;
        CScoreboard::entry_t entry;
        entry.objid = (uint32_t)client->m_obj;
        entry.name = client->name.substr(0, MAX_CLIENT_NAME_LEN);
        entry.score = client->hud.score;
        entry.deaths = (uint16_t)std::min(client->deaths, 0xffff);
        entry.zombies = (uint16_t)std::min(client->zombiekills, 0xffff);
        entry.players = (uint16_t)std::min(client->playerkills, 0xffff);
        entry.headshots = client->hud.headshots;
        entry.multikill = (uint16_t)std::min(client->multikill, 0xffff);
        entry.health = client->hud.health;
        entry.downtime = client->hud.downtime;
        entry.items = (client->hud.throwables[THROW_FLARE] > 0 ? CScoreboard::ENTRY_FLARE : 0) |
                      (client->hud.defib ? CScoreboard::ENTRY_DEFIB : 0);
        entry.ping = (uint16_t)std::min(client->GetPeer()->roundTripTime, (enet_uint32)0xffff);
        board.m_entries.push_back(entry);
    }
    if(board.m_entries.empty())
        return;
    board.Sort();

    m_stream.ResetWritePosition();
    CNetMsg::WriteHeader(&m_stream, NET_MSG_SCOREBOARD);
    board.Write(&m_stream);
    assert(!m_stream.GetWriteOverflow());
    for(const auto& iter : m_clientlist)
    {
        if(!iter.second->got_challenge || iter.second->disconnected)
            continue;
        // The next one is coming soon, so it does not have to be reliable
        ENetPacket* packet = enet_packet_create(m_stream.GetBuffer(), m_stream.GetBytesWritten(), 0);
        if(packet && enet_peer_send(iter.second->GetPeer(), 0, packet) != 0)
            enet_packet_destroy(packet); // still ours, if the call has failed
    }
}

void CServer::Print(CClientInfo* client, const std::string& text)
{
    CStream stream;
    stream.SetSize(MAX_PRINT_LEN + 16);
    CNetMsg::WriteHeader(&stream, NET_MSG_PRINT);
    stream.WriteString(text.substr(0, MAX_PRINT_LEN));
    for(const auto& iter : m_clientlist)
    {
        if((client && iter.second != client) || !iter.second->got_challenge || iter.second->disconnected)
            continue;
        ENetPacket* packet = enet_packet_create(stream.GetBuffer(), stream.GetBytesWritten(), ENET_PACKET_FLAG_RELIABLE);
        if(packet && enet_peer_send(iter.second->GetPeer(), 0, packet) != 0)
            enet_packet_destroy(packet); // still ours, if the call has failed
    }
}

bool CServer::SendWorldToClient(CClientInfo* client, const world_state_t& current)
{
    if(client->got_challenge == false) // don't send this client until auth'd
        return false;

    ENetPacket* packet;
    int localobj = client->m_obj;
    m_stream.ResetWritePosition();

    CNetMsg::WriteHeader(&m_stream, NET_MSG_SERIALIZE_WORLD); // Writing Header
    m_stream.WriteDWORD((uint32_t)localobj); // which object is linked to the player
    m_stream.WriteBYTE(client->teleportid);
    m_stream.WriteWORD((uint16_t)m_updatetime);
    m_stream.WriteFloat(m_world->GetGravity());
    // Statistics for the player
    const uint32_t now = m_world->GetLeveltime();
    const uint32_t lag = m_uselagcompensation && client->rendertime != 0 && client->rendertime < now ? now - client->rendertime : 0;
    m_stream.WriteBYTE(client->sequence++);
    m_stream.WriteWORD((uint16_t)std::min(lag, (uint32_t)SV_MAX_LAG_COMPENSATION));
    m_stream.WriteBYTE(client->lossout);
    m_stream.WriteDWORD(client->processedinput);
    client->hud.Serialize(true, &m_stream, NULL); // player head up display information

    snapshot_view_t view;
    const CObj* obj = m_world->GetObj(localobj);
    view.localobj = obj ? localobj : 0;
    view.origin = obj ? obj->GetOrigin() : vec3_t::origin;
    // With lost snapshots, the gaps would be too long for a smooth movement
    view.fardist = obj && client->snapshotloss == 0 ? SV_FAR_DISTANCE : FLT_MAX;
    view.sequence = client->sequence;

    // We always send the snapshot, even if nothing has changed in the world:
    // it contains the HUD, and the client needs it for the interpolation.
    const auto iter = client->snapshots.find(client->worldidACK);
    world_state_t known;
    m_world->WriteSnapshot(&m_stream, current, iter == client->snapshots.end() ? NULL : &(*iter).second, &view, &known);

    if(m_stream.GetWriteOverflow())
    {
        fprintf(stderr,
                "Failed to send packet to client. Pending data too large: %i\n",
                m_stream.GetBytesWritten());
        assert(0);
        return false;
    }

    const uint32_t packetflags = ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT;
    packet = enet_packet_create(m_stream.GetBuffer(),
                                m_stream.GetBytesWritten(),
                                packetflags);
    assert(packet);
    if(!packet)
        return false;

    if(enet_peer_send(client->GetPeer(), 0, packet) != 0)
    {
        enet_packet_destroy(packet); // still ours, if the call has failed
        return false;
    }
    client->snapshots[current.worldid] = known;
    return true;
}

