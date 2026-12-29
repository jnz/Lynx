#include <algorithm>
#include "NetStats.h"

void CNetStats::Reset()
{
    m_kbin = m_kbout = m_packetsin = m_packetsout = 0.0f;
    m_lagcompensation = 0;
    m_lossout = 0;
    m_snapshots.clear();
    m_lastsnapshot = 0;
    m_sequence = 0;
    m_first = true;
    m_lastupdate = 0;
    for(uint32_t& last : m_last)
        last = 0;
}

void CNetStats::AddSnapshot(const uint32_t ticks, const uint8_t sequence, const uint32_t size, const int objects)
{
    if(!m_first)
    {
        // ENet never delivers an old packet after a new one
        const int lost = std::min((int)(uint8_t)(sequence - m_sequence - 1), NETSTATS_HISTORY);
        for(int i=0;i<lost;i++)
            m_snapshots.push_back({ 0, 0, 0 });
    }
    m_snapshots.push_back({ std::max(size, 1u), m_first ? 0 : ticks - m_lastsnapshot, objects });
    while(m_snapshots.size() > NETSTATS_HISTORY)
        m_snapshots.pop_front();
    m_sequence = sequence;
    m_lastsnapshot = ticks;
    m_first = false;
}

void CNetStats::Update(const uint32_t ticks, const uint32_t bytesin, const uint32_t bytesout,
                       const uint32_t packetsin, const uint32_t packetsout)
{
    const uint32_t now[4] = { bytesin, bytesout, packetsin, packetsout };
    const uint32_t diff = ticks - m_lastupdate;
    if(m_lastupdate != 0 && diff < 1000)
        return;
    if(m_lastupdate != 0)
    {
        const float f = 1000.0f/diff;
        m_kbin = f*(now[0] - m_last[0])/1024.0f;
        m_kbout = f*(now[1] - m_last[1])/1024.0f;
        m_packetsin = f*(now[2] - m_last[2]);
        m_packetsout = f*(now[3] - m_last[3]);
    }
    std::copy(now, now + 4, m_last);
    m_lastupdate = std::max(ticks, 1u);
}

float CNetStats::GetLoss() const
{
    if(m_snapshots.empty())
        return 0.0f;
    const auto lost = std::count_if(m_snapshots.begin(), m_snapshots.end(),
                                    [](const snapshot_t& snapshot) { return snapshot.size == 0; });
    return (float)lost/m_snapshots.size();
}
