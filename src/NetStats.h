#pragma once

#include <stdint.h>
#include <deque>

#define NETSTATS_HISTORY    100 // snapshots

// Statistics of the network connection, for the console variable "netgraph"
class CNetStats
{
public:
    CNetStats() { Reset(); }
    void Reset();

    // A snapshot has arrived. sequence is increased for each one, so we can see the lost ones
    void AddSnapshot(const uint32_t ticks, const uint8_t sequence, const uint32_t size, const int objects);
    // Total values of the connection
    void Update(const uint32_t ticks, const uint32_t bytesin, const uint32_t bytesout,
                const uint32_t packetsin, const uint32_t packetsout);

    struct snapshot_t
    {
        uint32_t size;    // in bytes, before the compression. 0 = lost
        uint32_t gap;     // ms since the last one
        int      objects;
    };
    const std::deque<snapshot_t>& GetSnapshots() const { return m_snapshots; } // the latest one is the last
    float GetLoss() const; // lost snapshots in the history, 0..1

    // Per second
    float m_kbin, m_kbout; // on the wire
    float m_packetsin, m_packetsout;

    // From the server
    uint16_t m_lagcompensation; // ms, how far the world is moved back for our shots
    uint8_t  m_lossout;         // % of our packets that did not arrive

private:
    std::deque<snapshot_t> m_snapshots;
    uint32_t m_lastsnapshot;
    uint8_t  m_sequence;
    bool     m_first;

    uint32_t m_lastupdate;
    uint32_t m_last[4];
};
