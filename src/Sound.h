#pragma once

#include <string>
#include "math/vec3.h"

struct MIX_Audio;

/// A sound that is playing (or not), see CSound::Play
struct sound_state_t
{
    sound_state_t() { init(); }
    /// Not playing
    void init()
    {
        cur_channel = -1;
        serial = 0;
        is_playing = false;
        soundpath = "";
    }

    int cur_channel; ///< mixer channel or -1
    unsigned int serial; ///< the channel can have another sound in the meantime
    bool is_playing; ///< has the sound been started?
    std::string soundpath; ///< see obj_state_t::resource
};

/// A sound file in memory. It can be played several times at once
class CSound
{
public:
    CSound();
    ~CSound(void);

    /// Open/close the audio device. The game also works without sound:
    /// if InitDevice fails, every Play call simply returns false.
    static void UpdateVolume(); ///< use the setting "volume"
    /// Open the audio device
    static bool InitDevice();
    /// Close the audio device
    static void ShutdownDevice();

    /// Load an .ogg or .wav file
    bool Load(const std::string& path);
    /// Free the memory
    void Unload();

    /// Start the sound on a free channel.
    /// @param state  result, to change or stop the sound later
    /// @param gain   volume, 1.0 = like the recording
    /// @param pitch  1.0 = like the recording, 2.0 = twice as fast
    /// @param loop   start again at the end
    /// @return false if there is no free channel or no audio device
    bool Play(sound_state_t* state, const float gain=1.0f, const float pitch=1.0f, const bool loop=false) const;

    /// Is the sound not finished yet?
    static bool IsPlaying(const sound_state_t& state);
    /// Stop the sound within this time
    static void FadeOut(const sound_state_t& state, const int ms);

    /// Hold the lock to change many sounds at once, otherwise every call waits for the audio thread
    static void Lock();
    /// Counterpart of Lock
    static void Unlock();

    /// Place a playing sound relative to the listener.
    /// angle: 0 = front, PI/2 = right [rad], see CEars
    /// gain: 0.0 = silent, 1.0 = full volume
    static void SetPosition(int channel, float angle, float gain);
    /// Something is between the sound and the listener, e.g. a wall: the high
    /// frequencies are missing. 0.0 = nothing, 1.0 = only a dull noise is left
    static void SetMuffled(int channel, float muffled);

private:
    MIX_Audio* m_audio;

    // Rule of three
    CSound(const CSound&);
    CSound& operator=(const CSound&);
};
