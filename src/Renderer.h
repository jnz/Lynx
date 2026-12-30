#pragma once

#include <memory>
#include <map>
#include <set>
#include "WorldClient.h"
#include "Font.h"
#include "Casings.h"
#include "Coals.h"
#include "Gibs.h"
#include "Puddles.h"
#include "Dust.h"
#include "Grime.h"
#include "FogFlow.h"
#include "Haze.h"
#include "Litter.h"
#include "Rain.h"
#include "HotBarrel.h"
#include "Shader.h"
#include "PostProcess.h"
#include "Decals.h"

class CRenderer
{
public:
    CRenderer(CWorldClient* world);
    ~CRenderer(void);

    bool Init(int width, int height);
    void Resize(int width, int height);
    void Shutdown();

    void Update(const float dt, const uint32_t ticks);

protected:
    bool GetWeaponMatrix(CObj* obj, CModelMD5** model, matrix_t* matrix);
    static matrix_t GetModelMatrix(const CObj* obj);
    void DrawObj(CObj* obj, const render_pass_t& pass, const matrix_t& view); // with the weapon in the hand
    // A slow computer does not draw every dead body, the distant ones disappear first
    void HideBodies(CWorld* world, const vec3_t& campos, const float dt);
    void AddWounds(CWorld* world, const vec3_t& pos, const wounds_t& wounds);
    void UpdateBob(const float dt);
    matrix_t GetViewModelMatrix() const;
    // Move the sights of the weapon to the crosshair. aim = 0..1
    static matrix_t GetAimMatrix(const CModelMD5* model, const sight_t& sight, const matrix_t& hip, const float aim);
    void DrawWeapon(CObj* obj, const render_pass_t& pass, const matrix_t& view);
    // The eyes of the zombies glow a little in the dark. pixel: size of a pixel at a distance of 1
    void DrawEyes(CWorld* world, const vec3_t& campos, const vec3_t& side, const vec3_t& up, const float pixel) const;
    void DrawScene(const CFrustum& frustum,
                   CWorld* world,
                   int localctrlid,
                   const render_pass_t& pass,
                   const matrix_t& view,
                   bool generateShadowMap);
    matrix_t GetProjection(const float fov) const;
    void DrawHUD(const float dt);
    void DrawScope() const;
    void DrawCentered(const float y, const char* text, const float size,
                      const vec3_t& color = vec3_t(1.0f, 1.0f, 1.0f));
    void DrawScoreboard(const float top, const float size);

    // Shader
    CShader      m_shader;       // level and MD5
    CShader      m_shadermd2;
    CShader      m_shadersky;
    CShader      m_shaderdepth;  // shadow map
    int          m_lightmapactive; // on/off switch for lightmapping

    // Shadow
    int          m_shadowWidth;         // shadow map size in pixel
    int          m_shadowHeight;
    unsigned int m_fboId;               // framebuffer object to render light source view to
    unsigned int m_depthTextureId;      // this texture is bound to the fbo
    bool         CreateShadowFBO();     // Create framebuffer object
    matrix_t     PrepareShadowMap(const vec3_t& lightpos, // returns the world to shadow map matrix
                                  const quaternion_t& lightrot,
                                  CWorld* world, int localctrlid);
    matrix_t     PrepareSpotShadowMap(const vec3_t& lightpos, const quaternion_t& lightrot,
                                      CWorld* world, int localctrlid);
    // Dynamic lights. Each one has got a cube map as shadow map.
    int          m_dynlightsactive;     // on/off switch
    unsigned int m_dynfboId;
    unsigned int m_dynshadow[MAX_DYNLIGHTS];
    bool         CreateDynLightFBO();
    // Collect the most important lights, positions in world space
    int          FindDynLights(const CFrustum& frustum, const vec3_t& campos,
                               CWorld* world, dynlight_t* lights);
    // The shadow of a lamp only changes if something is moving there
    struct dynshadow_t
    {
        dynlight_t light;
        bool       objects; // there was an object
        bool       valid;
        const void* world;  // level
    };
    dynshadow_t  m_dynshadowstate[MAX_DYNLIGHTS];
    void         DrawDynShadowMap(const dynlight_t& light, unsigned int cubemap,
                                  CWorld* world, int localctrlid);

