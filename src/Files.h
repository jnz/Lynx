#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

/*
    Every file of the game is read with these functions. It is a normal file in the
    folder "baselynx", or it is in one of the archives baselynx/<name>.pk3.

    A .pk3 file is a zip file with another name, as in Quake 3. It contains the folders
    of baselynx: model/..., level/..., and so on. Normal files are preferred, so
    everything can be changed without a new archive. If a file is in more than one
    archive, the last one in the alphabet counts: pak1.pk3 is an update for pak0.pk3.
    Upper and lower case are the same in an archive.
*/
class CFiles
{
public:
    // Looks for the archives in this folder, call this once at the start of the program
    static void MountAll(const std::string& dir);
    static bool Mount(const std::string& pakpath, const std::string& dir); // dir: where the content seems to be, "baselynx/"
    static void Unmount();

    static bool Exists(const std::string& path);
    static bool Read(const std::string& path, std::vector<uint8_t>* data); // false: not found or damaged
    // All files in this folder and its subfolders. The names are relative to dir
    static std::vector<std::string> Find(const std::string& dir, const std::string& extension);

    // Raw deflate stream (RFC 1951). The result must have exactly this size
    static bool Inflate(const uint8_t* src, const size_t srcsize, uint8_t* dst, const size_t dstsize);
    static uint32_t GetCRC(const uint8_t* data, const size_t size);
};

// A complete file in the memory, with the usual functions to read it
class CFile
{
public:
    explicit CFile(const std::string& path);

    bool           IsOpen() const { return m_open; }
    const uint8_t* GetData() const { return m_data.data(); }
    size_t         GetSize() const { return m_data.size(); }

    size_t         Read(void* dst, const size_t size, const size_t count); // like fread
    void           Seek(const size_t pos);
    bool           Gets(char* line, const int size);  // like fgets
    bool           GetFloat(float* value);            // the next number, also in the next line

private:
    std::vector<uint8_t> m_data;
    size_t m_pos;
    bool   m_open;
};
