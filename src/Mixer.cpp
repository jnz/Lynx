#include "GameLogic.h"
#include "lynx.h"
#include "Mixer.h"
#include "Rain.h"
#include "math/mathconst.h"
#include "Sound.h"
#include <math.h> //atan2
#include <algorithm> // std::min

#define SOUND_MAX_DIST      (120.0f)         // max. 120 m distance to hear the sound
#define SOUND_OWN_DIST      (3.0f)           // closer sounds come from the player: no direction
#define SOUND_MAX_WAIT      1000             // ms
#define OCCLUSION_GAIN      0.55f            // behind a wall it is quieter by this factor
#define OCCLUSION_INTERVAL  0.1f             // s between two checks
#define OCCLUSION_TIME      0.25f            // s for a change from 0 to 1
#define AIR_DIST            (10.0f)          // the air swallows the high frequencies of sounds behind it
#define AIR_MUFFLED         0.5f             // at SOUND_MAX_DIST, like a wall with 1.0
#define SHOT_DIST           (5.0f)           // the shooter might have moved since the last shot
#define SHOT_FADE           90               // ms
#define STEP_MAX_DIST       (40.0f)
#define RAIN_GAIN           0.45f
#define THUNDER_GAIN        0.8f
#define RAIN_INTERVAL       0.2f             // s between two checks
#define GROAN_MAX_DIST      (45.0f)          // zombies you can hear all the time

CMixer::CMixer(CWorldClient* world)
{
    m_world = world;
    m_step = 0;
    m_fallspeed = 0.0f;
    m_nextgroan = 2.0f;
    m_raingain = 0.0f;
    m_thunder = 0.0;
    m_opensky = m_newopensky = 1.0f;
    m_nextraincheck = 0.0f;
    m_hudvalid = false;
    m_health = m_zoom = 0;
    m_pains = 0;
    m_weapon = m_hits = m_headshots = m_wavestate = m_shots_seen = 0;
}

CMixer::~CMixer(void)
{
    Shutdown();
}

bool CMixer::Init()
{
    return true;
}

void CMixer::Shutdown()
{
    for(sound_state_t& rain : m_rain)
    {
        CSound::FadeOut(rain, 100);
        rain.init();
    }
}

void CMixer::Update(const float dt, const uint32_t ticks)
{
    UpdateObjects();
    if(!m_world->GetBSP()->IsLoaded() || m_world->GetLocalObj() == m_world->GetLocalController())
        return; // not in the game yet
    UpdateHUD();
    UpdateSteps(dt);
    UpdateZombies(dt);
    UpdateRain(dt);
    UpdateThunder();
    UpdateSources(dt);
}

float CMixer::GetRain(const vec3_t& pos) const
{
    const float rain = CRain::GetVisibleWeather(m_world->GetBSP()).rain;
    return rain > 0.0f && CRain::IsOpenSky(m_world->GetBSP(), pos) ? rain : 0.0f;
}

