#pragma once

#include <memory>
#include <list>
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

/// For the net graph: the work for the last picture
struct render_stats_t
{
    level_stats_t level, shadows; ///< for the camera, and for the shadows of all lamps
    int   lights = 0; ///< lamps, flares, fire
    int   shadowmaps = 0; ///< how many of them have a new shadow
    float time = 0.0f; ///< in ms, only the CPU
};

/// Draws the world, the effects and the HUD with OpenGL 3.3.
///
/// A frame (Update): shadow maps, level and objects, effects (particles, fog, rain ...),
/// the weapon of the player, post processing (HDR, bloom) and at last the HUD.
class CRenderer
{
public:
    const render_stats_t& GetStats() const { return m_stats; } ///< of the last picture
    /// world has to live longer than the renderer
    CRenderer(CWorldClient* world);
    ~CRenderer(void);

    /// Load shaders and textures, create the buffers. false: this is not possible
    /// @param width, height  size of the window in pixel
    bool Init(int width, int height);
    /// The size of the window has changed
    void Resize(int width, int height);
    /// Show or hide the list of the keys. At first it is visible, until the player has fired
    static void ToggleKeyHelp();
    void UpdateGraphics(); ///< the player has changed the setting in the menu, see CSettings::SetGraphics
    /// Free everything
    void Shutdown();

    /// Draw a frame.
    /// @param dt     time since the last frame in s
    /// @param ticks  current time in ms
    void Update(const float dt, const uint32_t ticks);

protected:
    /// Weapon in the hand of another player. false: there is none
    bool GetWeaponMatrix(CObj* obj, CModelMD5** model, matrix_t* matrix);
    /// Model to world space
    static matrix_t GetModelMatrix(const CObj* obj);
    void DrawObj(CObj* obj, const render_pass_t& pass, const matrix_t& view); ///< with the weapon in the hand
    /// A slow computer does not draw every dead body, the distant ones disappear first
    void HideBodies(CWorld* world, const vec3_t& campos, const float dt);
    /// Holes in the body wounds.objid, pos: where it was hit
    void AddWounds(CWorld* world, const vec3_t& pos, const wounds_t& wounds);
    /// Movement of the weapon while the player walks, jumps or lands
    void UpdateBob(const float dt);
    void UpdateKick(const float dt); ///< the view shakes after a hit
    /// Position of the own weapon in camera space, with the movement and aiming
    matrix_t GetViewModelMatrix() const;
    /// Move the sights of the weapon to the crosshair. aim = 0..1
    static matrix_t GetAimMatrix(const CModelMD5* model, const sight_t& sight, const matrix_t& hip, const float aim);
    /// Weapon in the hand of another player
    void DrawWeapon(CObj* obj, const render_pass_t& pass, const matrix_t& view);
    /// The eyes of the zombies glow a little in the dark. pixel: size of a pixel at a distance of 1
    void DrawEyes(CWorld* world, const vec3_t& campos, const vec3_t& side, const vec3_t& up, const float pixel) const;
    /// Level and objects, for the picture or for a shadow map
    /// @param frustum            only what is inside gets drawn
    /// @param localctrlid        object ID of the player, it is not drawn
    /// @param generateShadowMap  only the depth
    void DrawScene(const CFrustum& frustum,
                   CWorld* world,
                   int localctrlid,
                   const render_pass_t& pass,
                   const matrix_t& view,
                   bool generateShadowMap);
    /// Projection matrix, fov: vertical in degree
    matrix_t GetProjection(const float fov) const;
    /// Health, ammo, messages, crosshair
    void DrawHUD(const float dt);
    /// Black border while the player looks through the scope
    void DrawScope() const;
    /// Text in the middle of the screen
    void DrawCentered(const float y, const char* text, const float size,
                      const vec3_t& color = vec3_t(1.0f, 1.0f, 1.0f));
    /// Table with all players
    void DrawScoreboard(const float top, const float size);
    /// Name and health above the head of the other players, as long as there are zombie waves
    /// What is inside the boxes with ammo, only close to them
    void DrawAmmoLabels(CWorld* world, const vec3_t& campos, const vec3_t& dir, const vec3_t& up, const vec3_t& side, const float fov);
    void DrawNames(CWorld* world, const vec3_t& campos, const vec3_t& dir, const vec3_t& up, const vec3_t& side, const float fov);
    /// Red marks around the crosshair: somebody there has hurt us
    void DrawHurtMarks();
    void DrawHurt(const float strength) const; ///< red screen, strength: 0..1
    /// Lying on the floor, or somebody else is lying in front of us: what to do, and the progress
    void DrawRevive(CWorld* world, const float size);
    /// The most important keys, only for some seconds after the first start
    void DrawKeyHelp(const float dt, const float x, const float y, const float size); ///< see ToggleKeyHelp

