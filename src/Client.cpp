#include "NetMsg.h"
#include "Client.h"
#include "ServerClient.h"
#include "math/mathconst.h"
#include <math.h>
#include <algorithm>
#include <SDL3/SDL_scancode.h>
#include "Settings.h"
#include "lynxsys.h"

CClient::CClient(CWorldClient* world, CGameLogic* gamelogic)
{
    m_world = world;
    enet_initialize();
    m_client = NULL;
    m_server = NULL;
    m_isconnecting = false;
    m_challenge_ok = false;
    m_inputactive = true;
    m_inputseq = m_blockseq = m_processedseq = 0;
    m_shotid = 0;
    m_weapon = WEAPON_NONE;
    m_trigger.Reset();
    m_shot = client_input_t();
    m_oldcmds.clear();
    m_world->m_hud.SettleShots(0xffffffff);
    m_zoomdown = false;
    m_sidearmdown = m_nextdown = m_prevdown = false;
    m_lightdown = false;
    m_disconnectreason = DISCONNECT_LOST;
    m_wasingame = false;

    m_gamelogic = gamelogic;

    m_lat = 0;
    m_lon = 0;

    m_lastupdate = CLynxSys::GetTicks();
}

CClient::~CClient()
{
    Shutdown();
    enet_deinitialize();
}

bool CClient::Connect(const char* server, const int port, const char* password)
{
    ENetAddress address;

    if(IsConnecting() || IsConnected())
        Shutdown();
    m_password = password ? password : CLynx::cfg.GetVarAsStr("password", "");
    m_disconnectreason = DISCONNECT_LOST;
    m_wasingame = false;
    m_stats.Reset();

    // channel limit 2
    m_client = enet_host_create(NULL, 1, 2, 0, OUTGOING_BANDWIDTH);
    if(!m_client)
        return false;
    m_client->mtu = NET_MTU;
    m_client->peers[0].mtu = NET_MTU;

#ifdef USE_RANGE_ENCODER
    enet_host_compress_with_range_coder(m_client);
#endif

    if(enet_address_set_host(&address, server) < 0)
    {
        fprintf(stderr, "CL: Unknown host: %s\n", server);
        Shutdown();
        return false;
    }
    address.port = port;

    m_server = enet_host_connect(m_client, &address, 1, NET_VERSION);
    if(m_server == NULL)
    {
        Shutdown();
        return false;
    }
    enet_peer_timeout(m_server, ENET_PEER_TIMEOUT_LIMIT, NET_TIMEOUT, ENET_PEER_TIMEOUT_MAXIMUM);
    m_isconnecting = true;

    // Precaching important resources while connecting
    m_gamelogic->Precache(m_world->GetResourceManager());

    // Load settings from config file
    m_cfg_mouse_sensitivity = CLynx::cfg.GetVarFloat("m_sensitiviy", 3.0f, true);
    m_cfg_mouse_invert = CLynx::cfg.GetVarFloat("m_invert", 0.0f, true);

    return true;
}

void CClient::Shutdown()
{
    if(IsConnected())
        enet_peer_disconnect_now(m_server, DISCONNECT_QUIT);

    if(m_server)
    {
        enet_peer_reset(m_server);
        m_server = NULL;
    }
    if(m_client)
    {
        enet_host_destroy(m_client);
        m_client = NULL;
    }
    m_isconnecting = false;
    m_challenge_ok = false;
    m_pendingcmds.clear();
    m_consolecmds.clear();
    m_inputs.clear();
    m_inputseq = m_blockseq = m_processedseq = 0;
    m_shotid = 0;
    m_weapon = WEAPON_NONE;
    m_trigger.Reset();
    m_shot = client_input_t();
    m_oldcmds.clear();
    m_world->m_hud.SettleShots(0xffffffff);
    m_zoomdown = false;
    m_sidearmdown = m_nextdown = m_prevdown = false;
    m_lightdown = false;
}

