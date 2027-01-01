#include <GL/glew.h>
#include <SDL3/SDL_timer.h>
#include "lynx.h"
#include "Renderer.h"
#include "lynxsys.h"
#include "ParticleSystemMuzzle.h"
#include "ParticleSystemTrail.h"
#include "ParticleSystemDust.h"
#include "ParticleSystemBlood.h"
#include "Frustum.h"
#include "Draw.h"
#include "GameLogic.h"
#include "GameObjPlayer.h"
#include "GameObjItem.h"
#include "Settings.h"
#include <stdio.h>
#include <algorithm>

#define PLANE_NEAR          0.1f
#define PLANE_NEAR_WEAPON   0.01f   // the weapon is so close, we would see the inside
#define PLANE_FAR           800.0f
#define ROCKET_SPIN_TIME    800     // ms for one turn
#define RENDERER_FOV        90.0f
#define DYNLIGHT_NEAR       0.05f   // same value as in dynlight.txt
#define DYNSHADOW_SIZE      512     // cube map size in pixel
// The field of view is vertical: 90 degree are 121 degree from left to right on a
// 16:9 screen. This looks like a wide-angle lens on things close to the eye, so the
// weapon has its own one, and is a bit further away to have the same size.
#define AIM_CLEAR           0.45f   // so much of the fog is gone while aiming
#define PISTOL_BOB          0.55f   // the light pistol is close to the crosshair
#define GHOST_TIME          0.28f   // in s, see UpdateGhosts
#define WEAPON_FOV          60.0f
static const vec3_t WEAPON_OFFSET(-0.03f, 0.02f, -0.16f);
#define WEAPON_UNITS        58.0f   // MD5 units per m, see tools/weapons/animate.py
#define MAX_VISIBLE_BODIES  200.0f
#define MIN_VISIBLE_BODIES  8.0f
#define SLOW_FRAME          0.022f  // s, 45 FPS: too many bodies
#define FAST_FRAME          0.0185f // 54 FPS: some more are possible
#define HUD_WIDTH           0.52f   // from the center to the left and right end, 1 = height of the screen
#define SPOT_FOV            74.0f   // flashlight
#define SPOT_NEAR           0.3f
#define SPOT_RADIUS         75.0f   // in m

// #define DRAW_NORMALS // debug mode: draw vertex normals, tangents and bitangents
// Shadow mapping bias matrix: moving from unit cube [-1,1] to [0,1]
static const matrix_t g_shadowBias(0.5f, 0.0f, 0.0f, 0.5f,
                                   0.0f, 0.5f, 0.0f, 0.5f,
                                   0.0f, 0.0f, 0.5f, 0.5f,
                                   0.0f, 0.0f, 0.0f, 1.0f);

#define HOTAIR_TIME         0.7f    // s
#define HOTAIR_STRENGTH     0.06f   // half of an explosion
#define LITTER_DIST         60.0f   // nobody beyond this distance moves the paper on the street
#define FOGFLOW_DIST        45.0f   // nobody beyond this distance moves the ground fog

// Eyes of the zombies, see DrawEyes
static const vec3_t EYES_COLOR(2.2f, 1.3f, 0.35f);
#define EYES_ALPHA          0.8f
#define EYES_SIZE           0.09f   // radius of the glow
#define EYES_NEAR           8.0f    // closer than that, there is no glow (3.5 m)
#define EYES_FAR            110.0f
#define EYES_FADE           12.0f
#define EYES_X              4.55f   // in the model, before the animation (MD5 units): just in front of the eye
#define EYES_Y              1.24f
#define EYES_Z              69.5f
#define WORLD_WEAPON_SCALE  0.78f // the first person models are a bit too large

// The help for the keys. Not a part of the renderer, or it would be visible again in the next level
#define IMPACT_TIME 1.1f // s, like the dust from the server
static bool g_help = true, g_helpauto = true; // auto: it disappears without F1
static bool g_helpread = false; // the player has fired

CRenderer::CRenderer(CWorldClient* world)
{
    m_world = world;
    m_width = 0;
    m_height = 0;

    // Shadow mapping
    m_fboId = 0;
    m_depthTextureId = 0;
    m_shadowWidth = 0;
    m_shadowHeight = 0;

    // Dynamic lights
    m_dynfboId = 0;
    for(int i=0;i<MAX_DYNLIGHTS;i++)
        m_dynshadow[i] = 0;
    for(dynshadow_t& state : m_dynshadowstate)
        state.valid = state.objects = false;
    m_time = 0.0f;
    m_muzzleflash = 0.0f;
    m_hotair = HOTAIR_TIME;
    m_lastshots = 0;
    m_ejecttime = 0.0f;
    m_ejectweapon = WEAPON_NONE;

    // Crosshair default
    m_crosshair = 0;
    m_weaponlower = 1.0f;
    m_frametime = 0.0f;
    m_maxbodies = MAX_VISIBLE_BODIES;
    m_bobactive = CLynx::cfg.GetVarAsInt("weaponbob", 1);
    m_bobphase = m_bobstrength = 0.0f;
    m_bobfall = m_bobdip = m_bobdipspeed = 0.0f;
    m_kick = m_kickspeed = 0.0f;
    m_hittime = 0.0f;
    m_hithead = false;
    m_down = 0.0f;
    m_lasthits = 0;
    m_lastheadshots = 0;
    m_crosshair_width = 0;
    m_crosshair_height = 0;

    // Config
    m_lightmapactive = CLynx::cfg.GetVarAsInt("uselightmap", 1);
    m_hdractive = CLynx::cfg.GetVarAsInt("hdr", 1);
    m_specular = CLynx::cfg.GetVarAsInt("specular", 1) ? 0.6f : 0.0f;
    m_groundfog = CLynx::cfg.GetVarAsInt("groundfog", 1);
    m_filmlook = CLynx::cfg.GetVarAsInt("filmlook", 1) ? 1.0f : 0.0f;
    m_hurt = 0.0f;
    m_lampflicker = CLynx::cfg.GetVarAsInt("lampflicker", 1);
    m_movingsky = CLynx::cfg.GetVarAsInt("movingsky", 1);
    m_zombieeyes = CLynx::cfg.GetVarAsInt("zombieeyes", 1);
    m_eyetexture = 0;
    m_grimeactive = CLynx::cfg.GetVarAsInt("grime", 1);
    m_litteractive = CLynx::cfg.GetVarAsInt("litter", 1);
    m_embers = CLynx::cfg.GetVarAsInt("embers", 1);
    m_hotbarrelactive = CLynx::cfg.GetVarAsInt("hotbarrel", 1);
    m_rainhere = 0.0f;
    ReadGraphics();
    m_dynlightsactive = CLynx::cfg.GetVarAsInt("dynamiclights", 1);
}

CRenderer::~CRenderer(void)
{
    Shutdown();
}

bool CRenderer::Init(int width, int height)
{
    m_width = width;
    m_height = height;

    if(!m_shader.Load("vshader.txt", "fshader.txt") ||
       !m_shadersky.Load("vshader.txt", "skyfshader.txt") ||
       !m_shaderdepth.Load("depthvshader.txt", "depthfshader.txt"))
    {
        fprintf(stderr, "Init shader failed\n");
        return false;
    }

    if(!CreateShadowFBO() || !CreateDynLightFBO())
        return false;
    if(m_hdractive && !m_post.Init(m_width, m_height))
        m_post.Shutdown(); // not critical, the game also works without it
    if(m_post.IsActive() && CLynx::cfg.GetVarAsInt("puddles", 1) && !m_puddles.Init())
        m_puddles.Shutdown();
    if(m_post.IsActive() && CLynx::cfg.GetVarAsInt("dust", 1) && !m_dust.Init())
        m_dust.Shutdown();
    if(m_post.IsActive() && CLynx::cfg.GetVarAsInt("rain", 1) && !m_rain.Init())
        m_rain.Shutdown();
    if(m_post.IsActive() && CLynx::cfg.GetVarAsInt("heathaze", 1) && !m_haze.Init())
        m_haze.Shutdown();
    InitFogFlow();

    // loading the crosshair
    std::string pathcross = CLynx::GetBaseDirTexture() + "crosshair.tga";
    m_crosshair = m_world->GetResourceManager()->GetTexture(pathcross);
    if(m_crosshair == 0)
        fprintf(stderr, "No crosshair found: %s\n", pathcross.c_str());
    m_world->GetResourceManager()->GetTextureDimension(pathcross,
             &m_crosshair_width, &m_crosshair_height);
    static const char* icons[ICON_COUNT] = { "hud_health.png", "hud_ammo.png", "hud_molotov.png", "hud_flare.png", "hud_defib.png", "hud_painkillers.png" };
    for(int i=0;i<ICON_COUNT;i++)
    {
        const std::string path = CLynx::GetBaseDirTexture() + icons[i];
        unsigned int width, height;
        m_icons[i] = m_world->GetResourceManager()->GetTexture(path);
        m_world->GetResourceManager()->GetTextureDimension(path, &width, &height);
        m_iconaspect[i] = height > 0 ? (float)width/height : 1.0f;
    }
    // load the particle textures now, and not during the first explosion
    const char* fxtextures[] = { "smoke.tga", "fire.tga", "glow.tga", "blood.tga",
                                 "scorch.tga", "bullethole.tga", "embers.tga",
                                 "dot.tga", "drop.tga", "bloodstain.tga", "grime.png", "coals.png", "litter.png" };
    for(const char* name : fxtextures)
        m_world->GetResourceManager()->GetTexture(CLynx::GetBaseDirFX() + name);
    m_eyetexture = m_world->GetResourceManager()->GetTexture(CLynx::GetBaseDirFX() + "glow.tga");
    // loading the font
    if(!m_font.Init(m_world->GetResourceManager()))
        return false;
    m_gibs.Init(m_world->GetResourceManager());
    m_coals.Init(m_world->GetResourceManager());
    m_hotbarrel.Init(m_world->GetResourceManager());
    m_casings.Init(m_world->GetResourceManager());

    return true;
}

void CRenderer::ReadGraphics()
{
    const int fog = CLynx::cfg.GetVarAsInt("volumetricfog", 2);
    m_fogsteps = fog <= 0 ? 0 : fog == 1 ? 16 : 32;
    m_occlusion = CLynx::cfg.GetVarAsInt("ambientocclusion", 1) ? 1.0f : 0.0f;
    m_post.SetSamples(CLynx::cfg.GetVarAsInt("antialiasing", 4));
}

void CRenderer::InitFogFlow()
{
    if(m_post.IsActive() && m_fogsteps > 0 && m_groundfog && CLynx::cfg.GetVarAsInt("fogflow", 1) && !m_fogflow.Init())
        m_fogflow.Shutdown();
}

void CRenderer::UpdateGraphics()
{
    ReadGraphics();
    Resize(m_width, m_height); // other buffers for the antialiasing
    m_fogflow.Shutdown();
    InitFogFlow();
}

void CRenderer::Shutdown()
{
    m_post.Shutdown();
    m_puddles.Shutdown();
    m_dust.Shutdown();
    m_rain.Shutdown();
    m_haze.Shutdown();
    m_fogflow.Shutdown();
    m_litter.Shutdown();
    m_shader.Unload();
    m_shadersky.Unload();
    m_shaderdepth.Unload();

    if(m_fboId)
        glDeleteFramebuffers(1, &m_fboId);
    if(m_depthTextureId)
        glDeleteTextures(1, &m_depthTextureId);
    m_fboId = 0;
    m_depthTextureId = 0;

    if(m_dynfboId)
        glDeleteFramebuffers(1, &m_dynfboId);
    glDeleteTextures(MAX_DYNLIGHTS, m_dynshadow); // zero is silently ignored
    m_dynfboId = 0;
    for(int i=0;i<MAX_DYNLIGHTS;i++)
        m_dynshadow[i] = 0;
}

void CRenderer::Resize(int width, int height)
{
    m_width = width;
    m_height = height;
    if(m_post.IsActive())
        m_post.Resize(width, height);
}

matrix_t CRenderer::GetProjection(const float fov) const
{
    matrix_t projection;
    projection.Perspective(fov,
                           (float)m_width/(float)m_height,
                           PLANE_NEAR,
                           PLANE_FAR);
    return projection;
}

// A bullet hole or a scorch mark, and what the surface does
void CRenderer::TakeDecal(CParticleSystem* system, const vec3_t& pos)
{
    CWorld* world = m_world->GetInterpWorld();
    decal_t decal;
    if(system->TakeDecal(pos, &decal))
    {
        m_decals.Add(world->GetBSP(), decal);
        if(m_embers)
            m_coals.Add(world->GetBSP(), decal);
        if(decal.type == decal_t::SCORCH && decal.places.empty())
        {
            m_fogflow.AddBurst(decal.pos, decal.size);
            m_litter.AddBurst(decal.pos, decal.size);
        }
        if(decal.type == decal_t::BULLETHOLE)
        {
            bsp_sphere_trace_t trace;
            trace.start = decal.pos + decal.normal*0.3f; // in front of the wall
            trace.dir = vec3_t(0.0f, -20.0f, 0.0f);
            trace.radius = 0.01f;
            world->GetBSP()->TraceSphere(&trace);
            system->HitSurface(pos, world->GetBSP()->GetSurface(decal.pos, decal.normal),
                                                 trace.start.y + trace.dir.y*std::min(trace.f, 1.0f));
        }
    }
}

