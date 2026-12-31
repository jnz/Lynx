#include <algorithm>
#include <math.h>
#include "lynx.h"
#include <GL/glew.h>
#include <stdio.h>
#include <vector>
#include "stb_image_aug.h"
#include "ResourceManager.h"
#include "World.h"
#include "ModelMD2.h"
#include "ModelMD5.h"
#include "Files.h"
#include "TextureCompress.h"

CResourceManager::CResourceManager(CWorld* world)
{
    // Don't call stuff from CWorld* world from here,
    // the world is not ready at this stage.
    m_world = world;
}

CResourceManager::~CResourceManager(void)
{
    Shutdown();
}

void CResourceManager::Shutdown()
{
    UnloadAllModels();
    UnloadAllTextures();
    UnloadAllSounds();
}

bool CResourceManager::IsServer() const
{
    if(m_world)
        return !m_world->IsClient();
    else
        return false;
}

void CResourceManager::Precache(const std::string filename, const resource_type_t type)
{
    switch(type)
    {
        case LYNX_RESOURCE_TYPE_TEXTURE:
            GetTexture(CLynx::GetBaseDirTexture() + filename, false);
            break;
        case LYNX_RESOURCE_TYPE_MD2:
        case LYNX_RESOURCE_TYPE_MD5:
            GetModel(CLynx::GetBaseDirModel() + filename);
            break;
        case LYNX_RESOURCE_TYPE_SOUND:
            GetSound(CLynx::GetBaseDirSound() + filename, true); // silent = true
            break;
        default:
            fprintf(stderr, "Unknown resource type in precache function\n");
            break;
    };
}

unsigned int CResourceManager::GetTexture(const std::string texname, const bool noerrormsg)
{
    if(IsServer())
        return 0;

    std::map<std::string, texture_t>::const_iterator iter;
    unsigned int texture; // opengl texture id

    iter = m_texmap.find(texname);
    if(iter == m_texmap.end())
    {
        texture_t t;
        t.path = texname;
        texture = LoadTexture(texname, &t.width, &t.height, noerrormsg);
        if(texture != 0)
        {
            t.id = texture;
            m_texmap[texname] = t;
        }
    }
    else
    {
        texture = ((*iter).second).id;
    }

    return texture;
}

bool CResourceManager::GetTextureDimension(const std::string texname,
                                           unsigned int* pwidth,
                                           unsigned int* pheight) const
{
    assert(pwidth && pheight);
    if(IsServer() || pwidth == NULL || pheight == NULL)
    {
        return 0;
    }

    std::map<std::string, texture_t>::const_iterator iter;

    iter = m_texmap.find(texname);
    if(iter == m_texmap.end())
    {
        *pwidth = 0;
        *pheight = 0;
        fprintf(stderr,
                "GetTextureDimension: Texture not loaded: %s\n",
                texname.c_str());
        return false;
    }
    else
    {
        *pwidth = ((*iter).second).width;
        *pheight = ((*iter).second).height;
        return true;
    }
}

// Free the result with stbi_image_free
static uint8_t* LoadPixels(const std::string& path, int* width, int* height, int* channels, const int wanted)
{
    const CFile file(path);
    if(!file.IsOpen() || file.GetSize() == 0 || file.GetSize() > INT_MAX)
        return NULL;
    return stbi_load_from_memory(file.GetData(), (int)file.GetSize(), width, height, channels, wanted);
}

// Less memory on the graphics card. Small pictures are not worth it
static bool IsCompressed(const int width, const int height)
{
    if(width*height < 256*256 || !CLynx::cfg.GetVarAsInt("texturecompression", 1))
        return false;
    static bool warned = false;
    if(!GLEW_ARB_texture_compression_bptc && !warned)
    {
        fprintf(stderr, "No texture compression (BPTC) on this graphics card\n");
        warned = true;
    }
    return GLEW_ARB_texture_compression_bptc;
}

// Upload a RGB or RGBA image, bottom row first
static unsigned int CreateTexture(const uint8_t* image, const int width, const int height, const int channels)
{
    unsigned int tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    if(channels == 3 && IsCompressed(width, height)) // transparent pictures have hard edges, and there are only a few
    {
        const std::vector<CTextureCompress::level_t> levels = CTextureCompress::Compress(image, width, height, channels);
        for(size_t i=0;i<levels.size();i++)
            glCompressedTexImage2D(GL_TEXTURE_2D, (GLint)i, GL_COMPRESSED_RGBA_BPTC_UNORM_ARB,
                                   levels[i].width, levels[i].height, 0,
                                   (GLsizei)levels[i].blocks.size(), levels[i].blocks.data());
    }
    else
    {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1); // the rows are not aligned
        glTexImage2D(GL_TEXTURE_2D, 0,
                     (channels == 4) ? GL_RGBA8 : GL_RGB8,
                     width, height, 0,
                     (channels == 4) ? GL_RGBA : GL_RGB,
                     GL_UNSIGNED_BYTE, image);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    if(GLEW_EXT_texture_filter_anisotropic) // sharp textures at a flat angle
    {
        float maxanisotropy = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxanisotropy);
        const float anisotropy = (float)CLynx::cfg.GetVarAsInt("anisotropy", 16);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT,
                        std::max(1.0f, std::min(anisotropy, maxanisotropy)));
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);

    return tex;
}

