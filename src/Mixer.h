#pragma once

#include <map>
#include <set>
#include <vector>
#include <string>
#include "Sound.h"
#include "WorldClient.h"

/**
    Plays the sound objects of the server. Everything that only depends on
    things the client already knows (steps, the groaning horde, the state of
    the HUD) is created here and needs no network traffic.
 */
class CMixer
{
public:
    CMixer(CWorldClient* world);
    ~CMixer(void);

    /// Nothing to do at the moment, always true
    bool Init();
    /// Stop the rain, everything else ends on its own
    void Shutdown();
    /// Has to be called every frame
    void Update(const float dt, const uint32_t ticks);

private:
    void Play(const std::string& name, const float gain); ///< not in the world, e.g. HUD
    /// objid: the sound moves with this object, 0 = it stays there
    void PlayAt(const std::string& name, const vec3_t& pos, const float gain, const int objid=0);
    /// Play a sound in the world. started: result, to change the sound later
    void StartSource(const CSound* sound, const vec3_t& pos, const float gain, const float pitch, const int objid=0,
                     sound_state_t* started=NULL);
    /// Direction, distance and walls for everything that is playing
    void UpdateSources(const float dt);
    /// How much of the sound is blocked by the level? 0 = nothing, 1 = everything
    float GetOcclusion(const vec3_t& pos) const;
    /// New sound objects of the server
    void UpdateObjects();
    /// Hits, damage, medkits, waves: compare the HUD with the last frame
    void UpdateHUD();
    /// Footsteps of everybody nearby
    void UpdateSteps(const float dt);
    /// Groaning of a random zombie now and then, more often for a horde
    void UpdateZombies(const float dt);
    /// Volume of the rain on the left and on the right
    void UpdateRain(const float dt);
    /// Thunder, some seconds after a lightning that was near
    void UpdateThunder();
    float GetRain(const vec3_t& pos) const; ///< 0..1, 0 = there is a roof above it
    /// Someone has moved. Returns true if there was a step
    bool Walk(const int id, const vec3_t& pos);

    CWorldClient* m_world;

    /// Everything that is playing in the world. The player turns around and the
    /// zombies are walking, so the direction changes all the time.
    struct source_t
    {
        sound_state_t state;
        vec3_t pos;
        float  gain;
        int    objid;
        float  occlusion;       ///< changes smoothly ...
        float  newocclusion;    ///< ... to this value
        float  nextcheck;       ///< in s
        /// Set the channel, seen from the ear. lookangle in rad
        void   Set(const vec3_t& ear, const float lookangle) const;
    };
    std::vector<source_t> m_sources;
    /// Position of the listener
    vec3_t GetEar() const;
    /// View direction of the listener in rad
    float  GetLookAngle() const;

    /// The world on the screen is a bit older than the latest snapshot. A sound of
    /// the server has to wait, until the player can see what makes this noise.
    struct pending_t
    {
        uint32_t time;          ///< leveltime
        const CSound* sound;
        vec3_t pos;
        bool   shot;
    };
    std::vector<pending_t> m_pending;
    /// The echo of a shot ends with the next one of the same weapon. Otherwise the MP5
    /// would play ten of them at the same time
    struct shot_t
    {
        const CSound* sound;
        vec3_t pos;
        sound_state_t state;
    };
    std::vector<shot_t> m_shots;
    std::set<int> m_known;      ///< ids of the sound objects

    /// Rain on the left and on the right
    sound_state_t m_rain[2];
    float   m_raingain;
    double  m_thunder;          ///< time of the last one, see CRain::GetLightning
    float   m_opensky;          ///< 0 = in a building, 1 = on the street
    float   m_newopensky;
    float   m_nextraincheck;    ///< in s

    // Steps
    struct walker_t
    {
        vec3_t pos;
        float  dist; ///< since the last step in m
        bool   active;
    };
    std::map<int, walker_t> m_walkers; ///< object id, 0 = local player
    int     m_step;
    float   m_fallspeed; ///< of the local player
    float   m_nextgroan; ///< in s

    /// The latest state of the HUD
    bool    m_hudvalid;
    int     m_health;
    uint8_t m_pains; ///< see CClientHUD
    int     m_zoom;
    uint8_t m_weapon, m_hits, m_wavestate;
    uint8_t m_shots_seen;
    uint16_t m_headshots;

    // Rule of three
    CMixer(const CMixer&);
    CMixer& operator=(const CMixer&);
};
