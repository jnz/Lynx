#pragma once

#include "lynx.h"

/// Time, keyboard and mouse. This is the layer above SDL
class CLynxSys
{
public:
    static uint32_t GetTicks(); ///< ms since the first call
    /// Do nothing for some time
    static void Delay(uint32_t ms);

    /// Movement of the mouse since the last call, in pixel
    static void GetMouseDelta(float* dx, float* dy);
    static bool MouseDown(const int button); ///< 1 = left, 2 = middle, 3 = right
    /// A button can be pressed and released within one frame: it is down for this frame
    static void MouseClick(const int button);
    static void ClearMouseClicks(); ///< before the events of the next frame

    /// Keys are identified by their SDL scancode (SDL_SCANCODE_*), i.e. by
    /// their physical position on the keyboard.
    /// GetKeyState()[key] is 0 if not pressed.
    /// GetKeyState()[key] is 1 if pressed once.
    /// GetKeyState()[key] is > 1 if auto-key repeat is active.
    static const uint8_t* GetKeyState();
    /// Called by the event loop
    static void SetKeyState(unsigned int scancode, bool down);
    static void ReleaseAllKeys(); ///< e.g. if the window has lost the focus
};
