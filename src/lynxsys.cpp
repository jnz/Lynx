#include "lynxsys.h"
#include <string.h>
#include <SDL3/SDL.h>

static uint8_t g_keymap[SDL_SCANCODE_COUNT];

uint32_t CLynxSys::GetTicks()
{
    static const uint64_t base = SDL_GetTicks();
    return (uint32_t)(SDL_GetTicks() - base);
}

void CLynxSys::Delay(uint32_t ms)
{
    SDL_Delay(ms);
}

void CLynxSys::GetMouseDelta(float* dx, float* dy)
{
    SDL_GetRelativeMouseState(dx, dy);
}

static uint32_t g_mouseclicks = 0; // see MouseClick

bool CLynxSys::MouseDown(const int button)
{
    return ((SDL_GetMouseState(NULL, NULL) | g_mouseclicks) & SDL_BUTTON_MASK(button)) != 0;
}

void CLynxSys::MouseClick(const int button)
{
    g_mouseclicks |= SDL_BUTTON_MASK(button);
}

void CLynxSys::ClearMouseClicks()
{
    g_mouseclicks = 0;
}

const uint8_t* CLynxSys::GetKeyState()
{
    return g_keymap;
}

void CLynxSys::SetKeyState(unsigned int scancode, bool down)
{
    if(scancode >= SDL_SCANCODE_COUNT)
        return;

    if(!down)
        g_keymap[scancode] = 0;
    else if(g_keymap[scancode] < UINT8_MAX) // don't wrap around to "not pressed"
        g_keymap[scancode]++;
}

void CLynxSys::ReleaseAllKeys()
{
    memset(g_keymap, 0, sizeof(g_keymap));
}
