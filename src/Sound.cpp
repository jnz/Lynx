#include "lynx.h"
#include "Files.h"
#include "Sound.h"
#include "Ears.h"
#include "math/mathconst.h"
#include <math.h>
#include <algorithm>
#include <stdio.h>
#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>

#define SOUND_CHANNELS      64      // max. number of sounds playing at the same time

static MIX_Mixer* g_mixdevice = NULL;
static MIX_Track* g_tracks[SOUND_CHANNELS];
static unsigned int g_serial[SOUND_CHANNELS];
static bool g_stereo = false;  // surround: SDL_mixer knows where the speakers are

// Low-pass filter for sounds behind a wall. It runs in the audio thread. The mixer
// is locked while we change something here.
#define FILTER_OPEN         16000.0f    // Hz, everything above that is only noise
#define FILTER_CLOSED       600.0f
#define FILTER_CHANNELS     8

struct filter_t
{
    float cutoff; // Hz, 0 = off
    float state[FILTER_CHANNELS][2];
    bool  direction; // use the ears
    CEars ears;
};
static filter_t g_filters[SOUND_CHANNELS];

static void SDLCALL FilterTrack(void* userdata, MIX_Track* track, const SDL_AudioSpec* spec, float* pcm, int samples)
{
    filter_t* filter = (filter_t*)userdata;
    if(spec->channels < 1 || spec->channels > FILTER_CHANNELS)
        return;
    const float a = 1.0f - expf(-2.0f*lynxmath::PI*filter->cutoff/spec->freq);
    for(int i=0;i<samples && filter->cutoff > 0.0f;i++)
    {
        float* state = filter->state[i % spec->channels];
        state[0] += a*(pcm[i] - state[0]);
        state[1] += a*(state[0] - state[1]);
        pcm[i] = state[1];
    }
    if(filter->direction && spec->channels == 2)
        filter->ears.Process(pcm, samples/2, spec->freq);
}

// The audio thread must not mix, while we change a track: SDL_mixer before
// 3.2.6 writes behind its buffer, if a track gets a position in this moment.
struct mixer_lock_t
{
    mixer_lock_t()  { MIX_LockMixer(g_mixdevice); }
    ~mixer_lock_t() { MIX_UnlockMixer(g_mixdevice); }
};

void CSound::UpdateVolume()
{
    if(g_mixdevice)
        MIX_SetMixerGain(g_mixdevice, 0.01f*std::max(0, std::min(CLynx::cfg.GetVarAsInt("volume", 80), 100)));
}

bool CSound::InitDevice()
{
    if(g_mixdevice)
        return true;

    if(!SDL_InitSubSystem(SDL_INIT_AUDIO) || !MIX_Init())
    {
        fprintf(stderr, "Sound: Failed to init audio: %s\n", SDL_GetError());
        return false;
    }

    g_mixdevice = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, NULL);
    if(!g_mixdevice)
    {
        fprintf(stderr, "Sound: Failed to open audio device: %s\n", SDL_GetError());
        MIX_Quit();
        return false;
    }

    SDL_AudioSpec spec;
    g_stereo = MIX_GetMixerFormat(g_mixdevice, &spec) && spec.channels == 2;
    UpdateVolume();
    for(int i=0;i<SOUND_CHANNELS;i++)
    {
        g_filters[i] = filter_t();
        g_tracks[i] = MIX_CreateTrack(g_mixdevice);
        if(g_tracks[i])
            MIX_SetTrackCookedCallback(g_tracks[i], FilterTrack, &g_filters[i]);
    }

    return true;
}

void CSound::ShutdownDevice()
{
    if(!g_mixdevice)
        return;

    MIX_DestroyMixer(g_mixdevice); // this also destroys the tracks
    g_mixdevice = NULL;
    for(int i=0;i<SOUND_CHANNELS;i++)
        g_tracks[i] = NULL;
    MIX_Quit();
}

CSound::CSound()
{
    m_audio = NULL;
}

CSound::~CSound(void)
{
    Unload();
}