void CMixer::UpdateRain(const float dt)
{
    const float rain = CRain::GetVisibleWeather(m_world->GetBSP()).rain;
    m_raingain += (rain - m_raingain)*std::min(1.0f, 2.0f*dt);
    if(rain <= 0.0f && m_raingain < 0.01f)
    {
        for(sound_state_t& state : m_rain)
            if(state.is_playing)
            {
                CSound::FadeOut(state, 500);
                state.init();
            }
        return;
    }
    // It is dull in a building, but not next to a door or below a small roof
    m_nextraincheck -= dt;
    if(m_nextraincheck <= 0.0f)
    {
        m_nextraincheck = RAIN_INTERVAL;
        const vec3_t ear = GetEar();
        int open = CRain::IsOpenSky(m_world->GetBSP(), ear) ? 4 : 0;
        for(int i=0;i<8 && open < 4;i++)
        {
            const float angle = 0.25f*lynxmath::PI*i;
            const vec3_t next = ear + vec3_t(cosf(angle), 0.0f, sinf(angle))*8.0f;
            if(m_world->IsVisible(ear, next) && CRain::IsOpenSky(m_world->GetBSP(), next))
                open++;
        }
        m_newopensky = 0.25f*open;
    }
    m_opensky += (m_newopensky - m_opensky)*std::min(1.0f, 4.0f*dt);

    const CSound* sound = m_world->GetResourceManager()->GetSound(CLynx::GetBaseDirSound() + "rain.ogg", true);
    CSound::Lock();
    for(int i=0;i<2 && sound;i++)
    {
        // The same sound twice, but with another speed nobody can hear that
        if(!CSound::IsPlaying(m_rain[i]))
        {
            m_rain[i].init();
            if(!sound->Play(&m_rain[i], 0.0f, i == 0 ? 1.0f : 0.91f, true))
                continue;
        }
        CSound::SetPosition(m_rain[i].cur_channel, (i == 0 ? -0.5f : 0.5f)*lynxmath::PI,
                            RAIN_GAIN*m_raingain*(0.45f + 0.55f*m_opensky));
        CSound::SetMuffled(m_rain[i].cur_channel, 0.65f*(1.0f - m_opensky));
    }
    CSound::Unlock();
}

void CMixer::UpdateThunder()
{
    const CRain::lightning_t lightning = CRain::GetLightning(m_world->GetBSP());
    const double late = CRain::GetClock() - lightning.thunder;
    if(lightning.strength <= 0.0f || late < 0.0 || late > 1.0 || lightning.thunder == m_thunder)
        return;
    m_thunder = lightning.thunder;
    const CSound* sound = m_world->GetResourceManager()->GetSound(CLynx::GetBaseDirSound() + "thunder.ogg", true);
    sound_state_t state;
    if(!sound || !sound->Play(&state, 0.0f, 1.15f - 0.3f*lightning.strength + 0.1f*CLynx::randf()))
        return;
    const float angle = atan2f(-lightning.dir.x, lightning.dir.z) - GetLookAngle();
    CSound::SetPosition(state.cur_channel, angle, THUNDER_GAIN*lightning.strength*(0.6f + 0.4f*m_opensky));
    CSound::SetMuffled(state.cur_channel, 0.6f*(1.0f - m_opensky));
}

vec3_t CMixer::GetEar() const
{
    return m_world->GetLocalController()->GetEyePos();
}

float CMixer::GetLookAngle() const
{
    vec3_t look;
    m_world->GetLocalController()->GetDir(&look, NULL, NULL);
    return atan2f(look.x, -look.z);
}

// Distance and direction, seen from the player
void CMixer::source_t::Set(const vec3_t& ear, const float lookangle) const
{
    const vec3_t diff = ear - pos;
    const float angle = atan2f(diff.x, -diff.z);
    const float dist = std::min(diff.Abs(), SOUND_MAX_DIST);
    const float f = 1.0f - dist/SOUND_MAX_DIST;
    const float air = AIR_MUFFLED*std::max(0.0f, dist - AIR_DIST)/(SOUND_MAX_DIST - AIR_DIST);
    CSound::SetPosition(state.cur_channel, angle - lookangle, gain*f*f*(1.0f - OCCLUSION_GAIN*occlusion));
    CSound::SetMuffled(state.cur_channel, 1.0f - (1.0f - occlusion)*(1.0f - air));
}

float CMixer::GetOcclusion(const vec3_t& pos) const
{
    const vec3_t ear = GetEar();
    if(m_world->IsVisible(ear, pos))
        return 0.0f;
    // Is there a way around the corner, or over the obstacle?
    vec3_t side = (pos - ear) ^ vec3_t::yAxis;
    side = side.AbsSquared() > 0.01f ? side.Normalized() : vec3_t::xAxis;
    const vec3_t center = vec3_t::Lerp(ear, pos, 0.5f);
    const vec3_t up(0.0f, 1.0f, 0.0f);
    const float width = std::min(0.4f*(pos - ear).Abs(), 12.0f);
    int open = 0;
    for(const vec3_t& start : { ear, center, pos })
        for(const vec3_t& dir : { side, -side, up })
        {
            const vec3_t corner = start + dir*(start == center ? width : 0.6f*width);
            if(m_world->IsVisible(ear, corner) && m_world->IsVisible(corner, pos))
                open++;
        }
    return open == 0 ? 1.0f : open == 1 ? 0.6f : 0.4f;
}

