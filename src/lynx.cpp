#include "lynx.h"
#include "Files.h"
#include <sstream>
#include <string>
#include <stdexcept>


CConfig CLynx::cfg; // global config

float CLynx::AngleMod(float a)
{
    // from quake 2
    return (360.0/65536) * ((int)(a*(65536/360.0)) & 65535);
}

std::string CLynx::StripFileExtension(std::string path)
{
    size_t pos;

    pos = path.rfind('.');
    const size_t slash = path.find_last_of("/\\");
    if(pos == std::string::npos || (slash != std::string::npos && pos < slash)) // the dot of a directory
        return path;

    return path.substr(0, pos);
}

std::string CLynx::GetFileExtension(std::string path)
{
    size_t pos;

    pos = path.rfind('.');
    if(pos == std::string::npos)
        return "";

    return path.substr(pos, std::string::npos);
}

std::string CLynx::ChangeFileExtension(std::string path, std::string newext)
{
    return StripFileExtension(path) + "." + newext;
}

std::string CLynx::GetDirectory(std::string path)
{
    size_t pos;

    pos = path.find_last_of("/\\");
    if(pos == std::string::npos)
        return path;

    return path.substr(0, pos+1);
}

std::string CLynx::GetFilename(std::string path)
{
    size_t pos;

    pos = path.find_last_of("/\\");
    if(pos == std::string::npos)
        return path;

    return path.substr(pos+1, std::string::npos);
}

std::string CLynx::FloatToString(float f, int precision)
{
   std::ostringstream o;
   o.precision(precision);
   if(!(o << f))
   {
       assert(0); // Unable to convert float to string?
       return "";
   }
   return o.str();
}

bool CLynx::IsFloat(float f)
{
   std::ostringstream o;
   return (o << f)?true:false;
}

int CLynx::random(int min, int max)
{
    return min + (int)((double)rand() / (RAND_MAX / (max - min + 1) + 1));
}

std::string CLynx::GetRandNumInStr(const char* str, unsigned int maxnumber)
{
    char tmpstr[512];

    assert(strlen(str) < sizeof(tmpstr)-10);
    snprintf(tmpstr, sizeof(tmpstr), str, CLynx::random(1, maxnumber));
    return std::string(tmpstr);
}

std::string CLynx::ReadCompleteFile(const std::string& path)
{
    std::vector<uint8_t> data;
    CFiles::Read(path, &data);
    return std::string(data.begin(), data.end());
}
