#pragma once

#include <assert.h>
#include <string>       // Default String Type for Lynx
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <limits.h>
#include <stdint.h>

#include "Config.h"     // Lynx config system

#define LYNX_TITLE      "Lynx"
#define LYNX_MAJOR      0
#define LYNX_MINOR      2

/// Delete an object and set the pointer to NULL
#define SAFE_RELEASE(x) if((x)) { delete (x); (x) = NULL; }
/// The same for new[]
#define SAFE_RELEASE_ARRAY(x) if((x)) { delete[] (x); (x) = NULL; }

/// Small helper functions and the global settings. All paths are relative to the
/// game folder and use '/'.
class CLynx
{
public:
    /// Angle in degree -> the same angle from 0 to 360
    static float AngleMod(float a);

    /// Folder of the game data
    static std::string GetBaseDir() { return "baselynx/"; }
    /// Levels (.lbsp)
    static std::string GetBaseDirLevel() { return "baselynx/level/"; }
    /// Models (.md5mesh, .md2)
    static std::string GetBaseDirModel() { return "baselynx/model/"; }
    /// Shaders and textures of effects
    static std::string GetBaseDirFX() { return "baselynx/fx/"; }
    /// Sounds (.ogg)
    static std::string GetBaseDirSound() { return "baselynx/sound/"; }
    /// Textures of the levels
    static std::string GetBaseDirTexture() { return "baselynx/texture/"; }
    static std::string GetBaseDirMaterial() { return "baselynx/material/"; } ///< PBR materials
    /// Pictures of the menu
    static std::string GetBaseDirMenu() { return "baselynx/menu/"; }

    /// "a/b.txt" -> "a/b"
    static std::string StripFileExtension(std::string path);
    /// "a/b.txt" -> ".txt", with the dot. "" if there is none
    static std::string GetFileExtension(std::string path);
    /// "a/b.txt", "jpg" -> "a/b.jpg", newext without the dot
    static std::string ChangeFileExtension(std::string path, std::string newext);
    /// "a/b.txt" -> "a/", with the slash. A path without a slash is not changed
    static std::string GetDirectory(std::string path);
    /// "a/b.txt" -> "b.txt"
    static std::string GetFilename(std::string path);

    /// precision: number of significant digits
    static std::string FloatToString(float f, int precision);
    /// Can this number be written as text?
    static bool        IsFloat(float f);

    static float randf() { return (rand()%20000)*0.0001f-1.0f; } ///< random number from -1 to 1
    static float randfabs() { return (rand()%10000)*0.0001f; } ///< random number from 0 to 1

    /// Random integer, min and max are possible too
    static int random(int min, int max);
    static std::string GetRandNumInStr(const char* str, unsigned int maxnumber); ///< replace %i in string with number from 1 - maxnumber, e.g. "gib%i.ogg"

    static CConfig cfg; ///< global static config system

    static std::string ReadCompleteFile(const std::string& path); ///< read a complete file and return it as a string
};

/// Access to the bits of a float
union intfloat_u
{
    unsigned int ui;
    int i;
    float f;
};
