#pragma once

#include <map>
#include <string>
#include "GameLogic.h"
#include "GameObj.h"
#include "GameObjPlayer.h"
#include "GameObjZombie.h"
#include "NavGrid.h"
#include "GameObjItem.h"
#include "Director.h"
#include "ClientHUD.h"

/// Rules of the game: waves of zombies, items, points, and the commands of the players.
/// This runs on the server. The client uses it only for the movement code.
class CGameZombie : public CGameLogic
{
public:
    CGameZombie(CWorld* world, CServer* server);
    ~CGameZombie(void);

    virtual bool InitGame(const char* level);
    virtual void Update(const float dt, const uint32_t ticks);

    virtual void Precache(CResourceManager* resman); ///< preload resources

    virtual bool IsInstantRespawn() const { return m_wavestate == WAVE_OFF; }
    /// Everybody fights against the zombies. Without waves and zombies, everybody is an enemy
    virtual bool IsTeammate(const CGameObjPlayer* player, const CGameObjPlayer* other) const;
    virtual void OnPlayerKilled(CGameObjPlayer* victim, CGameObj* dealer, const bool reflected);
    virtual void OnPlayerRevived(CGameObjPlayer* player, CGameObjPlayer* helper);
    /// Tell the others what a player has found, e.g. "Bert picked up a Shotgun".
    /// @param what  with article
    /// @param hint  only for the player who has found it
    void         PrintPickup(CGameObjPlayer* player, const std::string& what, const std::string& hint);
    /// Current wave, starts with 1
    int          GetWave() const { return m_wave; }
    /// The same wave after somebody has found the virus sample
    static int   GetLuckyWaveSize(const int size, const sample_t sample);
    /// More players have to fight against more zombies, and they come faster. 1 = one player.
    /// Setting sv_zombiesperplayer: 0.6 = 60 % more for everyone else
    static float GetTeamFactor(const int players);
    /// Green is common, red is rare. roll: 0..99
    static sample_t GetSampleColor(const int roll);
    sample_t     GetFoundSample() const { return m_sample; } ///< it makes the next wave smaller
    /// Fight, pause or game over
    wave_state_t GetWaveState() const { return m_wavestate; }
    /// Factor for the speed of a new zombie. kind, random: 0..1
    static float GetRandomPace(const int wave, const float kind, const float random);
    /// Later waves have more zombies that run in an arc, see CGameObjZombie::SetArc. kind: 0..1, random: -1..1
    static float GetRandomArc(const int wave, const float kind, const float random);
    /// Is it too hard or too easy for the players? (sv_director)
    const CDirector& GetDirector() const { return m_director; }
    /// Way finding for the zombies
    const CNavGrid& GetNavGrid() const { return m_nav; }
    /// Somebody wants to play another level: "" or the name. Server and world have to be created again
    const std::string& GetNextLevel() const { return m_nextlevel; }

protected:

    virtual void Notify(EventNewClientConnected);
    virtual void Notify(EventClientDisconnected);

    /// Lines from the console of a player
    void         ProcessCommand(CGameObjPlayer* player, CClientInfo* client, const std::string& line);
    /// Only with sv_cheats 1
    void         ProcessCheat(CGameObjPlayer* player, CClientInfo* client, const std::string& cmd);
    /// kick, map, restart and set. Only an admin is allowed to do this
    void         ProcessAdminCommand(CClientInfo* client, const std::string& cmd, const std::string& value);
    /// Command "admin". Too many wrong passwords are not accepted
    void         CheckAdminPassword(CClientInfo* client, const std::string& password);
    void         RestartGame(); ///< every player starts again with the first wave
    /// Keys and console lines of a player since the last frame
    virtual void ProcessClientCmds(CGameObjPlayer* clientobj, CClientInfo* client);

