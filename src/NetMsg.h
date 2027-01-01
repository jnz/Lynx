#pragma once

#include "lynx.h"
#include "Stream.h"

/// Header of all network messages: NET_MAGIC and the type (net_msg_t)
class CNetMsg
{
public:
    static void WriteHeader(CStream* stream, int msgtype); ///< prepares stream
    static int  ReadHeader(CStream* stream); ///< returns msg type
};

#define NET_VERSION             61      ///< Protocol compatible. Sent by the client with the connect request
#define NET_MAGIC               0x5     ///< 101 (binary)

typedef enum
{
    NET_MSG_INVALID = 0,
    NET_MSG_SERIALIZE_WORLD,       ///< world snapshot
    NET_MSG_CLIENT_CTRL,           ///< client input data
    NET_MSG_CLIENT_CHALLENGE,      ///< first message from client after connect
    NET_MSG_CLIENT_CHALLENGE_OK,   ///< server accepts us
    NET_MSG_SCOREBOARD,            ///< see CScoreboard
    NET_MSG_PRINT,                 ///< text for the console of the player
    NET_MSG_COMMAND,               ///< from the client: a line from the console, e.g. "say hello"

    NET_MSG_MAX                    ///< make this the last entry
} net_msg_t;

/// Why is the connection closed? Sent with the disconnect of ENet
typedef enum
{
    DISCONNECT_LOST = 0,           ///< no answer
    DISCONNECT_QUIT,               ///< the server or the player has stopped
    DISCONNECT_RESTART,            ///< the server is back in a moment, e.g. with another level
    DISCONNECT_VERSION,
    DISCONNECT_PASSWORD,
    DISCONNECT_NAME,
    DISCONNECT_FULL,
    DISCONNECT_KICKED,
    DISCONNECT_TIMEOUT,            ///< no login
    DISCONNECT_LEVEL               ///< only the client: we don't have the level
} disconnect_reason_t;
/// Message for the player, see disconnect_reason_t
const char* GetDisconnectText(const uint32_t reason);
