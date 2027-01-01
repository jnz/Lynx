#pragma once

#include <string>

/// Saves what is on the screen as a .png file
class CScreenshot
{
public:
    /// Call this after everything is drawn, before the buffers are swapped. The picture is taken
    /// now, but another thread writes the file, so the game does not stop.
    /// @param folder will be created if it is not there
    /// @param note will be a part of the file name, e.g. the position of the player
    /// @return name of the file, with the time of day. Empty if there is no folder for it
    static std::string Take(const std::string& folder, const int width, const int height, const std::string& note = "");
    /// Wait until the last file is complete. Necessary at the end of the program
    static void Finish();
};
