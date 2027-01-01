#include <assert.h>
#include <string.h>
#include <math.h>
#include <algorithm>
#include "lynx.h"
#include "math/mathconst.h"
#include "ClientHUD.h"

#define AIM_TIME            0.16f   // s
#define AIM_TIME_SIDEARM    (0.001f*(SIDEARM_DRAW_TIME - 10))
#define AIM_MOUSE           0.8f    // slower than the picture

CClientHUD::CClientHUD(void)
{
    m_model = NULL;
    m_startreload = false;
    score = 0;
    health = 0;
    weapon = WEAPON_NONE;
    clip = 0;
    reserve = 0;
    reloading = 0;
    for(uint8_t& count : throwables)
        count = 0;
    shots = 0;
    hits = 0;
    headshots = 0;
    headrow = 0;
    healed = supplied = 0;
    pickups = pickuptype = pickupdetail = 0;
    pickupcount = 0;
    faded = 0;
    for(pickup_t& pickup : lastpickups)
        pickup = { 0, 0, 0, 0.0f };
    hurts = hurtdir = 0;
    downtime = defib = revive = 0;
    m_defibmodel = NULL;
    for(hurt_t& mark : hurtmarks)
        mark.angle = mark.time = 0.0f;
    pains = 0;
    hurttime = hurtstrength = hurtkick = 0.0f;
    healtime = supplytime = killtime = headrowtime = 0.0f;
    kills = 0;
    m_known = false;
    wavestate = WAVE_OFF;
    wave = 0;
    enemies = 0;
    countdown = 0;
    zoom = 0;
    aimkey = false;
    aim = aimzoom = aimhold = throwing = 0.0f;
    flashlight = true;
    showscores = false;
}

CClientHUD::~CClientHUD(void)
{

}

float CClientHUD::GetAimSize() const
{
    const sight_t* sight = sight_t::Get(weapon);
    return sight ? sight->zoom : 1.0f;
}

float CClientHUD::GetFOV() const
{
    static const float fov[ZOOM_LEVELS] = { 0.0f, 35.0f, 14.0f };
    if(zoom > 0)
        return fov[zoom];
    const float size = 9.0f/16.0f*(1.0f + (GetAimSize() - 1.0f)*aimzoom); // of the picture
    return 2.0f*atanf(tanf(0.5f*GetFOVSetting()*lynxmath::DEGTORAD)*size)*lynxmath::RADTODEG;
}

int CClientHUD::GetFOVSetting()
{
    return std::max(FOV_MIN, std::min(CLynx::cfg.GetVarAsInt("fov", FOV_DEFAULT, true), FOV_MAX));
}

float CClientHUD::GetMouseScale() const
{
    return zoom > 0 ? GetFOV()/90.0f : 1.0f + (AIM_MOUSE*GetAimSize() - 1.0f)*aimzoom;
}

void CClientHUD::AddPickup(const int type, const int detail, const int count)
{
    pickuptype = (uint8_t)type;
    pickupdetail = (uint8_t)detail;
    pickupcount = (uint16_t)std::max(0, std::min(count, 0xffff));
    pickups++;
}

void CClientHUD::AddHurt(const vec3_t& dir)
{
    if(dir.x*dir.x + dir.z*dir.z < 0.01f*dir.AbsSquared() || dir.AbsSquared() < 0.0001f)
        return; // from above or below, e.g. the fire on the floor
    const float angle = atan2f(-dir.x, -dir.z)/(2.0f*lynxmath::PI);
    hurtdir = (uint8_t)((int)floorf(256.0f*angle + 0.5f) & 255);
    hurts++;
}

void CClientHUD::AddHurtMark(const float angle)
{
    hurt_t* mark = &hurtmarks[0];
    for(hurt_t& other : hurtmarks)
    {
        if(other.time > 0.0f && cosf(other.angle - angle) > 0.9f)
        {
            mark = &other;
            break;
        }
        if(other.time < mark->time)
            mark = &other;
    }
    mark->angle = angle;
    mark->time = HURT_TIME;
}

void CClientHUD::UpdateAim(const float dt)
{
    for(hurt_t& mark : hurtmarks)
        mark.time = health > 0 ? std::max(0.0f, mark.time - dt) : 0.0f;
    for(pickup_t& pickup : lastpickups)
        pickup.time = health > 0 ? std::max(0.0f, pickup.time - dt) : 0.0f;
    hurttime = health > 0 ? std::max(0.0f, hurttime - dt) : 0.0f;
    const bool possible = !m_defibmodel && !reloading && health > 0 && sight_t::Get(weapon);
    const float step = dt/AIM_TIME;
    const float faster = GetWeapon()->IsSidearm() ? dt/AIM_TIME_SIDEARM : step;
    aim = std::max(0.0f, std::min(aim + (possible && (aimkey || aimhold > 0.0f) ? faster : -step), 1.0f));
    aimzoom = std::max(0.0f, std::min(aimzoom + (possible && aimkey ? step : -step), 1.0f));
    aimhold = std::max(0.0f, aimhold - dt);
    throwing = std::max(0.0f, throwing - dt);
    killtime = std::max(0.0f, killtime - dt);
    headrowtime = std::max(0.0f, headrowtime - dt);
    healtime = std::max(0.0f, healtime - dt);
    supplytime = std::max(0.0f, supplytime - dt);
}