void CClient::Update(const float dt, const uint32_t ticks)
{
    ENetEvent event;
    CStream stream;
    int result=0;

    while(m_client && (result = enet_host_service(m_client, &event, 0)) > 0)
    {
        switch (event.type)
        {
        case ENET_EVENT_TYPE_RECEIVE:
            //if(rand()%5 == 2)
            //{
                //fprintf(stderr, "fake packet loss\n");
                //continue;
            //}

            stream.SetBuffer(event.packet->data,
                             (unsigned int)event.packet->dataLength,
                             (unsigned int)event.packet->dataLength);
            if(event.channelID == 0)
            {
                OnReceive(&stream);
            }

            enet_packet_destroy(event.packet);

            break;

        case ENET_EVENT_TYPE_CONNECT:
            m_isconnecting = false;
            fprintf(stderr, "CL: Connected to server.\n");
            SendChallenge();
            break;

        case ENET_EVENT_TYPE_DISCONNECT:
            m_disconnectreason = event.data;
            fprintf(stderr, "CL: Disconnected: %s\n", GetDisconnectText(event.data));
            Shutdown();
            break;
        case ENET_EVENT_TYPE_NONE:
            break;
        }
    }
    if(m_world->GetLevelError())
    {
        fprintf(stderr, "CL: Level of the server is missing. Disconnecting.\n");
        m_disconnectreason = DISCONNECT_LEVEL;
        Shutdown();
        return;
    }

    // result 1 happens, when too much data is being sent
    if(result == -1)
        return;

    // we are not ready to send our input yet.
    // only after the challenge_ok, the server will accept our data.
    if(!m_challenge_ok)
        return;

    m_wasingame = true;
    m_stats.Update(ticks, m_client->totalReceivedData, m_client->totalSentData,
                   m_client->totalReceivedPackets, m_client->totalSentPackets);
    const std::string playername = CSettings::GetPlayerName();
    if(m_inputactive && playername != m_playername) // changed, and the menu is closed
    {
        m_playername = playername;
        AddCommand("name " + playername);
    }
    SendCommands();

    // Input and control
    std::vector<std::string> clcmdlist;
    bool forcesend = false;
    InputGetCmdList(&clcmdlist, &forcesend);
    InputMouseMove(); // update m_lat and m_lon
    // Somebody who is lying on the floor can only look around
    m_gamelogic->ClientMove(GetLocalController(), m_world->m_hud.downtime > 0 ? std::vector<std::string>() : clcmdlist);

    // Don't wait with a shot: aim and target are moving
    forcesend |= UpdateTrigger(clcmdlist, ticks);

    // Send input to server
    SendClientState(clcmdlist, forcesend, ticks);
}

bool CClient::UpdateTrigger(const std::vector<std::string>& clcmdlist, const uint32_t ticks)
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
            m_blockseq = m_inputseq + 1; // the next one that we send
    }
    m_oldcmds = clcmdlist;

    const bool fire = has(clcmdlist, "+fire"), zoom = has(clcmdlist, "+zoom");
    const bool ready = hud.health > 0 && hud.weapon != WEAPON_NONE && hud.revive == 0 && m_processedseq >= m_blockseq &&
                       hud.GetLoaded() >= weapon->pershot && (!hud.reloading || weapon->reloadsingle);
    const bool shot = m_trigger.Pull(weapon, fire, false, zoom, ready, ticks);
    if(weapon->IsSidearm() && m_trigger.IsSidearmAiming(ticks) && hud.health > 0) // it moves in front of the eyes before the shot
        hud.aimhold = std::max(hud.aimhold, 0.001f*SIDEARM_DRAW_TIME);
    if(!shot)
        return false;

    CObj* player = GetLocalController();
    const aim_t aim = zoom || m_trigger.IsSidearmAiming(ticks) ? AIM_SIGHTS : weapon_t::IsRunning(player->GetVel()) ? AIM_RUNNING : AIM_STANDING;
    if(weapon->IsSidearm())
        m_trigger.AimSidearm(ticks);
    m_shot.shotweapon = hud.weapon;
    m_shot.shotaim = (uint8_t)aim;
    m_shot.shotid = ++m_shotid;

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
    hud.Shoot(m_inputseq + 1);
    return true;
}