void CRenderer::DrawScene(const CFrustum& frustum,
                          CWorld* world,
                          int localctrlid,
                          const render_pass_t& pass,
                          const matrix_t& view,
                          bool generateShadowMap)
{
    CObj* obj;
    OBJITER iter;

    // Draw the level
    if(!generateShadowMap && world->GetBSP()->IsLoaded())
    {
        // Draw the level with lightmapping?
        pass.shader->Bind();
        pass.shader->SetUseLightmap((m_lightmapactive || world->GetBSP()->GetLights().active) &&
                                    world->GetBSP()->HasLightmap());
        m_rain.Bind(*pass.shader, m_rain.GetWet());
        world->GetBSP()->RenderGL(pass, view, frustum);
        m_rain.Bind(*pass.shader, 0.0f); // only the level is wet
        pass.shader->SetUseLightmap(false);
    }

    // Draw every object
    for(iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
    {
        obj = (*iter).second;

        const auto ghost = m_ghosts.find(obj->GetID());
        const bool fading = !generateShadowMap && ghost != m_ghosts.end();
        if(((obj->GetFlags() & OBJ_FLAGS_GHOST) && !fading) || // ghosts are invisible - duh
            obj->GetID() == localctrlid || // don't draw the player object
           !obj->GetMesh() || // object has no md5 model
            m_hiddenbodies.count(obj->GetID()) > 0)
            continue;

        // check if object is in view frustum
        if(!generateShadowMap && !frustum.TestSphere(obj->GetOrigin(), std::max(obj->GetRadius(), 2.0f)*(2.0f*std::max(obj->GetScale(), 1.0f) - 1.0f)))
            continue;

        const float sunk = obj->GetSunk();
        const bool glow = !generateShadowMap && (obj->GetFlags() & OBJ_FLAGS_ITEM) &&
                          obj->GetResource().find("sample") == std::string::npos; // it is hidden
        if(glow) // slow pulse
        {
            pass.shader->Bind();
            pass.shader->SetGlow(0.6f + 0.4f*sinf(0.004f*(CLynxSys::GetTicks() % 1570796)));
        }
        if(fading)
        {
            const vec3_t& way = ghost->second.way;
            matrix_t move;
            move.SetTranslation(way.x, way.y, way.z);
            pass.shader->Bind();
            pass.shader->DrawFaded(ghost->second.age/GHOST_TIME, [&]() { DrawObj(obj, pass, view * move); });
        }
        else if(sunk > 0.0f)
        {
            if(!generateShadowMap)
            {
                pass.shader->Bind();
                pass.shader->DrawFaded(sunk, [&]() { DrawObj(obj, pass, view); });
            }
            else if(sunk < 0.5f)
                DrawObj(obj, pass, view);
        }
        else
            DrawObj(obj, pass, view);
        if(glow)
        {
            pass.shader->Bind();
            pass.shader->SetGlow(0.0f);
        }
#ifdef DRAW_NORMALS
        if(!generateShadowMap)
            obj->GetMesh()->RenderNormals(obj->GetMeshState(), GetProjection() * view * GetModelMatrix(obj));
#endif
    }
}

void CRenderer::HideBodies(CWorld* world, const vec3_t& campos, const float dt)
{
    m_hiddenbodies.clear();
    std::vector<std::pair<float, int> > bodies;
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
    {
        const CObj* obj = (*iter).second;
        if((obj->GetFlags() & (OBJ_FLAGS_BODY|OBJ_FLAGS_GHOST)) == OBJ_FLAGS_BODY &&
           obj->GetResource().find("player/") == std::string::npos) // always show a player who needs help
            bodies.push_back(std::make_pair((obj->GetOrigin() - campos).AbsSquared(), obj->GetID()));
    }
    // One slow frame, e.g. to load something, does not count
    m_frametime += (std::min(dt, 0.05f) - m_frametime)*std::min(2.0f*dt, 0.1f);
    if(m_frametime > SLOW_FRAME)
        m_maxbodies = std::max(MIN_VISIBLE_BODIES, std::min(m_maxbodies, (float)bodies.size()) - 10.0f*dt);
    else if(m_frametime < FAST_FRAME)
        m_maxbodies = std::min(MAX_VISIBLE_BODIES, m_maxbodies + 3.0f*dt);
    if((float)bodies.size() <= m_maxbodies)
        return;
    std::sort(bodies.begin(), bodies.end());
    for(size_t i=(size_t)m_maxbodies;i<bodies.size();i++)
        m_hiddenbodies.insert(bodies[i].second);
}

void CRenderer::UpdateGhosts(CWorld* world, const float dt)
{
    std::map<int, ghost_t> ghosts;
    std::set<int> bodies;
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
    {
        const CObj* obj = (*iter).second;
        const int id = obj->GetID();
        if(!(obj->GetFlags() & OBJ_FLAGS_GHOST))
        {
            if(obj->GetMesh())
                bodies.insert(id);
            continue;
        }
        const auto old = m_ghosts.find(id);
        ghost_t ghost;
        if(old != m_ghosts.end())
            ghost = old->second;
        else if((obj->GetFlags() & OBJ_FLAGS_BODY) && m_bodies.count(id) > 0)
        {
            ghost.age = 0.0f;
            ghost.vel = obj->GetVel();
        }
        else
            continue; // nobody has seen it before
        ghost.age += dt;
        if(ghost.age >= GHOST_TIME)
            continue;
        bsp_sphere_trace_t trace; // not through a wall
        trace.start = obj->GetOrigin() + ghost.way;
        trace.dir = ghost.vel*dt;
        trace.radius = 0.5f;
        world->GetBSP()->TraceSphere(&trace);
        ghost.way += trace.dir*std::max(0.0f, std::min(trace.f, 1.0f));
        ghosts[id] = ghost;
    }
    m_ghosts.swap(ghosts);
    m_bodies.swap(bodies);
}

// The empty case of our own weapon
void CRenderer::EjectCasing(const vec3_t& campos, const vec3_t& dir, const vec3_t& up, const vec3_t& side, const float fov)
{
    const CClientHUD& hud = m_world->m_hud;
    const port_t* port = port_t::Get(hud.weapon);
    CModelMD5* model;
    md5_state_t* state;
    matrix_t body;
    m_world->m_hud.GetModel(&model, &state);
    // The recoil is too fast to see, but not the movement at the bolt
    if(!port || !model || !model->GetIdleMatrix("body", &body, port->delay > 0.0f ? state : NULL))
        return;
    vec3_t pos = vec3_t(port->x, port->y, port->z)*WEAPON_UNITS;
    body.MultiplyVec3Fast(&pos, &pos);
    GetViewModelMatrix().MultiplyVec3Fast(&pos, &pos);
    // The same place on the screen, see the barrel
    const float f = hud.zoom > 0 ? 1.0f : tanf(0.5f*fov*lynxmath::DEGTORAD)/tanf(0.5f*WEAPON_FOV*lynxmath::DEGTORAD); // not in the scope
    const vec3_t start = campos + side*(pos.x*f) + up*(pos.y*f) - dir*pos.z;
    const auto random = [](const float a, const float b) { return a + (b - a)*CLynx::randfabs(); };
    vec3_t vel = m_world->GetLocalController()->GetVel();
    if(port->casing != CASING_PISTOL) // large, so not close to the eyes
        vel += side*random(4.5f, 6.0f) + up*random(2.2f, 3.4f) + dir*random(1.5f, 3.0f);
    else
        vel += side*random(4.5f, 6.5f) + up*random(4.0f, 6.0f) - dir*random(0.0f, 1.2f);
    m_casings.Add(start, vel, quaternion_t(vec3_t::yAxis, atan2f(-dir.z, dir.x)), port->casing);
}

matrix_t CRenderer::GetModelMatrix(const CObj* obj)
{
    matrix_t feet, scale;
    feet.SetTranslation(obj->GetOrigin().x, obj->GetOrigin().y - obj->GetRadius(), obj->GetOrigin().z);
    scale.SetScale(obj->GetScale());
    return feet * *obj->GetRotMatrix() * scale;
}

// They are the only ones that can burn and get different colors
static bool IsMonster(const CObj* obj)
{
    return obj->GetResource().find("zombie/") != std::string::npos || obj->GetResource().find("crawler/") != std::string::npos;
}

void CRenderer::DrawObj(CObj* obj, const render_pass_t& pass, const matrix_t& view)
{
    const bool md5 = obj->GetResource().find(".md5") != std::string::npos;
    if(md5 && (obj->GetFlags() & OBJ_FLAGS_ITEM) && obj->GetWeaponType() != WEAPON_NONE)
    {
        // A weapon on the floor: it lies on the side
        CModelMD5* model = (CModelMD5*)obj->GetMesh();
        vec3_t min, max;
        model->GetWeaponBounds(&min, &max);
        const vec3_t center = 0.5f*(min + max);
        matrix_t up, scale, side, tocenter;
        up.SetTranslation(0.0f, 0.5f*WORLD_WEAPON_SCALE*(max.x - min.x), 0.0f);
        scale.SetScale(WORLD_WEAPON_SCALE);
        side.SetRotationZ(90.0f);
        tocenter.SetTranslation(-center.x, -center.y, -center.z);
        model->RenderWeapon(pass, view * GetModelMatrix(obj) * up * scale * side * tocenter);
        return;
    }
    if(md5)
    {
        const blood_t blood = CSettings::GetBlood();
        md5_state_t* state = (md5_state_t*)obj->GetMeshState();
        state->headless = (obj->GetFlags() & OBJ_FLAGS_HEADLESS) && blood != BLOOD_NONE;
        state->woundblood = blood == BLOOD_NORMAL ? 1.0f : 0.3f;
        if(blood == BLOOD_NONE)
            state->wounds.clear();
        // Who hits harder can be recognized in the dark
        state->redeyes = !(obj->GetFlags() & OBJ_FLAGS_BODY) && obj->GetResource().find("zombie/fat") != std::string::npos ? 1.0f : 0.0f;
        if(state->look.dirt[3] <= 0.0f && IsMonster(obj))
            state->look = md5_look_t::Create(obj->GetID(), obj->GetResource());
    }
    matrix_t model = GetModelMatrix(obj);
    if(obj->GetResource().find("rocket/rocket.md5mesh") != std::string::npos)
    {
        // Spin around the long axis. Only for the eye, the server does not know it
        matrix_t spin;
        spin.SetRotationZ(-360.0f*(CLynxSys::GetTicks() % ROCKET_SPIN_TIME)/ROCKET_SPIN_TIME);
        model = model * spin;
    }
    obj->GetMesh()->Render(obj->GetMeshState(), pass, view * model);
    DrawWeapon(obj, pass, view);
}

// The bullets of the server have hit something. Only the client knows where the
// arms and legs are, so the exact place is found here.
void CRenderer::AddWounds(CWorld* world, const vec3_t& pos, const wounds_t& wounds)
{
    CObj* obj = world->GetObj(wounds.objid);
    if(!obj || !obj->GetMesh() || (obj->GetFlags() & OBJ_FLAGS_GHOST) ||
       obj->GetResource().find(".md5") == std::string::npos || CSettings::GetBlood() == BLOOD_NONE)
        return;
    if(wounds.headless)
        m_gibs.AddHead(pos, wounds.dir);
    const float scale = 1.0f/obj->GetScale();
    const vec3_t hit = obj->ToLocal(pos)*scale;
    const vec3_t dir = obj->GetRot().Inverse().Vec3Multiply(wounds.dir);
    for(int i=0;i<wounds.count;i++)
    {
        vec3_t start = hit - dir*0.7f; // the hit box is not exact
        if(i > 0) // pellets
            start += vec3_t(CLynx::randf(), CLynx::randf(), CLynx::randf())*0.7f;
        ((CModelMD5*)obj->GetMesh())->AddWound((md5_state_t*)obj->GetMeshState(), start, dir, i == 0);
    }
}

// The weapon in the hand of another player
bool CRenderer::GetWeaponMatrix(CObj* obj, CModelMD5** model, matrix_t* matrix)
{
    if(obj->GetWeaponType() == WEAPON_NONE || (obj->GetFlags() & OBJ_FLAGS_ITEM) || !obj->GetMesh() || obj->GetResource().find(".md5") == std::string::npos)
        return false;
    vec3_t hand, grip;
    *model = (CModelMD5*)m_world->GetResourceManager()->GetModel(CLynx::GetBaseDirModel() +
                                                                weapon_t::Get(obj->GetWeaponType())->resource);
    if(!*model || !(*model)->GetGrip(&grip) ||
       !((CModelMD5*)obj->GetMesh())->GetJoint((const md5_state_t*)obj->GetMeshState(), "handR", &hand))
        return false;

    matrix_t feet, tohand, scale, togrip;
    feet.SetTranslation(obj->GetOrigin().x, obj->GetOrigin().y - obj->GetRadius(), obj->GetOrigin().z);
    tohand.SetTranslation(hand.x, hand.y, hand.z);
    scale.SetScale(WORLD_WEAPON_SCALE);
    togrip.SetTranslation(-grip.x, -grip.y, -grip.z);
    *matrix = feet * *obj->GetRotMatrix() * tohand * scale * togrip;
    return true;
}

void CRenderer::DrawWeapon(CObj* obj, const render_pass_t& pass, const matrix_t& view)
{
    CModelMD5* model;
    matrix_t matrix;
    if(GetWeaponMatrix(obj, &model, &matrix))
        model->RenderWeapon(pass, view * matrix);
}

// Wind, bodies and fire. Explosions are added when their decal is drawn
void CRenderer::MoveLitter(CWorld* world, const CFrustum& frustum, const vec3_t& campos, const float dt)
{
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
    {
        CObj* obj = (*iter).second;
        const vec3_t pos = obj->GetOrigin();
        if((pos - campos).AbsSquared() > LITTER_DIST*LITTER_DIST)
            continue;
        fuel_t fuel;
        if(obj->GetParticleSystem() && obj->GetParticleSystem()->GetFuel(pos, &fuel))
            m_litter.AddFire(fuel.pos, fuel.amount, dt);
        if(!obj->GetMesh() || (obj->GetFlags() & (OBJ_FLAGS_GHOST|OBJ_FLAGS_ITEM|OBJ_FLAGS_BODY)))
            continue;
        const bool projectile = obj->GetRadius() < 1.0f;
        m_litter.AddMotion(pos - vec3_t(0.0f, obj->GetRadius(), 0.0f), obj->GetVel(), projectile ? 3.5f : 1.3f, dt, m_rain.GetWet());
    }
    m_litter.Move(dt, m_time, world->GetBSP(), campos, m_rain.GetWet());
    m_litter.Restore(frustum, campos);
}

// Everything that can move the ground fog
void CRenderer::UpdateFogFlow(CWorld* world, const float height, const vec3_t& campos, const float dt)
{
    if(!m_fogflow.IsActive())
        return;
    std::vector<std::pair<float, CFogFlow::body_t> > moving;
    std::vector<CFogFlow::fire_t> fires;
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
    {
        CObj* obj = (*iter).second;
        const vec3_t pos = obj->GetOrigin();
        const float dist = (pos - campos).AbsSquared();
        if(dist > FOGFLOW_DIST*FOGFLOW_DIST)
            continue;
        fuel_t fuel;
        if(obj->GetParticleSystem() && obj->GetParticleSystem()->GetFuel(pos, &fuel) && fabsf(pos.y - height) < 3.0f)
            fires.push_back({ fuel.pos, fuel.amount });
        if(!obj->GetMesh() || (obj->GetFlags() & (OBJ_FLAGS_GHOST|OBJ_FLAGS_ITEM)))
            continue;
        // A rocket flies above the fog, but it drags the air behind it. A grenade is too small
        const bool projectile = obj->GetRadius() < 1.0f;
        if(projectile && obj->GetResource().find("rocket/") == std::string::npos)
            continue;
        const float above = std::max(0.0f, pos.y - obj->GetRadius() - height);
        const float strength = expf(-above/(projectile ? 9.0f : 1.5f));
        if(strength > 0.1f && pos.y > height - 4.0f)
            moving.push_back(std::make_pair(dist, CFogFlow::body_t{ obj->GetID(), pos, projectile ? 1.6f : 1.1f, strength, projectile ? 0.0f : 0.6f }));
    }
    std::sort(moving.begin(), moving.end(), [](const std::pair<float, CFogFlow::body_t>& a, const std::pair<float, CFogFlow::body_t>& b) {
        return a.first < b.first; });
    std::vector<CFogFlow::body_t> bodies;
    for(const auto& body : moving)
        bodies.push_back(body.second);
    m_fogflow.Update(dt, world->GetBSP(), height, campos, bodies, fires);
}

void CRenderer::DrawEyes(CWorld* world, const vec3_t& campos, const vec3_t& side, const vec3_t& up, const float pixel) const
{
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
    {
        CObj* obj = (*iter).second;
        const float dist = (obj->GetOrigin() - campos).Abs();
        const float strength = std::min((dist - EYES_NEAR)/EYES_FADE, 1.0f)*std::min((EYES_FAR - dist)/EYES_FADE, 1.0f);
        matrix_t head;
        if(strength <= 0.0f || !obj->IsMonster() || !obj->GetMesh() ||
           !((const CModelMD5*)obj->GetMesh())->GetIdleMatrix("head", &head, (const md5_state_t*)obj->GetMeshState()))
            continue;
        head = GetModelMatrix(obj) * head;
        // In the coordinates of the model: x is forward, y left and z up
        const vec3_t local[3] = { vec3_t(EYES_X, EYES_Y, EYES_Z), vec3_t(EYES_X, -EYES_Y, EYES_Z), vec3_t(0.0f, 0.0f, EYES_Z) };
        vec3_t pos[3];
        for(int i=0;i<3;i++)
            head.MultiplyVec3Fast(&pos[i], &local[i]);
        const vec3_t forward = (0.5f*(pos[0] + pos[1]) - pos[2]).Normalized();
        const float front = forward*(campos - pos[2]).Normalized(); // nothing from behind
        if(front <= 0.2f)
            continue;
        // Never smaller than a few pixels, or it would sparkle. It gets darker instead
        const float size = std::max(EYES_SIZE, 2.5f*pixel*dist);
        const float alpha = EYES_ALPHA*strength*std::min((front - 0.2f)/0.4f, 1.0f)*std::max(EYES_SIZE/size, 0.35f);
        const vec3_t X = side*size, Y = up*size;
        for(int i=0;i<2;i++)
        {
            const vec3_t o = pos[i] + (campos - pos[i]).Normalized()*0.08f; // the quad is flat, but not the face
            const draw_vertex_t quad[4] = {
                { o + X + Y, 1.0f, 1.0f, {EYES_COLOR.x, EYES_COLOR.y, EYES_COLOR.z, alpha} },
                { o - X + Y, 0.0f, 1.0f, {EYES_COLOR.x, EYES_COLOR.y, EYES_COLOR.z, alpha} },
                { o - X - Y, 0.0f, 0.0f, {EYES_COLOR.x, EYES_COLOR.y, EYES_COLOR.z, alpha} },
                { o + X - Y, 1.0f, 0.0f, {EYES_COLOR.x, EYES_COLOR.y, EYES_COLOR.z, alpha} } };
            CDraw::AddQuad(quad);
        }
    }
    CDraw::SetAdditive(true);
    CDraw::SetSoftDistance(0.02f);
    CDraw::Flush(m_eyetexture);
}

matrix_t CRenderer::PrepareShadowMap(const vec3_t& lightpos,
                                     const quaternion_t& lightrot,
                                     CWorld* world, int localctrlid)
{
    CFrustum frustum;
    vec3_t dir, up, side;
    matrix_t viewlight;
    viewlight.SetCamTransform(lightpos, lightrot);

    viewlight.GetVec3Cam(&dir, &up, &side);
    dir = -dir;
    frustum.Setup(lightpos, dir, up, side,
                  RENDERER_FOV, (float)m_width/(float)m_height,
                  PLANE_NEAR,
                  PLANE_FAR);

    // Shadow mapping with ortho projection can be useful, too (matrix_t::Ortho)
    const matrix_t projection = GetProjection(RENDERER_FOV);
    m_shaderdepth.Bind();
    m_shaderdepth.SetProjection(projection);

    render_pass_t pass;
    pass.shader = &m_shaderdepth;

    // Render to FBO
    glViewport(0, 0, m_shadowWidth, m_shadowHeight);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fboId);
    glClear(GL_DEPTH_BUFFER_BIT);
    glPolygonOffset(1.1f, 4.0f);
    glEnable(GL_POLYGON_OFFSET_FILL);

    DrawScene(frustum, world, localctrlid, pass, viewlight, true);

    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, m_width, m_height);

    return g_shadowBias * projection * viewlight; // to map from -1..1 to 0..1
}