void CClientHUD::Serialize(const bool write, CStream* stream, CResourceManager* resman)
{
    if(write)
    {
        stream->WriteInt16(score);
        stream->WriteChar(health);
        stream->WriteBYTE(weapon);
        stream->WriteBYTE(clip);
        stream->WriteInt16(reserve);
        stream->WriteBYTE(reloading);
        for(const uint8_t count : throwables)
            stream->WriteBYTE(count);
        stream->WriteBYTE(hits);
        stream->WriteWORD(headshots);
        stream->WriteBYTE(headrow);
        stream->WriteBYTE(healed);
        stream->WriteBYTE(supplied);
        stream->WriteBYTE(pickups);
        stream->WriteBYTE(pickuptype);
        stream->WriteBYTE(pickupdetail);
        stream->WriteWORD(pickupcount);
        stream->WriteBYTE(faded);
        stream->WriteBYTE(hurts);
        stream->WriteBYTE(hurtdir);
        stream->WriteBYTE(downtime);
        stream->WriteBYTE(defib);
        stream->WriteBYTE(revive);
        stream->WriteBYTE(wavestate);
        stream->WriteBYTE(wave);
        stream->WriteWORD(enemies);
        stream->WriteBYTE(countdown);
    }
    else
    {
        const uint8_t oldweapon = weapon;
        const uint8_t oldreloading = reloading;
        const uint8_t oldclip = clip;
        const int16_t oldscore = score;
        const uint8_t oldheadrow = headrow;
        const uint8_t oldhealed = healed;
        const uint8_t oldsupplied = supplied;
        const uint8_t oldpickups = pickups;
        const uint8_t oldfaded = faded;
        const uint8_t oldhurts = hurts;
        const int oldhealth = health;
        const uint8_t oldrevive = revive;

        stream->ReadInt16(&score);
        stream->ReadChar(&health);
        stream->ReadBYTE(&weapon);
        stream->ReadBYTE(&clip);
        stream->ReadInt16(&reserve);
        stream->ReadBYTE(&reloading);
        for(uint8_t& count : throwables)
        {
            const uint8_t oldcount = count;
            stream->ReadBYTE(&count);
            if(count + 1 == oldcount && health > 0)
                throwing = 0.001f*THROW_TIME - 0.15f; // it needs some time to come back
        }
        stream->ReadBYTE(&hits);
        stream->ReadWORD(&headshots);
        stream->ReadBYTE(&headrow);
        stream->ReadBYTE(&healed);
        stream->ReadBYTE(&supplied);
        stream->ReadBYTE(&pickups);
        stream->ReadBYTE(&pickuptype);
        stream->ReadBYTE(&pickupdetail);
        stream->ReadWORD(&pickupcount);
        stream->ReadBYTE(&faded);
        stream->ReadBYTE(&hurts);
        stream->ReadBYTE(&hurtdir);
        stream->ReadBYTE(&downtime);
        stream->ReadBYTE(&defib);
        stream->ReadBYTE(&revive);
        stream->ReadBYTE(&wavestate);
        stream->ReadBYTE(&wave);
        stream->ReadWORD(&enemies);
        stream->ReadBYTE(&countdown);

        if(weapon >= WEAPON_COUNT)
            weapon = WEAPON_NONE;
        // After a reconnect, the score of the last game is not a kill
        if(m_known && score > oldscore)
        {
            kills = (killtime > 0.0f ? kills : 0) + score - oldscore;
            killtime = KILL_TIME;
        }
        else if(score < oldscore)
            killtime = 0.0f;
        if(headrow < oldheadrow)
            headrowtime = 0.0f;
        else if(m_known && headrow > oldheadrow)
            headrowtime = HEADROW_TIME;
        if(m_known && hurts != oldhurts && health > 0)
            AddHurtMark(2.0f*lynxmath::PI*hurtdir/256.0f);
        if(m_known && pickups != oldpickups && health > 0)
        {
            std::copy_backward(lastpickups, lastpickups + PICKUPS - 1, lastpickups + PICKUPS);
            lastpickups[0] = { pickuptype, pickupdetail, pickupcount, PICKUP_SHOW };
        }
        const int lost = oldhealth - health - (uint8_t)(faded - oldfaded); // painkillers do not hurt
        if(m_known && lost > 0 && health > 0)
        {
            pains++;
            hurtstrength = std::max(0.25f, std::min(lost/16.0f, 1.0f));
            hurttime = HURT_FLASH_TIME;
            hurtkick = std::max(hurtkick, hurtstrength);
        }
        m_known = true;
        if(healed != oldhealed && health > 0)
            healtime = PICKUP_TIME;
        if(supplied != oldsupplied && health > 0)
            supplytime = PICKUP_TIME;
        if(weapon != oldweapon)
            aimhold = 0.0f;
        if(weapon != oldweapon)
            UpdateModel(resman);
        // Often, this is in the same packet as the last shot
        if(!reloading)
            m_startreload = false;
        else if(!oldreloading || weapon != oldweapon)
            m_startreload = HasReloadAnimation();
        else if(GetWeapon()->reloadsingle && clip > oldclip && HasReloadAnimation())
        {
            // the next shell
            m_model_state.blendtime = 0.08f;
            m_model->SetAnimation(&m_model_state, ANIMATION_NONE);
            m_model->SetAnimation(&m_model_state, ANIMATION_RELOAD);
        }
        if(health <= 0 || (revive == 0 && oldrevive > 0 && oldrevive < 100)) // the key was released too early
            m_defibmodel = NULL;
        else if(revive > 0 && oldrevive == 0 && resman)
        {
            m_defibmodel = (CModelMD5*)resman->GetModel(CLynx::GetBaseDirModel() + "defib/defib.md5mesh");
            if(m_defibmodel)
            {
                m_defib_state.skel.clear();
                m_defibmodel->SetAnimation(&m_defib_state, ANIMATION_NONE);
                m_defibmodel->SetAnimation(&m_defib_state, ANIMATION_FIRE);
            }
        }
        if(!GetWeapon()->scope || reloading || health <= 0 || revive > 0)
            zoom = 0;
    }
}