// Average of the pixels in a square with the size 2*radius+1. The image is tiled.
static void BoxBlur(std::vector<float>& image, const int width, const int height, const int radius)
{
    std::vector<float> tmp(image.size());
    const float scale = 1.0f/(2*radius + 1);
    for(int y=0;y<height;y++)
    {
        const float* src = &image[y*width];
        float sum = 0.0f;
        for(int i=-radius;i<=radius;i++)
            sum += src[(i + radius*width) % width];
        for(int x=0;x<width;x++)
        {
            tmp[y*width + x] = sum*scale;
            sum += src[(x + radius + 1) % width] - src[(x - radius + radius*width) % width];
        }
    }
    for(int x=0;x<width;x++)
    {
        float sum = 0.0f;
        for(int i=-radius;i<=radius;i++)
            sum += tmp[((i + radius*height) % height)*width + x];
        for(int y=0;y<height;y++)
        {
            image[y*width + x] = sum*scale;
            sum += tmp[((y + radius + 1) % height)*width + x] -
                   tmp[((y - radius + radius*height) % height)*width + x];
        }
    }
}

// Linear interpolation between the pixels of a tiled image
static float SampleTiled(const std::vector<float>& image, const int width, const int height,
                         const float x, const float y)
{
    const int x0 = (int)x % width, x1 = (x0 + 1) % width;
    const int y0 = (int)y % height, y1 = (y0 + 1) % height;
    const float fx = x - floorf(x), fy = y - floorf(y);
    return (image[y0*width + x0]*(1.0f-fx) + image[y0*width + x1]*fx)*(1.0f-fy) +
           (image[y1*width + x0]*(1.0f-fx) + image[y1*width + x1]*fx)*fy;
}

unsigned int CResourceManager::GetGeneratedNormalMap(const std::string texname, const float strength,
                                                     const bool adddetail)
{
    if(IsServer() || !CLynx::cfg.GetVarAsInt("normalmaps", 1))
        return 0;

    const std::string key = texname + "|normal";
    std::map<std::string, texture_t>::const_iterator iter = m_texmap.find(key);
    if(iter != m_texmap.end())
        return iter->second.id;

    int width, height, channels;
    uint8_t* data = LoadPixels(texname, &width, &height, &channels, 3);
    if(!data)
        return 0;

    std::vector<float> bright(width*height);
    for(int y=0;y<height;y++) // OpenGL expects the bottom row first
    {
        const uint8_t* src = data + (height-1-y)*width*3;
        for(int x=0;x<width;x++, src+=3)
            bright[y*width + x] = (0.30f*src[0] + 0.59f*src[1] + 0.11f*src[2]) / 255.0f;
    }
    stbi_image_free(data);

    // The slope is the sum of small details and of larger shapes
    static const struct { int step; float weight; } scales[] = { {1, 1.0f}, {3, 2.0f}, {7, 2.5f} };
    std::vector<float> dx(width*height), dy(width*height);
    for(const auto& scale : scales)
    {
        const int d = scale.step;
        std::vector<float> h(bright);
        BoxBlur(h, width, height, d);
        for(int y=0;y<height;y++)
        {
            const float* row = &h[y*width];
            const float* above = &h[((y + d) % height)*width];
            const float* below = &h[((y - d + d*height) % height)*width];
            for(int x=0;x<width;x++)
            {
                dx[y*width + x] += scale.weight*(row[(x + d) % width] - row[(x - d + d*width) % width]);
                dy[y*width + x] += scale.weight*(above[x] - below[x]);
            }
        }
    }

    // In a small texture the slopes are far apart
    const float scale = strength * std::min(1.0f, std::max(width, height)/512.0f);
    float average = 0.0f;
    for(int i=0;i<width*height;i++)
    {
        dx[i] *= scale;
        dy[i] *= scale;
        average += fabsf(dx[i]) + fabsf(dy[i]);
    }
    average /= width*height;

    const float detail = 1.0f - average/0.25f; // <= 0: the texture has enough structure
    int dw, dh;
    uint8_t* standard = NULL;
    if(adddetail && detail > 0.0f)
        standard = LoadPixels(CLynx::GetBaseDirTexture() + "normal.jpg", &dw, &dh, &channels, 3);
    if(standard)
    {
        // The result needs the resolution of the larger image
        const int w = std::max(width, dw), h = std::max(height, dh);
        std::vector<float> newdx(w*h), newdy(w*h);
        for(int y=0;y<h;y++)
        {
            for(int x=0;x<w;x++)
            {
                const uint8_t* n = &standard[((dh - 1 - y*dh/h)*dw + x*dw/w)*3];
                const float nz = std::max(n[2] - 127.5f, 20.0f);
                newdx[y*w + x] = SampleTiled(dx, width, height, (float)x*width/w, (float)y*height/h) -
                                 detail*(n[0] - 127.5f)/nz;
                newdy[y*w + x] = SampleTiled(dy, width, height, (float)x*width/w, (float)y*height/h) -
                                 detail*(n[1] - 127.5f)/nz;
            }
        }
        stbi_image_free(standard);
        dx.swap(newdx);
        dy.swap(newdy);
        width = w;
        height = h;
    }

    std::vector<uint8_t> image(width*height*3);
    for(int i=0;i<width*height;i++)
    {
        const vec3_t n = vec3_t(-dx[i], -dy[i], 1.0f).Normalized();
        image[i*3 + 0] = (uint8_t)(n.x*127.0f + 128.0f);
        image[i*3 + 1] = (uint8_t)(n.y*127.0f + 128.0f);
        image[i*3 + 2] = (uint8_t)(n.z*127.0f + 128.0f);
    }

    texture_t t;
    t.path = key;
    t.width = width;
    t.height = height;
    t.id = CreateTexture(&image[0], width, height, 3);
    m_texmap[key] = t;
    return t.id;
}

