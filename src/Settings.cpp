#include <stdio.h>
#include <algorithm>
#include <iterator>
#include <set>
#include <SDL3/SDL.h>
#include "lynx.h"
#include "lynxsys.h"
#include "Settings.h"

#define SETTINGS_FILE       "settings.cfg"

struct actioninfo_t
{
    const char* var;
    const char* label;
    const char* key; // default
};

static const actioninfo_t g_actions[] =
{
    { "bind_forward",    "Forward",         "W" },
    { "bind_back",       "Back",            "S" },
    { "bind_left",       "Left",            "A" },
    { "bind_right",      "Right",           "D" },
    { "bind_jump",       "Jump",            "Space" },
    { "bind_fire",       "Fire",            "mouse1" },
    { "bind_zoom",       "Aim, Zoom",       "mouse3" },
    { "bind_reload",     "Reload",          "R" },
    { "bind_flashlight", "Flashlight",      "L" },
    { "bind_scores",     "Scoreboard",      "Tab" },
    { "bind_chat",       "Chat",            "T" },
    { "bind_molotov",    "Molotov",         "G" },
    { "bind_flare",      "Flare",           "F" },
    { "bind_use",        "Use, Revive",     "E" },
    { "bind_weapon1",    "Pistol",          "1" },
    { "bind_weapon2",    "MP5",             "2" },
    { "bind_weapon3",    "Shotgun",         "3" },
    { "bind_weapon4",    "Double Shotgun",  "4" },
    { "bind_weapon5",    "Rocket Launcher", "5" },
    { "bind_weapon6",    "Sniper Rifle",    "6" },
    { "bind_weapon7",    "K98",             "7" },
    { "bind_weapon8",    "Grenade Launcher", "8" },
    { "bind_sidearm",    "Pistol and back", "Left Ctrl" },
    { "bind_nextweapon", "Next weapon",     "wheeldown" },
    { "bind_prevweapon", "Previous weapon", "wheelup" }
};
static_assert(sizeof(g_actions)/sizeof(g_actions[0]) == ACTION_COUNT, "action table is not complete");

static int g_keys[ACTION_COUNT];
static std::set<std::string> g_changed; // only these are in the file, for the others game.cfg still counts

static int ParseKey(const std::string& name)
{
    int code;
    if(name == "wheelup")
        return CSettings::KEY_WHEELUP;
    if(name == "wheeldown")
        return CSettings::KEY_WHEELDOWN;
    if(sscanf(name.c_str(), "mouse%d", &code) == 1 && code >= 1 && code <= 5)
        return CSettings::KEY_MOUSE + code;
    if(sscanf(name.c_str(), "key%d", &code) == 1 && code > 0 && code < SDL_SCANCODE_COUNT)
        return code;
    return (int)SDL_GetScancodeFromName(name.c_str()); // 0 = unknown
}

static std::string KeyToString(const int key)
{
    if(key == 0)
        return "none";
    if(key == CSettings::KEY_WHEELUP)
        return "wheelup";
    if(key == CSettings::KEY_WHEELDOWN)
        return "wheeldown";
    if(key > CSettings::KEY_MOUSE)
        return "mouse" + std::to_string(key - CSettings::KEY_MOUSE);
    // Not every name survives the config file, # is a comment
    const std::string name = SDL_GetScancodeName((SDL_Scancode)key);
    if(name.empty() || name.find_first_of("#\"") != std::string::npos || ParseKey(name) != key)
        return "key" + std::to_string(key);
    return name;
}

void CSettings::Load()
{
    FILE* f = fopen(SETTINGS_FILE, "rb");
    if(f)
    {
        char buff[1024], name[1024];
        while(fgets(buff, sizeof(buff), f))
            if(buff[0] != '#' && sscanf(buff, "%1023s", name) == 1)
                g_changed.insert(name);
        fclose(f);
        CLynx::cfg.AddFile(SETTINGS_FILE);
    }
    UpdateKeys();
}

static void Save()
{
    FILE* f = fopen(SETTINGS_FILE, "wb");
    if(!f)
    {
        fprintf(stderr, "Failed to write %s\n", SETTINGS_FILE);
        return;
    }
    fprintf(f, "# Written by the settings menu. These values replace the ones from game.cfg\n");
    for(const std::string& name : g_changed)
        fprintf(f, "%s \"%s\"\n", name.c_str(), CLynx::cfg.GetVarAsStr(name, "").c_str());
    fclose(f);
}

