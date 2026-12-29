#include "Files.h"
#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FILE_SIZE       (512u*1024*1024) // of a single file in an archive
#define MAX_DEFLATE_RATIO   1032             // deflate can't be better than this

namespace
{

struct entry_t
{
    std::string pak;    // path of the archive
    std::string name;   // with the original upper and lower case
    uint32_t    offset; // of the local header
    uint32_t    packedsize, size;
    uint32_t    crc;
    uint16_t    method; // 0 = stored, 8 = deflate
};

std::map<std::string, entry_t> g_entries; // lower case path

typedef std::unique_ptr<FILE, int(*)(FILE*)> fileptr_t;

uint32_t Get16(const uint8_t* p) { return p[0] | (p[1] << 8); }
uint32_t Get32(const uint8_t* p) { return Get16(p) | (Get16(p + 2) << 16); }

std::string GetKey(std::string path)
{
    for(char& c : path)
        c = c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
    return path;
}

bool ReadAt(FILE* f, const uint32_t pos, uint8_t* data, const size_t size)
{
    return pos <= 0x7fffffffu && fseek(f, (long)pos, SEEK_SET) == 0 && (size == 0 || fread(data, 1, size, f) == size);
}

// -1: error, or too large for the 32 bits of a zip file
int64_t GetFileSize(FILE* f)
{
    if(fseek(f, 0, SEEK_END) != 0)
        return -1;
    const long size = ftell(f);
    return size < 0 || (int64_t)size > 0x7fffffff ? -1 : (int64_t)size;
}

bool ReadEntry(const entry_t& entry, std::vector<uint8_t>* data)
{
    const fileptr_t f(fopen(entry.pak.c_str(), "rb"), fclose);
    uint8_t header[30];
    if(!f || !ReadAt(f.get(), entry.offset, header, sizeof(header)) || Get32(header) != 0x04034b50)
        return false;
    // The extra data can have another size than in the directory at the end
    const uint64_t start = (uint64_t)entry.offset + sizeof(header) + Get16(header + 26) + Get16(header + 28);
    const int64_t filesize = GetFileSize(f.get());
    if(filesize < 0 || start + entry.packedsize > (uint64_t)filesize)
        return false;

    std::vector<uint8_t> packed(entry.packedsize);
    if(!ReadAt(f.get(), (uint32_t)start, packed.data(), packed.size()))
        return false;
    if(entry.method == 0)
        data->swap(packed);
    else
    {
        data->assign(entry.size, 0);
        if(!CFiles::Inflate(packed.data(), packed.size(), data->data(), data->size()))
            return false;
    }
    return data->size() == entry.size && CFiles::GetCRC(data->data(), data->size()) == entry.crc;
}

// Deflate --------------------------------------------------------------------

struct bitreader_t
{
    const uint8_t* pos;
    const uint8_t* end;
    uint64_t buffer = 0;
    int      count = 0;
    int      missing = 0; // bytes after the end

    void Fill() // at least 32 bits, zeros after the end
    {
        while(count <= 32)
        {
            if(pos < end)
                buffer |= (uint64_t)*pos++ << count;
            else
                missing++;
            count += 8;
        }
    }
    void     Skip(const int bits) { buffer >>= bits; count -= bits; }
    uint32_t Get(const int bits) // up to 16
    {
        Fill();
        const uint32_t value = (uint32_t)(buffer & ((1u << bits) - 1));
        Skip(bits);
        return value;
    }
    bool     IsOverrun() const { return missing*8 > count; } // bits were used that don't exist
};

struct huffman_t
{
    static const int MAX_BITS = 15, FAST_BITS = 10;
    uint16_t count[MAX_BITS + 1];
    uint16_t symbol[288];
    uint16_t fast[1 << FAST_BITS]; // symbol*16 + length, 0 = the code is longer

    bool Init(const uint8_t* lengths, const int n)
    {
        memset(count, 0, sizeof(count));
        memset(fast, 0, sizeof(fast));
        for(int i=0;i<n;i++)
            count[lengths[i]]++;
        const int used = n - count[0];
        count[0] = 0;
        int left = 1; // free codes
        for(int i=1;i<=MAX_BITS;i++)
        {
            left = 2*left - count[i];
            if(left < 0)
                return false;
        }
        if(left > 0 && used > 1) // only a single code is allowed to be incomplete
            return false;

        uint16_t offset[MAX_BITS + 2] = {}, code[MAX_BITS + 2] = {};
        for(int i=1;i<=MAX_BITS;i++)
        {
            offset[i + 1] = offset[i] + count[i];
            code[i + 1] = (uint16_t)((code[i] + count[i]) << 1);
        }
        for(int i=0;i<n;i++)
        {
            const int length = lengths[i];
            if(length == 0)
                continue;
            symbol[offset[length]++] = (uint16_t)i;
            unsigned int c = code[length]++, reversed = 0;
            if(length > FAST_BITS)
                continue;
            for(int b=0;b<length;b++, c >>= 1)
                reversed = (reversed << 1) | (c & 1);
            for(;reversed < (1u << FAST_BITS);reversed += 1u << length)
                fast[reversed] = (uint16_t)(i*16 + length);
        }
        return true;
    }

