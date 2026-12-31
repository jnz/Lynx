#pragma once

#include <string>
#include <map>
#include <vector>
#include "lynx.h"
class CResourceManager;
#include "Model.h"
#include "Sound.h"

class CWorld;

/// A loaded texture
struct texture_t
{
    unsigned int id; ///< OpenGL texture id
    unsigned int width; ///< width in pixel
    unsigned int height; ///< height in pixel
    std::string path; ///< file path
};

/// Type of a file for CResourceManager::Precache
typedef enum
{
    LYNX_RESOURCE_TYPE_TEXTURE,
    LYNX_RESOURCE_TYPE_MD5,
    LYNX_RESOURCE_TYPE_MD2,
    LYNX_RESOURCE_TYPE_SOUND
} resource_type_t;

/// Loads textures, models and sounds. Everything is loaded once and stays in memory
/// until Shutdown, the second call for the same file is fast. A server does not need
/// them, there all functions return 0 or NULL.
class CResourceManager
{
public:
    /// world: to know if this is a server. NULL = client, e.g. for the menu
    CResourceManager(CWorld* world);
    ~CResourceManager(void);

    void Precache(const std::string filename, const resource_type_t type); ///< just try to precache a resource for later use
    void Shutdown(); ///< unload everything

    /// OpenGL ID of a texture, it is loaded if necessary. 0 = failed
    /// @param texname     path of the file: jpg, png or tga
    /// @param noerrormsg  a missing file is not an error
    unsigned int GetTexture(const std::string texname, const bool noerrormsg=false);
    /// Normal map for a texture that doesn't have one. It is calculated from the
    /// brightness of the texture: dark parts are deep. Returns 0 if this is not
    /// possible or switched off ("normalmaps 0").
    /// adddetail: textures with only a few details get the structure of the
    /// standard normal map, too.
    unsigned int GetGeneratedNormalMap(const std::string texname, const float strength=1.0f,
                                       const bool adddetail=false);
    /// Square pictures of the same size, one layer (GL_TEXTURE_2D_ARRAY) for each file.
    /// Returns 0 if a file is missing
    unsigned int GetTextureArray(const std::string& name, const std::vector<std::string>& files);
    unsigned int GetFlatNormalMap(); ///< no structure at all
    /// All texture IDs are invalid after this
    void UnloadAllTextures();

    /// Size of a texture that is already loaded, in pixel. false: it is not loaded
    bool GetTextureDimension(const std::string texname,
                             unsigned int* pwidth,
                             unsigned int* pheight) const;

    /// Model from an .md5mesh or .md2 file. NULL = failed. Don't delete it
    CModel* GetModel(std::string mdlname);
    /// All pointers from GetModel are invalid after this
    void UnloadAllModels();
    /// GetModel returns this one, it belongs to the resource manager now. For tests without a graphics card
    void AddModel(const std::string& mdlname, CModel* model);

    CSound* GetSound(const std::string sndname, const bool silent=false); ///< silent: no output if loading works
    /// All pointers from GetSound are invalid after this
    void UnloadAllSounds();

    /// There is no window and no audio device
    bool IsServer() const;

private:
    /// Load a file without a look at m_texmap
    unsigned int LoadTexture(const std::string path,
                             unsigned int* pwidth,
                             unsigned int* pheight,
                             const bool noerrormsg=false);

    std::map<std::string, texture_t> m_texmap;
    std::map<std::string, CModel*> m_modelmap;
    std::map<std::string, CSound*> m_soundmap;

    CWorld* m_world;

    // Rule of three
    CResourceManager(const CResourceManager&);
    CResourceManager& operator=(const CResourceManager&);
};

