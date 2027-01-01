#pragma once

#define USE_RANGE_ENCODER       ///< use the enet compression mechanism

#define SV_MAX_CHALLENGE_TIME   15000                  ///< a client has X ms after the connection to send the challenge msg
                                                       ///< (ENet needs 7.5 s, if the message gets lost three times)
#define MAX_SV_PACKETLEN        (USHRT_MAX)
#define MAX_CL_PACKETLEN        (1024)
#define MAX_PRINT_LEN           (200)                  ///< text from the server for the console
#define MAX_COMMAND_LEN         (160)                  ///< line from the console of the client
#define MAX_COMMAND_QUEUE       (8)
#define MAX_CL_COMMANDS         (32)                   ///< max. number of commands (+mf, +fire, ...) in a client input
#define MAX_CL_INPUTS           (3)                    ///< A client packet repeats the last inputs, in case a packet gets lost

#define MAX_SV_CL_POS_DIFF      (45.0f*45.0f)          ///< Distance squared
#define SERVER_UPDATETIME       (50)                   ///< Server sends a snapshot to the clients every x ms.
                                                       ///< Default value for "sv_updatetime" in game.cfg.
#define SERVER_MIN_UPDATETIME   (20)
#define SERVER_MAX_UPDATETIME   (200)
#define RENDER_DELAY(update)    (2*(update))           ///< Render delay in ms: one snapshot can get lost
#define MAX_CLIENT_HISTORY      (1000)                 ///< in ms
#define MAX_CLIENT_EXTRAPOLATION (150)                 ///< in ms. For far objects, see SV_FAR_DISTANCE
#define SV_FAR_DISTANCE         (45.0f)                ///< (20 m) Objects behind this distance are only sent with every second snapshot
#define SV_LAG_TOLERANCE        (100)                  ///< in ms. A player might see an older world than the ping suggests
#define SV_MAX_LAG_COMPENSATION (500)                  ///< in ms. Players with a higher delay have to aim ahead

#define MAXCLIENTS              (8)
#define SV_EXTRA_CONNECTIONS    (4)                    ///< to tell somebody that the server is full

// The port is open for everybody. ENet accepts every connection, before we can check the version or the password
#define SV_CONNECTIONS          (64)                   ///< with the ones that are not logged in yet
#define SV_CONNECTIONS_PER_IP   (MAXCLIENTS + SV_EXTRA_CONNECTIONS) ///< friends in the same house have the same address
#define SV_FREE_CONNECTIONS     (16)                   ///< the oldest connections without a login have to go, if there are less
#define SV_MAX_MESSAGES         (500)                  ///< per second and client. A normal client sends 20
#define SV_MAX_EVENTS           (2000)                 ///< per frame, the other ones have to wait
#define SV_MAX_LOG_LINES        (20)                   ///< per second, for everything that a stranger can cause
#define NET_TIMEOUT             (12000)                ///< ms without an answer to a reliable packet. ENet waits longer and longer
                                                       ///< before it tries again, with 5 s a pause of 3 s could be the end
#define SV_DEAD_CONNECTION      (1500)                 ///< ms without a packet: the same player can take over
#define NET_MTU                 (1200)                 ///< small enough for a VPN or a tunnel
#define SERVER_MAX_WORLD_AGE    (6000)                 ///< Max. age of a server world snapshot in ms
#define MAX_WORLD_BACKLOG(update) (SERVER_MAX_WORLD_AGE/(update) + 8) ///< How many world snapshots does the server keep

#define OUTGOING_BANDWIDTH      (1024*15)              ///< bytes/sec
#define MAX_CL_SHOTINPUTS       (16)                   ///< The same, as long as there is a shot that the server has not confirmed
#define CLIENT_UPDATERATE       (50)                   ///< The clients sends an update every $CLIENT_UPDATERATE to the server