    int Decode(bitreader_t& in) const // -1: no such code
    {
        in.Fill();
        const uint16_t entry = fast[in.buffer & ((1 << FAST_BITS) - 1)];
        if(entry)
        {
            in.Skip(entry & 15);
            return entry >> 4;
        }
        int code = 0, first = 0, index = 0;
        for(int i=1;i<=MAX_BITS;i++)
        {
            code |= (int)((in.buffer >> (i - 1)) & 1);
            if(code - first < count[i])
            {
                in.Skip(i);
                return symbol[index + code - first];
            }
            index += count[i];
            first = (first + count[i]) << 1;
            code <<= 1;
        }
        return -1;
    }
};

bool ReadTables(bitreader_t& in, huffman_t* literals, huffman_t* distances)
{
    static const uint8_t order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    uint8_t lengths[320] = {};
    const int nliterals = (int)in.Get(5) + 257, ndistances = (int)in.Get(5) + 1, ncodes = (int)in.Get(4) + 4;
    if(nliterals > 286 || ndistances > 30)
        return false;
    for(int i=0;i<ncodes;i++)
        lengths[order[i]] = (uint8_t)in.Get(3);
    huffman_t codes;
    if(!codes.Init(lengths, 19))
        return false;
    memset(lengths, 0, sizeof(lengths));
    for(int i=0;i<nliterals + ndistances;)
    {
        const int symbol = codes.Decode(in);
        if(symbol < 0 || in.IsOverrun())
            return false;
        if(symbol < 16)
        {
            lengths[i++] = (uint8_t)symbol;
            continue;
        }
        if(symbol == 16 && i == 0)
            return false;
        const uint8_t value = symbol == 16 ? lengths[i - 1] : 0;
        const int repeat = symbol == 16 ? 3 + (int)in.Get(2) : symbol == 17 ? 3 + (int)in.Get(3) : 11 + (int)in.Get(7);
        if(i + repeat > nliterals + ndistances)
            return false;
        memset(lengths + i, value, repeat);
        i += repeat;
    }
    return lengths[256] != 0 && literals->Init(lengths, nliterals) && distances->Init(lengths + nliterals, ndistances);
}

} // namespace

bool CFiles::Inflate(const uint8_t* src, const size_t srcsize, uint8_t* dst, const size_t dstsize)
{
    static const uint16_t lengthbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59,
                                             67, 83, 99, 115, 131, 163, 195, 227, 258 };
    static const uint8_t lengthextra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static const uint16_t distbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769,
                                           1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
    bitreader_t in;
    in.pos = src;
    in.end = src + srcsize;
    size_t out = 0;
    huffman_t literals, distances;
    for(bool last = false;!last;)
    {
        last = in.Get(1) != 0;
        const uint32_t type = in.Get(2);
        if(type == 0) // not compressed
        {
            in.Skip(in.count & 7);
            const uint32_t length = in.Get(16);
            if((in.Get(16) ^ 0xffff) != length || in.IsOverrun() || length > dstsize - out)
                return false;
            uint32_t i = 0;
            for(;i<length && in.count >= 8;i++) // these are already in the buffer
                dst[out++] = (uint8_t)in.Get(8);
            if(in.IsOverrun())
                return false;
            continue;
        }
        if(type == 1)
        {
            uint8_t lengths[288];
            for(int i=0;i<288;i++)
                lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            literals.Init(lengths, 288);
            memset(lengths, 5, 32);
            distances.Init(lengths, 32);
        }
        else if(type != 2 || !ReadTables(in, &literals, &distances))
            return false;

        for(;;)
        {
            const int symbol = literals.Decode(in);
            if(symbol < 0 || symbol > 285 || in.IsOverrun())
                return false;
            if(symbol == 256)
                break;
            if(symbol < 256)
            {
                if(out >= dstsize)
                    return false;
                dst[out++] = (uint8_t)symbol;
                continue;
            }
            const size_t length = lengthbase[symbol - 257] + in.Get(lengthextra[symbol - 257]);
            const int distsymbol = distances.Decode(in);
            if(distsymbol < 0 || distsymbol > 29)
                return false;
            const size_t dist = distbase[distsymbol] + in.Get(distsymbol < 4 ? 0 : distsymbol/2 - 1);
            if(dist > out || length > dstsize - out)
                return false;
            for(size_t i=0;i<length;i++, out++) // the parts may overlap
                dst[out] = dst[out - dist];
        }
    }
    return out == dstsize && !in.IsOverrun();
}

