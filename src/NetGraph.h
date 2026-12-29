#pragma once

#include <stdint.h>

class CClient;
class CFont;
class CWorldClient;

// Upper right corner of the screen. Console variables:
//   showfps 1:  frames per second
//   netgraph 1: state of the network connection, and the frames per second
class CNetGraph
{
public:
    CNetGraph();
    // Has to be called every frame. client and world can be NULL
    void Update(const uint32_t ticks, const CClient* client, CWorldClient* world);
    // client can be NULL. The matrix of CDraw is changed
    void Render(const CFont& font, const int width, const int height, const CClient* client, CWorldClient* world) const;
    int  GetFPS() const { return m_fps; }

private:
    uint32_t m_start;     // of the current second
    uint32_t m_last;      // last frame
    int      m_frames;
    uint32_t m_longest;
    int      m_fps;       // the last second
    uint32_t m_frametime; // the longest one of the last second

    // Average of the last second, nobody can read numbers that change every frame
    uint64_t m_lagsum, m_sizesum;
    int      m_samples;
    uint32_t m_lag;       // ms
    uint32_t m_size;      // of a snapshot
    int      m_objects, m_newobjects;
};
