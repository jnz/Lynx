#pragma once

#include "ClientInfo.h"

/// A player has joined the game, the server sends this to its observers
struct EventNewClientConnected
{
    CClientInfo* client; ///< the new player
};

/// A player has left the game. The client is deleted after this event
struct EventClientDisconnected
{
    CClientInfo* client; ///< only valid during the event
};