    // HDR and bloom
    int          m_hdractive;           // on/off switch
    CPostProcess m_post;

    CDecals      m_decals;
    CGibs        m_gibs;
    CCasings     m_casings;
    void         EjectCasing(const vec3_t& campos, const vec3_t& dir, const vec3_t& up, const vec3_t& side, const float fov);
    CPuddles     m_puddles;
    CDust        m_dust;
    CHaze        m_haze;
    CLitter      m_litter;
    int          m_litteractive;        // on/off switch
    void         MoveLitter(CWorld* world, const CFrustum& frustum, const vec3_t& campos, const float dt);
    CRain        m_rain;
    float        m_rainhere;            // 0..1, amount of rain at the camera
    CGrime       m_grime;
    int          m_grimeactive;         // on/off switch
    CCoals       m_coals;
    int          m_embers;              // on/off switch
    CHotBarrel   m_hotbarrel;
    int          m_hotbarrelactive;     // on/off switch
    float        m_filmlook;            // 0 = off
    float        m_hurt;                // 0..1, the player has only a little health
    int          m_fogsteps;            // 0 = no fog
    int          m_groundfog;           // on/off switch
    CFogFlow     m_fogflow;
    void         UpdateFogFlow(CWorld* world, const float height, const vec3_t& campos, const float dt);
    int          m_lampflicker;         // on/off switch
    int          m_movingsky;           // on/off switch
    int          m_zombieeyes;          // on/off switch
    unsigned int m_eyetexture;
    float        m_occlusion;           // strength of the ambient occlusion
    float        m_time;                // in s
    float        m_muzzleflash;         // brightness
    float        m_hotair;              // s since the last shot with the double-barreled shotgun
    vec3_t       m_hotairpos;
    std::unique_ptr<CParticleSystem> m_flash; // at the end of our own barrel
    std::unique_ptr<CParticleSystem> m_trail; // of our own last shot
    float        m_ejecttime;           // s until the bolt is open and the empty case comes out
    uint8_t      m_ejectweapon;
    uint8_t      m_lastshots;
    float        m_specular;            // strength of the highlights, 0 = off

    // Crosshair
    unsigned int m_crosshair; // crosshair texture
    unsigned int m_crosshair_width;
    unsigned int m_crosshair_height;

    // Symbols of the HUD
    typedef enum { ICON_HEALTH = 0, ICON_AMMO, ICON_MOLOTOV, ICON_COUNT } icon_t;
    unsigned int m_icons[ICON_COUNT];
    float        m_iconaspect[ICON_COUNT]; // width/height
    // pulse: 0 = normal, 1 = larger and brighter. Returns the width
    float        DrawIcon(const icon_t icon, const float x, const float y, const float height, const float pulse=0.0f) const;
    void         DrawHealing(const float time) const; // 0..1

    float        m_frametime;           // average in s
    float        m_maxbodies;
    std::set<int> m_hiddenbodies;       // object ids
    // Bodies that are torn apart are ghosts at once. They fly on and fade out
    struct ghost_t
    {
        float  age;     // in s
        vec3_t vel;     // when it was torn apart
        vec3_t way;     // since then
    };
    std::map<int, ghost_t> m_ghosts;    // object ids
    std::set<int> m_bodies;             // object ids that were visible in the last frame
    void         UpdateGhosts(CWorld* world, const float dt);

    // HUD
    float        m_weaponlower;         // 0 = ready, 1 = the weapon is not visible (reload)
    int          m_bobactive;           // on/off switch
    float        m_bobphase;            // 2*PI are two steps
    float        m_bobstrength;         // 0 = standing, 1 = running
    float        m_bobfall;             // speed in the last frame
    float        m_bobdip, m_bobdipspeed; // after a jump
    float        m_hittime;             // show the hit marker for this time in s
    bool         m_hithead;
    uint8_t      m_lasthits;
    uint16_t     m_lastheadshots;

    // Font
    CFont        m_font;

private:
    int m_width, m_height;
    CWorldClient* m_world;

    // Rule of three
    CRenderer(const CRenderer&);
    CRenderer& operator=(const CRenderer&);
};

