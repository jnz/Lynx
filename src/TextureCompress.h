#pragma once

#include <stdint.h>
#include <vector>

/*
    Texture compression (BC7, in OpenGL: BPTC). A pixel needs one byte instead of
    four on the graphics card. The drivers can do this too, but they are slower
    and the quality is different on every computer.
*/
class CTextureCompress
{
public:
    struct level_t
    {
        int width, height;
        std::vector<uint8_t> blocks; // 16 bytes for every 4x4 pixels
    };

    // The image and all smaller versions of it (mipmaps), down to 1x1.
    // channels: 3 or 4. Uses several threads
    static std::vector<level_t> Compress(const uint8_t* image, const int width, const int height, const int channels);

    // Pixels in RGBA order
    static void CompressBlock(const uint8_t pixels[16][4], uint8_t block[16]);
    static void DecompressBlock(const uint8_t block[16], uint8_t pixels[16][4]); // only the blocks of CompressBlock
};