void CMixer::StartSource(const CSound* sound, const vec3_t& pos, const float gain, const float pitch, const int objid,
                         sound_state_t* started)
{
    source_t source;
    source.pos = pos;
    source.gain = gain;
    source.objid = objid;
    const vec3_t ear = GetEar();
    if((m_world->GetLocalController()->GetOrigin() - pos).Abs() < SOUND_OWN_DIST) // the player is the sound source
    {
        sound->Play(&source.state, gain, pitch);
        if(started)
            *started = source.state;
        return;
    }
    if((ear - pos).Abs() >= SOUND_MAX_DIST)
        return;
    source.occlusion = source.newocclusion = GetOcclusion(pos);
    source.nextcheck = OCCLUSION_INTERVAL;
    CSound::Lock(); // or the first moment comes from the wrong direction
    if(sound->Play(&source.state, gain, pitch))
    {
        source.Set(ear, GetLookAngle());
        m_sources.push_back(source);
        if(started)
            *started = source.state;
    }
    CSound::Unlock();
}

void CMixer::UpdateSources(const float dt)
{
    m_sources.erase(std::remove_if(m_sources.begin(), m_sources.end(),
                                   [](const source_t& source) { return !CSound::IsPlaying(source.state); }), m_sources.end());
    if(m_sources.empty())
        return;
    for(source_t& source : m_sources)
    {
        const CObj* obj = source.objid ? m_world->GetInterpWorld()->GetObj(source.objid) : NULL;
        if(obj)
            source.pos = obj->GetOrigin();
        source.nextcheck -= dt;
        if(source.nextcheck <= 0.0f)
        {
            source.nextcheck = OCCLUSION_INTERVAL;
            source.newocclusion = GetOcclusion(source.pos);
        }
        const float step = dt/OCCLUSION_TIME;
        source.occlusion += std::max(-step, std::min(source.newocclusion - source.occlusion, step));
    }
    const vec3_t ear = GetEar();
    const float angle = GetLookAngle();
    CSound::Lock();
    for(const source_t& source : m_sources)
        source.Set(ear, angle);
    CSound::Unlock();
}

void CMixer::Play(const std::string& name, const float gain)
{
    const CSound* sound = m_world->GetResourceManager()->GetSound(CLynx::GetBaseDirSound() + name, true);
    sound_state_t state;
    if(sound)
        sound->Play(&state, gain);
}

void CMixer::PlayAt(const std::string& name, const vec3_t& pos, const float gain, const int objid)
{
    const CSound* sound = m_world->GetResourceManager()->GetSound(CLynx::GetBaseDirSound() + name, true);
    if(sound)
        StartSource(sound, pos, gain, 0.92f + 0.16f*CLynx::randfabs(), objid);
}

// "weapon/mp5.ogg", but not "weapon/mp5_in.ogg"
static bool IsShot(const std::string& resource)
{
    const size_t dir = resource.find("weapon/");
    return dir != std::string::npos && resource.find('_', dir) == std::string::npos;
}