// Shadow map of the flashlight, with the level
matrix_t CRenderer::PrepareSpotShadowMap(const vec3_t& lightpos, const quaternion_t& lightrot,
                                         CWorld* world, int localctrlid)
{
    matrix_t view, projection;
    vec3_t dir, up, side;
    CFrustum frustum;
    view.SetCamTransform(lightpos, lightrot);
    view.GetVec3Cam(&dir, &up, &side);
    dir = -dir;
    frustum.Setup(lightpos, dir, up, side, SPOT_FOV, 1.0f, SPOT_NEAR, SPOT_RADIUS);
    projection.Perspective(SPOT_FOV, 1.0f, SPOT_NEAR, SPOT_RADIUS);

    render_pass_t pass;
    pass.shader = &m_shaderdepth;
    pass.stats = &m_stats.shadows;
    m_shaderdepth.Bind();
    m_shaderdepth.SetProjection(projection);

    glViewport(0, 0, m_shadowWidth, m_shadowHeight);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fboId);
    glClear(GL_DEPTH_BUFFER_BIT);
    glPolygonOffset(2.0f, 8.0f);
    glEnable(GL_POLYGON_OFFSET_FILL);
    world->GetBSP()->RenderDepth(pass, view, &frustum);
    DrawScene(frustum, world, localctrlid, pass, view, true);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, m_width, m_height);

    return g_shadowBias * projection * view;
}

// Brightness of a broken lamp, 0..1. Most of the time it is fine, and then the
// light gets weak for a moment, up to three times within a second.
static float GetLampBrightness(const dynlight_t& lamp, const float time)
{
    if(lamp.flicker <= 0.0f)
        return 1.0f;
    const auto random = [](const float n) {
        const float x = fabsf(sinf(n*12.9898f))*437.585f;
        return x - floorf(x);
    };
    const float period = 12.0f + 12.0f*lamp.flicker; // in s
    const float t = time + 100.0f*lamp.flicker;
    const float number = floorf(t/period);
    const float seed = number + 31.7f*lamp.flicker;
    const float now = t - number*period - random(seed)*(period - 1.5f);
    float brightness = 1.0f;
    for(int i=0;i<3;i++)
    {
        const float start = 0.4f*i + 0.1f*random(seed + 3.1f*i);
        const float length = 0.08f + 0.14f*random(seed + 5.3f*i);
        const float depth = 0.5f*random(seed + 7.7f*i);
        const float edge = std::min(now - start, start + length - now)/0.02f; // the glow needs some time
        brightness -= depth*std::max(0.0f, std::min(edge, 1.0f));
    }
    return brightness;
}

int CRenderer::FindDynLights(const CFrustum& frustum, const vec3_t& campos,
                             CWorld* world, dynlight_t* lights)
{
    if(!m_dynlightsactive)
        return 0;

    std::vector<dynlight_t> found;
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
    {
        CObj* obj = (*iter).second;
        dynlight_t light;
        // a rocket is a ghost after the impact, only the smoke is left
        if((obj->GetFlags() & OBJ_FLAGS_GHOST) || !obj->GetParticleSystem() ||
           obj->GetParticleSystem()->GetShooter() == m_world->GetLocalObj()->GetID() || // this is m_muzzleflash
           !obj->GetParticleSystem()->GetLight(obj->GetOrigin(), &light) ||
           !frustum.TestSphere(light.pos, light.radius))
            continue;
        found.push_back(light);
    }

    if(m_muzzleflash > 0.0f)
    {
        vec3_t dir;
        m_world->GetLocalController()->GetRot().GetVec3(&dir, NULL, NULL);
        dynlight_t light;
        light.pos = campos - dir*1.8f - vec3_t(0.0f, 0.2f, 0.0f);
        light.color = vec3_t(0.65f, 0.45f, 0.24f)*m_muzzleflash;
        light.radius = 20.0f;
        found.push_back(light);
    }

    // The nearest lights first
    std::sort(found.begin(), found.end(), [&campos](const dynlight_t& a, const dynlight_t& b)
    {
        return (a.pos-campos).Abs() - a.radius < (b.pos-campos).Abs() - b.radius;
    });

    // Two places are always free for rockets, so the lamps don't disappear
    const int maxlamps = MAX_DYNLIGHTS - 2;
    if((int)found.size() > MAX_DYNLIGHTS)
        found.resize(MAX_DYNLIGHTS);

    // Lamps of the level. The last ones are fading out, before they are
    // replaced by others.
    std::vector<std::pair<float, const dynlight_t*> > lamps;
    for(const dynlight_t& lamp : world->GetBSP()->GetLights().lights)
        if(frustum.TestSphere(lamp.pos, lamp.radius))
            lamps.push_back(std::make_pair((lamp.pos-campos).Abs() - 0.5f*lamp.radius, &lamp));
    std::sort(lamps.begin(), lamps.end());
    const float maxdist = (int)lamps.size() > maxlamps ? lamps[maxlamps].first : 1e6f;
    for(int i=0;i<std::min((int)lamps.size(), maxlamps) && found.size() < MAX_DYNLIGHTS;i++)
    {
        dynlight_t lamp = *lamps[i].second;
        lamp.color *= std::min((maxdist - lamps[i].first)/6.0f, 1.0f);
        if(m_lampflicker)
            lamp.color *= GetLampBrightness(lamp, m_time);
        found.push_back(lamp);
    }

    // Every lamp keeps its shadow map
    const int count = (int)found.size();
    std::vector<bool> used(count, false);
    bool taken[MAX_DYNLIGHTS] = {};
    for(int i=0;i<count;i++)
        for(int j=0;j<count;j++)
            if(!taken[i] && !used[j] && m_dynshadowstate[i].valid && m_dynshadowstate[i].light.pos == found[j].pos)
            {
                lights[i] = found[j];
                taken[i] = used[j] = true;
            }
    for(int i=0,j=0;i<count;i++)
    {
        if(taken[i])
            continue;
        while(used[j])
            j++;
        lights[i] = found[j];
        used[j] = true;
    }
    return count;
}

void CRenderer::DrawDynShadowMap(const dynlight_t& light, unsigned int cubemap,
                                 CWorld* world, int localctrlid)
{
    // Orientation of the cube map faces, as defined by OpenGL
    static const struct { vec3_t dir, up; } faces[6] = {
        { vec3_t( 1, 0, 0), vec3_t(0,-1, 0) }, { vec3_t(-1, 0, 0), vec3_t(0,-1, 0) },
        { vec3_t( 0, 1, 0), vec3_t(0, 0, 1) }, { vec3_t( 0,-1, 0), vec3_t(0, 0,-1) },
        { vec3_t( 0, 0, 1), vec3_t(0,-1, 0) }, { vec3_t( 0, 0,-1), vec3_t(0,-1, 0) } };

    render_pass_t pass;
    pass.shader = &m_shaderdepth;
    pass.stats = &m_stats.shadows;

    matrix_t projection;
    projection.Perspective(90.0f, 1.0f, DYNLIGHT_NEAR, light.radius);
    m_shaderdepth.Bind();
    m_shaderdepth.SetProjection(projection);

    for(int i=0;i<6;i++)
    {
        const vec3_t& d = faces[i].dir;
        const vec3_t& u = faces[i].up;
        const vec3_t s = d ^ u;
        const matrix_t view( s.x,  s.y,  s.z, -(s*light.pos),
                             u.x,  u.y,  u.z, -(u*light.pos),
                            -d.x, -d.y, -d.z,   d*light.pos,
                             0.0f, 0.0f, 0.0f,  1.0f);

        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                               GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, cubemap, 0);
        glClear(GL_DEPTH_BUFFER_BIT);

        m_shaderdepth.Bind();
        CFrustum frustum;
        frustum.Setup(light.pos, d, u, s, 90.0f, 1.0f, DYNLIGHT_NEAR, light.radius);
        world->GetBSP()->RenderDepth(pass, view, &frustum);

        for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
        {
            CObj* obj = (*iter).second;
            const vec3_t diff = obj->GetOrigin() - light.pos;
            if((obj->GetFlags() & OBJ_FLAGS_GHOST) || !obj->GetMesh() ||
               obj->GetID() == localctrlid ||
               obj->GetParticleSystem() || // the rocket is the light source
               diff.Abs() > light.radius + obj->GetRadius() ||
               d*diff < -obj->GetRadius()) // behind this face
                continue;

            DrawObj(obj, pass, view);
        }
    }
}

// The weapon moves with the steps, and goes down for a moment after a jump. This
// is only for the eye, the bullets are flying to the crosshair.
void CRenderer::UpdateBob(const float dt)
{
    const CObj* player = m_world->GetLocalController();
    vec3_t vel = player->GetVel();
    const float fall = -vel.y;
    vel.y = 0.0f;
    const bool ground = player->locGetIsOnGround() && m_world->m_hud.health > 0;
    const float speed = ground ? std::min(vel.Abs()/PLAYER_SPEED, 1.2f) : 0.0f;
    m_bobstrength += (speed - m_bobstrength)*std::min(9.0f*dt, 1.0f);
    m_bobphase = fmodf(m_bobphase + speed*PLAYER_SPEED*dt*lynxmath::PI/STEP_LENGTH, 2.0f*lynxmath::PI);

    if(ground && m_bobfall > 10.0f)
        m_bobdipspeed -= 0.06f*std::min(m_bobfall, 45.0f);
    m_bobfall = ground ? 0.0f : fall;
    float left = std::min(dt, 0.1f);
    while(left > 0.0f) // a damped spring
    {
        const float step = std::min(left, 0.01f);
        m_bobdipspeed += (-180.0f*m_bobdip - 24.0f*m_bobdipspeed)*step;
        m_bobdip += m_bobdipspeed*step;
        left -= step;
    }
}

