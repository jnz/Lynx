#pragma once

#include <string>

// Everything the player can change in the menu. The changes are stored in
// settings.cfg, which is read after game.cfg.
typedef enum
{
    ACTION_FORWARD = 0,
    ACTION_BACK,
    ACTION_LEFT,
    ACTION_RIGHT,
    ACTION_JUMP,
    ACTION_FIRE,
    ACTION_ZOOM,
    ACTION_RELOAD,
    ACTION_FLASHLIGHT,
    ACTION_SCORES,
    ACTION_CHAT,
    ACTION_THROW1, // the order of throw_type_t
    ACTION_THROW2,
    ACTION_USE,    // hold it to revive somebody
    ACTION_WEAPON1, // the order of weapon_type_t
    ACTION_WEAPON8 = ACTION_WEAPON1 + 7,
    ACTION_SIDEARM, // pistol and back
    ACTION_NEXTWEAPON,
    ACTION_PREVWEAPON,
    ACTION_COUNT
} action_t;

// The setting "blood". Only the client knows it, everybody has the own one
typedef enum
{
    BLOOD_NONE = 0,
    BLOOD_REDUCED,
    BLOOD_NORMAL
} blood_t;

// The line "Graphics" in the menu. There is no variable for it: it changes volumetricfog,
// antialiasing and ambientocclusion
typedef enum
{
    GRAPHICS_LOW = 0,
    GRAPHICS_MEDIUM,
    GRAPHICS_HIGH,
    GRAPHICS_COUNT,
    GRAPHICS_CUSTOM = GRAPHICS_COUNT // other values in game.cfg
} graphics_t;

class CSettings
{
public:
    static void        Load(); // read settings.cfg and the keys. Call this after game.cfg
    static void        Set(const std::string& name, const std::string& value); // and save it

    static blood_t     GetBlood();
    static graphics_t  GetGraphics();
    static void        SetGraphics(const graphics_t graphics); // see CRenderer::UpdateGraphics
    static std::string GetPlayerName(); // never empty, the server needs a name

    // Keys: a SDL scancode, or KEY_MOUSE + number of the mouse button. 0 = none
    static const int   KEY_MOUSE = 1000;
    static const int   KEY_WHEELUP = KEY_MOUSE + 30; // the wheel is a button that is down for one frame
    static const int   KEY_WHEELDOWN = KEY_MOUSE + 31;
    static void        UpdateKeys(); // use the config variables bind_*
    static int         GetKey(const action_t action);
    static void        SetKey(const action_t action, const int key); // the key is taken away from other actions
    static void        ResetKeys();
    static bool        IsReserved(const int key); // menu, console, screenshot and quit
    static bool        IsBound(const int key); // is it used by an action?
    static const char* GetLabel(const action_t action);
    static std::string GetKeyName(const int key); // as printed on the keyboard, UTF-8

    // 0 = up, 1 = down, > 1 = down and repeated by the keyboard
    static int         GetState(const action_t action);
};
