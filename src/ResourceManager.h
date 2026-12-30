#pragma once

#include <string>
#include <map>
#include <vector>
#include "lynx.h"
class CResourceManager;
#include "Model.h"
#include "Sound.h"

class CWorld;

struct texture_t
{
    unsigned int id; // OpenGL texture id
    unsigned int width; // width in pixel
    unsigned int height; // height in pixel
    std::string path; // file path
};

typedef enum
{
    LYNX_RESOURCE_TYPE_TEXTURE,
    LYNX_RESOURCE_TYPE_MD5,
    LYNX_RESOURCE_TYPE_MD2,
    LYNX_RESOURCE_TYPE_SOUND
} resource_type_t;

class CResourceManager
{
public:
    CResourceManager(CWorld* world);
    ~CResourceManager(void);

    void Precache(const std::string filename, const resource_type_t type); // just try to precache a resource for later use
    void Shutdown(); // unload everything

    unsigned int GetTexture(const std::string texname, const bool noerrormsg=false);
    // Normal map for a texture that doesn't have one. It is calculated from the
    // brightness of the texture: dark parts are deep. Returns 0 if this is not
    // possible or switched off ("normalmaps 0").
    // adddetail: textures with only a few details get the structure of the
    // standard normal map, too.
    unsigned int GetGeneratedNormalMap(const std::string texname, const float strength=1.0f,
                                       const bool adddetail=false);
    // Square pictures of the same size, one layer (GL_TEXTURE_2D_ARRAY) for each file.
    // Returns 0 if a file is missing
    unsigned int GetTextureArray(const std::string& name, const std::vector<std::string>& files);
    unsigned int GetFlatNormalMap(); // no structure at all
    void UnloadAllTextures();

    bool GetTextureDimension(const std::string texname,
                             unsigned int* pwidth,
                             unsigned int* pheight) const;

    CModel* GetModel(std::string mdlname);
    void UnloadAllModels();

    CSound* GetSound(const std::string sndname, const bool silent=false); // silent: no output if loading works
    void UnloadAllSounds();

    bool IsServer() const;

private:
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