// Only around the own axis: the crosshair stays where the bullets are flying
void CRenderer::UpdateKick(const float dt)
{
    CClientHUD& hud = m_world->m_hud;
    if(hud.hurtkick > 0.0f && m_bobactive)
    {
        vec3_t side;
        m_world->GetLocalController()->GetDir(NULL, NULL, &side);
        const float angle = 2.0f*lynxmath::PI*hud.hurtdir/256.0f;
        const float left = vec3_t(sinf(angle), 0.0f, cosf(angle))*side < 0.0f ? 1.0f : -1.0f;
        const float calm = hud.zoom > 0 ? 0.3f : 1.0f - 0.5f*hud.aimzoom;
        m_kickspeed = std::max(-1.2f, std::min(m_kickspeed + left*calm*hud.hurtkick, 1.2f));
    }
    hud.hurtkick = 0.0f;
    float rest = std::min(dt, 0.1f);
    while(rest > 0.0f) // a spring like in UpdateBob, but it swings a bit
    {
        const float step = std::min(rest, 0.01f);
        m_kickspeed += (-180.0f*m_kick - 13.0f*m_kickspeed)*step;
        m_kick += m_kickspeed*step;
        rest -= step;
    }
}

matrix_t CRenderer::GetViewModelMatrix() const
{
    vec3_t pos = WEAPON_OFFSET - vec3_t(0.0f, 1.5f*m_weaponlower, 0.0f);
    matrix_t translation, roll;
    const CClientHUD& hud = m_world->m_hud;
    if(m_bobactive)
    {
        // Left and right with every step, and down when a foot touches the floor
        const float side = sinf(m_bobphase);
        const sight_t* aimed = sight_t::Get(hud.weapon);
        const float strength = m_bobstrength*(1.0f - 0.8f*hud.aim)*(1.0f - (aimed ? aimed->calm : 0.0f)*hud.aim)*
                               (hud.weapon == WEAPON_PISTOL ? PISTOL_BOB : 1.0f);
        pos += strength*vec3_t(0.045f*side, -0.035f*side*side, 0.02f*side*side);
        pos.y += m_bobdip*(1.0f - 0.6f*hud.aim);
        roll.SetRotationZ(-0.9f*strength*side);
    }
    translation.SetTranslation(pos.x, pos.y, pos.z);
    const matrix_t hip = translation * roll;
    CModelMD5* model;
    md5_state_t* state;
    m_world->m_hud.GetModel(&model, &state);
    const sight_t* sight = sight_t::Get(hud.weapon);
    if(hud.aim <= 0.0f || !model || !sight)
        return hip;
    // The movement of the hip stays, but it is smaller
    matrix_t calm;
    calm.SetTranslation(pos.x - WEAPON_OFFSET.x, pos.y - WEAPON_OFFSET.y, pos.z - WEAPON_OFFSET.z);
    matrix_t offset;
    offset.SetTranslation(WEAPON_OFFSET.x, WEAPON_OFFSET.y, WEAPON_OFFSET.z);
    const matrix_t aimed = calm * GetAimMatrix(model, *sight, offset * roll, hud.aim*hud.aim*(3.0f - 2.0f*hud.aim));
    matrix_t now, idle;
    if(sight->calm <= 0.0f || !model->GetIdleMatrix("body", &now, state) || !model->GetIdleMatrix("body", &idle))
        return aimed;
    // Take away a part of the breathing and of the recoil: now -> between now and idle
    quaternion_t nowrot, idlerot;
    nowrot.FromMatrix(now);
    idlerot.FromMatrix(idle);
    const vec3_t center(0.0f, 0.0f, 0.0f);
    vec3_t nowpos, idlepos;
    now.MultiplyVec3Fast(&nowpos, &center);
    idle.MultiplyVec3Fast(&idlepos, &center);
    const vec3_t between = vec3_t::Lerp(nowpos, idlepos, sight->calm*hud.aim);
    matrix_t to, rotation, from;
    to.SetTranslation(between.x, between.y, between.z);
    (quaternion_t(nowrot, idlerot, sight->calm*hud.aim)*nowrot.Inverse()).ToMatrix(rotation);
    from.SetTranslation(-nowpos.x, -nowpos.y, -nowpos.z);
    return aimed * to * rotation * from;
}

matrix_t CRenderer::GetAimMatrix(const CModelMD5* model, const sight_t& sight, const matrix_t& hip, const float aim)
{
    matrix_t body;
    if(!model->GetIdleMatrix("body", &body))
        return hip;
    const auto place = [&](const float x, const float z)
    {
        const vec3_t local(x*WEAPON_UNITS, 0.0f, z*WEAPON_UNITS);
        vec3_t pos;
        body.MultiplyVec3Fast(&pos, &local);
        return pos;
    };
    const vec3_t rear = place(sight.rearx, sight.rearz), front = place(sight.frontx, sight.frontz);
    const vec3_t up = (place(sight.rearx, sight.rearz + 0.1f) - rear);
    const vec3_t dir = (front - rear).Normalized();
    const vec3_t side = (dir ^ up).Normalized();
    const vec3_t top = side ^ dir;
    const vec3_t eye = rear - dir*(sight.eye*(rear - front).Abs()/(sight.frontx - sight.rearx));

    // The sights are straight ahead: side is x, top is y and dir is -z
    const matrix_t turn(side.x, side.y, side.z, 0.0f,
                        top.x,  top.y,  top.z,  0.0f,
                        -dir.x, -dir.y, -dir.z, 0.0f,
                        0.0f,   0.0f,   0.0f,   1.0f);
    // Halfway, the weapon turns around its trigger and moves on a straight line
    const vec3_t center = place(0.0f, -0.05f);
    vec3_t start, end = center - eye;
    hip.MultiplyVec3Fast(&start, &center);
    turn.MultiplyVec3Fast(&end, &end);
    quaternion_t hiprot, aimrot;
    hiprot.FromMatrix(hip);
    aimrot.FromMatrix(turn);
    const vec3_t pos = vec3_t::Lerp(start, end, aim);
    matrix_t translation, rotation, tocenter;
    translation.SetTranslation(pos.x, pos.y, pos.z);
    quaternion_t(hiprot, aimrot, aim).ToMatrix(rotation);
    tocenter.SetTranslation(-center.x, -center.y, -center.z);
    return translation * rotation * tocenter;
}

