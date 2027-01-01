#pragma once

#include <stdint.h>

class CClient;
class CFont;
class CRenderer;
class CWorldClient;

// Upper right corner of the screen. Console variables:
//   showfps 1:  frames per second, the slowest frames, memory of the graphics card
//   netgraph 1: state of the network connection, and the frames per second
//   netgraph 2: also the player, the objects and the renderer
class CNetGraph
{
public:
    CNetGraph();
    // Has to be called every frame. client and world can be NULL
    // playing: the last frame was part of the game, and not of the menu or the loading of a level
    void Update(const uint32_t ticks, const bool playing, const CClient* client, CWorldClient* world);
    // client and renderer can be NULL. The matrix of CDraw is changed
    void Render(const CFont& font, const int width, const int height, const CClient* client, CWorldClient* world,
                const CRenderer* renderer) const;
    int  GetFPS() const { return m_fps; }
    // The longest frame in ms, 0 = unknown
    uint32_t GetWorst() const { return m_worst; } // since the start of the level
    uint32_t GetWorstRecent() const;              // the last 10 seconds

    // In MB, -1 = the driver doesn't tell. Other programs need memory too, this is the sum
    static bool GetVideoMemory(int* used, int* available);

private:
    uint32_t m_start;     // of the current second
    uint32_t m_last;      // last frame
    int      m_frames;
    uint32_t m_longest;
    int      m_fps;       // the last second
    uint32_t m_frametime; // the longest one of the last second

    static const int HISTORY = 10; // s
    bool     m_playing;
    uint32_t m_playstart;
    uint32_t m_worst;
    uint32_t m_recent[HISTORY]; // the longest frame of every second
    int      m_second;    // current place in m_recent
    int      m_vramused, m_vramfree; // see GetVideoMemory

    // Average of the last second, nobody can read numbers that change every frame
    uint64_t m_lagsum, m_sizesum;
    int      m_samples;
    uint32_t m_lag;       // ms
    uint32_t m_size;      // of a snapshot
    int      m_objects, m_newobjects;
};