    // Shader
    CShader      m_shader;       ///< level and MD5
    CShader      m_shadersky;
    CShader      m_shaderdepth;  ///< shadow map
    int          m_lightmapactive; ///< on/off switch for lightmapping

    // Shadow
    int          m_shadowWidth;         ///< shadow map size in pixel
    int          m_shadowHeight;
    unsigned int m_fboId;               ///< framebuffer object to render light source view to
    unsigned int m_depthTextureId;      ///< this texture is bound to the fbo
    bool         CreateShadowFBO();     ///< Create framebuffer object
    /// Draw the shadow map of the level light
    matrix_t     PrepareShadowMap(const vec3_t& lightpos, ///< returns the world to shadow map matrix
                                  const quaternion_t& lightrot,
                                  CWorld* world, int localctrlid);
    /// The same for the flashlight
    matrix_t     PrepareSpotShadowMap(const vec3_t& lightpos, const quaternion_t& lightrot,
                                      CWorld* world, int localctrlid);
    /// Dynamic lights. Each one has got a cube map as shadow map.
    int          m_dynlightsactive;     ///< on/off switch
    unsigned int m_dynfboId;
    unsigned int m_dynshadow[MAX_DYNLIGHTS];
    /// Buffers for the shadows of the dynamic lights
    bool         CreateDynLightFBO();
    /// Collect the most important lights, positions in world space
    int          FindDynLights(const CFrustum& frustum, const vec3_t& campos,
                               CWorld* world, dynlight_t* lights);
    /// The shadow of a lamp only changes if something is moving there
    struct dynshadow_t
    {
        dynlight_t light;
        bool       objects; ///< there was an object
        bool       valid;
        const void* world;  ///< level
    };
    dynshadow_t  m_dynshadowstate[MAX_DYNLIGHTS];
    render_stats_t m_stats;
    /// Shadow map of one light, for all six directions
    void         DrawDynShadowMap(const dynlight_t& light, unsigned int cubemap,
                                  CWorld* world, int localctrlid);

    // HDR and bloom
    int          m_hdractive;           ///< on/off switch
    CPostProcess m_post;