// gets called every frame to draw the scene
void CRenderer::Update(const float dt, const uint32_t ticks)
{
    const uint64_t starttime = SDL_GetTicksNS();
    m_stats = render_stats_t();
    CObj* obj, *localctrl;
    int localctrlid;
    OBJITER iter;
    matrix_t m;
    vec3_t dir, up, side;
    CFrustum frustum;
    CWorld* world;

    localctrl = m_world->GetLocalController();
    localctrlid = m_world->GetLocalObj()->GetID();
    world = m_world->GetInterpWorld();

    m_down = m_world->m_hud.downtime > 0 ? std::min(1.0f, m_down + 2.2f*dt) : std::max(0.0f, m_down - 3.0f*dt);
    UpdateKick(dt);
    const vec3_t campos = localctrl->GetEyePos() - vec3_t(0.0f, 2.9f*m_down*m_down*(3.0f - 2.0f*m_down) + 60.0f*m_kick*m_kick, 0.0f);
    const quaternion_t camrot = localctrl->GetRot()*quaternion_t(vec3_t::zAxis, m_kick);
    m_world->m_hud.UpdateAim(dt);
    const float fov = m_world->m_hud.GetFOV(); // smaller with a scope

    m.SetCamTransform(campos, camrot);
    m.GetVec3Cam(&dir, &up, &side);
    dir = -dir;
    frustum.Setup(campos, dir, up, side,
                  fov, (float)m_width/(float)m_height,
                  PLANE_NEAR,
                  PLANE_FAR);

    HideBodies(world, campos, dt);
    UpdateGhosts(world, dt);

    // light floating above the players head
    const vec3_t lightpos0(campos + vec3_t(0,25.0f,0));
    const quaternion_t lightrot0(quaternion_t(vec3_t::xAxis, -90.0f*lynxmath::DEGTORAD));
    const level_lights_t& levellights = world->GetBSP()->GetLights();
    const vec3_t spoteye(0.35f, -0.45f, 0.0f); // the flashlight is at the weapon, so we can see its shadows
    const matrix_t shadowmatrix = levellights.active ?
        PrepareSpotShadowMap(campos + side*spoteye.x + up*spoteye.y, camrot, world, localctrlid) :
        PrepareShadowMap(lightpos0, lightrot0, world, localctrlid); // the player is the light

    // Muzzle flash
    const CClientHUD& playerhud = m_world->m_hud;
    m_hotbarrel.Cool(dt*(1.0f + 0.7f*m_rainhere));
    if(playerhud.health <= 0)
        m_hotbarrel.Reset();
    if(playerhud.shots != m_lastshots)
    {
        g_helpread = true;
        m_hotbarrel.Shoot(playerhud.weapon);
        if(playerhud.weapon == WEAPON_DOUBLE_SHOTGUN)
        {
            m_hotair = 0.0f;
            m_litter.AddBlast(world->GetBSP(), campos, dir, m_rain.GetWet());
        }
        m_muzzleflash = 1.0f;
        const port_t* port = port_t::Get(playerhud.weapon);
        m_ejecttime = port ? port->delay : 0.0f;
        m_ejectweapon = playerhud.weapon;
        if(port && port->delay <= 0.0f)
            EjectCasing(campos, dir, up, side, fov);
        PROPERTYMAP properties;
        CParticleSystem::SetPropertyMap(CParticleSystemMuzzle::GetConfigString(dir, 0), properties);
        m_flash.reset(CParticleSystem::CreateSystem("muzz", properties, m_world->GetResourceManager(), campos));

        const weapon_t* weapon = playerhud.GetWeapon();
        const ownshot_t& shot = playerhud.ownshot;
        if(weapon->trail > 0.0f && !shot.bullets.empty())
        {
            const vec3_t end = shot.bullets[0].end;
            PROPERTYMAP trail;
            CParticleSystem::SetPropertyMap(CParticleSystemTrail::GetConfigString(end - campos, weapon->trail, 0, true), trail);
            m_trail.reset(CParticleSystem::CreateSystem("trail", trail, m_world->GetResourceManager(), end));
        }
        int count = 0;
        for(const ownshot_t::bullet_t& bullet : shot.bullets)
            for(const auto& wall : bullet.walls)
                if(count++ < MAX_DUST_PER_SHOT)
                {
                    PROPERTYMAP dust;
                    CParticleSystem::SetPropertyMap(CParticleSystemDust::GetConfigString(wall.second), dust);
                    m_impacts.push_back({ std::unique_ptr<CParticleSystem>(CParticleSystem::CreateSystem("dust", dust, m_world->GetResourceManager(), wall.first)), wall.first, IMPACT_TIME, 0, 0.0f });
                }
        // Only the splatter. Wounds and stains come from the server, if it was really a hit
        for(const ownshot_t::victim_t& victim : shot.victims)
        {
            const float size = BLOOD_HIT*weapon->splatter;
            PROPERTYMAP blood;
            CParticleSystem::SetPropertyMap(CParticleSystemBlood::GetConfigString(victim.dir, size), blood);
            m_impacts.push_back({ std::unique_ptr<CParticleSystem>(CParticleSystem::CreateSystem("blood", blood, m_world->GetResourceManager(), victim.pos)), victim.pos, IMPACT_TIME, victim.objid, size });
            decal_t stain;
            m_impacts.back().system->TakeDecal(victim.pos, &stain);
        }
    }
    else if(m_ejecttime > 0.0f)
    {
        m_ejecttime -= dt;
        if(m_ejectweapon != playerhud.weapon || playerhud.health <= 0)
            m_ejecttime = 0.0f;
        else if(m_ejecttime <= 0.0f)
            EjectCasing(campos, dir, up, side, fov);
    }
    m_lastshots = playerhud.shots;
    m_time += dt;
    UpdateBob(dt);

    m_rain.Update(world->GetBSP(), m_shaderdepth, campos, m_time, dt);
    const float rainhere = m_rain.GetRain() > 0.0f && CRain::IsOpenSky(world->GetBSP(), campos) ? m_rain.GetRain() : 0.0f;
    m_rainhere += (rainhere - m_rainhere)*std::min(1.0f, 3.0f*dt);

    // Dynamic lights
    dynlight_t dynlights[MAX_DYNLIGHTS];
    const int dynlightcount = world->GetBSP()->IsLoaded() ?
                              FindDynLights(frustum, campos, world, dynlights) : 0;
    m_stats.lights = dynlightcount;
    if(dynlightcount > 0)
    {
        glViewport(0, 0, DYNSHADOW_SIZE, DYNSHADOW_SIZE);
        glBindFramebuffer(GL_FRAMEBUFFER, m_dynfboId);
        for(int i=0;i<dynlightcount;i++)
        {
            bool objects = false;
            for(iter=world->ObjBegin();iter!=world->ObjEnd() && !objects;++iter)
            {
                obj = (*iter).second;
                objects = obj->GetMesh() && !(obj->GetFlags() & OBJ_FLAGS_GHOST) && obj->GetID() != localctrlid &&
                          (obj->GetOrigin() - dynlights[i].pos).Abs() <= dynlights[i].radius + obj->GetRadius();
            }
            dynshadow_t& state = m_dynshadowstate[i];
            if(objects || state.objects || !state.valid || state.world != world->GetBSP()->GetTriangleData() ||
               !(state.light.pos == dynlights[i].pos) || state.light.radius != dynlights[i].radius)
            {
                DrawDynShadowMap(dynlights[i], m_dynshadow[i], world, localctrlid);
                m_stats.shadowmaps++;
            }
            state.light = dynlights[i];
            state.objects = objects;
            state.valid = true;
            state.world = world->GetBSP()->GetTriangleData();
            m.MultiplyVec3Fast(&dynlights[i].pos, &dynlights[i].pos); // the shaders expect eye space
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, m_width, m_height);
    }

    m_muzzleflash = std::max(0.0f, m_muzzleflash - dt*16.0f);

    // Setup the shaders for this frame
    const matrix_t projection = GetProjection(fov);
    vec3_t lighteye; // light position in eye space
    m.MultiplyVec3Fast(&lighteye, &lightpos0);

    // The shaders are working in eye space, the shadow matrix expects world space
    matrix_t viewinverse;
    m.Inverse(&viewinverse);

    m_shader.Bind();
    m_shader.SetProjection(projection);
    m_shader.SetShadowMatrix(shadowmatrix * viewinverse);
    m_shader.SetLightPos(lighteye);
    m_shader.SetSpecular(m_specular);
    m_shader.SetDynLights(dynlights, dynlightcount, viewinverse);
    float dimlamps[4*MAX_DIMLAMPS];
    int dimlampcount = 0;
    for(const dynlight_t& lamp : levellights.lights)
    {
        const float brightness = m_lampflicker && m_dynlightsactive ? GetLampBrightness(lamp, m_time) : 1.0f;
        if(brightness >= 1.0f || dimlampcount >= MAX_DIMLAMPS)
            continue;
        vec3_t eye;
        m.MultiplyVec3Fast(&eye, &lamp.pos);
        const float values[4] = { eye.x, eye.y, eye.z, brightness };
        std::copy(values, values + 4, dimlamps + 4*dimlampcount++);
    }
    m_shader.SetDimLamps(dimlamps, dimlampcount);
    m_rain.SetLightning(m_shader);
    const bool flashlight = playerhud.flashlight && playerhud.health > 0;
    const vec3_t spotcolor = flashlight ? vec3_t(1.8f, 1.7f, 1.5f) : vec3_t(0.0f, 0.0f, 0.0f);
    const auto setspot = [&](const CShader& shader) {
        shader.SetSpotLight(levellights.active, spoteye, spotcolor, SPOT_RADIUS, levellights.ambient);
    };
    setspot(m_shader);

    render_pass_t pass;
    pass.shader = &m_shader;
    pass.shadersky = &m_shadersky;
    pass.stats = &m_stats.level;

    const int fogsteps = m_post.IsActive() && levellights.active && levellights.fogdensity > 0.0f ? m_fogsteps : 0;
    m_shadersky.Bind();
    m_shadersky.SetProjection(projection);
    m_shadersky.SetDynLights(dynlights, 0, viewinverse);
    m_shadersky.SetFog(vec3_t::origin, 0.0f, 0, m_movingsky ? m_time : 0.0f, m_post.IsActive() ? 1.0f : 0.0f); // mark the sky
    m_rain.SetLightning(m_shadersky);

    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_SHADOW);
    glBindTexture(GL_TEXTURE_2D, m_depthTextureId);
    for(int i=0;i<MAX_DYNLIGHTS;i++)
    {
        glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DYNSHADOW + i);
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_dynshadow[i]);
    }
    glActiveTexture(GL_TEXTURE0);

    if(m_post.IsActive())
        m_post.Begin();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f); // seen while the level is loading. alpha: not the sky
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);

    // Main drawing
    DrawScene(frustum, world, localctrlid, pass, m, false);
    m_gibs.RenderModels(pass, m, frustum);
    m_casings.Render(pass, m, frustum);
    if(m_litteractive && world->GetBSP()->IsLoaded())
    {
        MoveLitter(world, frustum, campos, dt);
        m_litter.Render(m_shader, m, frustum, campos, m_world->GetResourceManager());
        m_shader.SetSpecular(m_specular);
    }

    // Particle Draw
    CDraw::SetMatrix(projection * m);
    if(m_grimeactive && world->GetBSP()->IsLoaded())
        m_grime.Render(world->GetBSP(), frustum, campos, m_world->GetResourceManager());
    m_decals.Render(dt, world->GetBSP(), m_world->GetResourceManager());
    if(m_embers)
        m_coals.RenderGlow(world->GetBSP(), m_world->GetResourceManager());
    unsigned int depth = 0;
    if(m_post.IsActive())
    {
        depth = m_post.CopyDepth();
        std::vector<fuel_t> fuels;
        for(iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
        {
            fuel_t fuel;
            CObj* burning = (*iter).second;
            if(!burning->GetParticleSystem() || !burning->GetParticleSystem()->GetFuel(burning->GetOrigin(), &fuel))
                continue;
            fuel.objid = burning->GetID();
            fuels.push_back(fuel);
        }
        m_puddles.Render(world->GetBSP(), m_post, depth, projection, m, viewinverse, PLANE_NEAR, PLANE_FAR, m_time,
                         levellights.active ? levellights.fogcolor : vec3_t(0.1f, 0.12f, 0.16f), fuels, m_movingsky != 0, m_rain);
        if(fogsteps > 0 || m_occlusion > 0.0f)
        {
            if(fogsteps > 0 && levellights.groundfogdensity > 0.0f)
                UpdateFogFlow(world, levellights.groundfogheight, campos, dt);
            const CShader& fog = m_post.BeginFog(PLANE_NEAR, PLANE_FAR);
            m_rain.Bind(fog, m_rain.GetWet());
            m_rain.SetLightning(fog);
            if(m_fogflow.IsActive())
                m_fogflow.Bind(fog);
            fog.SetViewScale(1.0f/projection.pm[0], 1.0f/projection.pm[5]);
            // The eye looks into the distance while aiming
            const float clear = 1.0f - AIM_CLEAR*(m_world->m_hud.zoom > 0 ? 1.0f : m_world->m_hud.aimzoom);
            fog.SetFog(levellights.fogcolor, clear*levellights.fogdensity*(1.0f + 0.25f*m_rain.GetRain()), fogsteps, m_time, m_occlusion);
            fog.SetGroundFog(levellights.groundfogheight, m_groundfog ? clear*levellights.groundfogdensity : 0.0f);
            fog.SetDynLights(dynlights, dynlightcount, viewinverse);
            fog.SetShadowMatrix(shadowmatrix * viewinverse);
            setspot(fog);
            m_post.EndFog(PLANE_NEAR, PLANE_FAR);
        }
        if(m_dust.IsActive() && levellights.active)
        {
            const CShader& dust = m_dust.Begin(projection, m, m_width, m_height);
            dust.SetFog(levellights.fogcolor, 0.0f, 0, m_time, 0.0f);
            dust.SetDynLights(dynlights, dynlightcount, viewinverse);
            dust.SetShadowMatrix(shadowmatrix * viewinverse);
            setspot(dust);
            m_dust.End();
        }
        if(m_rain.IsActive() && m_rain.GetRain() > 0.0f)
        {
            const CShader& rain = m_rain.Begin(projection, m, m_width, m_height);
            rain.SetFog(levellights.fogcolor, 0.0f, 0, m_time, 0.0f);
            rain.SetDynLights(dynlights, dynlightcount, viewinverse);
            rain.SetShadowMatrix(shadowmatrix * viewinverse);
            setspot(rain);
            m_rain.End();
        }
        CDraw::SetSoftDepth(depth, PLANE_NEAR, PLANE_FAR);
    }
    glDepthMask(false);
    // End of our own barrel. With zoom, the weapon is not visible
    vec3_t barrel = campos + dir*2.0f - up*0.5f;
    {
        CModelMD5* model;
        md5_state_t* state;
        vec3_t muzzle;
        m_world->m_hud.GetModel(&model, &state);
        if(playerhud.zoom == 0 && model && model->GetMuzzle(state, &muzzle))
        {
            // The same place on the screen, but with the field of view of the world
            GetViewModelMatrix().MultiplyVec3Fast(&muzzle, &muzzle);
            const float f = tanf(0.5f*fov*lynxmath::DEGTORAD)/tanf(0.5f*WEAPON_FOV*lynxmath::DEGTORAD);
            barrel = campos + side*(muzzle.x*f) + up*(muzzle.y*f) - dir*muzzle.z;
        }
    }
    std::vector<std::pair<float, CParticleSystem*> > systems; // distance to the camera
    std::vector<haze_t> hazes;
    for(iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
    {
        obj = (*iter).second;

        if(obj->GetMesh())
        {
            // Animate mesh is done in the particle loop
            // and not in DrawScene, because DrawScene
            // can be called multiple times per frame
            obj->Animate(dt);
            if(IsMonster(obj)) // a dead body can also burn
            {
                md5_state_t* state = (md5_state_t*)obj->GetMeshState();
                state->Burn(obj->GetParticleSystemName().compare(0, 5, "fire|") == 0, dt);
                if(!m_embers)
                    state->heat = 0.0f;
            }
        }

        if(obj->GetID() == localctrlid || !obj->GetParticleSystem())
            continue;

        const int shooterid = obj->GetParticleSystem()->GetShooter();
        if(shooterid == localctrlid)
        {
            if(obj->GetParticleSystem()->IsHiddenForShooter())
                continue; // we have our own flash without the delay of the network
            obj->GetParticleSystem()->MoveTo(barrel);
        }
        CObj* shooter = shooterid && shooterid != localctrlid ? world->GetObj(shooterid) : NULL;
        CModelMD5* weaponmodel;
        matrix_t weaponmatrix;
        vec3_t muzzle;
        if(shooter && GetWeaponMatrix(shooter, &weaponmodel, &weaponmatrix) && weaponmodel->GetMuzzle(NULL, &muzzle))
        {
            vec3_t pos;
            weaponmatrix.MultiplyVec3Fast(&pos, &muzzle);
            obj->GetParticleSystem()->MoveTo(pos);
        }
        vec3_t shotdir;
        if(shooter && shooter->GetWeaponType() == WEAPON_DOUBLE_SHOTGUN && obj->GetParticleSystem()->TakeShot(&shotdir))
            m_litter.AddBlast(world->GetBSP(), obj->GetOrigin(), shotdir, m_rain.GetWet());

        TakeDecal(obj->GetParticleSystem(), obj->GetOrigin());
        wounds_t wounds;
        if(obj->GetParticleSystem()->TakeWounds(&wounds))
        {
            AddWounds(world, obj->GetOrigin(), wounds);
            // We have already shown this splatter. A bigger one is a kill
            const auto own = std::find_if(m_impacts.begin(), m_impacts.end(), [&](const impact_t& impact) {
                return impact.victim == wounds.objid && wounds.blood < 1.5f*impact.blood; });
            if(own != m_impacts.end())
            {
                (*own).victim = 0;
                obj->GetParticleSystem()->Clear();
            }
        }
        gibs_t gibs;
        if(obj->GetParticleSystem()->TakeGibs(&gibs))
        {
            if(gibs.bits)
                m_gibs.AddBits(obj->GetOrigin(), gibs);
            else
            {
                m_gibs.Add(obj->GetOrigin(), gibs);
                m_decals.AddSplatter(world->GetBSP(), obj->GetOrigin(), gibs.dir, 5 + gibs.count);
            }
        }

        // Update/animate the particles, depending on dt and the current position.
        // Ghosts (e.g. a rocket after the impact) don't create new particles.
        obj->GetParticleSystem()->Update(dt, ticks, obj->GetOrigin(),
                                         !(obj->GetFlags() & OBJ_FLAGS_GHOST));
        systems.push_back(std::make_pair((obj->GetOrigin()-campos).Abs(), obj->GetParticleSystem()));
        obj->GetParticleSystem()->GetHaze(obj->GetOrigin(), hazes);
    }
    m_gibs.Move(dt, world->GetBSP(), &m_decals);
    m_casings.Move(dt, world->GetBSP());
    m_gibs.Update(dt, ticks, vec3_t::origin, false);
    systems.push_back(std::make_pair(0.0f, &m_gibs)); // blood trails
    m_coals.SetRain(m_rain.GetRain());
    m_coals.Update(dt, ticks, vec3_t::origin, true);
    systems.push_back(std::make_pair(0.0f, &m_coals)); // smoke
    if(m_flash)
    {
        m_flash->MoveTo(barrel);
        m_flash->Update(dt, ticks, campos, false);
        if(playerhud.zoom == 0 && playerhud.health > 0)
            systems.push_back(std::make_pair(0.1f, m_flash.get()));
    }
    for(auto iter=m_impacts.begin();iter!=m_impacts.end();) // of our own bullets
    {
        impact_t& impact = *iter;
        impact.time -= dt;
        if(impact.time <= 0.0f)
        {
            iter = m_impacts.erase(iter);
            continue;
        }
        TakeDecal(impact.system.get(), impact.pos);
        impact.system->Update(dt, ticks, impact.pos, true);
        systems.push_back(std::make_pair((impact.pos-campos).Abs(), impact.system.get()));
        ++iter;
    }
    if(m_trail)
    {
        m_trail->MoveTo(barrel);
        m_trail->Update(dt, ticks, campos, false);
        systems.push_back(std::make_pair(0.2f, m_trail.get()));
    }
    if(m_hotbarrelactive)
    {
        const bool visible = playerhud.zoom == 0 && playerhud.health > 0 && m_weaponlower <= 0.0f;
        m_hotbarrel.Update(dt, ticks, campos, false);
        m_hotbarrel.Smoke(dt, playerhud.weapon, barrel, m_world->GetLocalController()->GetVel(),
                          visible ? 1.0f - 0.8f*playerhud.aim : 0.0f, m_rainhere);
        systems.push_back(std::make_pair(0.05f, &m_hotbarrel));
    }
    // Draw the particles, the most distant ones first.
    std::sort(systems.rbegin(), systems.rend());
    if(m_zombieeyes)
        DrawEyes(world, campos, side, up, 2.0f/(projection.pm[5]*m_height)); // behind the smoke
    for(size_t i=0;i<systems.size();i++)
        systems[i].second->Render(side, up, campos);
    CDraw::SetAdditive(false);
    CDraw::SetSoftDepth(0);
    if(m_hotair < HOTAIR_TIME) // in front of the double-barreled shotgun after a shot
    {
        const float age = m_hotair/HOTAIR_TIME;
        if(m_hotair <= 0.0f)
            m_hotairpos = barrel + dir*1.6f;
        haze_t haze;
        haze.pos = m_hotairpos + vec3_t(0.0f, 1.0f*age, 0.0f);
        haze.radius = haze.height = 0.9f + 0.9f*age;
        haze.strength = HOTAIR_STRENGTH*(1.0f - age)*(1.0f - age);
        if(playerhud.health > 0)
            hazes.push_back(haze);
        m_hotair += dt;
    }
    m_haze.Render(hazes, m_post, depth, projection, m, side, up, PLANE_NEAR, PLANE_FAR, m_time);
    glDepthMask(true);

#ifdef DRAW_NORMALS
    // Draw vertex normals of level geometry (not face normals)
    glDisable(GL_DEPTH_TEST);
    CDraw::SetMatrix(projection * m);
    world->GetBSP()->RenderNormals();
    CDraw::FlushLines();
    glEnable(GL_DEPTH_TEST);
#endif

    // Draw weapon
    CModelMD5* viewmodel;
    md5_state_t* viewmodelstate;
    m_world->m_hud.GetModel(&viewmodel, &viewmodelstate);
    const CClientHUD& hud = m_world->m_hud;
    CModelMD5* defibmodel;
    md5_state_t* defibstate;
    // The lamps nearby and the flashlight are reflected by the steel. Smooth, because the lamps change suddenly
    vec3_t studio = vec3_t(1.0f, 1.0f, 1.0f)*(levellights.active ? 0.25f + 0.5f*levellights.ambient : 0.7f);
    for(int i=0;i<dynlightcount;i++)
    {
        const float dist = dynlights[i].pos.Abs()/dynlights[i].radius; // in eye space
        if(dist < 1.0f)
            studio += dynlights[i].color*(0.45f*(1.0f - dist*dist)*(1.0f - dist*dist));
    }
    if(flashlight)
        studio += spotcolor*0.10f;
    const float studiomax = std::max(studio.x, std::max(studio.y, studio.z));
    if(studiomax > 1.4f)
        studio = studio*(1.4f/studiomax);
    m_studio += (studio - m_studio)*std::min(1.0f, 6.0f*dt);
    m_shader.Bind();
    m_shader.SetStudio(m_studio);
    const bool defib = m_world->m_hud.GetDefib(&defibmodel, &defibstate); // the weapon has to be away first
    const float lower = defib ? 1.0f : (hud.reloading && !hud.HasReloadAnimation()) || hud.health <= 0 ? 1.0f : hud.throwing > 0.0f ? 0.7f : 0.0f; // the animations go on
    const float lowerstep = (hud.throwing > 0.0f || defib ? 7.0f : 4.0f)*dt;
    m_weaponlower += std::max(-lowerstep, std::min(lowerstep, lower - m_weaponlower));
    if(defib && m_weaponlower >= 1.0f)
    {
        glClear(GL_DEPTH_BUFFER_BIT);
        matrix_t weaponprojection, place;
        weaponprojection.Perspective(WEAPON_FOV, (float)m_width/(float)m_height, PLANE_NEAR_WEAPON, 50.0f);
        place.SetTranslation(WEAPON_OFFSET.x, WEAPON_OFFSET.y + m_bobdip, WEAPON_OFFSET.z);
        m_shader.Bind();
        m_shader.SetProjection(weaponprojection);
        defibmodel->Render(defibstate, pass, place);
        m_world->m_hud.AnimateDefib(dt);
    }
    else if(viewmodel && hud.zoom == 0 && m_weaponlower < 1.0f)
    {
        glClear(GL_DEPTH_BUFFER_BIT);
        matrix_t weaponprojection;
        weaponprojection.Perspective(WEAPON_FOV, (float)m_width/(float)m_height, PLANE_NEAR_WEAPON, 50.0f);
        m_shader.Bind();
        m_shader.SetProjection(weaponprojection);
        viewmodelstate->barrelglow = m_hotbarrelactive ? m_hotbarrel.GetGlow(hud.weapon) : 0.0f;
        CHotBarrel::GetSize(hud.weapon, &viewmodelstate->barrellength, &viewmodelstate->barrelradius);
        viewmodel->Render(viewmodelstate, pass, GetViewModelMatrix());
        m_world->m_hud.Animate(dt);
    }
    m_shader.Bind();
    m_shader.SetStudio(vec3_t::origin);

    // Don't leave the shadow map bound, we are going to render to it in the next frame
    glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_SHADOW);
    glBindTexture(GL_TEXTURE_2D, 0);
    for(int i=0;i<MAX_DYNLIGHTS;i++)
    {
        glActiveTexture(GL_TEXTURE0 + SHADER_TEXUNIT_DYNSHADOW + i);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    }
    glActiveTexture(GL_TEXTURE0);

    if(m_post.IsActive())
    {
        const float hurt = std::max(0.0f, std::min(1.0f - (playerhud.health - 10)/30.0f, 1.0f)); // below 40
        m_hurt += (hurt - m_hurt)*std::min(4.0f*dt, 1.0f);
        m_post.End(m_filmlook, m_filmlook > 0.0f ? m_hurt : 0.0f, m_time, m_world->m_hud.aimzoom);
    }

    // Draw HUD
    glDisable(GL_DEPTH_TEST);
    matrix_t ortho;
    ortho.Ortho(0.0f, (float)m_width, (float)m_height, 0.0f, 0.0f, 1.0f);
    CDraw::SetMatrix(ortho);

    DrawAmmoLabels(world, campos, dir, up, side, fov);
    DrawNames(world, campos, dir, up, side, fov);
    DrawHUD(dt);
    DrawRevive(world, std::max(18.0f, floorf(m_height/22.0f)));
    glEnable(GL_DEPTH_TEST);
    m_stats.time = 1e-6f*(SDL_GetTicksNS() - starttime);
}