    /// Zombie waves (sv_waves 1): the next wave starts when every zombie is
    /// dead. Dead players are back in the next wave. If everybody is dead, the
    /// game starts again with the first wave.
    void         UpdateWaves();
    void         UpdateBodies(std::vector<CGameObjZombie*>& bodies); ///< remove some of the dead
    /// Pause before the next wave, duration in ms
    void         StartPause(const uint32_t duration);
    /// One new zombie, stronger ones are only in later waves
    void         SpawnZombie(const std::vector<CGameObjPlayer*>& players);
    /// A place where no player can see the new zombie
    bool         FindSpawnPos(const std::vector<CGameObjPlayer*>& players, vec3_t* pos) const;
    /// Remove all objects of this type, see CObj::GetType
    void         RemoveObjects(const int type);
    /// Boxes with ammo (sv_ammoboxes), medkits (sv_healthpacks), painkillers (sv_painkillers), weapons (sv_weapons), Molotovs (sv_molotovs),
    /// flares (sv_flares) and defibrillators (sv_defibs) appear in the pause between two waves, where nobody is, and
    /// nobody can see it. They stay there until someone takes them.
    void         UpdateItems(const std::vector<CGameObjPlayer*>& alive, const std::vector<CGameObjPlayer*>& players);
    /// behind: a place behind the back of all players is good enough
    bool         FindItemPos(const std::vector<CGameObjPlayer*>& players, const std::vector<CObj*>& items, const bool behind, vec3_t* pos) const;
    /// A corner, and not one of the open places. The direction away from the wall is in dir
    bool         FindHiddenPos(const std::vector<CGameObjPlayer*>& players, const std::vector<CObj*>& items, vec3_t* pos, vec3_t* dir) const;
    /// Somebody has found the virus sample: it is good for the next wave
    void         FindSample(CGameObjPlayer* player, const sample_t sample);
    /// What is still needed in this pause?
    void         Restock(const std::vector<CGameObjPlayer*>& alive, std::vector<CObj*>& items, const int players);
    /// One that somebody still needs, prefer those that are not in the level yet. WEAPON_NONE = everybody has all of them
    weapon_type_t GetRandomWeapon(const std::vector<CGameObjPlayer*>& alive, const std::vector<CObj*>& items) const;
    /// Ammo for the next box: only for weapons that somebody has, prefer those with the fewest boxes. There is always one for the MP5,
    /// and only now and then one with rockets or grenades
    weapon_type_t GetRandomAmmo(const std::vector<CGameObjPlayer*>& alive, const std::vector<CObj*>& items) const;
    /// Number of zombies: 40 % of the first wave more with every wave
    /// @param factor  see GetTeamFactor
    static int   GetWaveSize(const int firstwave, const int wave, const float factor);

private:
    /// Players with a lost connection can come back
    struct session_t
    {
        uint32_t       time; ///< leveltime of the disconnect
        int            wave; ///< when the connection was lost
        player_state_t player;
        int16_t        score;
        uint16_t       headshots;
        int            deaths;
        int            zombiekills;
        int            playerkills;
        int            multikill;
    };
    std::map<std::string, session_t> m_sessions; ///< key: clientid
    std::string  m_nextlevel; ///< see GetNextLevel

    wave_state_t m_wavestate;
    int          m_wave;        ///< starts with 1
    int          m_tospawn;     ///< zombies of this wave that are not in the world yet
    sample_t     m_sample;      ///< the best virus sample that somebody has found for the next wave
    uint32_t     m_nextbeep;    ///< leveltime
    uint32_t     m_statetime;   ///< leveltime when the pause is over
    uint32_t     m_nextspawn; ///< leveltime of the next zombie
    uint32_t     m_spawninterval; ///< ms between two zombies in this wave
    uint32_t     m_nextnav;     ///< leveltime of the next path finding update
    uint32_t     m_nextsink;    ///< leveltime when the next body disappears in the pause
    uint32_t     m_nexthelp;    ///< when to look for helpless zombies
    uint32_t     m_oldtime;     ///< last think tick
    uint32_t     m_nextitem[ITEM_COUNT];  ///< leveltime of the next one
    bool         m_restock; ///< a new pause has started
    bool         m_rareammo[WEAPON_COUNT]; ///< can there be a box for this rare ammo in the current pause?
    int          m_newitems[ITEM_COUNT];  ///< so many are missing
    int          m_itemtries[ITEM_COUNT]; ///< how often there was no place for it
    CNavGrid     m_nav;
    CDirector    m_director;
    std::vector<int> m_itemnodes; ///< nodes of m_nav, places for the items
};
