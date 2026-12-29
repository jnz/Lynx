#include "NetMsg.h"

void CNetMsg::WriteHeader(CStream *stream, int msgtype)
{
    stream->WriteBYTE(NET_MAGIC);
    stream->WriteBYTE(msgtype);
}

int CNetMsg::ReadHeader(CStream* stream)
{
    uint8_t magic;
    uint8_t type;

    stream->ReadBYTE(&magic);
    stream->ReadBYTE(&type);

    if(magic == NET_MAGIC && type > NET_MSG_INVALID && type < NET_MSG_MAX)
        return type;
    else
        return NET_MSG_INVALID;
}

const char* GetDisconnectText(const uint32_t reason)
{
    switch(reason)
    {
    case DISCONNECT_LOST:     return "No answer from the server";
    case DISCONNECT_QUIT:     return "The server was stopped";
    case DISCONNECT_RESTART:  return "The server starts again";
    case DISCONNECT_VERSION:  return "Server has another version";
    case DISCONNECT_PASSWORD: return "Wrong password (see console)";
    case DISCONNECT_NAME:     return "Invalid player name";
    case DISCONNECT_FULL:     return "The server is full";
    case DISCONNECT_KICKED:   return "You were kicked";
    case DISCONNECT_TIMEOUT:  return "Login failed";
    case DISCONNECT_LEVEL:    return "Level not found";
    default:                  return "Disconnected from server";
    }
}