// Dark background, otherwise nobody can read the text
static void DrawPanel(const float x, const float y, const float width, const float height,
                      const vec3_t& color, const float alpha)
{
    const draw_vertex_t quad[4] = {
        { vec3_t(x,         y + height, 0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} },
        { vec3_t(x + width, y + height, 0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} },
        { vec3_t(x + width, y,          0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} },
        { vec3_t(x,         y,          0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} } };
    CDraw::AddQuad(quad);
    CDraw::Flush(0);
}

void CRenderer::DrawCentered(const float y, const char* text, const float size, const vec3_t& color)
{
    const float width = m_font.GetWidth(text, size);
    const float x = 0.5f*(m_width - width);
    DrawPanel(x - 0.4f*size, y, width + 0.8f*size, size, vec3_t(0.0f, 0.0f, 0.0f), 0.5f);
    m_font.DrawGL(x, y, size, text, color);
}

// Color and alpha for the four corners of an icon or a panel
static void AddColoredRect(const float x, const float y, const float width, const float height, const vec3_t& color,
                           const float lefttop, const float righttop, const float rightbottom, const float leftbottom)
{
    const draw_vertex_t quad[4] = {
        { vec3_t(x,         y + height, 0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, leftbottom} },
        { vec3_t(x + width, y + height, 0.0f), 1.0f, 0.0f, {color.x, color.y, color.z, rightbottom} },
        { vec3_t(x + width, y,          0.0f), 1.0f, 1.0f, {color.x, color.y, color.z, righttop} },
        { vec3_t(x,         y,          0.0f), 0.0f, 1.0f, {color.x, color.y, color.z, lefttop} } };
    CDraw::AddQuad(quad);
}

float CRenderer::DrawIcon(const icon_t icon, const float x, const float y, const float height, const float pulse) const
{
    const float width = height*m_iconaspect[icon];
    const float more = 0.5f*0.55f*pulse; // on every side
    const float left = x - more*width, top = y - more*height, scale = 1.0f + 2.0f*more;
    const float shadow = std::max(1.0f, 0.04f*height); // like the text
    AddColoredRect(left + shadow, top + shadow, scale*width, scale*height, vec3_t(0.0f, 0.0f, 0.0f), 0.75f, 0.75f, 0.75f, 0.75f);
    CDraw::AddRect(left, top, scale*width, scale*height);
    CDraw::Flush(m_icons[icon]);
    if(pulse > 0.0f)
    {
        CDraw::SetAdditive(true);
        AddColoredRect(left, top, scale*width, scale*height, vec3_t(1.0f, 1.0f, 1.0f), pulse, pulse, pulse, pulse);
        CDraw::Flush(m_icons[icon]);
        CDraw::SetAdditive(false);
    }
    return width;
}

// Large at once, and smaller twice. time: 0..1
static float GetPulse(const float time)
{
    return time <= 0.0f || time >= 1.0f ? 0.0f : (1.0f - time)*fabsf(cosf(2.0f*lynxmath::PI*time));
}

// The border is red, and there is a little bit of it everywhere
void CRenderer::DrawHurt(const float strength) const
{
    const vec3_t red(0.70f, 0.02f, 0.01f);
    const float w = (float)m_width, h = (float)m_height;
    const float a = 0.38f*strength, all = 0.10f*strength;
    const float bx = 0.24f*w, by = 0.30f*h;
    AddColoredRect(0.0f, 0.0f, w, h, red, all, all, all, all);
    AddColoredRect(0.0f, 0.0f, bx, h, red, a, 0.0f, 0.0f, a);
    AddColoredRect(w - bx, 0.0f, bx, h, red, 0.0f, a, a, 0.0f);
    AddColoredRect(0.0f, 0.0f, w, by, red, a, a, 0.0f, 0.0f);
    AddColoredRect(0.0f, h - by, w, by, red, 0.0f, 0.0f, a, a);
    CDraw::Flush(0);
}

// Light at the border of the screen and rising icons. ICON_COUNT = only a bit of light
void CRenderer::DrawPickupLight(const float time, const vec3_t& color, const icon_t icon) const
{
    const float w = (float)m_width, h = (float)m_height;
    const float a = (icon == ICON_COUNT ? 0.22f : 0.42f)*std::min(1.0f, 10.0f*time)*(1.0f - time)*(1.0f - time);
    const float bx = 0.20f*w, by = 0.26f*h;
    AddColoredRect(0.0f, 0.0f, bx, h, color, a, 0.0f, 0.0f, a);
    AddColoredRect(w - bx, 0.0f, bx, h, color, 0.0f, a, a, 0.0f);
    AddColoredRect(0.0f, 0.0f, w, by, color, a, a, 0.0f, 0.0f);
    AddColoredRect(0.0f, h - by, w, by, color, 0.0f, 0.0f, a, a);
    CDraw::Flush(0);
    if(icon == ICON_COUNT)
        return;

    const vec3_t white(1.0f, 1.0f, 1.0f);
    for(int i=0;i<12;i++)
    {
        const auto random = [i](const float k) { const float x = sinf(12.9898f*(i + 1) + 78.233f*k)*43758.5453f; return x - floorf(x); };
        const float t = (time - 0.3f*random(1.0f))/0.7f;
        if(t <= 0.0f || t >= 1.0f)
            continue;
        const float size = h*(0.030f + 0.040f*random(2.0f))*(0.7f + 0.3f*t), width = size*m_iconaspect[icon];
        const float side = 0.03f + 0.23f*random(3.0f); // not in front of the crosshair
        const float x = w*(i & 1 ? 1.0f - side : side) + 0.008f*w*sinf(5.0f*t + i) - 0.5f*width;
        const float y = h*(0.45f + 0.50f*random(4.0f) - 0.22f*t);
        const float alpha = 0.85f*std::min(1.0f, 6.0f*t)*(1.0f - t);
        AddColoredRect(x, y, width, size, white, alpha, alpha, alpha, alpha);
    }
    CDraw::Flush(m_icons[icon]);
}

// What the player has taken, e.g. "+50 health". It is above the health and not in front of the weapon.
// The newest one is at the bottom, it jumps into the picture
void CRenderer::DrawPickups(const float left, const float bottom, const float size)
{
    static const struct { icon_t icon; vec3_t color; } looks[ITEM_COUNT] = {
        { ICON_AMMO, vec3_t(1.0f, 0.82f, 0.35f) }, { ICON_HEALTH, vec3_t(0.35f, 1.0f, 0.45f) }, { ICON_AMMO, vec3_t(1.0f, 0.82f, 0.35f) },
        { ICON_MOLOTOV, vec3_t(1.0f, 0.82f, 0.35f) }, { ICON_FLARE, vec3_t(1.0f, 0.82f, 0.35f) }, { ICON_DEFIB, vec3_t(1.0f, 0.82f, 0.35f) },
        { ICON_COUNT, vec3_t(0.45f, 1.0f, 0.25f) }, { ICON_PAINKILLERS, vec3_t(1.0f, 0.62f, 0.25f) } };
    const CClientHUD& hud = m_world->m_hud;
    const vec3_t gold(1.0f, 0.82f, 0.35f);
    float y = bottom;
    for(const CClientHUD::pickup_t& pickup : hud.lastpickups)
    {
        if(pickup.time <= 0.0f || pickup.type >= ITEM_COUNT)
            continue;
        const icon_t icon = looks[pickup.type].icon;
        vec3_t color = looks[pickup.type].color;
        if(pickup.type == ITEM_SAMPLE && pickup.detail != SAMPLE_GREEN)
            color = pickup.detail == SAMPLE_RED ? vec3_t(1.0f, 0.25f, 0.18f) : vec3_t(1.0f, 0.85f, 0.2f);
        const float age = PICKUP_SHOW - pickup.time;
        if(&pickup == hud.lastpickups && age < PICKUP_TIME)
            DrawPickupLight(age/PICKUP_TIME, pickup.type == ITEM_SAMPLE ? gold : color, icon == ICON_HEALTH || icon == ICON_PAINKILLERS ? icon : ICON_COUNT); // a red light would be a hit
        const float more = std::max(0.0f, 1.0f - age/0.18f), alpha = std::min(1.0f, pickup.time/0.5f);
        const float textsize = size*(1.1f + 0.6f*more*more), shadow = 0.06f*textsize;
        const std::string text = CGameObjItem::GetPickupText(pickup.type, pickup.detail, pickup.count);
        const float iconsize = 1.15f*textsize, iconwidth = icon == ICON_COUNT ? 0.0f : iconsize*m_iconaspect[icon] + 0.35f*textsize;
        const float x = left, top = y - 0.5f*textsize;
        if(icon != ICON_COUNT)
        {
            AddColoredRect(x, y - 0.5f*iconsize, iconsize*m_iconaspect[icon], iconsize, vec3_t(1.0f, 1.0f, 1.0f), alpha, alpha, alpha, alpha);
            CDraw::Flush(m_icons[icon]);
        }
        m_font.DrawGL(x + iconwidth + shadow, top + shadow, textsize, text, vec3_t(0.0f, 0.0f, 0.0f), alpha);
        m_font.DrawGL(x + iconwidth, top, textsize, text, vec3_t::Lerp(color, vec3_t(1.0f, 1.0f, 1.0f), more), alpha);
        y -= 1.5f*size;
    }
}