void CClient::SendClientState(const std::vector<std::string>& clcmdlist, bool forcesend, uint32_t ticks)
{
    size_t i;
    if(!IsConnected() || m_world->GetBSP()->GetFilename() == "")
        return;

    // A key can be pressed and released between two updates. Remember every
    // command, the latest one is the last in the list.
    for(i=0;i<clcmdlist.size();i++)
    {
        if(clcmdlist[i] == "+fire") // the server gets the shots
            continue;
        m_pendingcmds.erase(std::remove(m_pendingcmds.begin(), m_pendingcmds.end(), clcmdlist[i]),
                            m_pendingcmds.end());
        m_pendingcmds.push_back(clcmdlist[i]);
    }

    if((ticks - m_lastupdate) < CLIENT_UPDATERATE && !forcesend)
        return;

    ENetPacket* packet;
    CObj* localctrl = GetLocalController();
    CStream stream;
    stream.SetSize(MAX_CL_PACKETLEN);

    CNetMsg::WriteHeader(&stream, NET_MSG_CLIENT_CTRL);
    stream.WriteDWORD(m_world->GetWorldID());
    stream.WriteBYTE((uint8_t)ceilf(100.0f*m_stats.GetLoss()));
    stream.WriteBYTE(m_world->GetTeleportID());
    stream.WriteDWORD(m_world->GetMoveTime());
    stream.WriteVec3(localctrl->GetOrigin());
    stream.WriteVec3(localctrl->GetVel());

    assert(m_pendingcmds.size() <= MAX_CL_COMMANDS);
    client_input_t input;
    input.seq = ++m_inputseq;
    input.rendertime = m_world->GetRenderTime();
    input.lat = m_lat;
    input.lon = m_lon;
    input.cmds.swap(m_pendingcmds);
    input.shotweapon = m_shot.shotweapon;
    input.shotaim = m_shot.shotaim;
    input.shotid = m_shot.shotid;
    m_shot.shotweapon = WEAPON_NONE;
    m_inputs.push_back(input);
    // The packet might get lost, so we also repeat the previous inputs. The player has already
    // seen the shots, they are repeated until the server has got them.
    while(m_inputs.size() > MAX_CL_SHOTINPUTS || (m_inputs.size() > MAX_CL_INPUTS &&
          (m_inputs.front().shotweapon == WEAPON_NONE || m_inputs.front().seq <= m_processedseq)))
        m_inputs.pop_front();

    stream.WriteBYTE((uint8_t)m_inputs.size());
    for(i=0;i<m_inputs.size();i++)
    {
        stream.WriteDWORD(m_inputs[i].seq);
        stream.WriteDWORD(m_inputs[i].rendertime);
        stream.WriteFloat(m_inputs[i].lat);
        stream.WriteFloat(m_inputs[i].lon);
        stream.WriteWORD((uint16_t)m_inputs[i].cmds.size());
        for(size_t j=0;j<m_inputs[i].cmds.size();j++)
            stream.WriteString(m_inputs[i].cmds[j]);
        stream.WriteBYTE(m_inputs[i].shotweapon);
        if(m_inputs[i].shotweapon != WEAPON_NONE)
        {
            stream.WriteBYTE(m_inputs[i].shotaim);
            stream.WriteWORD(m_inputs[i].shotid);
        }
    }

    if(stream.GetWriteOverflow())
    {
        fprintf(stderr, "CL: Packet size too large.\n");
        assert(0);
        return;
    }

    // thanks to the ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT
    // option, we don't have to take care of packets larger
    // than the MTU (1400 bytes normally). Otherwise we would
    // have to split the stream up in multiple packets and
    // then reassemble them.
    const uint32_t packetflags = ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT;
    packet = enet_packet_create(stream.GetBuffer(),
                                stream.GetBytesWritten(),
                                packetflags);
    assert(packet);
    if(packet)
    {
        int success = enet_peer_send(m_server, 0, packet);
        if(success != 0)
        {
            fprintf(stderr, "Failed to send packet\n");
            enet_packet_destroy(packet);
        }
    }
    enet_host_flush(m_client); // now, and not in the next frame
    m_lastupdate = ticks;
}

bool CClient::SendReliable(CStream& stream)
{
    if(stream.GetWriteOverflow())
    {
        assert(0); // this should not happen
        return false;
    }
    ENetPacket* packet = enet_packet_create(stream.GetBuffer(), stream.GetBytesWritten(), ENET_PACKET_FLAG_RELIABLE);
    if(!packet)
        return false;
    if(enet_peer_send(m_server, 0, packet) != 0)
    {
        fprintf(stderr, "Failed to send packet\n");
        enet_packet_destroy(packet);
        return false;
    }
    return true;
}

// after connecting, we send a challenge message to the server
void CClient::SendChallenge()
{
    CStream stream;
    stream.SetSize(1024);
    m_playername = CSettings::GetPlayerName();

    CNetMsg::WriteHeader(&stream, NET_MSG_CLIENT_CHALLENGE);
    stream.WriteString(m_playername.substr(0, 200));
    stream.WriteString(m_password.substr(0, 200));
    stream.WriteString(CLynx::cfg.GetVarAsStr("clientid", "").substr(0, MAX_CLIENT_ID_LEN));
    if(!SendReliable(stream))
        Shutdown(); // this is bad, but what can we do
}

