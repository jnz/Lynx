#include <algorithm>
#include "lynx.h"
#include <stdio.h>
#include "BSPLevel.h"
#include "Frustum.h"
#include "Gibs.h"
#include "ParticleSystemRetro.h"
#include "Settings.h"
#include "math/mathconst.h"

#define GIB_MAX_COUNT       160     // without the splinters
#define SPLINTER_MAX_COUNT  300
#define SPLINTERS           4       // for every large piece
#define GIB_LIFETIME        14.0f   // in s
#define GIB_FADE_TIME       1.8f    // it fades out and gets smaller at the end
#define GIB_GRAVITY         45.0f
#define GIB_RADIUS          0.22f   // in m
#define GIB_TRAIL_INTERVAL  0.012f  // in s
#define SPLINTER_TRAIL_INTERVAL 0.05f
#define BIT_TRAIL_INTERVAL  0.006f
#define BIT_RADIUS          0.05f
#define BIT_SLIDE_SPEED     0.16f

CParticleSystemGibs::CParticleSystemGibs(const PROPERTYMAP& properties, CResourceManager* resman, const vec3_t& ownerpos)
{
    float count;
    GetProperty(properties, "dx", &m_gibs.dir.x, 0);
    GetProperty(properties, "dy", &m_gibs.dir.y, 0);
    GetProperty(properties, "dz", &m_gibs.dir.z, 0);
    GetProperty(properties, "n", &count, 8.0f);
    GetProperty(properties, "v", &m_gibs.speed, 0.0f);
    m_gibs.count = (int)std::max(0.0f, std::min(count, 20.0f));
}

std::string CParticleSystemGibs::GetConfigString(const vec3_t& dir, const int count, const float speed)
{
    return "dx=" + CLynx::FloatToString(dir.x, 2) +
           ",dy=" + CLynx::FloatToString(dir.y, 2) +
           ",dz=" + CLynx::FloatToString(dir.z, 2) +
           ",n=" + CLynx::FloatToString((float)count, 0) +
           ",v=" + CLynx::FloatToString(speed, 1);
}

void CGibs::Init(CResourceManager* resman)
{
    // 0..1: only one per body
    static const char* models[] = { "gibs/skull.md5mesh", "gibs/ribs.md5mesh", "gibs/bone.md5mesh", "gibs/meat.md5mesh" };
    for(const char* name : models)
    {
        CModel* model = resman->GetModel(CLynx::GetBaseDirModel() + name);
        if(!model)
            fprintf(stderr, "Failed to load the gibs\n");
        m_models.push_back(model);
    }
    m_dust = AddLayer(resman, "smoke.tga", false, 0.7f);
    m_mist = AddLayer(resman, "blood.tga", false, 0.7f); // not directly in front of the eye
    m_drops = AddLayer(resman, "drop.tga", false, 0.05f);
    SetSizeLimit(m_drops, 0.002f, 0.035f);
    m_dots = AddLayer(resman, "dot.tga", false, 0.02f);
    SetSizeLimit(m_dots, 0.0035f, 0.022f);
}

void CGibs::AddPiece(const vec3_t& pos, const gibs_t& gibs, const int model, const bool splinter)
{
    piece_t piece;
    piece.model = model;
    piece.pos = pos + vec3_t(Random(-0.5f, 0.5f), Random(-1.4f, 1.4f), Random(-0.5f, 0.5f));
    piece.vel = gibs.dir*Random(3.0f, 14.0f) + RandomDir()*Random(3.0f, 9.0f) + vec3_t(0.0f, Random(6.0f, 20.0f), 0.0f);
    if(splinter) // in all directions, and not only up
        piece.vel = gibs.dir*Random(0.0f, 16.0f) + RandomDir()*Random(6.0f, 20.0f) + vec3_t(0.0f, Random(0.0f, 14.0f), 0.0f);
    piece.vel += gibs.dir*(gibs.speed*Random(0.6f, 1.1f));
    piece.axis = RandomDir();
    piece.rot = quaternion_t(RandomDir(), Random(0.0f, 2.0f*lynxmath::PI));
    piece.speed = Random(4.0f, 16.0f);
    piece.lifetime = splinter ? Random(0.9f, 3.0f) : GIB_LIFETIME*Random(0.8f, 1.2f);
    piece.trail = 0.0f;
    piece.stains = splinter ? rand()%2 : 3;
    piece.size = splinter ? Random(0.35f, 0.8f) : Random(1.0f, 1.35f);
    piece.splinter = splinter;
    piece.resting = false;
    piece.sticky = false;
    piece.slide = 0.0f;
    m_pieces.push_back(piece);
}