bool CSound::Load(const std::string& path)
{
    Unload();
    if(!g_mixdevice)
        return true; // running without sound is not an error

    const CFile file(path);
    if(!file.IsOpen())
        return false;
    // Decode it now, so nothing needs the file afterwards
    m_audio = MIX_LoadAudio_IO(g_mixdevice, SDL_IOFromConstMem(file.GetData(), file.GetSize()), true, true);
    return m_audio != NULL;
}

void CSound::Unload()
{
    if(m_audio && g_mixdevice) // MIX_Quit has already freed everything
        MIX_DestroyAudio(m_audio);
    m_audio = NULL;
}

bool CSound::Play(sound_state_t* state, const float gain, const float pitch, const bool loop) const
{
    assert(state);
    if(!state || !g_mixdevice || !m_audio)
        return false;

    const mixer_lock_t lock;
    for(int i=0;i<SOUND_CHANNELS;i++)
    {
        if(!g_tracks[i] || MIX_TrackPlaying(g_tracks[i]))
            continue;

        g_filters[i] = filter_t();
        MIX_SetTrack3DPosition(g_tracks[i], NULL);
        MIX_SetTrackGain(g_tracks[i], gain);
        MIX_SetTrackFrequencyRatio(g_tracks[i], pitch);
        const SDL_PropertiesID options = loop ? SDL_CreateProperties() : 0;
        if(options)
            SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOPS_NUMBER, -1);
        const bool success = MIX_SetTrackAudio(g_tracks[i], m_audio) && MIX_PlayTrack(g_tracks[i], options);
        if(options)
            SDL_DestroyProperties(options);
        if(!success)
        {
            fprintf(stderr, "Failed to play sound: %s\n", SDL_GetError());
            return false;
        }
        state->cur_channel = i;
        state->serial = ++g_serial[i];
        state->is_playing = true;
        return true;
    }

    return false; // every channel is busy
}

bool CSound::IsPlaying(const sound_state_t& state)
{
    const int i = state.cur_channel;
    return i >= 0 && i < SOUND_CHANNELS && g_tracks[i] && g_serial[i] == state.serial && MIX_TrackPlaying(g_tracks[i]);
}

void CSound::FadeOut(const sound_state_t& state, const int ms)
{
    if(!g_mixdevice)
        return;
    const mixer_lock_t lock;
    if(IsPlaying(state))
        MIX_StopTrack(g_tracks[state.cur_channel], MIX_TrackMSToFrames(g_tracks[state.cur_channel], ms));
}

void CSound::Lock()
{
    if(g_mixdevice)
        MIX_LockMixer(g_mixdevice);
}

void CSound::Unlock()
{
    if(g_mixdevice)
        MIX_UnlockMixer(g_mixdevice);
}

void CSound::SetMuffled(int channel, float muffled)
{
    if(channel < 0 || channel >= SOUND_CHANNELS || !g_tracks[channel])
        return;
    const mixer_lock_t lock;
    filter_t& filter = g_filters[channel];
    if(muffled < 0.01f && filter.cutoff <= 0.0f)
        return;
    // Once it is running, the filter stays on: no crackling
    filter.cutoff = FILTER_OPEN*powf(FILTER_CLOSED/FILTER_OPEN, std::max(0.0f, std::min(muffled, 1.0f)));
}

void CSound::SetPosition(int channel, float angle, float gain)
{
    if(channel < 0 || channel >= SOUND_CHANNELS || !g_tracks[channel])
        return;
    const mixer_lock_t lock;

    // The distance attenuation is done by the gain, so we only need the direction here
    if(g_stereo)
    {
        const MIX_StereoGains both = { 1.0f, 1.0f };
        if(!g_filters[channel].direction)
            MIX_SetTrackStereo(g_tracks[channel], &both);
        g_filters[channel].direction = true;
        g_filters[channel].ears.SetAngle(angle);
    }
    else // a point on the unit circle around the listener
    {
        const MIX_Point3D pos = { sinf(angle), 0.0f, -cosf(angle) };
        MIX_SetTrack3DPosition(g_tracks[channel], &pos);
    }
    MIX_SetTrackGain(g_tracks[channel], gain);
}