void CClient::SendCommands()
{
    for(const std::string& cmd : m_consolecmds)
    {
        CStream stream;
        stream.SetSize(MAX_COMMAND_LEN + 16);
        CNetMsg::WriteHeader(&stream, NET_MSG_COMMAND);
        stream.WriteString(cmd.substr(0, MAX_COMMAND_LEN));
        SendReliable(stream);
    }
    m_consolecmds.clear();
}

void CClient::OnReceive(CStream* stream)
{
    uint8_t type;
    uint32_t localobj = 0;
    uint8_t teleportid = 0;
    uint8_t sequence = 0;
    uint32_t processed = 0;
    const uint32_t size = stream->GetBytesToRead();
    uint16_t updatetime = SERVER_UPDATETIME;
    float gravity = CWorld::DefaultGravity();

    // fprintf(stderr, "%i Client Incoming data: %i bytes\n", CLynx::GetTicks()&255, stream->GetBytesToRead());

    type = CNetMsg::ReadHeader(stream);
    switch(type)
    {
    case NET_MSG_SERIALIZE_WORLD:
        stream->ReadDWORD(&localobj);
        stream->ReadBYTE(&teleportid);
        stream->ReadWORD(&updatetime);
        stream->ReadFloat(&gravity);
        stream->ReadBYTE(&sequence);
        stream->ReadWORD(&m_stats.m_lagcompensation);
        stream->ReadBYTE(&m_stats.m_lossout);
        stream->ReadDWORD(&processed);
        if(processed > m_processedseq && processed <= m_inputseq)
            m_processedseq = processed;
        m_world->m_hud.SettleShots(m_processedseq);
        m_world->m_hud.Serialize(false, stream, m_world->GetResourceManager());
        if(m_world->Serialize(false, stream))
        {
            m_world->SetLocalObj(localobj, teleportid);
            m_world->SetUpdateTime(updatetime);
            m_stats.AddSnapshot(CLynxSys::GetTicks(), sequence, size, m_world->GetObjCount());
            if(gravity > 0.0f && gravity < 1000.0f)
                m_world->SetGravity(gravity);
        }
        break;
    case NET_MSG_SCOREBOARD:
        if(!m_world->m_scoreboard.Read(stream))
            fprintf(stderr, "CL: Invalid scoreboard\n");
        break;
    case NET_MSG_PRINT:
        {
            std::string text;
            stream->ReadString(&text);
            if(stream->GetReadOverflow() || text.size() > MAX_PRINT_LEN)
                break;
            text.erase(std::remove_if(text.begin(), text.end(),
                                      [](unsigned char c) { return c < 32 || c == 127; }), text.end());
            m_messages.push_back(text);
        }
        break;
    case NET_MSG_CLIENT_CHALLENGE_OK:
        m_challenge_ok = true;
        fprintf(stderr, "CL: Server accepted us. Challenge OK.\n");
        break;
    case NET_MSG_INVALID:
    default:
        fprintf(stderr, "CL: Invalid server message\n");
        break;
    }
}

std::vector<std::string> CClient::TakeMessages()
{
    std::vector<std::string> messages;
    messages.swap(m_messages);
    return messages;
}

void CClient::InputMouseMove()
{
    CObj* obj = GetLocalController();
    const float sensitivity = m_cfg_mouse_sensitivity->value/6.0f *
                              m_world->m_hud.GetMouseScale();
    const float invert = (m_cfg_mouse_invert->value != 0.0f) ? -1.0f : 1.0f;
    float dx, dy;
    CLynxSys::GetMouseDelta(&dx, &dy);
    if(!m_inputactive)
        dx = dy = 0.0f;

    m_lat -= dy * sensitivity * invert;
    if(m_lat >= 89)
        m_lat = 89;
    else if(m_lat <= -89)
        m_lat = -89;

    m_lon -= dx * sensitivity;
    m_lon = CLynx::AngleMod(m_lon);

    quaternion_t qlat(vec3_t::xAxis, m_lat*lynxmath::DEGTORAD);
    quaternion_t qlon(vec3_t::yAxis, m_lon*lynxmath::DEGTORAD);
    obj->SetRot(qlon*qlat);
}

