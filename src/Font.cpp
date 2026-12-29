#include "lynx.h"
#include <stdio.h>
#include <sstream>
#include "ResourceManager.h"
#include "Font.h"
#include "Draw.h"
#include "Files.h"

// Layout of the texture, see tools/font.py
#define FONT_COLUMNS    16
#define FONT_ROWS       (FONT_CHAR_COUNT/FONT_COLUMNS)
#define FONT_LEFT       (6.0f/64.0f) // space next to a character

CFont::CFont(void)
{
    m_texture = 0;
    for(float& width : m_width)
        width = 0.5f;
}

bool CFont::Init(CResourceManager* resman)
{
    m_texture = resman->GetTexture(CLynx::GetBaseDirTexture() + "font.png");
    if(!m_texture)
        return false;
    std::istringstream file(CLynx::ReadCompleteFile(CLynx::GetBaseDirTexture() + "font.txt"));
    for(float& width : m_width)
        if(!(file >> width))
        {
            fprintf(stderr, "Failed to load font.txt\n");
            return false;
        }
    return true;
}

// Index of the next character
static int NextChar(const std::string& text, size_t& i)
{
    unsigned int c = (uint8_t)text[i++];
    if(c >= 0xc0) // UTF-8
    {
        const int count = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1;
        c &= 0x3f >> count;
        for(int j=0;j<count && i<text.size() && ((uint8_t)text[i] & 0xc0) == 0x80;j++)
            c = (c << 6) | ((uint8_t)text[i++] & 0x3f);
    }
    if(c < 32 || c >= 32 + FONT_CHAR_COUNT || (c >= 127 && c <= 160))
        c = '?';
    return (int)c - 32;
}

float CFont::GetWidth(const std::string& text, const float size) const
{
    float width = 0.0f;
    for(size_t i=0;i<text.size();)
        width += m_width[NextChar(text, i)]*size;
    return width;
}

void CFont::AddText(float x, const float y, const float size, const std::string& text,
                    const vec3_t& color, const float alpha) const
{
    x -= FONT_LEFT*size;
    for(size_t i=0;i<text.size();)
    {
        const int c = NextChar(text, i);
        const float left = (float)(c % FONT_COLUMNS)/FONT_COLUMNS;
        const float top = 1.0f - (float)(c / FONT_COLUMNS)/FONT_ROWS;
        const float right = left + 1.0f/FONT_COLUMNS, bottom = top - 1.0f/FONT_ROWS;
        const draw_vertex_t quad[4] = {
            { vec3_t(x,        y,        0.0f), left,  top,    {color.x, color.y, color.z, alpha} },
            { vec3_t(x,        y + size, 0.0f), left,  bottom, {color.x, color.y, color.z, alpha} },
            { vec3_t(x + size, y + size, 0.0f), right, bottom, {color.x, color.y, color.z, alpha} },
            { vec3_t(x + size, y,        0.0f), right, top,    {color.x, color.y, color.z, alpha} } };
        CDraw::AddQuad(quad);
        x += m_width[c]*size;
    }
}

void CFont::DrawGL(const float x, const float y, const float size, const std::string& text,
                   const vec3_t& color, const float alpha, const bool shadow) const
{
    if(shadow)
    {
        const float offset = std::max(1.0f, 0.05f*size);
        AddText(x + offset, y + offset, size, text, vec3_t(0.0f, 0.0f, 0.0f), 0.75f*alpha);
    }
    AddText(x, y, size, text, color, alpha);
    CDraw::Flush(m_texture);
}