uint32_t CFiles::GetCRC(const uint8_t* data, const size_t size)
{
    struct table_t
    {
        uint32_t value[256];
        table_t()
        {
            for(uint32_t i=0;i<256;i++)
            {
                uint32_t c = i;
                for(int k=0;k<8;k++)
                    c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
                value[i] = c;
            }
        }
    };
    static const table_t table;
    uint32_t crc = 0xffffffffu;
    for(size_t i=0;i<size;i++)
        crc = table.value[(crc ^ data[i]) & 0xff] ^ (crc >> 8);
    return ~crc;
}

// Archives -------------------------------------------------------------------

bool CFiles::Mount(const std::string& pakpath, const std::string& dir)
{
    const fileptr_t f(fopen(pakpath.c_str(), "rb"), fclose);
    const int64_t filesize = f ? GetFileSize(f.get()) : -1;
    if(filesize < 22)
    {
        fprintf(stderr, "Not a pk3 file: %s\n", pakpath.c_str());
        return false;
    }
    // The directory is at the end, only a comment can be behind it
    std::vector<uint8_t> tail((size_t)std::min<int64_t>(filesize, 22 + 0xffff));
    if(!ReadAt(f.get(), (uint32_t)(filesize - tail.size()), tail.data(), tail.size()))
        return false;
    size_t end = tail.size() - 22;
    while(Get32(&tail[end]) != 0x06054b50)
    {
        if(end == 0)
        {
            fprintf(stderr, "Not a pk3 file: %s\n", pakpath.c_str());
            return false;
        }
        end--;
    }
    const uint32_t count = Get16(&tail[end + 10]), dirsize = Get32(&tail[end + 12]), diroffset = Get32(&tail[end + 16]);
    if(count == 0xffff || (int64_t)diroffset + dirsize > filesize)
    {
        fprintf(stderr, "Damaged or unknown format (zip64): %s\n", pakpath.c_str());
        return false;
    }
    std::vector<uint8_t> directory(dirsize);
    if(!ReadAt(f.get(), diroffset, directory.data(), directory.size()))
        return false;

    std::map<std::string, entry_t> entries; // nothing changes if the file is damaged
    const std::string prefix = GetKey(dir);
    size_t pos = 0;
    int skipped = 0;
    for(uint32_t i=0;i<count;i++)
    {
        const uint8_t* p = directory.data() + pos;
        if(dirsize - pos < 46 || Get32(p) != 0x02014b50)
        {
            fprintf(stderr, "Damaged directory: %s\n", pakpath.c_str());
            return false;
        }
        const uint32_t namesize = Get16(p + 28);
        const size_t size = 46 + (size_t)namesize + Get16(p + 30) + Get16(p + 32);
        if(dirsize - pos < size)
        {
            fprintf(stderr, "Damaged directory: %s\n", pakpath.c_str());
            return false;
        }
        pos += size;

        entry_t entry;
        entry.pak = pakpath;
        entry.name.assign((const char*)p + 46, namesize);
        std::replace(entry.name.begin(), entry.name.end(), '\\', '/');
        entry.method = (uint16_t)Get16(p + 10);
        entry.crc = Get32(p + 16);
        entry.packedsize = Get32(p + 20);
        entry.size = Get32(p + 24);
        entry.offset = Get32(p + 42);
        if(entry.name.empty() || entry.name.back() == '/') // a folder
            continue;
        const bool encrypted = Get16(p + 8) & 1;
        if(encrypted || (entry.method != 0 && entry.method != 8) || entry.size > MAX_FILE_SIZE ||
           entry.size > (uint64_t)entry.packedsize*MAX_DEFLATE_RATIO || (entry.method == 0 && entry.size != entry.packedsize))
        {
            skipped++;
            continue;
        }
        // Somebody has packed the folder itself, and not its content
        if(GetKey(entry.name).compare(0, prefix.size(), prefix) == 0)
            entry.name.erase(0, prefix.size());
        entry.name = dir + entry.name;
        entries[GetKey(entry.name)] = entry;
    }
    for(const auto& iter : entries)
        g_entries[iter.first] = iter.second;
    fprintf(stderr, "Loaded archive: %s (%i files)\n", pakpath.c_str(), (int)entries.size());
    if(skipped > 0)
        fprintf(stderr, "%i files in it are encrypted or have an unknown format\n", skipped);
    return true;
}