void CClient::InputGetCmdList(std::vector<std::string>* clcmdlist, bool* forcesend)
{
    *forcesend = false;

    clcmdlist->clear();
    if(!m_inputactive)
    {
        if(m_world->m_hud.zoom > 0)
            clcmdlist->push_back("+zoom");
        m_world->m_hud.showscores = false;
        m_world->m_hud.aimkey = false;
        return;
    }

    static const struct { action_t action; const char* cmd; } movekeys[] = {
        { ACTION_FORWARD, "+mf" }, { ACTION_BACK, "+mb" }, { ACTION_LEFT, "+ml" }, { ACTION_RIGHT, "+mr" },
        { ACTION_FIRE, "+fire" }, { ACTION_RELOAD, "reload" }, { ACTION_USE, CMD_USE } };
    for(const auto& key : movekeys)
        if(CSettings::GetState(key.action))
            clcmdlist->push_back(key.cmd);
    if(CSettings::GetState(ACTION_JUMP) == 1)
        clcmdlist->push_back("+jmp");
    for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
        if(CSettings::GetState((action_t)(ACTION_WEAPON1 + i-1)))
            clcmdlist->push_back(weapon_t::Get(i)->cmd);
    // Once per key press. The wheel is never held, two notches can be in two frames in a row
    const struct { action_t action; const char* cmd; bool* down; } switchkeys[] = {
        { ACTION_SIDEARM, CMD_SIDEARM, &m_sidearmdown }, // pistol and back to the weapon before
        { ACTION_NEXTWEAPON, CMD_NEXTWEAPON, &m_nextdown },
        { ACTION_PREVWEAPON, CMD_PREVWEAPON, &m_prevdown } };
    for(const auto& key : switchkeys)
    {
        const int code = CSettings::GetKey(key.action);
        const bool wheel = code == CSettings::KEY_WHEELUP || code == CSettings::KEY_WHEELDOWN;
        const bool down = CSettings::GetState(key.action) != 0;
        if(down && (wheel || !*key.down))
            clcmdlist->push_back(key.cmd);
        *key.down = down;
    }

    for(int i=0;i<THROW_COUNT;i++)
        if(CSettings::GetState((action_t)(ACTION_THROW1 + i)))
            clcmdlist->push_back(throwable_t::Get(i)->cmd);

    // Switch between the zoom levels
    CClientHUD& hud = m_world->m_hud;
    const bool zoomdown = CSettings::GetState(ACTION_ZOOM) != 0;
    if(zoomdown && !m_zoomdown && hud.GetWeapon()->scope && !hud.reloading && hud.health > 0)
        hud.zoom = (hud.zoom + 1) % ZOOM_LEVELS;
    m_zoomdown = zoomdown;
    hud.aimkey = zoomdown; // only for the other weapons
    // Less spread and slower
    if(hud.zoom > 0 || (zoomdown && sight_t::Get(hud.weapon) && !hud.reloading && hud.health > 0))
        clcmdlist->push_back("+zoom");

    hud.showscores = CSettings::GetState(ACTION_SCORES) != 0;
    const bool lightdown = CSettings::GetState(ACTION_FLASHLIGHT) != 0;
    if(lightdown && !m_lightdown)
        hud.flashlight = !hud.flashlight;
    m_lightdown = lightdown;

    // Debug keys
    const uint8_t* keystate = CLynxSys::GetKeyState();
    if(keystate[SDL_SCANCODE_E] == 1 && !CSettings::IsBound(SDL_SCANCODE_E)) // key down event
    {
        // Print some stats to the console
        const vec3_t pos = GetLocalController()->GetOrigin();
        const quaternion_t orient = GetLocalController()->GetRot();
        fprintf(stderr, "POS: (%.2f,%.2f,%.2f)\n", pos.x, pos.y, pos.z);
        fprintf(stderr, "ROT: (%.2f,%.2f,%.2f,%.2f)\n", orient.x, orient.y, orient.z, orient.w);
        fprintf(stderr, "Network stats:\n");
        fprintf(stderr, "Mean round trip time: %i (msec)\n", m_server->roundTripTime);
        fprintf(stderr, "Incoming data total: %i (kbytes)\n", m_client->totalReceivedData/1024);
        fprintf(stderr, "Outgoing data total: %i (kbytes)\n", m_client->totalSentData/1024);
        fprintf(stderr, "Incoming packets total: %i\n", m_client->totalReceivedPackets);
        fprintf(stderr, "Outgoing packets total: %i\n", m_client->totalSentPackets);
    }
    if(keystate[SDL_SCANCODE_K] == 1 && !CSettings::IsBound(SDL_SCANCODE_K)) // debug method: respawn local player. Needs sv_cheats 1
        AddCommand("respawn");
}

CObj* CClient::GetLocalController()
{
    return m_world->GetLocalController();
}

CObj* CClient::GetLocalObj()
{
    return m_world->GetLocalObj();
}