unsigned int CResourceManager::GetTextureArray(const std::string& name, const std::vector<std::string>& files)
{
    if(IsServer() || files.empty())
        return 0;

    std::map<std::string, texture_t>::const_iterator iter = m_texmap.find(name);
    if(iter != m_texmap.end())
        return iter->second.id;

    texture_t t;
    t.path = name;
    t.id = 0; // remember a failure too
    std::vector<uint8_t> image;
    int size = 0;
    for(const std::string& file : files)
    {
        int width, height, channels;
        uint8_t* data = LoadPixels(file, &width, &height, &channels, 4);
        const bool ok = data && width == height && (size == 0 || size == width);
        if(ok)
        {
            size = width;
            for(int y=size-1;y>=0;y--) // OpenGL expects the bottom row first
                image.insert(image.end(), data + 4*y*size, data + 4*(y + 1)*size);
        }
        else
            fprintf(stderr, "Texture array: failed to load %s\n", file.c_str());
        stbi_image_free(data);
        if(!ok)
        {
            m_texmap[name] = t;
            return 0;
        }
    }

    t.width = t.height = size;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D_ARRAY, t.id);
    if(IsCompressed(size, size))
    {
        std::vector<std::vector<CTextureCompress::level_t>> layers;
        for(size_t i=0;i<files.size();i++)
            layers.push_back(CTextureCompress::Compress(&image[i*size*size*4], size, size, 4));
        for(size_t i=0;i<layers[0].size();i++)
        {
            std::vector<uint8_t> blocks; // of all layers
            for(const auto& layer : layers)
                blocks.insert(blocks.end(), layer[i].blocks.begin(), layer[i].blocks.end());
            glCompressedTexImage3D(GL_TEXTURE_2D_ARRAY, (GLint)i, GL_COMPRESSED_RGBA_BPTC_UNORM_ARB,
                                   layers[0][i].width, layers[0][i].height, (GLsizei)layers.size(), 0,
                                   (GLsizei)blocks.size(), blocks.data());
        }
    }
    else
    {
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, size, size, (int)files.size(), 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, image.data());
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    }
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    m_texmap[name] = t;
    return t.id;
}

unsigned int CResourceManager::GetFlatNormalMap()
{
    if(IsServer())
        return 0;

    const std::string key = "|flatnormal";
    std::map<std::string, texture_t>::const_iterator iter = m_texmap.find(key);
    if(iter != m_texmap.end())
        return iter->second.id;

    const uint8_t image[3] = { 128, 128, 255 };
    texture_t t;
    t.path = key;
    t.width = t.height = 1;
    t.id = CreateTexture(image, 1, 1, 3);
    m_texmap[key] = t;
    return t.id;
}