void CRenderer::DrawScoreboard(const float top, const float textsize)
{
    const float size = std::min(textsize, m_width/34.0f); // everything fits on a narrow screen
    const std::vector<CScoreboard::entry_t>& entries = m_world->m_scoreboard.m_entries;
    const CClientHUD& hud = m_world->m_hud;
    const vec3_t white(1.0f, 1.0f, 1.0f), grey(0.62f, 0.62f, 0.62f), red(1.0f, 0.3f, 0.22f), gold(1.0f, 0.8f, 0.35f);
    const float line = 1.15f*size, border = 0.6f*size;
    const float width = std::min(32.8f*size, m_width - 2.0f*border);
    const float x = 0.5f*(m_width - width), right = x + width - border;
    char text[64];

    // The numbers are aligned to the right, this is the right side of the columns
    static const int COLUMNS = 7;
    static const struct { const char* title; float pos; } columns[COLUMNS] = {
        { "Zombies", 21.4f }, { "Players", 17.8f }, { "Headshots", 13.0f }, { "Multikill", 9.2f }, { "Deaths", 5.9f }, { "Health", 2.6f }, { "Ping", 0.0f } };
    const auto draw = [&](const int column, const float y, const std::string& str, const vec3_t& color)
    {
        m_font.DrawGL(right - columns[column].pos*size - m_font.GetWidth(str, size), y, size, str, color);
    };

    float y = top;
    DrawPanel(x, y, width, line*(entries.size() + 2) + border, vec3_t(0.0f, 0.0f, 0.0f), 0.72f);
    DrawPanel(x, y, width, line, vec3_t(0.35f, 0.02f, 0.02f), 0.8f);
    m_font.DrawGL(x + border, y + 0.07f*size, size, "LYNX", white);
    if(hud.wavestate != WAVE_OFF && hud.wave > 0)
    {
        snprintf(text, sizeof(text), "Wave %i", hud.wave);
        draw(COLUMNS - 1, y + 0.07f*size, text, gold);
    }
    y += line + 0.15f*size;

    m_font.DrawGL(x + border, y, size, "Player", grey);
    for(int i=0;i<COLUMNS;i++)
        draw(i, y, columns[i].title, grey);
    y += line;

    uint16_t record = 0; // the best multikill of all players is golden
    for(const CScoreboard::entry_t& entry : entries)
        record = std::max(record, entry.multikill);

    const CObj* localobj = m_world->GetLocalObj();
    for(const CScoreboard::entry_t& entry : entries)
    {
        const bool dead = entry.health <= 0;
        const vec3_t color = dead ? grey : white;
        if(localobj && (uint32_t)localobj->GetID() == entry.objid) // this is us
            DrawPanel(x, y, width, line, white, 0.13f);
        std::string name = entry.name;
        while(!name.empty() && x + border + m_font.GetWidth(name, size) > right - (columns[0].pos + 3.6f)*size)
            name.pop_back();
        m_font.DrawGL(x + border, y, size, name, color);
        draw(0, y, std::to_string(entry.zombies), color);
        draw(1, y, std::to_string(entry.players), color);
        draw(2, y, std::to_string(entry.headshots), color);
        draw(3, y, entry.multikill >= 2 ? "x" + std::to_string(entry.multikill) : std::string("-"),
             entry.multikill >= 2 && entry.multikill == record ? gold : color);
        draw(4, y, std::to_string(entry.deaths), color);
        draw(5, y, dead ? std::string("dead") : std::to_string((int)entry.health), dead ? red : color);
        draw(6, y, std::to_string(entry.ping), color);
        y += line;
    }
}

void CRenderer::DrawAmmoLabels(CWorld* world, const vec3_t& campos, const vec3_t& dir, const vec3_t& up, const vec3_t& side, const float fov)
{
    static const float FADE_START = 9.0f, FADE_END = 12.0f; // distance, about 5 m
    if(m_world->m_hud.health <= 0 || m_world->m_hud.showscores)
        return;
    const float scale = 0.5f*m_height/tanf(0.5f*fov*lynxmath::DEGTORAD);
    const float size = floorf(0.8f*std::max(18.0f, floorf(m_height/22.0f)));
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
    {
        const CObj* obj = (*iter).second;
        if(!(obj->GetFlags() & OBJ_FLAGS_ITEM) || obj->GetResource().find("ammo_") == std::string::npos)
            continue;
        const vec3_t diff = obj->GetOrigin() + vec3_t(0.0f, 1.0f, 0.0f) - campos;
        const float depth = diff*dir;
        if(depth < 0.5f || depth > FADE_END || !world->IsVisible(campos, obj->GetOrigin()))
            continue;
        for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
        {
            if(weapon_t::GetAmmoType(i) != i)
                continue;
            const std::string resource = CGameObjItem::GetAmmoResource(i);
            const std::string& name = obj->GetResource();
            if(name.size() < resource.size() || name.compare(name.size() - resource.size(), resource.size(), resource) != 0)
                continue;
            const std::string text = std::string(weapon_t::Get(i)->name) + (i == WEAPON_SHOTGUN ? " shells" : " ammo");
            const float alpha = 0.9f*std::min(1.0f, (FADE_END - depth)/(FADE_END - FADE_START));
            m_font.DrawGL(0.5f*m_width + scale*(diff*side)/depth - 0.5f*m_font.GetWidth(text, size),
                          0.5f*m_height - scale*(diff*up)/depth - size, size, text, vec3_t(1.0f, 0.95f, 0.8f), alpha);
        }
    }
}

void CRenderer::DrawNames(CWorld* world, const vec3_t& campos, const vec3_t& dir, const vec3_t& up, const vec3_t& side, const float fov)
{
    static const float FADE_START = 120.0f, FADE_END = 160.0f; // distance
    const CClientHUD& hud = m_world->m_hud;
    if(hud.wavestate == WAVE_OFF || hud.wavestate == WAVE_GAMEOVER || hud.showscores) // OFF: maybe they are enemies
        return;
    const float scale = 0.5f*m_height/tanf(0.5f*fov*lynxmath::DEGTORAD);
    const float textsize = std::max(18.0f, floorf(m_height/22.0f));
    for(const CScoreboard::entry_t& entry : m_world->m_scoreboard.m_entries)
    {
        const CObj* obj = world->GetObj((int)entry.objid);
        if(!obj || obj->GetID() == m_world->GetLocalObj()->GetID() || (obj->GetFlags() & OBJ_FLAGS_GHOST) || (entry.health <= 0 && entry.downtime == 0))
            continue;
        if(entry.health <= 0) // needs help: also behind walls and far away
        {
            const vec3_t body = obj->GetOrigin() - vec3_t(0.0f, 0.2f, 0.0f) - campos;
            const float bodydepth = body*dir;
            if(bodydepth < 1.0f)
                continue;
            const float size = floorf(0.9f*textsize);
            const std::string text = entry.name + "  " + std::to_string(entry.downtime);
            const float width = m_font.GetWidth(text, size);
            const float x = 0.5f*m_width + scale*(body*side)/bodydepth, y = 0.5f*m_height - scale*(body*up)/bodydepth;
            DrawPanel(x - 0.5f*width - 0.3f*size, y - size, width + 0.6f*size, size, vec3_t(0.35f, 0.0f, 0.0f), 0.55f);
            m_font.DrawGL(x - 0.5f*width, y - size, size, text, vec3_t(1.0f, 0.55f, 0.45f));
            continue;
        }
        const vec3_t head = obj->GetOrigin() + vec3_t(0.0f, 2.7f, 0.0f); // the player is 4.1 high, the origin is at 2.0
        const vec3_t diff = head - campos;
        const float depth = diff*dir;
        if(depth < 1.0f || depth > FADE_END ||
           (!world->IsVisible(campos, obj->GetEyePos()) && !world->IsVisible(campos, obj->GetOrigin())))
            continue;
        const float size = floorf(textsize*std::max(0.6f, std::min(24.0f/depth, 0.85f)));
        const float x = 0.5f*m_width + scale*(diff*side)/depth, y = 0.5f*m_height - scale*(diff*up)/depth;
        const float alpha = 0.85f*std::min(1.0f, (FADE_END - depth)/(FADE_END - FADE_START));
        const float barwidth = 2.6f*size, barheight = std::max(3.0f, floorf(0.14f*size));
        const float health = std::min(entry.health/100.0f, 1.0f);
        const float namewidth = m_font.GetWidth(entry.name, size);
        m_font.DrawGL(x - 0.5f*namewidth, y - 1.3f*size, size, entry.name, vec3_t(1.0f, 1.0f, 1.0f), alpha);
        float iconx = x + 0.5f*namewidth + 0.25f*size;
        if(entry.items & CScoreboard::ENTRY_DEFIB)
            iconx += DrawIcon(ICON_DEFIB, iconx, y - 1.25f*size, size, 0.0f) + 0.15f*size;
        if(entry.items & CScoreboard::ENTRY_FLARE)
            DrawIcon(ICON_FLARE, iconx, y - 1.25f*size, size, 0.0f);
        DrawPanel(x - 0.5f*barwidth - 1.0f, y - 0.1f*size - 1.0f, barwidth + 2.0f, barheight + 2.0f, vec3_t(0.0f, 0.0f, 0.0f), 0.6f*alpha);
        DrawPanel(x - 0.5f*barwidth, y - 0.1f*size, barwidth*health, barheight,
                  vec3_t::Lerp(vec3_t(1.0f, 0.2f, 0.12f), vec3_t(0.35f, 0.9f, 0.4f), health), alpha);
    }
}

void CRenderer::DrawHurtMarks()
{
    static const int STEPS = 10;
    vec3_t back, side;
    m_world->GetLocalController()->GetDir(&back, NULL, &side);
    const float inner = 0.23f*m_height, outer = 0.265f*m_height, width = 24.0f*lynxmath::DEGTORAD; // half of the arc
    for(const CClientHUD::hurt_t& mark : m_world->m_hud.hurtmarks)
    {
        if(mark.time <= 0.0f)
            continue;
        const vec3_t attacker(sinf(mark.angle), 0.0f, cosf(mark.angle));
        const float center = atan2f(attacker*side, -(attacker*back)); // clockwise, 0 = in front of us
        const float strength = 0.8f*std::min(1.0f, 1.6f*mark.time/HURT_TIME);
        const auto vertex = [&](const float f, const bool out) { // f = -1..1
            const float angle = center + f*width, radius = out ? outer : inner;
            const float alpha = out ? strength*(1.0f - f*f) : 0.0f; // no hard edges
            return draw_vertex_t{ vec3_t(0.5f*m_width + radius*sinf(angle), 0.5f*m_height - radius*cosf(angle), 0.0f),
                                  0.0f, 0.0f, { 0.9f, 0.06f, 0.03f, alpha } };
        };
        for(int i=0;i<STEPS;i++)
        {
            const float left = 2.0f*i/STEPS - 1.0f, right = 2.0f*(i + 1)/STEPS - 1.0f;
            const draw_vertex_t quad[4] = { vertex(left, false), vertex(right, false), vertex(right, true), vertex(left, true) };
            CDraw::AddQuad(quad);
        }
        CDraw::Flush(0);
    }
}

void CRenderer::DrawRevive(CWorld* world, const float size)
{
    const CClientHUD& hud = m_world->m_hud;
    const float y = 0.62f*m_height;
    const auto bar = [&]() {
        const float width = 9.0f*size, height = floorf(0.35f*size), x = 0.5f*(m_width - width);
        DrawPanel(x - 2.0f, y + 1.35f*size - 2.0f, width + 4.0f, height + 4.0f, vec3_t(0.0f, 0.0f, 0.0f), 0.6f);
        DrawPanel(x, y + 1.35f*size, width*std::min((int)hud.revive, 100)/100.0f, height, vec3_t(1.0f, 0.82f, 0.25f), 0.95f);
    };
    if(hud.downtime > 0)
    {
        if(hud.revive > 0)
        {
            DrawCentered(y, "Somebody is reviving you", size, vec3_t(0.5f, 1.0f, 0.55f));
            bar();
        }
        else if(hud.wavestate != WAVE_GAMEOVER)
            DrawCentered(y, ("You are down. Time for help: " + std::to_string(hud.downtime)).c_str(), size, vec3_t(1.0f, 0.55f, 0.45f));
        return;
    }
    if(hud.health <= 0)
        return;
    if(hud.revive > 0)
    {
        DrawCentered(y, hud.revive < 100 ? "Reviving..." : "Clear!", size);
        bar();
        return;
    }

    CObj* controller = m_world->GetLocalController();
    vec3_t back;
    controller->GetDir(&back, NULL, NULL);
    const vec3_t eye = controller->GetEyePos();
    for(const CScoreboard::entry_t& entry : m_world->m_scoreboard.m_entries)
    {
        const CObj* obj = entry.downtime > 0 && entry.health <= 0 ? world->GetObj((int)entry.objid) : NULL;
        if(!obj || (obj->GetFlags() & (OBJ_FLAGS_BODY|OBJ_FLAGS_GHOST)) != OBJ_FLAGS_BODY ||
           !CGameObjPlayer::CanRevive(eye, -back, obj->GetOrigin()) || !world->IsVisible(eye, obj->GetOrigin()))
            continue;
        if(hud.defib)
            DrawCentered(y, ("Hold " + CSettings::GetKeyName(CSettings::GetKey(ACTION_USE)) + " to revive " + entry.name).c_str(), size);
        else
            DrawCentered(y, ("You need a defibrillator to revive " + entry.name).c_str(), size, vec3_t(0.75f, 0.75f, 0.75f));
        return;
    }
}

void CRenderer::ToggleKeyHelp()
{
    g_help = !g_help;
    g_helpauto = false;
}

void CRenderer::DrawKeyHelp(const float dt, const float x, const float y, const float size)
{
    static const float HELP_MIN_TIME = 5.0f, HELP_MAX_TIME = 25.0f, FADE_TIME = 0.4f; // s
    static float time = 0.0f, alpha = 1.0f;
    time += dt;
    if(g_helpauto && ((g_helpread && time > HELP_MIN_TIME) || time > HELP_MAX_TIME))
        g_help = g_helpauto = false;
    alpha = std::max(0.0f, std::min(alpha + (g_help ? dt : -dt)/FADE_TIME, 1.0f));
    if(alpha <= 0.0f)
        return;
    static const char* const FIRST_KEY = "F1", * const FIRST_TEXT = "Hide this help"; // first, so it is easy to find
    static const struct { action_t action; const char* text; } keys[] = {
        { ACTION_RELOAD, "Reload" }, { ACTION_ZOOM, "Aim" }, { ACTION_THROW1, "Throw a Molotov" }, { ACTION_THROW2, "Throw a flare" }, { ACTION_USE, "Revive a player" }, { ACTION_SIDEARM, "Pistol and back" },
        { ACTION_NEXTWEAPON, "Next weapon" }, { ACTION_FLASHLIGHT, "Flashlight" }, { ACTION_SCORES, "Scoreboard" }, { ACTION_CHAT, "Chat" } };
    const float line = 1.15f*size;
    float column = m_font.GetWidth(FIRST_KEY, size) + 0.8f*size; // the text begins behind the longest key
    float width = m_font.GetWidth(FIRST_TEXT, size);
    for(const auto& key : keys)
    {
        column = std::max(column, m_font.GetWidth(CSettings::GetKeyName(CSettings::GetKey(key.action)), size) + 0.8f*size);
        width = std::max(width, m_font.GetWidth(key.text, size));
    }
    const int count = (int)(sizeof(keys)/sizeof(keys[0]));
    DrawPanel(x - 0.4f*size, y - 0.2f*size, column + width + 0.8f*size, (count + 1)*line + 0.4f*size, vec3_t(0.0f, 0.0f, 0.0f), 0.4f*alpha);
    m_font.DrawGL(x, y, size, FIRST_KEY, vec3_t(1.0f, 0.8f, 0.35f), alpha);
    m_font.DrawGL(x + column, y, size, FIRST_TEXT, vec3_t(1.0f, 1.0f, 1.0f), alpha);
    for(int i=0;i<count;i++)
    {
        m_font.DrawGL(x, y + (i + 1)*line, size, CSettings::GetKeyName(CSettings::GetKey(keys[i].action)), vec3_t(1.0f, 0.8f, 0.35f), alpha);
        m_font.DrawGL(x + column, y + (i + 1)*line, size, keys[i].text, vec3_t(1.0f, 1.0f, 1.0f), alpha);
    }
}

