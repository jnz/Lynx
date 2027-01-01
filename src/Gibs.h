#pragma once

#include "Decals.h"
#include "ModelMD5.h"
#include "ParticleSystem.h"

class CBSPLevel;
struct CFrustum;

// The message of the server: there is a body to be torn apart. The pieces
// itself only exist on the client, see CGibs.
class CParticleSystemGibs :
    public CParticleSystem
{
public:
    CParticleSystemGibs(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos);
    static std::string GetConfigString(const vec3_t& dir, const int count, const float speed);

protected:
    bool GetGibs(gibs_t* gibs) const { *gibs = m_gibs; return true; }

private:
    gibs_t m_gibs;
};

/*
    Pieces of meat and bones. They fly through the level, bounce, and leave a
    trail of blood behind them. Most of them are splinters, that disappear after
    a short time. All of this is created by the client from one small message.
*/
class CGibs :
    public CParticleSystem // for the trail
{
public:
    void Init(CResourceManager* resman);
    void Add(const vec3_t& pos, const gibs_t& gibs);
    /// A bullet of a pistol takes some tiny bits with it. They leave a thin trail of blood, and stick to the first wall
    void AddBits(const vec3_t& pos, const gibs_t& gibs);
    void AddHead(const vec3_t& pos, const vec3_t& dir); // only the head is torn apart
    void Move(const float dt, const CBSPLevel* level, CDecals* decals);
    void RenderModels(const render_pass_t& pass, const matrix_t& view, const CFrustum& frustum);

    int  GetCount() const { return (int)m_pieces.size(); }
    int  GetRestingCount() const;
    int  GetSplinterCount() const;

private:
    struct piece_t
    {
        int     model;
        vec3_t  pos, vel;
        quaternion_t rot;
        vec3_t  axis;       // rotation
        float   speed;      // in rad/s
        float   lifetime;   // in s
        float   trail;      // time until the next drop of the trail in s
        int     stains;     // number of stains it can leave on the walls
        float   size;
        bool    splinter;   // small, disappears soon
        bool    resting;
        bool    sticky;     // see AddBits
        float   slide;      // so far it slides down the wall
    };
    void AddPiece(const vec3_t& pos, const gibs_t& gibs, const int model, const bool splinter);
    void AddDust(const vec3_t& pos);
    void AddBlood(const vec3_t& pos, const gibs_t& gibs);

    int m_dust, m_dots, m_mist, m_drops; // particle layers
    std::vector<piece_t> m_pieces; // the oldest one first
    std::vector<CModel*> m_models;
    md5_state_t m_state; // there is no animation, so every piece has the same
};
