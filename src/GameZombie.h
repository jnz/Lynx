#pragma once

#include <map>
#include <string>
#include "GameLogic.h"
#include "GameObj.h"
#include "GameObjPlayer.h"
#include "GameObjZombie.h"
#include "NavGrid.h"
#include "GameObjItem.h"
#include "ClientHUD.h"

class CGameZombie : public CGameLogic
{
public:
    CGameZombie(CWorld* world, CServer* server);
    ~CGameZombie(void);

    virtual bool InitGame(const char* level);
    virtual void Update(const float dt, const uint32_t ticks);

    virtual void Precache(CResourceManager* resman); // preload resources

    virtual bool IsInstantRespawn() const { return m_wavestate == WAVE_OFF; }
    int          GetWave() const { return m_wave; }
    wave_state_t GetWaveState() const { return m_wavestate; }
    // Factor for the speed of a new zombie. kind, random: 0..1
    static float GetRandomPace(const int wave, const float kind, const float random);
    const CNavGrid& GetNavGrid() const { return m_nav; }
    // Somebody wants to play another level: "" or the name. Server and world have to be created again
    const std::string& GetNextLevel() const { return m_nextlevel; }

protected:

    virtual void Notify(EventNewClientConnected);
    virtual void Notify(EventClientDisconnected);

    // Lines from the console of a player
    void         ProcessCommand(CGameObjPlayer* player, CClientInfo* client, const std::string& line);
    void         ProcessCheat(CGameObjPlayer* player, CClientInfo* client, const std::string& cmd);
    void         ProcessAdminCommand(CClientInfo* client, const std::string& cmd, const std::string& value);
    void         CheckAdminPassword(CClientInfo* client, const std::string& password);
    void         RestartGame(); // every player starts again with the first wave
    virtual void ProcessClientCmds(CGameObjPlayer* clientobj, CClientInfo* client);

    // Zombie waves (sv_waves 1): the next wave starts when every zombie is
    // dead. Dead players are back in the next wave. If everybody is dead, the
    // game starts again with the first wave.
    void         UpdateWaves();
    void         UpdateBodies(std::vector<CGameObjZombie*>& bodies); // remove some of the dead
    void         StartPause(const uint32_t duration);
    void         SpawnZombie(const std::vector<CGameObjPlayer*>& players);
    // A place where no player can see the new zombie
    bool         FindSpawnPos(const std::vector<CGameObjPlayer*>& players, vec3_t* pos) const;
    void         RemoveObjects(const int type);
    // Boxes with ammo (sv_ammoboxes), medkits (sv_healthpacks) and weapons
    // (sv_weapons) appear in the pause between two waves, where nobody is, and
    // nobody can see it. They stay there until someone takes them.
    void         UpdateItems(const std::vector<CGameObjPlayer*>& alive, const int players);
    // behind: a place behind the back of all players is good enough
    bool         FindItemPos(const std::vector<CGameObjPlayer*>& players, const std::vector<CObj*>& items, const bool behind, vec3_t* pos) const;
    // What is still needed in this pause?
    void         Restock(const std::vector<CGameObjPlayer*>& alive, std::vector<CObj*>& items, const int players);
    weapon_type_t GetRandomWeapon(const std::vector<CGameObjPlayer*>& alive, const std::vector<CObj*>& items) const;
    static int   GetWaveSize(const int firstwave, const int wave);

private:
    // Players with a lost connection can come back
    struct session_t
    {
        uint32_t       time; // leveltime of the disconnect
        int            wave;
        player_state_t player;
        int16_t        score;
        uint16_t       headshots;
        int            deaths;
    };
    std::map<std::string, session_t> m_sessions; // key: clientid
    std::string  m_nextlevel;

    wave_state_t m_wavestate;
    int          m_wave;        // starts with 1
    int          m_tospawn;     // zombies of this wave that are not in the world yet
    uint32_t     m_statetime;   // leveltime when the pause is over
    uint32_t     m_nextspawn;
    uint32_t     m_nextnav;     // leveltime of the next path finding update
    uint32_t     m_nextsink;    // leveltime when the next body disappears in the pause
    uint32_t     m_nexthelp;    // when to look for helpless zombies
    uint32_t     m_oldtime;     // last think tick
    uint32_t     m_nextitem[ITEM_COUNT];  // leveltime of the next one
    bool         m_restock; // a new pause has started
    int          m_newitems[ITEM_COUNT];  // so many are missing
    int          m_itemtries[ITEM_COUNT]; // how often there was no place for it
    CNavGrid     m_nav;
    std::vector<int> m_itemnodes; // nodes of m_nav, places for the items
};