void CRenderer::DrawHUD(const float dt)
{
    if(!m_world->GetBSP()->IsLoaded()) // still connecting
        return;
    const CClientHUD& hud = m_world->m_hud;
    const weapon_t* weapon = hud.GetWeapon();
    const float cx = 0.5f*m_width, cy = 0.5f*m_height;
    const float size = std::max(18.0f, floorf(m_height/22.0f)); // of the text
    const float line = 1.15f*size;
    char text[64];

    if(hud.zoom > 0)
        DrawScope();
    else if(hud.health > 0 && hud.aim < 0.5f) // or use the sights
    {
        CDraw::AddRect(((float)m_width-(float)m_crosshair_width)*0.5f,
                       ((float)m_height-(float)m_crosshair_height)*0.5f,
                       (float)m_crosshair_width,
                       (float)m_crosshair_height);
        CDraw::Flush(m_crosshair);
    }

    // Hit marker, red for a hit in the head
    if(hud.hits != m_lasthits)
    {
        m_hittime = 0.2f;
        m_hithead = hud.headshots != m_lastheadshots;
        m_lasthits = hud.hits;
    }
    m_lastheadshots = hud.headshots; // a new game starts with 0, this is not a hit
    if(m_hittime > 0.0f)
    {
        m_hittime -= dt;
        const vec3_t color = m_hithead ? vec3_t(1.0f, 0.1f, 0.1f) : vec3_t(1.0f, 1.0f, 1.0f);
        for(int i=0;i<4;i++)
        {
            const float x = i & 1 ? 1.0f : -1.0f, y = i & 2 ? 1.0f : -1.0f;
            CDraw::AddLine(vec3_t(cx + 8.0f*x, cy + 8.0f*y, 0.0f), vec3_t(cx + 18.0f*x, cy + 18.0f*y, 0.0f), color);
        }
        CDraw::FlushLines();
    }

    // Several kills in a short time. Every new one makes the text larger for a moment
    if(hud.kills >= 2 && hud.killtime > 0.0f && !hud.showscores && hud.wavestate != WAVE_GAMEOVER)
    {
        if(hud.kills == 2)
            snprintf(text, sizeof(text), "Double Kill");
        else if(hud.kills == 3)
            snprintf(text, sizeof(text), "Triple Kill");
        else
            snprintf(text, sizeof(text), "Multikill x%i", hud.kills);
        const float age = KILL_TIME - hud.killtime;
        const float more = std::max(0.0f, 1.0f - age/0.18f), hot = std::min(1.0f, (hud.kills - 2)/5.0f);
        const float textsize = size*(1.35f + 0.35f*hot + 0.6f*more*more);
        const vec3_t color = vec3_t::Lerp(vec3_t(1.0f, 0.82f, 0.35f), vec3_t(1.0f, 0.25f, 0.12f), hot);
        const float textx = cx - 0.5f*m_font.GetWidth(text, textsize), texty = 0.29f*m_height - 0.5f*textsize;
        const float shadow = 0.06f*textsize;
        m_font.DrawGL(textx + shadow, texty + shadow, textsize, text, vec3_t(0.0f, 0.0f, 0.0f));
        m_font.DrawGL(textx, texty, textsize, text, color);
    }

    // Headshots without another hit or a miss between them
    if(hud.headrow >= 2 && hud.headrowtime > 0.0f && !hud.showscores && hud.wavestate != WAVE_GAMEOVER)
    {
        snprintf(text, sizeof(text), "Headshot x%i", hud.headrow);
        const float age = HEADROW_TIME - hud.headrowtime;
        const float more = std::max(0.0f, 1.0f - age/0.18f), hot = std::min(1.0f, (hud.headrow - 2)/6.0f);
        const float textsize = size*(1.05f + 0.35f*hot + 0.5f*more*more);
        const float alpha = std::min(1.0f, hud.headrowtime/0.3f), shadow = 0.06f*textsize;
        const float textx = cx - 0.5f*m_font.GetWidth(text, textsize), texty = 0.37f*m_height - 0.5f*textsize; // below the multikill
        m_font.DrawGL(textx + shadow, texty + shadow, textsize, text, vec3_t(0.0f, 0.0f, 0.0f), alpha);
        m_font.DrawGL(textx, texty, textsize, text, vec3_t::Lerp(vec3_t(1.0f, 1.0f, 1.0f), vec3_t(1.0f, 0.22f, 0.15f), 0.35f + 0.65f*hot), alpha);
    }

    const float hurt = hud.hurttime/HURT_FLASH_TIME; // 1..0
    if(hurt > 0.0f)
        DrawHurt(hud.hurtstrength*hurt*hurt);
    DrawHurtMarks();

    // Something was picked up
    const float healing = 1.0f - hud.healtime/PICKUP_TIME, supplying = 1.0f - hud.supplytime/PICKUP_TIME;
    // The icon of the last thing flashes, if it has no own counter
    const CClientHUD::pickup_t& last = hud.lastpickups[0];
    const float lastpulse = last.time > 0.0f ? GetPulse((PICKUP_SHOW - last.time)/PICKUP_TIME) : 0.0f;
    const float pillpulse = last.type == ITEM_PAINKILLERS ? lastpulse : 0.0f;
    const float healpulse = GetPulse(healing), supplypulse = GetPulse(supplying);
    const float hurtpulse = hurt > 0.0f ? hurt*fabsf(cosf(2.0f*lynxmath::PI*hurt)) : 0.0f; // the health flashes

    // Everything is near the center, nobody looks at the corners of a wide screen.
    // Left: health. The score is on the scoreboard
    const float big = 2.0f*size, border = std::max(0.6f*size, cx - HUD_WIDTH*m_height);
    const vec3_t white(1.0f, 1.0f, 1.0f), grey(0.85f, 0.85f, 0.85f), red(1.0f, 0.3f, 0.22f);
    const float bottom = m_height - 0.3f*size;
    const float space = 0.4f*size; // around the text
    const float icon = 0.82f*big; // height
    const bool low = hud.health <= 25;
    snprintf(text, sizeof(text), "%i", hud.health);
    const float crosswidth = DrawIcon(ICON_HEALTH, border, bottom - 0.93f*big, icon, std::max(healpulse, pillpulse));
    m_font.DrawGL(border + crosswidth + space, bottom - big, big, text,
                  vec3_t::Lerp(vec3_t::Lerp(low ? red : white, low ? white : red, hurtpulse), vec3_t(0.3f, 1.0f, 0.4f), healpulse));
    if(hud.health > 0 && !hud.showscores)
        DrawPickups(border, bottom - big - 1.0f*size, size);

    // Right: weapon and ammo
    if(hud.weapon != WEAPON_NONE && hud.health > 0)
    {
        const float right = m_width - border;
        const float iconsize = 1.15f*size; // height of the icon for the Molotov cocktails
        // All parts of the line with the ammo
        const bool reloading = hud.reloading && !weapon->reloadsingle;
        const std::string clip = std::to_string(hud.clip);
        const std::string reserve = hud.reserve >= 0 ? " / " + std::to_string(hud.reserve) : "";
        const float ammowidth = reloading ? m_font.GetWidth("Reloading", size) : m_font.GetWidth(clip, big) + m_font.GetWidth(reserve, size);
        const float iconwidth = icon*m_iconaspect[ICON_AMMO] + space;
        const float width = std::max(std::max(ammowidth + iconwidth, 6.5f*size), m_font.GetWidth(weapon->name, size));
        m_font.DrawGL(right - m_font.GetWidth(weapon->name, size), bottom - big - 0.9f*size, size, weapon->name, grey);
        DrawIcon(ICON_AMMO, right - width, bottom - 0.93f*big, icon, supplypulse);
        if(reloading)
            m_font.DrawGL(right - ammowidth, bottom - 1.45f*size, size, "Reloading");
        else
        {
            m_font.DrawGL(right - m_font.GetWidth(reserve, size), bottom - 1.45f*size, size, reserve,
                          vec3_t::Lerp(grey, vec3_t(1.0f, 0.8f, 0.2f), supplypulse));
            m_font.DrawGL(right - ammowidth, bottom - big, big, clip, hud.clip == 0 ? red : white);
        }
        const std::string molotovs = std::to_string(hud.throwables[THROW_MOLOTOV]);
        const float x = right - m_font.GetWidth(molotovs, size);
        m_font.DrawGL(x, bottom - big - 2.0f*size, size, molotovs, hud.throwables[THROW_MOLOTOV] == 0 ? red : white);
        DrawIcon(ICON_MOLOTOV, x - 0.25f*size - iconsize*m_iconaspect[ICON_MOLOTOV], bottom - big - 2.12f*size, iconsize, supplypulse);
        // Only if there is one, they are rare
        float left = x - 0.7f*size - iconsize*m_iconaspect[ICON_MOLOTOV];
        for(const icon_t extra : { ICON_FLARE, ICON_DEFIB })
        {
            if(!(extra == ICON_FLARE ? hud.throwables[THROW_FLARE] > 0 : hud.defib != 0))
                continue;
            left -= iconsize*m_iconaspect[extra];
            DrawIcon(extra, left, bottom - big - 2.12f*size, iconsize, last.type == (extra == ICON_FLARE ? ITEM_FLARE : ITEM_DEFIB) ? lastpulse : 0.0f);
            left -= 0.3f*size;
        }
    }

    // Waves
    const bool scores = hud.showscores || hud.wavestate == WAVE_GAMEOVER;
    if(!scores && hud.health > 0)
        DrawKeyHelp(dt, 0.8f*size, 0.34f*m_height, 0.8f*size); // at the side, not in front of the others
    if(scores)
        DrawScoreboard(hud.wavestate == WAVE_GAMEOVER ? 0.28f*m_height + 3.5f*line : 0.28f*m_height, size);
    switch(hud.wavestate)
    {
    case WAVE_PAUSE:
        if(hud.wave > 0)
        {
            snprintf(text, sizeof(text), "Wave %i survived", hud.wave);
            DrawCentered(0.12f*m_height, text, size);
        }
        snprintf(text, sizeof(text), "Wave %i starts in %i", hud.wave + 1, hud.countdown);
        DrawCentered(0.12f*m_height + line, text, size);
        break;
    case WAVE_FIGHT:
        snprintf(text, sizeof(text), "Wave %i - %i left", hud.wave, hud.enemies);
        DrawCentered(12.0f, text, size);
        if(hud.health <= 0 && hud.downtime == 0)
            DrawCentered(12.0f + 1.3f*line, "You are dead. Wait for the next wave", size);
        break;
    case WAVE_GAMEOVER:
        DrawCentered(0.28f*m_height, "GAME OVER", big, red);
        snprintf(text, sizeof(text), "You have reached wave %i", hud.wave);
        DrawCentered(0.28f*m_height + big + 0.2f*size, text, size);
        break;
    default:
        break;
    }
}

// Everything outside of the scope is black
void CRenderer::DrawScope() const
{
    const int segments = 64;
    const float cx = 0.5f*m_width, cy = 0.5f*m_height;
    const float inner = 0.45f*std::min(m_width, m_height);
    const float outer = (float)(m_width + m_height);
    draw_vertex_t quad[4] = {};
    for(int i=0;i<4;i++)
        quad[i].color[3] = 1.0f;
    for(int i=0;i<segments;i++)
    {
        const float a = 2.0f*lynxmath::PI*i/segments, b = 2.0f*lynxmath::PI*(i+1)/segments;
        quad[0].pos = vec3_t(cx + inner*cosf(a), cy + inner*sinf(a), 0.0f);
        quad[1].pos = vec3_t(cx + inner*cosf(b), cy + inner*sinf(b), 0.0f);
        quad[2].pos = vec3_t(cx + outer*cosf(b), cy + outer*sinf(b), 0.0f);
        quad[3].pos = vec3_t(cx + outer*cosf(a), cy + outer*sinf(a), 0.0f);
        CDraw::AddQuad(quad);
    }
    CDraw::Flush(0);
    const vec3_t black(0.0f, 0.0f, 0.0f);
    CDraw::AddLine(vec3_t(cx - inner, cy, 0.0f), vec3_t(cx + inner, cy, 0.0f), black);
    CDraw::AddLine(vec3_t(cx, cy - inner, 0.0f), vec3_t(cx, cy + inner, 0.0f), black);
    CDraw::FlushLines();
}

bool CRenderer::CreateShadowFBO()
{
    // fbo + depth buffer
    m_shadowWidth = 2048;
    m_shadowHeight = 2048;

    GLenum FBOstatus;

    // Try to use a texture depth component
    glGenTextures(1, &m_depthTextureId);
    glBindTexture(GL_TEXTURE_2D, m_depthTextureId);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    // Remove artifact on the edges of the shadowmap
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, m_shadowWidth, m_shadowHeight, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);

    glBindTexture(GL_TEXTURE_2D, 0);

    // create a framebuffer object
    glGenFramebuffers(1, &m_fboId);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fboId);

    // Instruct openGL that we won't bind a color texture with the current FBO
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);

    // attach the texture to FBO depth attachment point
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_depthTextureId, 0);

    // check FBO status
    FBOstatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if(FBOstatus != GL_FRAMEBUFFER_COMPLETE)
    {
        fprintf(stderr, "GL_FRAMEBUFFER_COMPLETE failed, CANNOT use FBO\n");
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }

    // switch back to window-system-provided framebuffer
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return true;
}

bool CRenderer::CreateDynLightFBO()
{
    glGenTextures(MAX_DYNLIGHTS, m_dynshadow);
    for(int i=0;i<MAX_DYNLIGHTS;i++)
    {
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_dynshadow[i]);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        for(int face=0;face<6;face++)
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_DEPTH_COMPONENT24,
                         DYNSHADOW_SIZE, DYNSHADOW_SIZE, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    }
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS); // no visible edges between the faces

    glGenFramebuffers(1, &m_dynfboId);
    glBindFramebuffer(GL_FRAMEBUFFER, m_dynfboId);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                           GL_TEXTURE_CUBE_MAP_POSITIVE_X, m_dynshadow[0], 0);
    const bool success = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if(!success)
        fprintf(stderr, "Failed to create the framebuffer for dynamic lights\n");

    return success;
}