    CDecals      m_decals;
    CGibs        m_gibs;
    CCasings     m_casings;
    /// An empty case leaves the own weapon
    void         EjectCasing(const vec3_t& campos, const vec3_t& dir, const vec3_t& up, const vec3_t& side, const float fov);
    CPuddles     m_puddles;
    CDust        m_dust;
    CHaze        m_haze;
    CLitter      m_litter;
    int          m_litteractive;        ///< on/off switch
    /// Feet, projectiles, fire and wind move the leaves
    void         MoveLitter(CWorld* world, const CFrustum& frustum, const vec3_t& campos, const float dt);
    CRain        m_rain;
    float        m_rainhere;            ///< 0..1, amount of rain at the camera
    CGrime       m_grime;
    int          m_grimeactive;         ///< on/off switch
    CCoals       m_coals;
    int          m_embers;              ///< on/off switch
    CHotBarrel   m_hotbarrel;
    int          m_hotbarrelactive;     ///< on/off switch
    float        m_filmlook;            ///< 0 = off
    float        m_hurt;                ///< 0..1, the player has only a little health
    void         ReadGraphics();        ///< settings that can change during the game
    void         InitFogFlow();         ///< only if the settings want it
    int          m_fogsteps;            ///< 0 = no fog
    int          m_groundfog;           ///< on/off switch
    CFogFlow     m_fogflow;
    /// Everybody who walks moves the fog on the ground
    void         UpdateFogFlow(CWorld* world, const float height, const vec3_t& campos, const float dt);
    int          m_lampflicker;         ///< on/off switch
    int          m_movingsky;           ///< on/off switch
    int          m_zombieeyes;          ///< on/off switch
    unsigned int m_eyetexture;
    float        m_occlusion;           ///< strength of the ambient occlusion
    float        m_time;                ///< in s
    vec3_t       m_studio;              ///< light at the place of the player, reflected by the weapon
    float        m_muzzleflash;         ///< brightness
    float        m_hotair;              ///< s since the last shot with the double-barreled shotgun
    vec3_t       m_hotairpos;
    std::unique_ptr<CParticleSystem> m_flash; ///< at the end of our own barrel
    std::unique_ptr<CParticleSystem> m_trail; ///< of our own last shot
    struct impact_t
    {
        std::unique_ptr<CParticleSystem> system;
        vec3_t pos;
        float  time; ///< s, counts down
        int    victim; ///< this is blood, and the server has not sent its own yet. 0 = no
        float  blood; ///< size
    };
    std::list<impact_t> m_impacts; ///< what our own bullets have hit
    void         TakeDecal(CParticleSystem* system, const vec3_t& pos);
    float        m_ejecttime;           ///< s until the bolt is open and the empty case comes out
    uint8_t      m_ejectweapon;
    uint8_t      m_lastshots;
    float        m_specular;            ///< strength of the highlights, 0 = off

    // Crosshair
    unsigned int m_crosshair; ///< crosshair texture
    unsigned int m_crosshair_width;
    unsigned int m_crosshair_height;

    /// Symbols of the HUD
    typedef enum { ICON_HEALTH = 0, ICON_AMMO, ICON_MOLOTOV, ICON_FLARE, ICON_DEFIB, ICON_PAINKILLERS, ICON_COUNT } icon_t;
    unsigned int m_icons[ICON_COUNT];
    float        m_iconaspect[ICON_COUNT]; ///< width/height
    /// pulse: 0 = normal, 1 = larger and brighter. Returns the width
    float        DrawIcon(const icon_t icon, const float x, const float y, const float height, const float pulse=0.0f) const;
    void         DrawPickupLight(const float time, const vec3_t& color, const icon_t icon) const; ///< time: 0..1
    void         DrawPickups(const float left, const float bottom, const float size); ///< size of the text

    float        m_frametime;           ///< average in s
    float        m_maxbodies;
    std::set<int> m_hiddenbodies;       ///< object ids
    /// Bodies that are torn apart are ghosts at once. They fly on and fade out
    struct ghost_t
    {
        float  age;     ///< in s
        vec3_t vel;     ///< when it was torn apart
        vec3_t way;     ///< since then
    };
    std::map<int, ghost_t> m_ghosts;    ///< object ids
    std::set<int> m_bodies;             ///< object ids that were visible in the last frame
    /// See ghost_t
    void         UpdateGhosts(CWorld* world, const float dt);

    // HUD
    float        m_weaponlower;         ///< 0 = ready, 1 = the weapon is not visible (reload)
    int          m_bobactive;           ///< on/off switch
    float        m_bobphase;            ///< 2*PI are two steps
    float        m_bobstrength;         ///< 0 = standing, 1 = running
    float        m_bobfall;             ///< speed in the last frame
    float        m_bobdip, m_bobdipspeed; ///< after a jump
    float        m_kick, m_kickspeed;   ///< rad, the view is turned around its own axis, see UpdateKick
    float        m_hittime;             ///< show the hit marker for this time in s
    bool         m_hithead;
    float        m_down;                ///< 0..1, the camera is on the floor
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