void CClientHUD::Shoot(const uint32_t seq)
{
    m_newshots.push_back(std::make_pair(seq, weapon));
    shots++;
    if(GetWeapon()->IsSidearm())
        aimhold = 0.001f*SIDEARM_AIM_TIME;
    if(!m_model)
        return;
    // start again, even if the last shot is not finished. After
    // that, the model goes back to the idle animation.
    m_startreload = false;
    m_model_state.blendtime = 0.04f;
    m_model->SetAnimation(&m_model_state, ANIMATION_NONE);
    m_model->SetAnimation(&m_model_state, GetLoaded() == 0 && m_model->HasAnimation(ANIMATION_FIRE_EMPTY) ? ANIMATION_FIRE_EMPTY : ANIMATION_FIRE);
}

int CClientHUD::GetLoaded() const
{
    int loaded = clip;
    for(const auto& shot : m_newshots)
        if(shot.second == weapon)
            loaded -= GetWeapon()->pershot;
    return std::max(0, loaded);
}

void CClientHUD::SettleShots(const uint32_t seq)
{
    while(!m_newshots.empty() && m_newshots.front().first <= seq)
        m_newshots.pop_front();
}

void CClientHUD::UpdateModel(CResourceManager* resman)
{
    assert(resman);
    if(!resman)
        return;

    m_model = NULL;
    if(weapon == WEAPON_NONE)
        return;
    CModelMD5* resmodel = (CModelMD5*)resman->GetModel(CLynx::GetBaseDirModel() + GetWeapon()->resource);
    if(resmodel)
    {
        m_model = resmodel;
        m_model_state.skel.clear(); // no smooth change from the old weapon
        m_model_state.blendtime = 0.15f;
        m_model->SetAnimation(&m_model_state, ANIMATION_NONE); // hackisch
        m_model->SetAnimation(&m_model_state,
                              m_model->HasAnimation(ANIMATION_RAISE) ? ANIMATION_RAISE : ANIMATION_IDLE);
    }
}

bool CClientHUD::GetDefib(CModelMD5** model, md5_state_t** state)
{
    *model = m_defibmodel;
    *state = &m_defib_state;
    return m_defibmodel != NULL;
}

void CClientHUD::AnimateDefib(const float dt)
{
    if(!m_defibmodel)
        return;
    m_defibmodel->Animate(&m_defib_state, dt);
    if(m_defib_state.animation != ANIMATION_FIRE) // it is over
        m_defibmodel = NULL;
}

void CClientHUD::Animate(float dt)
{
    if(!m_model)
        return;
    if(m_startreload && m_model_state.animation == ANIMATION_IDLE)
    {
        m_startreload = false;
        m_model_state.blendtime = 0.15f;
        m_model->SetAnimation(&m_model_state, clip == 0 && m_model->HasAnimation(ANIMATION_RELOAD_EMPTY) ? ANIMATION_RELOAD_EMPTY : ANIMATION_RELOAD);
    }
    m_model->Animate(&m_model_state, dt*GetAnimationSpeed(m_model, m_model_state.animation, GetWeapon()));
}

float CClientHUD::GetAnimationSpeed(const CModelMD5* model, animation_t animation, const weapon_t* weapon)
{
    if(animation == ANIMATION_RELOAD || animation == ANIMATION_RELOAD_EMPTY)
        return model->GetAnimationTime(animation)*1000.0f/weapon->reloadtime;
    if(animation == ANIMATION_RAISE)
        return model->GetAnimationTime(animation)*1000.0f/weapon->raisetime;
    return 1.0f;
}

void CClientHUD::GetModel(CModelMD5** model, md5_state_t** state)
{
    if(model)
        *model = m_model;
    if(state)
        *state = &m_model_state;
}