void CGibs::Add(const vec3_t& pos, const gibs_t& gibs)
{
    const blood_t setting = CSettings::GetBlood();
    if(setting != BLOOD_NORMAL)
    {
        // The monster can't just disappear: some dust
        AddDust(pos);
        if(setting == BLOOD_NONE)
            return;
        gibs_t less = gibs;
        less.count = std::max(1, gibs.count/4);
        for(int i=0;i<less.count && GetSplinterCount() < SPLINTER_MAX_COUNT;i++)
            AddPiece(pos, less, 3, true);
        AddBlood(pos, less);
        return;
    }

    for(int i=0;i<gibs.count;i++)
        AddPiece(pos, gibs, i < 2 ? i : 2 + rand()%2, false);
    int old = GetCount() - GetSplinterCount() - GIB_MAX_COUNT;
    m_pieces.erase(std::remove_if(m_pieces.begin(), m_pieces.end(),
                                  [&old](const piece_t& piece) { return !piece.splinter && old-- > 0; }), m_pieces.end());

    // If a whole horde dies at once, everybody gets less of them
    const int space = SPLINTER_MAX_COUNT - GetSplinterCount();
    for(int i=0;i<std::min(SPLINTERS*gibs.count, space/3);i++)
        AddPiece(pos, gibs, rand()%5 == 0 ? 2 : 3, true);
    AddBlood(pos, gibs);
}

void CGibs::AddBits(const vec3_t& pos, const gibs_t& gibs)
{
    const blood_t setting = CSettings::GetBlood();
    if(setting == BLOOD_NONE)
        return;
    const int count = setting == BLOOD_REDUCED ? 1 : gibs.count;
    for(int i=0;i<count && GetSplinterCount() < SPLINTER_MAX_COUNT;i++)
    {
        AddPiece(pos, gibs, 3, true);
        piece_t& piece = m_pieces.back();
        piece.pos = pos + RandomDir()*0.1f;
        piece.vel = gibs.dir*Random(20.0f, 38.0f) + RandomDir()*Random(1.0f, 5.0f) + vec3_t(0.0f, Random(0.0f, 5.0f), 0.0f);
        piece.size = Random(0.16f, 0.36f);
        piece.lifetime = Random(5.0f, 9.0f);
        piece.stains = 1;
        piece.sticky = true;
    }
}

void CGibs::AddHead(const vec3_t& pos, const vec3_t& dir)
{
    const blood_t setting = CSettings::GetBlood();
    if(setting == BLOOD_NONE)
        return;
    gibs_t gibs;
    gibs.dir = dir;
    gibs.count = 1;
    const int count = setting == BLOOD_REDUCED ? 3 : 14;
    for(int i=0;i<count && GetSplinterCount() < SPLINTER_MAX_COUNT;i++)
    {
        AddPiece(pos, gibs, i%4 == 0 ? 2 : 3, true);
        piece_t& piece = m_pieces.back();
        piece.pos = pos + RandomDir()*0.25f;
        piece.vel *= 0.8f;
    }
}

void CGibs::AddDust(const vec3_t& pos)
{
    for(int i=0;i<16;i++)
    {
        particle_t p;
        p.layer = m_dust;
        p.origin = pos + vec3_t(Random(-0.4f, 0.4f), Random(-1.6f, 1.6f), Random(-0.4f, 0.4f));
        p.vel = RandomDir()*Random(1.0f, 5.0f);
        p.drag = 3.0f;
        p.gravity = 0.5f;
        p.startsize = Random(0.8f, 1.3f);
        p.endsize = Random(2.2f, 3.6f);
        p.startcolor = vec3_t(0.75f, 0.72f, 0.68f);
        p.endcolor = vec3_t(0.5f, 0.48f, 0.45f);
        p.alpha = Random(0.4f, 0.65f);
        p.fadein = 0.04f;
        p.rotation = Random(0.0f, lynxmath::PI*2.0f);
        p.rotationspeed = Random(-1.0f, 1.0f);
        AddParticle(p, Random(0.5f, 1.2f));
    }
}