void CFiles::MountAll(const std::string& dir)
{
    Unmount();
    std::vector<std::string> paks;
    std::error_code error; // no exceptions: without the folder there are no archives
    for(std::filesystem::directory_iterator file(dir, error), end;!error && file != end;file.increment(error))
        if(GetKey(file->path().extension().string()) == ".pk3")
            paks.push_back(file->path().filename().string());
    std::sort(paks.begin(), paks.end(), [](const std::string& a, const std::string& b) { return GetKey(a) < GetKey(b); });
    for(const std::string& pak : paks)
        Mount(dir + pak, dir);
}

void CFiles::Unmount()
{
    g_entries.clear();
}

static bool IsFile(const std::string& path)
{
    std::error_code error;
    return std::filesystem::is_regular_file(path, error);
}

bool CFiles::Exists(const std::string& path)
{
    return IsFile(path) || g_entries.count(GetKey(path)) > 0;
}

bool CFiles::Read(const std::string& path, std::vector<uint8_t>* data)
{
    data->clear();
    if(IsFile(path))
    {
        const fileptr_t f(fopen(path.c_str(), "rb"), fclose);
        const int64_t size = f ? GetFileSize(f.get()) : -1;
        if(size < 0)
            return false;
        data->resize((size_t)size);
        return ReadAt(f.get(), 0, data->data(), data->size());
    }
    const auto entry = g_entries.find(GetKey(path));
    if(entry == g_entries.end())
        return false;
    if(!ReadEntry(entry->second, data))
    {
        fprintf(stderr, "Damaged file %s in %s\n", path.c_str(), entry->second.pak.c_str());
        data->clear();
        return false;
    }
    return true;
}

std::vector<std::string> CFiles::Find(const std::string& dir, const std::string& extension)
{
    std::vector<std::string> files;
    std::error_code error;
    for(std::filesystem::recursive_directory_iterator file(dir, std::filesystem::directory_options::skip_permission_denied, error), end;
        !error && file != end;file.increment(error))
        if(file->path().extension() == extension)
            files.push_back(file->path().lexically_relative(dir).generic_string());
    const std::string prefix = GetKey(dir);
    for(auto iter=g_entries.lower_bound(prefix);iter!=g_entries.end() && iter->first.compare(0, prefix.size(), prefix) == 0;++iter)
        if(iter->first.size() >= prefix.size() + extension.size() &&
           iter->first.compare(iter->first.size() - extension.size(), extension.size(), extension) == 0)
            files.push_back(iter->second.name.substr(prefix.size()));
    std::sort(files.begin(), files.end());
    files.erase(std::unique(files.begin(), files.end()), files.end());
    return files;
}

// CFile ----------------------------------------------------------------------

CFile::CFile(const std::string& path)
{
    m_pos = 0;
    m_open = CFiles::Read(path, &m_data);
}

size_t CFile::Read(void* dst, const size_t size, const size_t count)
{
    if(size == 0 || count == 0)
        return 0;
    const size_t n = std::min(count, (m_data.size() - m_pos)/size);
    if(n > 0)
        memcpy(dst, m_data.data() + m_pos, n*size);
    m_pos += n*size;
    return n;
}

void CFile::Seek(const size_t pos)
{
    m_pos = std::min(pos, m_data.size());
}

bool CFile::Gets(char* line, const int size)
{
    if(m_pos >= m_data.size() || size < 2)
        return false;
    const size_t max = std::min(m_data.size() - m_pos, (size_t)size - 1);
    const void* newline = memchr(m_data.data() + m_pos, '\n', max);
    const size_t length = newline ? (const uint8_t*)newline - (m_data.data() + m_pos) + 1 : max;
    memcpy(line, m_data.data() + m_pos, length);
    line[length] = 0;
    m_pos += length;
    return true;
}

bool CFile::GetFloat(float* value)
{
    const auto isspace = [](const uint8_t c) { return c == ' ' || (c >= '\t' && c <= '\r'); };
    while(m_pos < m_data.size() && isspace(m_data[m_pos]))
        m_pos++;
    char number[64];
    size_t length = 0;
    while(m_pos + length < m_data.size() && length + 1 < sizeof(number) && !isspace(m_data[m_pos + length]))
    {
        number[length] = (char)m_data[m_pos + length];
        length++;
    }
    number[length] = 0;
    char* end;
    *value = strtof(number, &end);
    if(end == number)
        return false;
    m_pos += end - number;
    return true;
}
