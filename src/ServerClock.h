#pragma once

#include <stdint.h>
#include <algorithm>
#include <deque>

/*
    CServerClock estimates on the client, what time it is on the server
    (leveltime). The snapshots do not arrive in regular intervals, so we can't
    use their time of arrival to move the objects smoothly.
    The difference between both clocks is chosen in a way, that 85 % of the
    snapshots of the last second were in time. In a good network this costs
    nothing, in a bad network we get some extra delay instead of a jerky
    movement.
 */
class CServerClock
{
public:
    CServerClock() : m_offset(0) {}

    // A snapshot has arrived
    void AddSample(const uint32_t localtime, const uint32_t servertime)
    {
        m_samples.push_back((int32_t)(localtime - servertime));
        if(m_samples.size() > 20)
            m_samples.pop_front();

        std::deque<int32_t> sorted(m_samples);
        std::sort(sorted.begin(), sorted.end());
        const int32_t best = sorted[(sorted.size() - 1)*85/100];
        const int32_t diff = best - m_offset;
        if(m_samples.size() == 1 || diff > 200 || diff < -200)
            m_offset = best;
        else // change the speed only a little bit, so nobody notices it
            m_offset += std::max(-4, std::min(diff, 4));
    }

    bool     IsValid() const { return !m_samples.empty(); }
    uint32_t GetServerTime(const uint32_t localtime) const { return localtime - (uint32_t)m_offset; }

private:
    std::deque<int32_t> m_samples; // local time - server time, in ms
    int32_t m_offset;
};
