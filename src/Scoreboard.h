#pragma once

#include <stdint.h>
#include <string>
#include <vector>

class CStream;

#define SCOREBOARD_MAX_PLAYERS  32
#define SCOREBOARD_INTERVAL     500 // ms

// List of all players. The server sends it from time to time to every client.
class CScoreboard
{
public:
    enum { ENTRY_FLARE = 1, ENTRY_DEFIB = 2 }; ///< see entry_t::items
    struct entry_t
    {
        uint32_t    objid;
        std::string name;
        int16_t     score;
        uint16_t    deaths;
        uint16_t    zombies;   // killed zombies
        uint16_t    players;   // killed players, teammates too
        uint16_t    headshots;
        int8_t      health; // 0 = dead
        uint16_t    ping;   // ms
        uint8_t     downtime = 0; ///< dead, but there is time for help: seconds
        uint8_t     items = 0;    ///< ENTRY_*, what the player can use for the others
        uint16_t    multikill = 0; ///< the record of this game
    };

    void Sort(); // the best player is the first one
    void Write(CStream* stream) const;
    bool Read(CStream* stream); // keeps the old list, if the data is invalid

    std::vector<entry_t> m_entries;
};