// Sounds from the server
void CMixer::UpdateObjects()
{
    const uint32_t now = m_world->GetLeveltime();
    std::set<int> known;
    for(OBJITER iter=m_world->ObjBegin();iter!=m_world->ObjEnd();iter++)
    {
        CObj* obj = (*iter).second;
        if(!obj->GetSound())
            continue;
        known.insert(obj->GetID());
        if(m_known.count(obj->GetID()) == 0)
            {
            const CSound* sound = obj->GetSound();
            // The rain puts the fire out, see CGameObjFire
            if(obj->GetResource() == CLynx::GetBaseDirSound() + "fire.ogg" && GetRain(obj->GetOrigin() + vec3_t(0.0f, 1.0f, 0.0f)) > 0.3f)
            {
                const CSound* rain = m_world->GetResourceManager()->GetSound(CLynx::GetBaseDirSound() + "firerain.ogg", true);
                sound = rain ? rain : sound;
            }
            m_pending.push_back({ now, sound, obj->GetOrigin(), IsShot(obj->GetResource()) });
        }
    }
    m_known.swap(known);

    // Our own shot, the server does not send it to us
    const CClientHUD& hud = m_world->m_hud;
    if(hud.shots != m_shots_seen)
    {
        m_shots_seen = hud.shots;
        const auto add = [&](const std::string& name, const vec3_t& pos, const bool shot) {
            const CSound* sound = m_world->GetResourceManager()->GetSound(CLynx::GetBaseDirSound() + name, true);
            if(sound)
                m_pending.push_back({ m_world->GetRenderTime(), sound, pos, shot }); // now
        };
        add(std::string("weapon/") + weapon_t::Get(hud.ownshot.weapon)->sound + ".ogg", hud.ownshot.start, true);
        for(const ownshot_t::bullet_t& bullet : hud.ownshot.bullets)
        {
            if(bullet.walls.empty())
                continue;
            add(CLynx::GetRandNumInStr("impact%i.ogg", 4), bullet.walls[0].first, false);
            break; // one sound is enough for a shotgun
        }
    }

    const uint32_t rendertime = m_world->GetRenderTime();
    const vec3_t player = m_world->GetLocalController()->GetOrigin();
    for(size_t i=0;i<m_pending.size();)
    {
        const pending_t& pending = m_pending[i];
        const int32_t wait = (int32_t)(pending.time - rendertime);
        // Our own weapon: the muzzle flash does not wait either
        const bool own = (player - pending.pos).Abs() < SOUND_OWN_DIST;
        if(wait > 0 && wait < SOUND_MAX_WAIT && !own)
        {
            i++;
            continue;
        }
        // A small variation, otherwise the MP5 sounds like a machine
        sound_state_t state;
        StartSource(pending.sound, pending.pos, 1.0f, 0.97f + 0.06f*CLynx::randfabs(), 0, &state);
        if(pending.shot)
        {
            m_shots.erase(std::remove_if(m_shots.begin(), m_shots.end(), [&](const shot_t& old)
            {
                if(old.sound == pending.sound && (old.pos - pending.pos).AbsSquared() < SHOT_DIST*SHOT_DIST)
                {
                    CSound::FadeOut(old.state, SHOT_FADE);
                    return true;
                }
                return !CSound::IsPlaying(old.state);
            }), m_shots.end());
            m_shots.push_back({ pending.sound, pending.pos, state });
        }
        m_pending.erase(m_pending.begin() + i);
    }
}

void CMixer::UpdateHUD()
{
    const CClientHUD& hud = m_world->m_hud;
    if(m_hudvalid)
    {
        if(hud.health <= 0 && m_health > 0)
        {
            if(hud.downtime == 0) // otherwise the body does it, for everybody
                Play("death.ogg", 0.9f);
        }
        else if(hud.pains != m_pains)
            Play(CLynx::GetRandNumInStr("pain%i.ogg", 4), 0.8f);
        if(hud.hits != m_hits)
            Play(hud.headshots != m_headshots ? "headshot.ogg" : "hit.ogg", 0.5f);
        if(hud.weapon != m_weapon && hud.health > 0)
            Play("draw.ogg", 0.5f);
        if(hud.zoom != m_zoom)
            Play("zoom.ogg", 0.5f);
        if(hud.wavestate != m_wavestate)
        {
            if(hud.wavestate == WAVE_FIGHT)
                Play("wave.ogg", 0.8f);
            else if(hud.wavestate == WAVE_GAMEOVER)
                Play("gameover.ogg", 0.9f);
            else if(hud.wavestate == WAVE_PAUSE && m_wavestate == WAVE_FIGHT)
                Play("survived.ogg", 0.8f);
        }
    }
    m_hudvalid = hud.weapon != WEAPON_NONE; // the first one is only the start
    m_health = hud.health;
    m_pains = hud.pains;
    m_zoom = hud.zoom;
    m_weapon = hud.weapon;
    m_hits = hud.hits;
    m_headshots = hud.headshots;
    m_wavestate = hud.wavestate;
}