void CResourceManager::UnloadAllTextures()
{
    std::map<std::string, texture_t>::iterator iter;

    for(iter=m_texmap.begin();iter!=m_texmap.end();iter++)
        glDeleteTextures(1, &(((*iter).second).id));
    m_texmap.clear();
}

CModel* CResourceManager::GetModel(std::string mdlname)
{
    std::map<std::string, CModel*>::iterator iter;
    CModel* model;

    if(IsServer())
        return NULL;

    iter = m_modelmap.find(mdlname);
    if(iter == m_modelmap.end())
    {
        if(mdlname.find(".md5") != std::string::npos)
        {
            model = new CModelMD5();
        }
        else if(mdlname.find(".md2") != std::string::npos)
        {
            model = new CModelMD2();
        }
        else
        {
            assert(0); // unknown file extension
            return NULL;
        }

        if(model->Load((char*)mdlname.c_str(), this, !IsServer()))
        {
            m_modelmap[mdlname] = model;
        }
        else
        {
            fprintf(stderr, "Failed to load model: %s\n", mdlname.c_str());
            delete model;
            model = NULL;
        }
    }
    else
    {
        model = (*iter).second;
    }

    return model;
}

void CResourceManager::AddModel(const std::string& mdlname, CModel* model)
{
    assert(model && m_modelmap.count(mdlname) == 0);
    m_modelmap[mdlname] = model;
}

void CResourceManager::UnloadAllModels()
{
    std::map<std::string, CModel*>::iterator iter;

    for(iter=m_modelmap.begin();iter!=m_modelmap.end();iter++)
        delete (*iter).second;
    m_modelmap.clear();
}

CSound* CResourceManager::GetSound(const std::string sndname, const bool silent)
{
    if(IsServer())
        return NULL;

    std::map<std::string, CSound*>::iterator iter;
    CSound* sound;

    iter = m_soundmap.find(sndname);
    if(iter == m_soundmap.end())
    {
        sound = new CSound();
        // Own recordings that are not part of the repository, see sources.txt
        const std::string dir = CLynx::GetBaseDirSound();
        std::string path = sndname;
        if(sndname.compare(0, dir.length(), dir) == 0)
        {
            const std::string own = dir + "private/" + sndname.substr(dir.length());
            if(CFiles::Exists(own))
                path = own;
        }
        if(sound->Load(path))
        {
            if(!silent)
                fprintf(stderr, "Loaded sound: %s\n", sndname.c_str());
            m_soundmap[sndname] = sound;
        }
        else
        {
            fprintf(stderr, "Failed to load sound: %s\n", sndname.c_str());
            delete sound;
            sound = NULL;
        }
    }
    else
    {
        sound = (*iter).second;
    }

    return sound;
}

void CResourceManager::UnloadAllSounds()
{
    std::map<std::string, CSound*>::iterator iter;

    for(iter=m_soundmap.begin();iter!=m_soundmap.end();iter++)
        delete (*iter).second;
    m_soundmap.clear();
}

unsigned int CResourceManager::LoadTexture(const std::string path,
                                           unsigned int* pwidth,
                                           unsigned int* pheight,
                                           const bool noerrormsg)
{
    int width = 0;
    int height = 0;
    int channels = 0;

    if(pwidth)
        *pwidth = 0;
    if(pheight)
        *pheight = 0;

    uint8_t* data = LoadPixels(path, &width, &height, &channels, 0);
    if(data && channels < 3) // grayscale image
    {
        const int rgbchannels = (channels == 2) ? 4 : 3;
        stbi_image_free(data);
        data = LoadPixels(path, &width, &height, &channels, rgbchannels);
        channels = rgbchannels;
    }
    if(!data)
    {
        if(!noerrormsg)
            fprintf(stderr, "Failed to load texture: %s (%s)\n",
                    path.c_str(),
                    CFiles::Exists(path) ? stbi_failure_reason() : "file not found");
        return 0;
    }

    // OpenGL expects the bottom row first.
    // The colors are scaled from 0..255 to 16..235. SOIL did this in the
    // past, so without it the game would look different (more contrast).
    const int stride = width*channels;
    std::vector<uint8_t> image(stride*height);
    for(int y=0;y<height;y++)
    {
        const uint8_t* src = data + (height-1-y)*stride;
        uint8_t* dst = &image[y*stride];
        for(int x=0;x<stride;x++)
        {
            const bool alpha = (channels == 4) && (x%4 == 3);
            dst[x] = alpha ? src[x] : (uint8_t)(15.501f + src[x]*219.998f/255.0f);
        }
    }
    stbi_image_free(data);

    const unsigned int tex = CreateTexture(&image[0], width, height, channels);

    if(pwidth)
        *pwidth = width;
    if(pheight)
        *pheight = height;

    return tex;
}
