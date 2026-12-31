#pragma once

#include "math/vec3.h"
class CModel;
#include "ResourceManager.h"

typedef int16_t animation_t;         ///< animation id
enum
{
    /// if you change the order here, change the
    /// animation registry in Model.cpp too.
    /// if you forget, an assertion error will remind you.
    ANIMATION_NONE = 0,
    ANIMATION_IDLE,
    ANIMATION_RUN,
    ANIMATION_ATTACK,
    ANIMATION_FIRE,
    ANIMATION_RELOAD,
    ANIMATION_RAISE,
    ANIMATION_DEATH, ///< falls on the back
    ANIMATION_DEATH_FRONT, ///< on the face
    ANIMATION_IDLE_PISTOL, ///< a player with a small weapon
    ANIMATION_RUN_PISTOL,
    ANIMATION_FIRE_EMPTY, ///< the last shot of a magazine
    ANIMATION_RELOAD_EMPTY,
    ANIMATION_COUNT ///< make this the last item
};

/// Animation state of one object. The model itself (CModel) is shared by many objects
struct model_state_t
{
    model_state_t()
    {
        curr_frame = 0;
        next_frame = 1;
        animation = ANIMATION_NONE;
        time = 0.0f;
        play_count = 0;
    }
    virtual ~model_state_t(){}
    // abstract base struct

    int curr_frame; ///< the model is between this frame ...
    int next_frame; ///< ... and this one
    animation_t animation; ///< animation id
    float time; ///< from 0.0 s to num_frames/framerate
    int play_count; ///< how many times is the current animation played
};

struct render_pass_t;
class matrix_t;

/// Model Interface
class CModel
{
public:
    CModel();
    virtual ~CModel();

    /// Load the model with its animations.
    /// @param path         path of the file
    /// @param resman       loads the textures
    /// @param loadtexture  false: only the geometry
    /// @return false if the file is missing or invalid
    virtual bool    Load(const char *path, CResourceManager* resman, bool loadtexture=true) = 0;
    /// Free everything
    virtual void    Unload() = 0;

    /// Draw the model. modelview: model to camera space
    virtual void    Render(const model_state_t* state, const render_pass_t& pass, const matrix_t& modelview) = 0;
    virtual void    RenderNormals(const model_state_t* state, const matrix_t& mvp) = 0; ///< debug
    /// Next step of the animation, dt in s. Has to be called every frame
    virtual void    Animate(model_state_t* state, const float dt) const = 0;
    /// Start an animation. Nothing happens if it is already the current one
    virtual void    SetAnimation(model_state_t* state, const animation_t animation) const = 0;
    /// Length of the animation in s
    virtual float   GetAnimationTime(const animation_t animation) const = 0;
    /// Does the model have this animation?
    virtual bool    HasAnimation(const animation_t animation) const = 0;
    /// Speed of an object, for that the animation was made. 0 = does not matter
    virtual float   GetMoveSpeed(const animation_t animation) const { return 0.0f; }

    /// Position in the current animation in s. Seek only works for animations without a loop
    virtual float   GetTime(const model_state_t* state) const { return 0.0f; }
    /// See GetTime
    virtual void    Seek(model_state_t* state, const float time) const {}

    /// Radius of the model, to test if it is visible
    virtual float   GetSphere() const = 0;

    /// "run" -> ANIMATION_RUN
    static animation_t GetAnimationFromString(const std::string& animation_name);
    /// ANIMATION_RUN -> "run"
    static std::string GetStringFromAnimation(const animation_t animation);
    static animation_t GetNextAnimation(const animation_t animation); ///< NONE: stop at the last frame
};