void CSettings::Set(const std::string& name, const std::string& value)
{
    CLynx::cfg.AddLine(name + " \"" + value + "\"");
    g_changed.insert(name);
    Save();
}

blood_t CSettings::GetBlood()
{
    return (blood_t)std::max((int)BLOOD_NONE, std::min(CLynx::cfg.GetVarAsInt("blood", BLOOD_NORMAL, true), (int)BLOOD_NORMAL));
}

// The values for low, medium and high
static const struct { const char* var; int values[GRAPHICS_COUNT]; } g_graphics[] =
{
    { "volumetricfog",    { 0, 1, 2 } },
    { "antialiasing",     { 0, 2, 4 } },
    { "ambientocclusion", { 0, 1, 1 } }
};

graphics_t CSettings::GetGraphics()
{
    for(int i=0;i<GRAPHICS_COUNT;i++)
        if(std::all_of(std::begin(g_graphics), std::end(g_graphics), [i](const auto& setting) {
            return CLynx::cfg.GetVarAsInt(setting.var, setting.values[GRAPHICS_HIGH]) == setting.values[i]; }))
            return (graphics_t)i;
    return GRAPHICS_CUSTOM;
}

void CSettings::SetGraphics(const graphics_t graphics)
{
    if(graphics < 0 || graphics >= GRAPHICS_COUNT)
        return;
    for(const auto& setting : g_graphics)
        Set(setting.var, std::to_string(setting.values[graphics]));
}

std::string CSettings::GetPlayerName()
{
    const std::string name = CLynx::cfg.GetVarAsStr("playername", "");
    return name.find_first_not_of(' ') == std::string::npos ? "Player" : name;
}

void CSettings::UpdateKeys()
{
    for(int i=0;i<ACTION_COUNT;i++)
        g_keys[i] = ParseKey(CLynx::cfg.GetVarAsStr(g_actions[i].var, g_actions[i].key));
}

int CSettings::GetKey(const action_t action)
{
    return g_keys[action];
}

void CSettings::SetKey(const action_t action, const int key)
{
    for(int i=0;i<ACTION_COUNT;i++)
        if(i != action && key != 0 && g_keys[i] == key)
            Set(g_actions[i].var, "none");
    Set(g_actions[action].var, KeyToString(key));
    UpdateKeys();
}

void CSettings::ResetKeys()
{
    for(const actioninfo_t& action : g_actions)
        Set(action.var, action.key);
    UpdateKeys();
}

bool CSettings::IsReserved(const int key)
{
    return (key > KEY_MOUSE + 5 && key != KEY_WHEELUP && key != KEY_WHEELDOWN) || // mouse with a lot of buttons
           key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_GRAVE || key == SDL_SCANCODE_F1 || key == SDL_SCANCODE_F10 ||
           key == SDL_SCANCODE_F12;
}

bool CSettings::IsBound(const int key)
{
    return std::find(g_keys, g_keys + ACTION_COUNT, key) != g_keys + ACTION_COUNT;
}

const char* CSettings::GetLabel(const action_t action)
{
    return g_actions[action].label;
}

std::string CSettings::GetKeyName(const int key)
{
    static const char* mouse[] = { "Left mouse button", "Middle mouse button", "Right mouse button",
                                   "Mouse button 4", "Mouse button 5" };
    if(key == 0)
        return "-";
    if(key == KEY_WHEELUP)
        return "Wheel up";
    if(key == KEY_WHEELDOWN)
        return "Wheel down";
    if(key > KEY_MOUSE)
        return mouse[key - KEY_MOUSE - 1];
    const std::string name = SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)key, SDL_KMOD_NONE, false));
    return name.empty() ? KeyToString(key) : name;
}

int CSettings::GetState(const action_t action)
{
    const int key = g_keys[action];
    if(key == 0)
        return 0;
    if(key > KEY_MOUSE)
        return CLynxSys::MouseDown(key - KEY_MOUSE) ? 1 : 0;
    return CLynxSys::GetKeyState()[key];
}
