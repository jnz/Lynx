#include "Screenshot.h"
#include <GL/glew.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <filesystem>
#include <thread>

static std::thread g_writer;

std::string CScreenshot::Take(const std::string& folder, const int width, const int height, const std::string& note)
{
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    SDL_Time now;
    SDL_DateTime date;
    if(error || !SDL_GetCurrentTime(&now) || !SDL_TimeToDateTime(now, &date, true))
        return "";
    char name[64];
    snprintf(name, sizeof(name), "/lynx-%04i-%02i-%02i_%02i%02i%02i-%03i", date.year, date.month, date.day,
             date.hour, date.minute, date.second, date.nanosecond/1000000);
    const std::string path = folder + name + note + ".png";

    SDL_Surface* picture = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGB24);
    if(!picture)
        return "";
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, picture->pitch/3);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, picture->pixels);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);

    Finish();
    g_writer = std::thread([picture, path]()
    {
        SDL_FlipSurface(picture, SDL_FLIP_VERTICAL); // OpenGL starts at the bottom
        if(!SDL_SavePNG(picture, path.c_str()))
            fprintf(stderr, "Failed to save %s: %s\n", path.c_str(), SDL_GetError());
        SDL_DestroySurface(picture);
    });
    return path;
}

void CScreenshot::Finish()
{
    if(g_writer.joinable())
        g_writer.join();
}
