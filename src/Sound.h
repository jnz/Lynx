#pragma once

#include <string>
#include "math/vec3.h"

struct MIX_Audio;

struct sound_state_t
{
    sound_state_t() { init(); }
    void init()
    {
        cur_channel = -1;
        serial = 0;
        is_playing = false;
        soundpath = "";
    }

    int cur_channel; // mixer channel or -1
    unsigned int serial; // the channel can have another sound in the meantime
    bool is_playing; // has the sound been started?
    std::string soundpath;
};

class CSound
{
public:
    CSound();
    ~CSound(void);

    // Open/close the audio device. The game also works without sound:
    // if InitDevice fails, every Play call simply returns false.
    static void UpdateVolume(); // use the setting "volume"
    static bool InitDevice();
    static void ShutdownDevice();

    bool Load(const std::string& path);
    void Unload();

    // pitch: 1.0 = like the recording
    bool Play(sound_state_t* state, const float gain=1.0f, const float pitch=1.0f, const bool loop=false) const;

    static bool IsPlaying(const sound_state_t& state);
    static void FadeOut(const sound_state_t& state, const int ms);

    // Hold the lock to change many sounds at once, otherwise every call waits for the audio thread
    static void Lock();
    static void Unlock();

    // Place a playing sound relative to the listener.
    // angle: 0 = front, PI/2 = right [rad]
    // gain: 0.0 = silent, 1.0 = full volume
    static void SetPosition(int channel, float angle, float gain);
    // Something is between the sound and the listener, e.g. a wall: the high
    // frequencies are missing. 0.0 = nothing, 1.0 = only a dull noise is left
    static void SetMuffled(int channel, float muffled);

private:
    MIX_Audio* m_audio;

    // Rule of three
    CSound(const CSound&);
    CSound& operator=(const CSound&);
};