void CGibs::AddBlood(const vec3_t& pos, const gibs_t& gibs)
{
    for(int i=0;i<12*gibs.count;i++)
    {
        particle_t p = CParticleSystemRetro::GetDot(pos + RandomDir()*0.8f,
            gibs.dir*(Random(0.0f, 6.0f) + 0.7f*gibs.speed) + RandomDir()*Random(1.0f, 9.0f) + vec3_t(0.0f, 4.0f, 0.0f));
        p.layer = m_dots;
        p.gravity = 22.0f;
        AddParticle(p, Random(0.5f, 1.2f));
    }

    // Clouds: a fast and dense one at first, the thin ones stay a bit longer
    const bool reduced = CSettings::GetBlood() == BLOOD_REDUCED;
    for(int i=0;i<(reduced ? 4 : 10+gibs.count);i++)
    {
        const bool thin = i%3 == 0;
        particle_t p;
        p.layer = m_mist;
        p.origin = pos + vec3_t(Random(-0.5f, 0.5f), Random(-1.3f, 1.3f), Random(-0.5f, 0.5f));
        p.vel = gibs.dir*(Random(1.0f, 9.0f) + 0.8f*gibs.speed) + RandomDir()*Random(2.0f, 8.0f);
        p.drag = 3.5f;
        p.gravity = thin ? 1.0f : 5.0f;
        p.startsize = Random(0.8f, 1.4f);
        p.endsize = thin ? Random(4.0f, 6.0f) : Random(2.2f, 3.8f);
        p.startcolor = vec3_t(0.8f, 0.7f, 0.7f);
        p.endcolor = vec3_t(0.35f, 0.3f, 0.3f);
        p.alpha = thin ? Random(0.18f, 0.32f) : Random(0.4f, 0.65f);
        p.fadein = 0.04f;
        p.rotation = Random(0.0f, lynxmath::PI*2.0f);
        p.rotationspeed = Random(-1.5f, 1.5f);
        AddParticle(p, thin ? Random(0.9f, 1.6f) : Random(0.35f, 0.8f));
    }

    // Squirts: many drops with nearly the same direction, the fast ones ahead
    for(int i=0;i<(reduced ? 2 : 6+gibs.count);i++)
    {
        const vec3_t vel = gibs.dir*(Random(0.0f, 14.0f) + 0.6f*gibs.speed) + RandomDir()*Random(6.0f, 15.0f) + vec3_t(0.0f, Random(1.0f, 8.0f), 0.0f);
        const vec3_t origin = pos + vec3_t(0.0f, Random(-1.0f, 1.2f), 0.0f);
        const int drops = 8 + rand()%8;
        for(int j=0;j<drops;j++)
        {
            particle_t p;
            p.layer = m_drops;
            p.origin = origin + RandomDir()*0.1f;
            p.vel = vel*(0.3f + 0.7f*(j + 1)/drops) + RandomDir()*0.6f;
            p.drag = 0.4f;
            p.gravity = 28.0f;
            p.startsize = Random(0.07f, 0.20f);
            p.endsize = 0.04f;
            const float shade = Random(0.12f, 0.42f);
            p.startcolor = p.endcolor = vec3_t(shade, 0.02f*shade, 0.02f*shade);
            p.fadein = 0.01f;
            p.streak = 0.025f;
            AddParticle(p, Random(0.4f, 1.1f));
        }
    }
}

