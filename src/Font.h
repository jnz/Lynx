#pragma once

#include <string>
#include "math/vec3.h"

class CResourceManager;

#define FONT_CHAR_COUNT     224 ///< Latin-1 without the control characters

/// Draws text with a bitmap font. The texture is created by tools/font.py.
/// The text is UTF-8, but only the Latin-1 characters are available.
/// "size" is the height of a line in pixel.
class CFont
{
public:
    CFont(void);

    /// Load the texture. false: there is no font
    bool          Init(CResourceManager* resman);

    /// Draw one line of text. (x, y) is the upper left corner. Use CDraw::SetMatrix first
    void          DrawGL(const float x, const float y, const float size, const std::string& text,
                         const vec3_t& color = vec3_t(1.0f, 1.0f, 1.0f), const float alpha = 1.0f,
                         const bool shadow = true) const;
    /// Width of the text in pixel
    float         GetWidth(const std::string& text, const float size) const;

private:
    /// Add the quads of all characters to CDraw
    void          AddText(float x, const float y, const float size, const std::string& text,
                          const vec3_t& color, const float alpha) const;

    unsigned int  m_texture; ///< all characters
    float         m_width[FONT_CHAR_COUNT]; ///< relative to the size
};