bool CMixer::Walk(const int id, const vec3_t& pos)
{
    const auto iter = m_walkers.find(id);
    if(iter == m_walkers.end())
    {
        m_walkers[id] = { pos, 0.0f, true };
        return false;
    }
    walker_t& walker = (*iter).second;
    vec3_t diff = pos - walker.pos;
    const float height = fabsf(diff.y);
    diff.y = 0.0f;
    const float dist = diff.Abs();
    walker.pos = pos;
    walker.active = true;
    if(dist > 6.0f || height > dist + 0.05f) // respawn, falling or on a ladder
    {
        walker.dist = 0.0f;
        return false;
    }
    walker.dist += dist;
    if(walker.dist < STEP_LENGTH)
        return false;
    walker.dist = 0.0f;
    return true;
}

void CMixer::UpdateSteps(const float dt)
{
    const auto play = [this](const vec3_t& pos, const float gain)
    {
        m_step = (m_step + 1 + rand()%2)%6; // never the same sound twice
        PlayAt("step" + std::to_string(m_step + 1) + ".ogg", pos, gain);
    };

    CObj* controller = m_world->GetLocalController();
    const vec3_t eye = controller->GetOrigin();
    if(m_world->m_hud.health > 0 && controller->locGetIsOnGround())
    {
        if(m_fallspeed > 22.0f)
            Play("land.ogg", std::min(0.25f + 0.012f*m_fallspeed, 0.9f));
        if(Walk(0, eye))
            play(eye, 0.3f);
        m_fallspeed = 0.0f;
    }
    else
        m_fallspeed = m_world->m_hud.health > 0 ? -controller->GetVel().y : 0.0f;

    // The other players, at the position on the screen
    CWorld* world = m_world->GetInterpWorld();
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();iter++)
    {
        CObj* obj = (*iter).second;
        if(obj->GetID() == m_world->GetLocalObj()->GetID() || (obj->GetFlags() & OBJ_FLAGS_GHOST) ||
           obj->GetResource().find("player/") == std::string::npos ||
           (obj->GetOrigin() - eye).AbsSquared() > STEP_MAX_DIST*STEP_MAX_DIST)
            continue;
        if(Walk(obj->GetID(), obj->GetOrigin()))
            play(obj->GetOrigin(), 0.6f);
    }

    for(auto iter=m_walkers.begin();iter!=m_walkers.end();)
    {
        if(!(*iter).second.active && (*iter).first != 0)
            iter = m_walkers.erase(iter);
        else
            (*iter++).second.active = false;
    }
}

// From time to time, one of the zombies nearby is groaning
void CMixer::UpdateZombies(const float dt)
{
    m_nextgroan -= dt;
    if(m_nextgroan > 0.0f)
        return;

    const vec3_t eye = m_world->GetLocalController()->GetOrigin();
    std::vector<const CObj*> zombies;
    for(OBJITER iter=m_world->ObjBegin();iter!=m_world->ObjEnd();iter++)
    {
        CObj* obj = (*iter).second;
        if(!obj->GetMesh() || !obj->IsMonster() ||
           (obj->GetOrigin() - eye).AbsSquared() > GROAN_MAX_DIST*GROAN_MAX_DIST)
            continue;
        zombies.push_back(obj);
    }
    if(!zombies.empty())
    {
        const CObj* zombie = zombies[rand()%zombies.size()];
        PlayAt(CLynx::GetRandNumInStr("zombieidle%i.ogg", 8), zombie->GetOrigin(), 0.7f, zombie->GetID());
    }
    // a big horde is louder
    m_nextgroan = (0.6f + 2.0f*CLynx::randfabs())*(zombies.size() > 8 ? 0.6f : 1.4f);
}