void CGibs::Move(const float dt, const CBSPLevel* level, CDecals* decals)
{
    for(piece_t& piece : m_pieces)
    {
        piece.lifetime -= dt;
        if(piece.resting)
        {
            const float way = std::min(piece.slide, BIT_SLIDE_SPEED*dt);
            piece.slide -= way;
            piece.pos.y -= way;
            continue;
        }

        piece.vel.y -= GIB_GRAVITY*dt;
        piece.rot = quaternion_t(piece.axis, piece.speed*dt)*piece.rot;
        piece.rot.Normalize();
        const vec3_t oldpos = piece.pos;

        float time = dt;
        for(int i=0;i<3 && time > 0.0f;i++) // there might be more than one wall
        {
            bsp_sphere_trace_t trace;
            trace.start = piece.pos;
            trace.dir = piece.vel*time;
            trace.radius = piece.sticky ? BIT_RADIUS : GIB_RADIUS;
            level->TraceSphere(&trace);
            const float f = std::max(0.0f, std::min(trace.f, 1.0f));
            piece.pos += trace.dir*f;
            if(trace.f >= 1.0f)
                break;
            time *= 1.0f - f;

            const vec3_t normal = trace.p.m_n;
            const float impact = -(piece.vel*normal);
            if(impact > 5.0f && piece.stains > 0)
            {
                piece.stains--;
                decal_t stain;
                stain.type = decal_t::BLOOD;
                stain.pos = piece.pos;
                stain.normal = normal*-1.0f;
                stain.size = piece.sticky ? Random(0.35f, 0.75f) : piece.splinter ? Random(0.5f, 1.2f) : Random(1.2f, 2.8f);
                decals->Add(level, stain);
            }
            if(piece.sticky)
            {
                piece.resting = true;
                piece.slide = fabsf(normal.y) < 0.3f ? Random(0.0f, 0.35f) : 0.0f;
                break;
            }
            piece.vel += normal*(std::max(impact, 0.0f)*1.35f);
            piece.vel *= 0.7f;
            piece.speed *= 0.6f;
            if(normal.y > 0.7f && piece.vel.AbsSquared() < 2.5f*2.5f)
            {
                piece.resting = true;
                break;
            }
        }
        if(piece.pos.y < -500.0f) // out of the level
            piece.lifetime = 0.0f;

        // The trail must not depend on the frame rate
        const float speed = piece.vel.Abs();
        for(;piece.trail < dt;piece.trail += piece.sticky ? BIT_TRAIL_INTERVAL : piece.splinter ? SPLINTER_TRAIL_INTERVAL : GIB_TRAIL_INTERVAL)
        {
            if(speed < 4.0f || CSettings::GetBlood() == BLOOD_NONE || (!piece.splinter && piece.lifetime < 0.5f*GIB_LIFETIME))
                continue;
            particle_t p = CParticleSystemRetro::GetDot(vec3_t::Lerp(oldpos, piece.pos, piece.trail/dt) + RandomDir()*0.06f,
                                                        RandomDir()*0.4f);
            p.layer = m_dots;
            p.gravity = 4.0f;
            if(piece.sticky) // thin and dark
            {
                p.startsize = 0.055f;
                p.endsize = 0.035f;
                p.startcolor *= 0.45f;
                p.endcolor *= 0.45f;
            }
            AddParticle(p, Random(0.4f, piece.sticky ? 0.7f : 1.1f));
        }
        piece.trail -= dt;
    }
    m_pieces.erase(std::remove_if(m_pieces.begin(), m_pieces.end(),
                                  [](const piece_t& piece) { return piece.lifetime <= 0.0f; }), m_pieces.end());
}

int CGibs::GetRestingCount() const
{
    return (int)std::count_if(m_pieces.begin(), m_pieces.end(), [](const piece_t& piece) { return piece.resting; });
}

int CGibs::GetSplinterCount() const
{
    return (int)std::count_if(m_pieces.begin(), m_pieces.end(), [](const piece_t& piece) { return piece.splinter; });
}

void CGibs::RenderModels(const render_pass_t& pass, const matrix_t& view, const CFrustum& frustum)
{
    if(CSettings::GetBlood() == BLOOD_NONE) // changed in the menu
        return;
    for(const piece_t& piece : m_pieces)
    {
        if(piece.model >= (int)m_models.size() || !m_models[piece.model] ||
           !frustum.TestSphere(piece.pos, 2.0f*GIB_RADIUS))
            continue;
        matrix_t translation, rotation, scale;
        translation.SetTranslation(piece.pos.x, piece.pos.y, piece.pos.z);
        piece.rot.ToMatrix(rotation);
        // A splinter has not that much time
        const float left = std::min(1.0f, piece.lifetime/(piece.splinter ? 0.35f*GIB_FADE_TIME : GIB_FADE_TIME));
        scale.SetScale(piece.size*(0.45f + 0.55f*left));
        pass.shader->Bind();
        pass.shader->DrawFaded(1.0f - left, [&]() {
            m_models[piece.model]->Render(&m_state, pass, view * translation * rotation * scale);
        });
    }
}
