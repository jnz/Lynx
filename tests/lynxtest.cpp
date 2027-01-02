// Tests for everything that works without a window.
// The working directory has to be the game folder.

#include "BSPLevel.h"
#include "Client.h"
#include "Console.h"
#include "Ears.h"
#include "Files.h"
#include "GameObjItem.h"
#include "GameZombie.h"
#include "Settings.h"
#include "Coals.h"
#include "FogFlow.h"
#include "Grime.h"
#include "HotBarrel.h"
#include "Litter.h"
#include "Rain.h"
#include "GameObjRocket.h"
#include "GameObjThrown.h"
#include "GameObjZombie.h"
#include "Casings.h"
#include "Gibs.h"
#include "ParticleSystemBlood.h"
#include "Puddles.h"
#include "ServerClient.h"
#include "KDTree.h"
#include "lynxsys.h"
#include "MoveCheck.h"
#include "NetMsg.h"
#include "Scoreboard.h"
#include "Server.h"
#include "Stream.h"
#include "NetGraph.h"
#include "TextureCompress.h"
#include "Think.h"
#include "WorldClient.h"
#include <set>
#include <stdio.h>
#include <algorithm>
#include <string.h>
#include <filesystem>
#ifdef _WIN32
#include <io.h>
#define NULL_DEVICE "NUL"
#else
#include <unistd.h>
#define NULL_DEVICE "/dev/null"
#endif
#include <fstream>
#include <sstream>
#include <deque>
#include <functional>
#include <random>

static int g_failed = 0;
static std::string g_failures; // the first ones, to show them again at the end of the long output
static void Fail(const char* file, const int line, const char* what)
{
    const std::string text = std::string(file) + ":" + std::to_string(line) + ": CHECK failed: " + what + "\n";
    fprintf(stderr, "%s", text.c_str());
    if(g_failed++ < 20)
        g_failures += text;
}
#define CHECK(x) do { if(!(x)) Fail(__FILE__, __LINE__, #x); } while(0)

static bool Near(float a, float b) { return fabsf(a-b) < 0.0001f; }

static void TestMath()
{
    CHECK(Near(vec3_t(3.0f, 4.0f, 12.0f).Abs(), 13.0f));
    CHECK(vec3_t(1.0f, 2.0f, 3.0f).Normalized().IsNormalized());
    CHECK(vec3_t::origin.Normalized() == vec3_t::origin); // no NaN

    quaternion_t q(1.0f, 2.0f, 3.0f, 4.0f);
    q.Normalize();
    CHECK(q.IsNormalized());
    CHECK(Near(q.x, 1.0f/sqrtf(30.0f)));
    CHECK(Near(q.w, 4.0f/sqrtf(30.0f)));

    const quaternion_t rot(vec3_t::yAxis, lynxmath::PI_HALF);
    CHECK(rot.Vec3Multiply(vec3_t::xAxis).Equals(vec3_t(0.0f, 0.0f, -1.0f), 0.0001f));

    // the projection matrices have to map to the OpenGL unit cube
    matrix_t m;
    vec3_t v;
    m.Perspective(90.0f, 2.0f, 1.0f, 100.0f);
    const vec3_t nearcorner(2.0f, 1.0f, -1.0f), farcorner(-200.0f, -100.0f, -100.0f);
    m.MultiplyVec3(&v, &nearcorner);
    CHECK(v.Equals(vec3_t(1.0f, 1.0f, -1.0f), 0.0001f));
    m.MultiplyVec3(&v, &farcorner);
    CHECK(v.Equals(vec3_t(-1.0f, -1.0f, 1.0f), 0.0001f));

    m.Ortho(0.0f, 800.0f, 600.0f, 0.0f, 0.0f, 1.0f); // y is pointing down
    const vec3_t topleft(0.0f, 0.0f, 0.0f), bottomright(800.0f, 600.0f, 0.0f);
    m.MultiplyVec3(&v, &topleft);
    CHECK(v.Equals(vec3_t(-1.0f, 1.0f, -1.0f), 0.0001f));
    m.MultiplyVec3(&v, &bottomright);
    CHECK(v.Equals(vec3_t(1.0f, -1.0f, -1.0f), 0.0001f));

    // first scale, then translate
    matrix_t scale, translation;
    scale.SetScale(2.0f);
    translation.SetTranslation(1.0f, 0.0f, 0.0f);
    (translation * scale).MultiplyVec3(&v, &vec3_t::xAxis);
    CHECK(v.Equals(vec3_t(3.0f, 0.0f, 0.0f), 0.0001f));
}

static void TestStream()
{
    CStream s;
    s.SetSize(256);
    const quaternion_t q(vec3_t(1.0f, 1.0f, 0.0f), 1.0f);
    s.WriteBYTE(7); // everything after this is not aligned
    s.WriteDWORD(0xdeadbeef);
    s.WriteInt16(-1234);
    s.WriteFloat(1.5f);
    s.WriteString("lynx");
    s.WriteQuatUnit(q);

    uint8_t b; uint32_t dw; int16_t i; float f; std::string str; quaternion_t q2;
    s.ReadBYTE(&b);
    s.ReadDWORD(&dw);
    s.ReadInt16(&i);
    s.ReadFloat(&f);
    s.ReadString(&str);
    s.ReadQuatUnit(&q2);
    CHECK(b == 7 && dw == 0xdeadbeef && i == -1234 && f == 1.5f && str == "lynx");
    // same rotation
    CHECK(q2.Vec3Multiply(vec3_t::xAxis).Equals(q.Vec3Multiply(vec3_t::xAxis), 0.001f));
    CHECK(!s.GetReadOverflow() && s.GetBytesToRead() == 0);

    s.ReadDWORD(&dw);
    CHECK(s.GetReadOverflow() && dw == 0);

    // a string that claims to be longer than the packet
    uint8_t evil[] = { 0xff, 0xff, 'a' };
    CStream e;
    e.SetBuffer(evil, sizeof(evil), sizeof(evil));
    e.ReadString(&str);
    CHECK(e.GetReadOverflow() && str.empty());
}

static int g_thinkcount;
class CThinkFuncTest : public CThinkFunc
{
public:
    CThinkFuncTest(uint32_t time) : CThinkFunc(time, NULL, NULL) {}
    bool DoThink(uint32_t) { g_thinkcount++; return true; }
};

static void TestVarInt()
{
    const int32_t values[] = { 0, -1, 1, 63, -64, 64, 8191, -8192, 8192, 123456789, INT_MAX, INT_MIN };
    const unsigned int sizes[] = { 1, 1, 1, 1, 1, 2, 2, 2, 3, 4, 5, 5 };
    for(size_t i=0;i<sizeof(values)/sizeof(values[0]);i++)
    {
        CStream s;
        s.SetSize(16);
        s.WriteVarInt(values[i]);
        CHECK(s.GetBytesWritten() == sizes[i]);
        int32_t v;
        s.ReadVarInt(&v);
        CHECK(v == values[i] && !s.GetReadOverflow() && s.GetBytesToRead() == 0);
    }
    uint8_t endless[8];
    memset(endless, 0xff, sizeof(endless));
    CStream s;
    s.SetBuffer(endless, sizeof(endless), sizeof(endless));
    uint32_t v;
    s.ReadVarUInt(&v);
    CHECK(v == 0 && s.GetReadOverflow());
}

static void TestThink()
{
    CThink think;
    think.AddFunc(new CThinkFuncTest(100)); // not yet, but must not block the next one
    think.AddFunc(new CThinkFuncTest(10));
    think.DoThink(50);
    CHECK(g_thinkcount == 1);
    think.DoThink(100);
    CHECK(g_thinkcount == 2);
    think.DoThink(1000);
    CHECK(g_thinkcount == 2);
}

// Every run has its own folder, two of them can run at the same time
static const std::string& GetTempDir()
{
    static const std::string dir = (std::filesystem::temp_directory_path() / ("lynxtest" + std::to_string(std::random_device()()))).string();
    return dir;
}

static void TestLevels(const std::string& tmpdir)
{
    const char* levels[] = { "urban/urban.lbsp", "crossing/crossing.lbsp", "testlvl/level1.lbsp" };
    for(const char* name : levels)
    {
        CBSPLevel level;
        CHECK(level.Load(CLynx::GetBaseDirLevel() + name, NULL));
        bsp_sphere_trace_t trace;
        trace.start = level.GetRandomSpawnPoint().point;
        trace.dir = vec3_t(0.0f, -1000.0f, 0.0f);
        trace.radius = 1.0f;
        level.TraceSphere(&trace);
        CHECK(trace.f < 1.0f); // there is a floor
    }

    // compile a level. the obj file has got an empty line
    const std::string obj = tmpdir + "/test.obj";
    const std::string lbsp = tmpdir + "/test.lbsp";
    std::ofstream(obj) << "v -10 0 -10\nv -10 0 10\nv 10 0 10\nv 10 0 -10\n\n"
                          "vt 0 0\nvt 0 1\nvt 1 1\nvt 1 0\nvn 0 1 0\n"
                          "spawn 0 5 0\nusemtl floor.jpg\n"
                          "f 1/1/1 2/2/1 3/3/1\nf 1/1/1 3/3/1 4/4/1\n";
    CKDTree tree;
    CHECK(tree.Load(obj, ""));
    CHECK(tree.WriteToBinary(lbsp));
    CBSPLevel level;
    CHECK(level.Load(lbsp, NULL));
    CHECK(level.IsSphereStuck(vec3_t(0.0f, 0.5f, 0.0f), 1.0f));
    CHECK(!level.IsSphereStuck(vec3_t(0.0f, 5.0f, 0.0f), 1.0f));

    // Only the collision detection knows a clip wall, and only the renderer knows a detail
    std::ofstream(obj, std::ios::app) << "v -10 2 -10\nv -10 2 10\nv 10 2 10\nv -10 3 -10\nv -10 3 10\nv 10 3 10\n"
                                         "v -10 4 -10\nv -10 4 10\nv 10 4 10\nusemtl fence_metal\nf 11/1/1 12/2/1 13/3/1\n"
                                         "usemtl detail_cable\nf 5/1/1 6/2/1 7/3/1\nusemtl clip_metal\nf 8/1/1 9/2/1 10/3/1\n";
    CHECK(tree.Load(obj, "") && tree.WriteToBinary(lbsp) && level.Load(lbsp, NULL) && level.GetTriangleCount() == 5);
    for(const float x : { -5.0f, 5.0f }) // above the two triangles, and next to them
    {
        bsp_sphere_trace_t down;
        down.start = vec3_t(x, 10.0f, -x);
        down.dir = vec3_t(0.0f, -20.0f, 0.0f);
        down.radius = 0.01f;
        level.TraceSphere(&down);
        CHECK(down.f < 1.0f && fabsf(down.start.y + down.dir.y*down.f - 3.0f*(x < 0.0f)) < 0.05f);
        down.radius = 1.0f; // a player can't go through the fence
        level.TraceSphere(&down);
        CHECK(fabsf(down.start.y + down.dir.y*down.f - 1.0f - 4.0f*(x < 0.0f)) < 0.05f);
    }
    const vec3_t axis[3] = { vec3_t::xAxis, vec3_t::zAxis, vec3_t::yAxis };
    const float half[3] = { 0.5f, 0.5f, 0.5f };
    std::vector<vec3_t> visible;
    for(const float height : { 0.0f, 2.0f, 3.0f, 4.0f })
    {
        level.GetTrianglesInBox(vec3_t(-5.0f, height, 5.0f), axis, half, &visible);
        CHECK(visible.empty() == (height >= 3.0f));
    }

    // damaged files have to be rejected
    const std::string data = CLynx::ReadCompleteFile(lbsp);
    for(size_t len = 0; len < data.size(); len += 7)
    {
        std::ofstream(lbsp, std::ios::binary) << data.substr(0, len);
        CHECK(!level.Load(lbsp, NULL));
    }
    std::ofstream(obj) << "v 0 0 0\nvt 0 0\nf 1/1/1 2/2/1 3/3/1\n"; // invalid index
    CHECK(!tree.Load(obj, ""));
}

// A zip file, the content is already packed
class CTestPak
{
public:
    void Add(const std::string& name, const std::string& packed, const std::string& content, const int method)
    {
        const uint32_t crc = CFiles::GetCRC((const uint8_t*)content.data(), content.size());
        const uint32_t offset = (uint32_t)m_data.size();
        const std::string info = Get16(20) + Get16(0) + Get16(method) + Get32(0) + Get32(crc) + Get32((uint32_t)packed.size()) +
                                 Get32((uint32_t)content.size()) + Get16((uint32_t)name.size()) + Get16(0);
        m_data += Get32(0x04034b50) + info + name + packed;
        m_directory += Get32(0x02014b50) + Get16(20) + info + Get16(0) + Get16(0) + Get16(0) + Get32(0) + Get32(offset) + name;
        m_count++;
    }
    std::string Get() const
    {
        return m_data + m_directory + Get32(0x06054b50) + Get32(0) + Get16(m_count) + Get16(m_count) +
               Get32((uint32_t)m_directory.size()) + Get32((uint32_t)m_data.size()) + Get16(0);
    }

private:
    static std::string Get16(const uint32_t v) { return std::string({ (char)v, (char)(v >> 8) }); }
    static std::string Get32(const uint32_t v) { return Get16(v) + Get16(v >> 16); }
    std::string m_data, m_directory;
    int m_count = 0;
};

static void WriteTestFile(const std::string& path, const std::string& data)
{
    std::ofstream(path, std::ios::binary) << data;
}

static void TestFiles(const std::string& tmpdir)
{
    // The same text, compressed by zlib with dynamic and with fixed codes
    static const uint8_t dynamic[] = {
        0x95, 0x92, 0x4b, 0x0a, 0x02, 0x41, 0x0c, 0x44, 0xf7, 0x9e, 0xa2, 0x8f, 0x60, 0xff, 0x92, 0xf4,
        0x71, 0x44, 0x7a, 0x98, 0x81, 0x41, 0x41, 0xc4, 0xf3, 0x8b, 0x6b, 0x5f, 0x2d, 0x7a, 0x5b, 0x84,
        0xca, 0x4b, 0x55, 0xce, 0xe3, 0x31, 0xd3, 0x35, 0x3d, 0xb7, 0xf4, 0xde, 0x67, 0xba, 0xbd, 0xee,
        0xfb, 0xf1, 0x99, 0x97, 0xf3, 0xa7, 0x66, 0x54, 0x1b, 0xaa, 0x83, 0x1d, 0x0c, 0xe5, 0xd2, 0x51,
        0xae, 0x3c, 0xdd, 0xd8, 0xdb, 0x18, 0x24, 0x98, 0xba, 0x32, 0x08, 0x7b, 0x34, 0x47, 0xd9, 0x0b,
        0x9b, 0xf0, 0x42, 0xe6, 0x30, 0x9e, 0x1e, 0x22, 0x11, 0xc6, 0x76, 0xd1, 0x17, 0x7b, 0x77, 0x36,
        0x19, 0x22, 0x6d, 0xd1, 0xaf, 0x78, 0x06, 0xe1, 0xcd, 0x26, 0x9d, 0xb9, 0x83, 0x93, 0xe2, 0x48,
        0x0a, 0x77, 0x13, 0x6c, 0xd2, 0x19, 0xa4, 0x70, 0x52, 0x21, 0x3e, 0x4d, 0xbc, 0x14, 0x03, 0x66,
        0x9e, 0x0e, 0x8e, 0xdb, 0x44, 0x0b, 0x7c, 0x4e, 0x65, 0xee, 0x2c, 0x12, 0xe4, 0x6e, 0xb8, 0xb2,
        0xe0, 0x6b, 0x9c, 0x23, 0x71, 0x31, 0x5d, 0x97, 0xe4, 0xa5, 0x95, 0x02, 0x50, 0x9c, 0x63, 0x2b,
        0x41, 0x89, 0x58, 0x45, 0x09, 0xa2, 0xb2, 0xff, 0x82, 0xbf,
    };
    static const uint8_t fixed[] = {
        0xcb, 0xc9, 0xcc, 0x4b, 0x55, 0x30, 0x50, 0xc8, 0x4f, 0x53, 0x28, 0xc9, 0x48, 0x55, 0x48, 0x2c,
        0x4a, 0xce, 0xc8, 0x2c, 0x4b, 0xe5, 0xca, 0x01, 0x89, 0x1a, 0x62, 0x15, 0x35, 0xc1, 0x2a, 0x6a,
        0x89, 0xdd, 0x04, 0x33, 0xac, 0xc2, 0x46, 0xa6, 0x58, 0x85, 0x8d, 0xb1, 0xab, 0x36, 0xc1, 0x6e,
        0xb6, 0x19, 0x76, 0x87, 0x58, 0x60, 0x77, 0xb5, 0x31, 0x76, 0x87, 0x60, 0x37, 0xc3, 0xc4, 0x1c,
        0xab, 0xb0, 0xb9, 0x11, 0x76, 0x43, 0xb0, 0x5b, 0x88, 0xdd, 0x1d, 0x66, 0xd8, 0x55, 0x5b, 0xe2,
        0x08, 0x11, 0xec, 0xce, 0x36, 0xc7, 0x11, 0x5f, 0xd8, 0xcd, 0x36, 0xc5, 0x6e, 0x88, 0x25, 0x8e,
        0xd0, 0xc6, 0x11, 0xbf, 0x38, 0x12, 0x03, 0x0e, 0xb3, 0xb1, 0x1b, 0x62, 0x8a, 0xdd, 0xdd, 0x16,
        0xd8, 0x43, 0x0a, 0x7b, 0x90, 0x18, 0x61, 0x8f, 0x1b, 0x0b, 0xec, 0x86, 0x98, 0x62, 0x77, 0x88,
        0x11, 0xf6, 0x90, 0xb2, 0xc0, 0x91, 0xd2, 0x70, 0x24, 0x29, 0xec, 0x0e, 0x34, 0xc4, 0xae, 0xda,
        0x02, 0x7b, 0x70, 0x9b, 0xe1, 0x88, 0x05, 0xec, 0xde, 0x31, 0xc6, 0xee, 0x6e, 0x43, 0x1c, 0x21,
        0x88, 0x3d, 0x6e, 0xb0, 0x47, 0x99, 0x05, 0x76, 0xdf, 0x98, 0x63, 0x0f, 0x12, 0x73, 0x1c, 0xaa,
        0x8d, 0x49, 0x12, 0x26, 0xc9, 0x4a, 0x1c, 0x0e, 0xc4, 0xe1, 0x1d, 0x33, 0x52, 0x02, 0x0a, 0x47,
        0xb0, 0xe2, 0x88, 0x04, 0x1c, 0x51, 0x86, 0x19, 0xc1, 0x00,
    };
    std::string text;
    for(int i=0;i<60;i++)
        text += "line " + std::to_string(i*i % 97) + " of the archive\n";
    const std::string packed((const char*)dynamic, sizeof(dynamic)), packed2((const char*)fixed, sizeof(fixed));

    const std::string dir = tmpdir + "/files/";
    std::filesystem::create_directories(dir + "level/a");
    CTestPak pak, update;
    pak.Add("text/dynamic.txt", packed, text, 8);
    pak.Add("text/fixed.txt", packed2, text, 8);
    pak.Add("Text/Stored.TXT", text, text, 0);
    pak.Add("text/empty.txt", "", "", 0);
    pak.Add("text/loose.txt", "old", "old", 0);
    pak.Add("text/secret.txt", "x", "x", 99); // unknown method
    pak.Add("level/b/b.lbsp", "b", "b", 0);
    pak.Add("level/a/a.lbsp", "a", "a", 0);
    pak.Add("other/c.lbsp", "c", "c", 0);
    update.Add("text/fixed.txt", "new", "new", 0);
    WriteTestFile(dir + "PAK1.PK3", update.Get());
    WriteTestFile(dir + "pak0.pk3", pak.Get());
    WriteTestFile(dir + "level/a/a.lbsp", "loose");
    CFiles::MountAll(dir);
    CHECK(CLynx::ReadCompleteFile(dir + "text/dynamic.txt") == text);
    CHECK(CLynx::ReadCompleteFile(dir + "text/fixed.txt") == "new"); // the last archive counts
    CHECK(CLynx::ReadCompleteFile(dir + "text/stored.txt") == text);
    CHECK(CFiles::Exists(dir + "text/empty.txt") && CFile(dir + "text/empty.txt").IsOpen());
    CHECK(!CFiles::Exists(dir + "text/secret.txt") && !CFile(dir + "text/secret.txt").IsOpen());
    CHECK(!CFiles::Exists(dir + "text") && !CFile(dir + "level").IsOpen()); // folders
    CHECK(CLynx::ReadCompleteFile(dir + "text/loose.txt") == "old");
    std::filesystem::create_directories(dir + "text");
    WriteTestFile(dir + "text/loose.txt", "changed");
    CHECK(CLynx::ReadCompleteFile(dir + "text/loose.txt") == "changed"); // files on the disk are preferred
    CHECK((CFiles::Find(dir + "level/", ".lbsp") == std::vector<std::string>{ "a/a.lbsp", "b/b.lbsp" }));

    // Read it like a file
    CFile file(dir + "text/dynamic.txt");
    char line[32];
    CHECK(file.IsOpen() && file.GetSize() == text.size());
    CHECK(file.Gets(line, sizeof(line)) && strcmp(line, "line 0 of the archive\n") == 0);
    CHECK(file.Gets(line, 5) && strcmp(line, "line") == 0);
    float number = 0.0f;
    CHECK(file.GetFloat(&number) && number == 1.0f && !file.GetFloat(&number));
    file.Seek(text.size() - 3);
    CHECK(file.Read(line, 2, 10) == 1 && file.Read(line, 2, 1) == 0 && file.Gets(line, sizeof(line)) && !file.Gets(line, sizeof(line)));
    file.Seek(text.size() + 1000);
    CHECK(file.Read(line, 1, 1) == 0);

    // The prefix baselynx/ in the archive does not matter
    CFiles::Unmount();
    CHECK(!CFiles::Exists(dir + "text/stored.txt"));
    CTestPak folder;
    folder.Add(dir + "text/new.txt", "x", "x", 0);
    WriteTestFile(dir + "folder.pk3", folder.Get());
    CHECK(CFiles::Mount(dir + "folder.pk3", dir) && CLynx::ReadCompleteFile(dir + "text/new.txt") == "x");

    // Damaged archives: no crash, and never a wrong content. Use only a few of the messages
    const std::string good = pak.Get();
    const int console = dup(2);
    FILE* null = fopen(NULL_DEVICE, "w");
    CHECK(null != NULL);
    if(null)
        dup2(fileno(null), 2);
    int wrong = 0, mounted = 0;
    srand(1);
    for(int i=0;i<1500;i++)
    {
        std::string bad = good;
        if(i % 3 == 0)
            bad.resize(rand() % good.size());
        else
            for(int k=0;k<=i % 4;k++)
                bad[rand() % bad.size()] = (char)(rand() & 255);
        CFiles::Unmount();
        WriteTestFile(dir + "bad.pk3", bad);
        mounted += CFiles::Mount(dir + "bad.pk3", dir);
        for(const char* name : { "text/dynamic.txt", "text/fixed.txt" })
        {
            std::vector<uint8_t> data;
            if(CFiles::Read(dir + name, &data) && std::string(data.begin(), data.end()) != text)
                wrong++;
        }
    }
    // Damaged compressed data without the checksum
    for(int i=0;i<20000;i++)
    {
        std::vector<uint8_t> src((const uint8_t*)packed.data(), (const uint8_t*)packed.data() + packed.size()), dst(text.size());
        src[rand() % src.size()] = (uint8_t)rand();
        src[rand() % 60] = (uint8_t)rand();
        CFiles::Inflate(src.data(), i % 2 ? src.size() : rand() % src.size(), dst.data(), i % 5 ? dst.size() : rand() % dst.size());
    }
    if(null)
    {
        fflush(stderr);
        dup2(console, 2);
        fclose(null);
    }
    close(console);
    CHECK(wrong == 0 && mounted > 100);
    CFiles::MountAll(CLynx::GetBaseDir());
}

// Server and client in one process, connected by the real network code.
// There is no OpenGL context, so the client has to live without textures.
class CHeadlessWorld : public CWorldClient
{
public:
    virtual bool IsClient() const { return false; }
    const world_state_t& GetReceived() const { return m_received.rbegin()->second; } // the latest snapshot
};

static CObj* AddTestObj(CWorld* world, const vec3_t& origin, float radius)
{
    CObj* obj = new CObj(world);
    obj->SetOrigin(origin);
    obj->SetRadius(radius);
    world->AddObj(obj, true);
    return obj;
}

static bool SendSnapshot(CWorld* server, CWorldClient* client, const world_state_t* base)
{
    CStream stream;
    stream.SetSize(USHRT_MAX);
    server->Serialize(true, &stream, base);
    return client->Serialize(false, &stream);
}

static void TestSnapshots()
{
    CWorld sv;
    CHeadlessWorld cl;
    CHECK(sv.LoadLevel(CLynx::GetBaseDirLevel() + "testlvl/level1.lbsp"));
    CObj* obj = AddTestObj(&sv, vec3_t(1.0f, 2.0f, 3.0f), 1.0f);
    const int id = obj->GetID();
    obj->SetAnimation(ANIMATION_IDLE);

    sv.Update(0.01f, 10);
    const world_state_t base = sv.GetWorldState();
    CHECK(SendSnapshot(&sv, &cl, NULL));
    CHECK(cl.GetObj(id) && cl.GetObj(id)->GetOrigin() == obj->GetOrigin());

    // Something changes and changes back, before the server gets the ACK for
    // the second snapshot. Both snapshots are based on the first one.
    obj->SetAnimation(ANIMATION_RUN);
    obj->SetVel(vec3_t(5.0f, 0.0f, 0.0f));
    CObj* temp = AddTestObj(&sv, vec3_t(0.0f, 0.0f, 0.0f), 1.0f);
    sv.Update(0.01f, 20);
    const world_state_t second = sv.GetWorldState();
    CHECK(SendSnapshot(&sv, &cl, &base));
    CHECK(cl.GetObj(id)->GetAnimation() == ANIMATION_RUN);
    CHECK(cl.GetObjCount() == 2);

    obj->SetAnimation(ANIMATION_IDLE);
    obj->SetVel(vec3_t::origin);
    sv.DelObj(temp->GetID());
    sv.Update(0.01f, 30);
    CHECK(SendSnapshot(&sv, &cl, &base));
    CHECK(cl.GetObj(id)->GetAnimation() == ANIMATION_IDLE);
    CHECK(cl.GetObj(id)->GetVel() == vec3_t::origin);
    CHECK(cl.GetObjCount() == 1);

    // outdated and damaged snapshots don't change anything
    const uint32_t worldid = cl.GetWorldID();
    CHECK(!SendSnapshot(&sv, &cl, &base)); // the same again
    obj->SetAnimation(ANIMATION_RUN);
    sv.Update(0.01f, 40);
    CStream stream;
    stream.SetSize(USHRT_MAX);
    sv.Serialize(true, &stream, &second);
    for(unsigned int len=0;len<stream.GetBytesWritten();len++)
    {
        CStream damaged;
        damaged.SetBuffer(stream.GetBuffer(), len, len);
        CHECK(!cl.Serialize(false, &damaged));
    }
    CHECK(cl.GetWorldID() == worldid);
    CHECK(cl.GetObj(id)->GetAnimation() == ANIMATION_IDLE);
    CHECK(cl.Serialize(false, &stream));
    CHECK(cl.GetObj(id)->GetAnimation() == ANIMATION_RUN);

    // the server uses a base that this client never had
    CHeadlessWorld cl2;
    CHECK(!SendSnapshot(&sv, &cl2, &base));
    CHECK(cl2.GetObjCount() == 0);
}

static bool IsSame(const vec3_t& a, const vec3_t& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

// The snapshots of the server for one player: many moving objects, lost and
// late packets. The client always has to have exactly the state the server
// thinks it has.
static void TestDelta()
{
    CWorld sv;
    CHeadlessWorld cl;
    CHECK(sv.LoadLevel(CLynx::GetBaseDirLevel() + "testlvl/level1.lbsp"));
    CObj* player = AddTestObj(&sv, vec3_t::origin, 1.0f);
    std::vector<int> ids;
    for(int i=0;i<60;i++)
        ids.push_back(AddTestObj(&sv, vec3_t(i*2.0f, 0.1f*i, -3.0f*i), 1.0f)->GetID());

    srand(7);
    const auto rnd = []() { return rand()/(float)RAND_MAX - 0.5f; };
    std::map<uint32_t, world_state_t> known;
    std::deque<uint32_t> acks; // on the way to the server
    uint32_t acked = 0;
    unsigned int bytes = 0, count = 0, later = 0;
    std::map<int, vec3_t> center;
    for(int n=1;n<=400;n++)
    {
        for(int& id : ids)
        {
            CObj* obj = sv.GetObj(id);
            if(id%5 == 0) // does not move
                continue;
            obj->SetOrigin(obj->GetOrigin() + obj->GetVel()*0.05f + vec3_t(rnd(), rnd(), rnd())*0.05f);
            obj->SetVel(obj->GetVel()*0.95f + vec3_t(rnd(), rnd(), rnd())*2.0f);
            obj->SetRot(quaternion_t(vec3_t::yAxis, rnd()*6.0f));
            if(rand()%100 == 0)
                obj->SetScale(1.0f + 0.3f*rnd());
            if(rand()%50 == 0)
                obj->SetAnimation(rand()%2 ? ANIMATION_RUN : ANIMATION_ATTACK);
            if(rand()%200 == 0) // and a new one
            {
                sv.DelObj(id);
                id = AddTestObj(&sv, vec3_t(rnd()*200.0f, 0.0f, rnd()*200.0f), 1.0f)->GetID();
            }
        }
        player->SetOrigin(vec3_t(rnd(), rnd(), rnd())*10.0f);
        sv.Update(0.05f, n*50);

        const snapshot_view_t view = { player->GetID(), player->GetOrigin(), 45.0f, (uint32_t)n };
        const world_state_t current = sv.GetNetState();
        const auto base = known.find(acked);
        CStream stream;
        stream.SetSize(USHRT_MAX);
        world_state_t& state = known[current.worldid];
        sv.WriteSnapshot(&stream, current, base == known.end() ? NULL : &(*base).second, &view, &state);
        CHECK(!stream.GetWriteOverflow());
        if(base != known.end())
        {
            bytes += stream.GetBytesWritten();
            count++;
        }
        if(rand()%10 != 0) // otherwise it is lost
        {
            CHECK(cl.Serialize(false, &stream));
            CHECK(stream.GetBytesToRead() == 0);
            acks.push_back(current.worldid);
            const world_state_t received = cl.GetReceived();
            CHECK(received.GetObjCount() == sv.GetObjCount() && cl.GetObjCount() == sv.GetObjCount());
            for(WORLD_STATE_OBJITERCONST iter=state.ObjBegin();iter!=state.ObjEnd();iter++)
            {
                const world_state_obj_t* obj = received.FindObj((*iter).first);
                CHECK(obj && obj->time == (*iter).second.time);
                if(!obj)
                    continue;
                const obj_movement_t a = obj->state->GetMovement(), b = (*iter).second.state->GetMovement();
                CHECK(IsSame(a.origin, b.origin) && IsSame(a.vel, b.vel));
                CHECK(a.rot.x == b.rot.x && a.rot.y == b.rot.y && a.rot.z == b.rot.z && a.rot.w == b.rot.w);
                CHECK(obj->state->animation == sv.GetObj((*iter).first)->GetAnimation());
                CHECK(current.leveltime - obj->time <= 500);
                const vec3_t real = sv.GetObj((*iter).first)->GetOrigin();
                if(obj->time == current.leveltime)
                    CHECK((a.origin - real).Abs() < 0.01f);
                else
                {
                    later++;
                    CHECK((real - player->GetOrigin()).Abs() > 45.0f);
                }
            }
            // no rounding for the object of the player
            CHECK(IsSame(cl.GetObj(player->GetID())->GetOrigin(), player->GetOrigin()));
        }
        if(acks.size() > 3)
        {
            acked = acks.front();
            acks.pop_front();
        }
    }
    CHECK(later > 1000);
    CHECK(bytes/count < 60*16); // it was 48 bytes for every moving object
}

// An object that was moved to another place must not fly through the level
static void TestTeleport()
{
    obj_movement_t a = { vec3_t::origin, vec3_t::origin, quaternion_t() }, b = a;
    b.origin = vec3_t(100.0f, 0.0f, 0.0f);
    vec3_t origin;
    quaternion_t rot;
    obj_movement_t::Interpolate(a, b, 0.5f, &origin, &rot);
    CHECK(origin == a.origin);
    obj_movement_t::Interpolate(a, b, 1.0f, &origin, &rot);
    CHECK(origin == b.origin);
    b.origin = vec3_t(10.0f, 0.0f, 0.0f);
    obj_movement_t::Interpolate(a, b, 0.5f, &origin, &rot);
    CHECK(fabsf(origin.x - 5.0f) < 0.5f);
}

// A far object is only in every second snapshot, but moves as smooth as before
static void TestFarObjects()
{
    CWorld sv;
    CHeadlessWorld cl;
    CHECK(sv.LoadLevel(CLynx::GetBaseDirLevel() + "testlvl/level1.lbsp"));
    CObj* obj[2] = { AddTestObj(&sv, vec3_t(0.0f, 0.0f, 100.0f), 1.0f), AddTestObj(&sv, vec3_t(0.0f, 0.0f, 110.0f), 1.0f) };
    std::map<uint32_t, world_state_t> known;
    uint32_t acked = 0, sequence = 0;
    const uint32_t start = CLynxSys::GetTicks();
    int checked = 0;
    float worst = 0.0f;
    for(int i=0;i<150;i++)
    {
        const uint32_t ticks = CLynxSys::GetTicks();
        const auto pos = [&](uint32_t t) { const float a = 0.0015f*(t-start); return vec3_t(12.0f*sinf(a), 0.0f, 100.0f + 12.0f*cosf(a)); };
        for(CObj* o : obj)
        {
            o->SetOrigin(pos(ticks));
            o->SetVel((pos(ticks + 5) - pos(ticks - 5))*100.0f);
        }
        sv.Update(0.01f, ticks);
        if(i%5 == 0)
        {
            const snapshot_view_t view = { 0, vec3_t::origin, 45.0f, sequence++ };
            CStream stream;
            stream.SetSize(USHRT_MAX);
            const world_state_t current = sv.GetNetState();
            const auto base = known.find(acked);
            sv.WriteSnapshot(&stream, current, base == known.end() ? NULL : &(*base).second, &view, &known[current.worldid]);
            CHECK(cl.Serialize(false, &stream));
            acked = current.worldid;
        }
        cl.Update(0.01f, ticks);
        for(CObj* o : obj)
        {
            CObj* interp = cl.GetInterpWorld()->GetObj(o->GetID());
            if(!interp || i < 40)
                continue;
            worst = std::max(worst, (interp->GetOrigin() - pos(cl.GetRenderTime() + ticks - sv.GetLeveltime())).Abs());
            checked++;
        }
        CLynxSys::Delay(10);
    }
    CHECK(checked > 100);
    CHECK(worst < 0.5f); // it moves 0.9 between two snapshots
}

// An object with constant speed has to move with constant speed on the client
static void TestInterpolation()
{
    CWorld sv;
    CHeadlessWorld cl;
    CHECK(sv.LoadLevel(CLynx::GetBaseDirLevel() + "testlvl/level1.lbsp"));
    CObj* obj = AddTestObj(&sv, vec3_t::origin, 1.0f);
    obj->SetVel(vec3_t(20.0f, 0.0f, 0.0f));

    const uint32_t start = CLynxSys::GetTicks();
    uint32_t lastticks = 0;
    float last = 0.0f;
    int moved = 0;
    for(int i=0;i<80;i++)
    {
        const uint32_t ticks = CLynxSys::GetTicks();
        obj->SetOrigin(vec3_t(0.02f*(ticks-start), 0.0f, 0.0f));
        sv.Update(0.01f, ticks);
        if(i%5 == 0)
            SendSnapshot(&sv, &cl, NULL);
        cl.Update(0.01f, ticks);

        CObj* interp = cl.GetInterpWorld()->GetObj(obj->GetID());
        if(interp && i > 30)
        {
            const float x = interp->GetOrigin().x;
            if(lastticks)
            {
                const float step = x - last;
                const float ideal = 0.02f*(ticks - lastticks);
                CHECK(step > 0.5f*ideal && step < 1.5f*ideal);
                moved++;
            }
            last = x;
            lastticks = ticks;
        }
        CLynxSys::Delay(10);
    }
    CHECK(moved > 40);
}

// Another player stops at once. On the screen, it is a smooth stop, but the position is right all the time
static void TestSmoothPlayers()
{
    CWorld sv;
    CHeadlessWorld cl;
    CHECK(sv.LoadLevel(CLynx::GetBaseDirLevel() + "testlvl/level1.lbsp"));
    CObj* objs[2]; // player and zombie
    for(int i=0;i<2;i++)
    {
        objs[i] = AddTestObj(&sv, vec3_t(0.0f, 0.0f, 10.0f*i), 1.0f);
        objs[i]->SetResource(CLynx::GetBaseDirModel() + (i == 0 ? "player/player.md5mesh" : "zombie/zombie.md5mesh"));
    }
    const uint32_t start = CLynxSys::GetTicks();
    const float speed = 17.0f;
    const float TURN = 5.0f; // rad/s, also more than 180 degree
    float last[2] = {}, drop[2] = {}, lastspeed[2] = {}, runerror = 0.0f, error = 0.0f;
    float lastangle[2] = {}, turndrop[2] = {}, lastturn[2] = {}, turnerror = 0.0f;
    const auto getangle = [](const CObj* obj) {
        vec3_t dir;
        obj->GetRot().GetVec3(&dir, NULL, NULL);
        return atan2f(dir.x, dir.z);
    };
    const auto diff = [](const float a, const float b) { return fabsf(atan2f(sinf(a - b), cosf(a - b))); };
    bool run = false;
    uint32_t lastticks = 0;
    for(int i=0;i<160;i++)
    {
        const uint32_t ticks = CLynxSys::GetTicks();
        const float t = std::min(0.001f*(ticks - start), 0.8f);
        for(CObj* obj : objs)
        {
            obj->SetOrigin(vec3_t(speed*t, 0.0f, obj->GetOrigin().z));
            obj->SetVel(vec3_t(t < 0.8f ? speed : 0.0f, 0.0f, 0.0f));
            obj->SetRot(quaternion_t(vec3_t::yAxis, TURN*t));
            obj->SetAnimation(t < 0.8f ? ANIMATION_RUN : ANIMATION_IDLE);
        }
        sv.Update(0.01f, ticks);
        if(i%5 == 0)
            SendSnapshot(&sv, &cl, NULL);
        cl.Update(0.01f, ticks);
        CObj* seen[2] = { cl.GetInterpWorld()->GetObj(objs[0]->GetID()), cl.GetInterpWorld()->GetObj(objs[1]->GetID()) };
        if(seen[0] && seen[1] && ticks > lastticks)
        {
            for(int j=0;j<2;j++)
            {
                const float x = seen[j]->GetOrigin().x, now = 1000.0f*(x - last[j])/(ticks - lastticks);
                if(i > 40)
                    drop[j] = std::max(drop[j], lastspeed[j] - now);
                last[j] = x;
                lastspeed[j] = now;
                const float angle = getangle(seen[j]), turn = 1000.0f*diff(angle, lastangle[j])/(ticks - lastticks);
                if(i > 40)
                    turndrop[j] = std::max(turndrop[j], lastturn[j] - turn);
                lastangle[j] = angle;
                lastturn[j] = turn;
            }
            if(i > 25)
                turnerror = std::max(turnerror, diff(lastangle[0], lastangle[1]));
            if(i > 25) // the zombie is at the exact position
            {
                float& max = last[1] > 3.0f && last[1] < speed*0.7f ? runerror : error;
                max = std::max(max, fabsf(last[1] - last[0]));
            }
            run |= seen[0]->GetAnimation() == ANIMATION_RUN;
        }
        lastticks = ticks;
        CLynxSys::Delay(10);
    }
    const CObj* player = cl.GetInterpWorld()->GetObj(objs[0]->GetID());
    fprintf(stderr, "Stop: player %.1f slower in one frame, zombie %.1f. Wrong position: %.3f while running, %.3f at the stop\n", drop[0], drop[1], runerror, error);
    CHECK(run && player->GetAnimation() == ANIMATION_IDLE);
    CHECK((player->GetOrigin() - objs[0]->GetOrigin()).Abs() < 0.02f);
    CHECK(drop[0] < 0.5f*drop[1]);
    fprintf(stderr, "Turn: player %.1f rad/s slower in one frame, zombie %.1f. Max. %.1f degree wrong\n", turndrop[0], turndrop[1], turnerror*lynxmath::RADTODEG);
    CHECK(turndrop[0] < 0.6f*turndrop[1] && turnerror*lynxmath::RADTODEG < 6.0f);
    CHECK(diff(getangle(player), getangle(objs[0])) < 0.01f);
    CHECK(runerror < 0.05f && error < 0.5f);

    // A teleport is not a walk
    objs[0]->SetOrigin(vec3_t(200.0f, 0.0f, 0.0f));
    for(int i=0;i<30;i++)
    {
        sv.Update(0.01f, CLynxSys::GetTicks());
        if(i%5 == 0)
            SendSnapshot(&sv, &cl, NULL);
        cl.Update(0.01f, CLynxSys::GetTicks());
        const float x = player->GetOrigin().x;
        CHECK(x < 20.0f || x > 199.0f);
        CLynxSys::Delay(10);
    }
    CHECK(player->GetOrigin().x > 199.0f);
}

static void TestPhysics()
{
    CWorld world;
    CHECK(world.LoadLevel(CLynx::GetBaseDirLevel() + "urban/urban.lbsp"));
    for(int i=0;i<40;i++)
    {
        const vec3_t spawn = world.GetBSP()->GetRandomSpawnPoint().point;

        // monsters are larger than the player and don't fit into every spawn point
        CObj monster(&world);
        monster.SetRadius(2.83f);
        monster.SetOrigin(spawn);
        world.FindFreePosition(&monster);
        CHECK(!world.GetBSP()->IsBodyStuck(monster.GetOrigin(), monster.GetRadius()));

        // standing on the ground
        CObj player(&world);
        player.SetRadius(2.0f);
        player.SetOrigin(spawn);
        for(int j=0;j<200;j++)
            world.ObjMove(&player, 0.01f);
        for(int j=0;j<10;j++)
        {
            world.ObjMove(&player, 0.01f);
            CHECK(player.locGetIsOnGround());
        }

        // An overlapping object must not fall through the floor. As large as a monster:
        // something larger can slip off the narrow stairs of the level
        CObj stuck(&world);
        stuck.SetRadius(2.83f);
        stuck.SetOrigin(spawn);
        for(int j=0;j<300;j++)
            world.ObjMove(&stuck, 0.01f);
        CHECK(stuck.GetOrigin().y > player.GetOrigin().y - 0.5f); // the player is on the floor now
    }

    // point blank shot
    const vec3_t pos = world.GetBSP()->GetRandomSpawnPoint().point;
    CObj* target = AddTestObj(&world, pos, 4.0f);
    world_obj_trace_t trace;
    trace.start = pos + vec3_t(1.0f, 0.0f, 0.0f);
    trace.dir = vec3_t(-1.0f, 0.0f, 0.0f);
    trace.excludeobj_id = 0;
    world.TraceObj(&trace, 50.0f);
    CHECK(trace.hitobj == target);
    trace.dir = vec3_t(1.0f, 0.0f, 0.0f); // looking away
    world.TraceObj(&trace, 50.0f);
    CHECK(trace.hitobj == NULL);
}

// A floor with many triangles and a wall, far away from the origin
static void TestCollision(const std::string& tmpdir)
{
    const std::string obj = tmpdir + "/collision.obj";
    const std::string lbsp = tmpdir + "/collision.lbsp";
    const int n = 20; // floor tiles in one direction
    const float size = 7.3f, x0 = 300.0f, z0 = -400.0f;
    {
        std::ofstream f(obj);
        for(int i=0;i<=n;i++)
            for(int j=0;j<=n;j++)
                f << "v " << x0 + i*size << " 0 " << z0 + j*size << "\n";
        const float x1 = x0 + n*size, z1 = z0 + n*size;
        f << "v " << x0 << " 0 " << z0 << "\nv " << x1 << " 0 " << z0 << "\n"
          << "v " << x1 << " 50 " << z0 << "\nv " << x0 << " 50 " << z0 << "\n";
        f << "vt 0 0\nvn 0 1 0\nspawn " << (x0+x1)*0.5f << " 5 " << (z0+z1)*0.5f << "\nusemtl floor.jpg\n";
        const auto face = [&f](int a, int b, int c) {
            f << "f " << a << "/1/1 " << b << "/1/1 " << c << "/1/1\n";
        };
        for(int i=0;i<n;i++)
        {
            for(int j=0;j<n;j++)
            {
                const int v = i*(n+1) + j + 1;
                face(v, v+1, v+n+2);
                face(v, v+n+2, v+n+1);
            }
        }
        const int w = (n+1)*(n+1) + 1;
        face(w, w+1, w+2);
        face(w, w+2, w+3);
    }
    CKDTree tree;
    CHECK(tree.Load(obj, ""));
    CHECK(tree.WriteToBinary(lbsp));
    CWorld world;
    CHECK(world.LoadLevel(lbsp));

    const float radius = 2.0f;
    const vec3_t center(x0 + n*size*0.5f, 0.0f, z0 + n*size*0.5f);
    for(int i=0;i<200;i++)
    {
        const float angle = i*0.31f;
        const vec3_t offset(cosf(angle)*30.0f, 0.0f, sinf(angle)*30.0f);

        // bullets hit the floor at the right place
        bsp_sphere_trace_t trace;
        trace.start = center + offset + vec3_t(0.0f, 5.0f, 0.0f);
        trace.dir = vec3_t(-offset.x, -10.0f, -offset.z);
        trace.radius = 0.01f;
        world.GetBSP()->TraceSphere(&trace);
        CHECK(fabsf(trace.f - 0.497f) < 0.001f);
        CHECK(trace.p.m_n.y > 0.999f);

        // sliding over the floor: the triangle edges must not stop anything
        CObj player(&world);
        player.SetRadius(radius);
        player.SetOrigin(center + offset + vec3_t(0.0f, radius + 0.02f, 0.0f));
        const vec3_t start = player.GetOrigin();
        const vec3_t vel(cosf(angle*3.0f)*20.0f, 0.0f, sinf(angle*3.0f)*20.0f);
        for(int j=0;j<100;j++)
        {
            player.SetVel(vec3_t(vel.x, player.GetVel().y, vel.z));
            world.ObjMove(&player, 0.01f);
            CHECK(player.GetOrigin().y > radius);
        }
        CHECK(fabsf((player.GetOrigin() - start).Abs() - 20.0f) < 1.0f);

        // sliding along the wall
        player.SetOrigin(vec3_t(center.x + offset.x, radius + 0.02f, z0 + radius + 0.02f));
        const float startx = player.GetOrigin().x;
        for(int j=0;j<100;j++)
        {
            player.SetVel(vec3_t(14.0f, player.GetVel().y, -14.0f));
            world.ObjMove(&player, 0.01f);
            CHECK(player.GetOrigin().z > z0 + BODY_WIDTH);
        }
        CHECK(fabsf(player.GetOrigin().x - startx - 14.0f) < 1.0f);

        CHECK(player.GetOrigin().z < z0 + BODY_WIDTH + 0.1f); // a body is not as wide as it is high
        const vec3_t wall(center.x + offset.x, radius + 0.02f, z0);
        CHECK(!world.GetBSP()->IsBodyStuck(wall + vec3_t(0.0f, 0.0f, BODY_WIDTH + 0.02f), radius));
        CHECK(world.GetBSP()->IsBodyStuck(wall + vec3_t(0.0f, 0.0f, BODY_WIDTH - 0.05f), radius));
        CHECK(world.GetBSP()->IsBodyStuck(wall + vec3_t(0.0f, -0.07f, 5.0f), radius));

        // pushed into the floor: has to come out on the right side
        player.SetOrigin(center + offset + vec3_t(0.0f, radius - 0.01f*i, 0.0f));
        player.SetVel(vec3_t::origin);
        for(int j=0;j<50;j++)
            world.ObjMove(&player, 0.01f);
        CHECK(fabsf(player.GetOrigin().y - radius) < 0.05f);
    }
}

static CGameObjPlayer* AddTestPlayer(CWorld* world, const vec3_t& origin)
{
    CGameObjPlayer* player = new CGameObjPlayer(world);
    player->SetOrigin(origin);
    player->SetRadius(2.0f);
    world->AddObj(player, true);
    return player;
}

static void TestDamage()
{
    CWorld world;
    CHECK(world.LoadLevel(CLynx::GetBaseDirLevel() + "testlvl/level1.lbsp"));
    const vec3_t pos = world.GetBSP()->GetRandomSpawnPoint().point;

    // find a wall
    bsp_sphere_trace_t trace;
    trace.start = pos;
    trace.dir = vec3_t(500.0f, 0.0f, 0.0f);
    trace.radius = 0.2f;
    world.GetBSP()->TraceSphere(&trace);
    CHECK(trace.f < 1.0f);
    const vec3_t wall = pos + trace.dir*trace.f;

    // damage of an explosion at this wall
    CGameObjRocket rocket(&world);
    struct { vec3_t origin; int minhealth, maxhealth; } victims[] = {
        { wall - vec3_t(2.0f, 0.0f, 0.0f),  20,  20 },  // direct hit
        { wall - vec3_t(7.0f, 0.0f, 0.0f),  59,  61 },  // half of the splash radius
        { wall - vec3_t(13.0f, 0.0f, 0.0f), 100, 100 }, // too far away
        { wall + vec3_t(3.0f, 0.0f, 0.0f),  100, 100 }  // behind the wall
    };
    for(const auto& v : victims)
    {
        CGameObjPlayer* player = AddTestPlayer(&world, v.origin);
        rocket.DealDamageToNearbyObjs(wall, std::vector<CObj*>(1, player));
        CHECK(player->GetHealth() >= v.minhealth && player->GetHealth() <= v.maxhealth);
        world.DelObj(player->GetID());
        world.Update(0.01f, CLynxSys::GetTicks());
    }

    // a monster next to the player
    CGameObjPlayer* player = AddTestPlayer(&world, pos);
    CGameObjZombie* zombie = new CGameObjZombie(&world);
    zombie->SetOrigin(pos + vec3_t(5.0f, 0.0f, 0.0f));
    world.AddObj(zombie, true);
    zombie->currenttarget = player->GetID();
    const uint32_t start = CLynxSys::GetTicks();
    int hits = 0, health = player->GetHealth();
    for(int t=100;t<=3100;t+=50)
    {
        world.Update(0.05f, start + t);
        zombie->m_think.DoThink(world.GetLeveltime());
        if(player->GetHealth() < health)
            hits++;
        health = player->GetHealth();
        if(t == 400)
            CHECK(hits == 0); // the player has some time to react
        if(t == 1000)
            CHECK(hits == 1);
    }
    CHECK(hits >= 2 && hits <= 3); // one hit per second

    // out of range
    zombie->SetOrigin(pos + vec3_t(12.0f, 0.0f, 0.0f));
    for(int t=3150;t<=6000;t+=50)
    {
        world.Update(0.05f, start + t);
        zombie->m_think.DoThink(world.GetLeveltime());
    }
    CHECK(player->GetHealth() == health);
}

// A bad network connection: sits between client and server
class CBadNetwork
{
public:
    /// @param delay    one way, in ms. jitter: up to so much more
    /// @param loss     in percent
    /// @param reorder  in percent: these packets are late, and the next ones overtake them
    /// @param twice    in percent: these packets arrive two times
    /// @param stall    in ms: once per second, nothing arrives for this time
    CBadNetwork(int port, int serverport, uint32_t delay, uint32_t jitter, int loss, int reorder = 0, int twice = 0, uint32_t stall = 0) :
        m_delay(delay), m_jitter(jitter), m_loss(loss), m_reorder(reorder), m_twice(twice), m_stall(stall), m_random(1), m_dropped(0), m_overtaken(0)
    {
        enet_address_set_host(&m_server, "127.0.0.1");
        m_server.port = serverport;
        m_client.port = 0;
        ENetAddress any;
        any.host = ENET_HOST_ANY;
        any.port = port;
        for(int i=0;i<2;i++)
        {
            m_socket[i] = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
            enet_socket_set_option(m_socket[i], ENET_SOCKOPT_NONBLOCK, 1);
        }
        CHECK(enet_socket_bind(m_socket[0], &any) == 0); // to the client
        any.port = 0;
        CHECK(enet_socket_bind(m_socket[1], &any) == 0); // to the server
    }
    ~CBadNetwork()
    {
        enet_socket_destroy(m_socket[0]);
        enet_socket_destroy(m_socket[1]);
    }

    void Update()
    {
        const uint32_t now = CLynxSys::GetTicks();
        for(int i=0;i<2;i++)
        {
            uint8_t data[4096];
            ENetAddress from;
            ENetBuffer buffer;
            buffer.data = data;
            buffer.dataLength = sizeof(data);
            int len;
            while((len = enet_socket_receive(m_socket[i], &from, &buffer, 1)) > 0)
            {
                if(i == 0)
                    m_client = from;
                if((int)(Random()%100) < m_loss)
                {
                    m_dropped++;
                    continue;
                }
                packet_t packet;
                packet.time = now + m_delay + (m_jitter ? Random()%m_jitter : 0);
                if((int)(Random()%100) < m_reorder)
                    packet.time += 60 + Random()%60;
                packet.number = m_number[i]++;
                packet.data.assign(data, data + len);
                m_queue[i].push_back(packet);
                if((int)(Random()%100) < m_twice)
                {
                    packet.time += Random()%40;
                    m_queue[i].push_back(packet);
                }
            }
            if(now%1000 < m_stall)
                continue;
            for(size_t j=0;j<m_queue[i].size();)
            {
                packet_t& packet = m_queue[i][j];
                if((int32_t)(now - packet.time) < 0)
                {
                    j++;
                    continue;
                }
                m_overtaken += packet.number < m_latest[i];
                m_latest[i] = std::max(m_latest[i], packet.number);
                buffer.data = &packet.data[0];
                buffer.dataLength = packet.data.size();
                enet_socket_send(m_socket[1-i], i == 0 ? &m_server : &m_client, &buffer, 1);
                m_queue[i].erase(m_queue[i].begin() + j);
            }
        }
    }
    int GetDropped() const { return m_dropped; }
    int GetOvertaken() const { return m_overtaken; } ///< wrong order

private:
    uint32_t Random() { m_random = m_random*1103515245 + 12345; return (m_random >> 16) & 0x7fff; }

    struct packet_t { uint32_t time; uint32_t number; std::vector<uint8_t> data; };
    std::deque<packet_t> m_queue[2];
    ENetSocket m_socket[2];
    ENetAddress m_server, m_client;
    uint32_t m_delay, m_jitter; // one way, in ms
    int m_loss, m_reorder, m_twice; // in percent
    uint32_t m_stall;
    uint32_t m_random;
    int m_dropped, m_overtaken;
    uint32_t m_number[2] = {}, m_latest[2] = {};
};

// The complete game with one server and one client
struct game_t
{
    game_t(int port, int clientport=0) : server(&worldsv), svgame(&worldsv, &server),
                       clgame(&worldcl, NULL), client(&worldcl, &clgame), svtime(0)
    {
        ((CSubject<EventNewClientConnected>*)&server)->AddObserver(&svgame);
        ((CSubject<EventClientDisconnected>*)&server)->AddObserver(&svgame);
        CHECK(server.Create(port));
        CHECK(svgame.InitGame("testlvl/level1.lbsp"));
        CHECK(client.Connect("127.0.0.1", clientport ? clientport : port));
    }

    void UpdateServer()
    {
        const uint32_t ticks = CLynxSys::GetTicks() + svtime;
        worldsv.Update(0.01f, ticks);
        svgame.Update(0.01f, ticks);
        server.Update(0.01f, ticks);
    }

    void UpdateClient()
    {
        const uint32_t ticks = CLynxSys::GetTicks();
        if(client.IsInGame())
            worldcl.Update(0.01f, ticks);
        client.Update(0.01f, ticks);
    }

    void Run(int frames)
    {
        for(int i=0;i<frames;i++)
        {
            UpdateServer();
            UpdateClient();
            CLynxSys::Delay(10);
        }
    }

    CGameObjPlayer* GetPlayer()
    {
        if(server.GetClientCount() < 1)
            return NULL;
        return (CGameObjPlayer*)worldsv.GetObj((*server.GetClientBegin()).second->m_obj);
    }

    CWorld worldsv;
    CServer server;
    CGameZombie svgame;
    CHeadlessWorld worldcl;
    CGameZombie clgame;
    CClient client;
    uint32_t svtime; // to simulate a client that does not answer for some time
};

static void TestNetwork()
{
    const int port = 29999;
    game_t game(port);
    CServer& server = game.server;
    CClient& client = game.client;
    CWorldClient& worldcl = game.worldcl;

    CLynxSys::SetKeyState(13 /* SDL_SCANCODE_J */, true); // fire
    game.Run(150);
    CLynxSys::ReleaseAllKeys();

    CHECK(client.IsInGame());
    CHECK(server.GetClientCount() == 1);
    CHECK(worldcl.GetObjCount() >= 4); // 3 zombies + player
    CHECK(worldcl.GetLocalObj() != worldcl.GetLocalController());
    CHECK(worldcl.GetWorldID() > 0);

    // A key is pressed for a single frame
    game.GetPlayer()->GiveAllWeapons();
    CLynxSys::SetKeyState(32 /* SDL_SCANCODE_3 */, true);
    game.Run(1);
    CLynxSys::ReleaseAllKeys();
    game.Run(20);
    CHECK(game.GetPlayer()->GetWeapon()->type == WEAPON_SHOTGUN);
    CHECK(worldcl.m_hud.weapon == WEAPON_SHOTGUN);
    CHECK(worldcl.m_hud.clip == game.GetPlayer()->GetClip());

    // One key for the pistol and back, it only counts once if somebody holds it
    for(const weapon_type_t type : { WEAPON_PISTOL, WEAPON_SHOTGUN, WEAPON_PISTOL })
    {
        CLynxSys::SetKeyState(224 /* SDL_SCANCODE_LCTRL */, true);
        game.Run(25);
        CHECK(game.GetPlayer()->GetWeapon()->type == type && worldcl.m_hud.weapon == type);
        CLynxSys::ReleaseAllKeys();
        game.Run(5);
        CHECK(game.GetPlayer()->GetWeapon()->type == type);
    }
    game.GetPlayer()->ActivateWeapon(WEAPON_SHOTGUN);

    // The same for a Molotov cocktail
    CLynxSys::SetKeyState(10 /* SDL_SCANCODE_G */, true);
    game.Run(1);
    CLynxSys::ReleaseAllKeys();
    game.Run(20);
    CHECK(game.GetPlayer()->GetThrowables(THROW_MOLOTOV) == 1 && worldcl.m_hud.throwables[THROW_MOLOTOV] == 1);

    // Feedback for medkits and ammo, but not if nothing was taken
    CHECK(worldcl.m_hud.healtime == 0.0f && worldcl.m_hud.supplytime == 0.0f);
    const uint8_t healed = worldcl.m_hud.healed, supplied = worldcl.m_hud.supplied;
    game.GetPlayer()->SetHealth(50);
    int bullets = 100; // there is no space for it
    CHECK(game.GetPlayer()->GiveHealth() && game.GetPlayer()->GiveThrowable(THROW_MOLOTOV));
    CHECK(!game.GetPlayer()->GiveAmmo(WEAPON_PISTOL, bullets) && !game.GetPlayer()->GiveAmmo(WEAPON_K98, bullets) && bullets == 100);
    game.Run(20);
    CHECK(worldcl.m_hud.healed == (uint8_t)(healed + 1) && worldcl.m_hud.supplied == (uint8_t)(supplied + 1));
    CHECK(worldcl.m_hud.healtime > 0.0f && worldcl.m_hud.supplytime > 0.0f);
    worldcl.m_hud.UpdateAim(2.0f); // the renderer does this
    CHECK(worldcl.m_hud.healtime == 0.0f && worldcl.m_hud.supplytime == 0.0f);
    game.GetPlayer()->SetHealth(100);
    CHECK(!game.GetPlayer()->GiveHealth());
    game.GetPlayer()->ActivateWeapon(WEAPON_MP5); // another number of bullets is not a new box
    game.Run(20);
    CHECK(worldcl.m_hud.healtime == 0.0f && worldcl.m_hud.supplytime == 0.0f);
    game.GetPlayer()->ActivateWeapon(WEAPON_SHOTGUN);
    CLynxSys::SetKeyState(9 /* SDL_SCANCODE_F */, true);
    game.Run(1);
    CLynxSys::ReleaseAllKeys();
    game.Run(20);

    // Scoreboard
    (*server.GetClientBegin()).second->hud.score = 7;
    (*server.GetClientBegin()).second->hud.headshots = 300; // more than one byte
    (*server.GetClientBegin()).second->deaths = 3;
    game.Run(70);
    const std::vector<CScoreboard::entry_t>& scores = worldcl.m_scoreboard.m_entries;
    CHECK(scores.size() == 1);
    CHECK(worldcl.m_hud.headshots >= 300);
    CHECK(scores.size() == 1 && scores[0].score >= 7 && scores[0].deaths >= 3 &&
          (int)scores[0].objid == worldcl.GetLocalObj()->GetID());

    // The player respawns nearby. The client must not overrule this.
    const vec3_t spawn = game.GetPlayer()->GetOrigin() + vec3_t(0.0f, 20.0f, 0.0f);
    game.GetPlayer()->Respawn(spawn, quaternion_t());
    game.Run(15);
    CHECK((game.GetPlayer()->GetOrigin() - spawn).Abs() < 7.0f); // it is falling
    CHECK((worldcl.GetLocalController()->GetOrigin() - spawn).Abs() < 7.0f); // it is falling

    // A cheater wants to be somewhere else
    game.Run(100); // wait until the player stands on the floor
    const vec3_t before = game.GetPlayer()->GetOrigin();
    worldcl.GetLocalController()->SetOrigin(before + vec3_t(0.0f, 30.0f, 0.0f));
    game.Run(15);
    CHECK((game.GetPlayer()->GetOrigin() - before).Abs() < 1.0f);
    CHECK((worldcl.GetLocalController()->GetOrigin() - before).Abs() < 1.0f);

    // The client does not answer for a while
    for(int i=0;i<800;i++)
    {
        game.svtime += 10;
        game.UpdateServer();
    }
    game.Run(20);
    CHECK(client.IsInGame());
    CHECK(worldcl.GetWorldID() + 20 > game.worldsv.GetWorldID());

    // now some garbage
    ENetHost* host = enet_host_create(NULL, 2, 2, 0, 0);
    enet_host_compress_with_range_coder(host);
    ENetAddress address;
    enet_address_set_host(&address, "127.0.0.1");
    address.port = port;
    ENetPeer* peer = enet_host_connect(host, &address, 1, NET_VERSION);
    ENetPeer* wrongversion = enet_host_connect(host, &address, 1, NET_VERSION-1);
    for(int i=0;i<150;i++)
    {
        ENetEvent event;
        while(enet_host_service(host, &event, 0) > 0)
            if(event.type == ENET_EVENT_TYPE_RECEIVE)
                enet_packet_destroy(event.packet);

        if(peer->state == ENET_PEER_STATE_CONNECTED)
        {
            uint8_t data[64];
            for(size_t j=0;j<sizeof(data);j++)
                data[j] = rand();
            data[0] = NET_MAGIC;
            data[1] = NET_MSG_CLIENT_CTRL;
            size_t len = 1 + rand()%sizeof(data); // the range coder can't send empty packets
            if(i%3 == 0) // a valid login, so that the server looks at the garbage
            {
                const uint8_t login[] = { NET_MAGIC, NET_MSG_CLIENT_CHALLENGE, 4, 0, 'e', 'v', 'i', 'l', 0, 0, 0, 0 };
                memcpy(data, login, sizeof(login));
                len = sizeof(login);
            }
            ENetPacket* packet = enet_packet_create(data, len, 0);
            if(enet_peer_send(peer, 0, packet) != 0)
                enet_packet_destroy(packet);
        }
        game.UpdateServer();
        game.UpdateClient();
        CLynxSys::Delay(2);
    }
    CHECK(client.IsInGame());
    CHECK(server.GetClientCount() == 2);
    CHECK(wrongversion->state == ENET_PEER_STATE_DISCONNECTED);
    enet_host_destroy(host);

    // The client has to notice immediately that the server is gone
    server.Shutdown();
    for(int i=0;i<20 && client.IsRunning();i++)
    {
        game.UpdateClient();
        CLynxSys::Delay(10);
    }
    CHECK(!client.IsRunning());
}

// The cheats from the console
static void TestCheats()
{
    game_t game(29997);
    game.Run(60);
    CHECK(game.client.IsInGame());
    CGameObjPlayer* player = game.GetPlayer();
    bool killed;
    const auto cheat = [&](const char* cmd) {
        game.client.AddCommand(cmd);
        game.Run(15);
        std::string text;
        for(const std::string& message : game.client.TakeMessages())
            text += message + "\n";
        return text;
    };
    const auto shotgun = [&]() {
        player->ActivateWeapon(WEAPON_SHOTGUN);
        return player->GetWeapon()->type == WEAPON_SHOTGUN;
    };

    // At the start: only pistol and MP5
    CHECK(player->GetWeapon()->type == WEAPON_MP5);
    CHECK(player->HasWeapon(WEAPON_PISTOL) && !player->HasWeapon(WEAPON_K98) && !shotgun());

    CLynx::cfg.AddLine("sv_cheats 0");
    CHECK(cheat("idkfa").find("Cheats are off") != std::string::npos);
    CHECK(cheat("iddqd").find("Cheats are off") != std::string::npos);
    CHECK(!shotgun() && !player->GetGodMode());

    CLynx::cfg.AddLine("sv_cheats 1");
    CHECK(cheat("idkfa").find("all weapons") != std::string::npos);
    CHECK(shotgun());
    CHECK(cheat("iddqd").find("god mode on") != std::string::npos);
    player->SetHealth(GAME_OBJ_BASE_HEALTH);
    player->DealDamage(1000, player->GetOrigin(), vec3_t::xAxis, NULL, killed);
    CHECK(!killed && player->GetHealth() == GAME_OBJ_BASE_HEALTH);

    CLynx::cfg.AddLine("sv_cheats 0"); // the cheater is not a god any more
    player->DealDamage(10, player->GetOrigin(), vec3_t::xAxis, NULL, killed);
    CHECK(player->GetHealth() == GAME_OBJ_BASE_HEALTH - 10);
    CLynx::cfg.AddLine("sv_cheats 1");
    CHECK(cheat("iddqd").find("god mode off") != std::string::npos);
    player->DealDamage(10, player->GetOrigin(), vec3_t::xAxis, NULL, killed);
    CHECK(player->GetHealth() < GAME_OBJ_BASE_HEALTH);
    CLynx::cfg.AddLine("sv_cheats 0");

    // The weapons are gone after the death
    player->Respawn(player->GetOrigin(), quaternion_t());
    CHECK(player->GetWeapon()->type == WEAPON_MP5 && !player->HasWeapon(WEAPON_SHOTGUN));

    // The keys are for the console
    game.client.SetInputActive(false);
    CLynxSys::SetKeyState(30 /* SDL_SCANCODE_1 */, true);
    game.Run(20);
    CHECK(player->GetWeapon()->type == WEAPON_MP5);
    game.client.SetInputActive(true);
    game.Run(20);
    CHECK(player->GetWeapon()->type == WEAPON_PISTOL);
    CLynxSys::ReleaseAllKeys();
}

// Another player on the same server
struct player2_t
{
    player2_t(const int port, const char* password=NULL) : game(&world, NULL), client(&world, &game)
    {
        CHECK(client.Connect("127.0.0.1", port, password));
    }
    void Update()
    {
        const uint32_t ticks = CLynxSys::GetTicks();
        if(client.IsInGame())
            world.Update(0.01f, ticks);
        client.Update(0.01f, ticks);
    }
    CHeadlessWorld world;
    CGameZombie game;
    CClient client;
};

static CClientInfo* FindClient(CServer& server, const std::string& name)
{
    for(CLIENTITER iter=server.GetClientBegin();iter!=server.GetClientEnd();iter++)
        if((*iter).second->name == name)
            return (*iter).second;
    return NULL;
}

// Chat, names and the admin
static void TestCommands()
{
    CLynx::cfg.AddLine("sv_zombies 0"); // nobody is allowed to bite, this counts the deaths
    CLynx::cfg.AddLine("playername \"Anna\"");
    CLynx::cfg.AddLine("sv_adminpassword \"top secret\"");
    CLynx::cfg.AddLine("sv_testvar \"1\"");
    const int port = 29988;
    game_t game(port);
    game.Run(60);
    CHECK(game.client.IsInGame());
    player2_t second(port);
    const auto run = [&](const int frames) {
        for(int i=0;i<frames;i++)
        {
            second.Update();
            game.Run(1);
        }
    };
    const auto texts = [](CClient& client) {
        std::string text;
        for(const std::string& message : client.TakeMessages())
            text += message + "\n";
        return text;
    };
    const auto command = [&](CClient& client, const std::string& cmd) {
        texts(client);
        client.AddCommand(cmd);
        run(55); // not too many commands
        return texts(client);
    };
    const auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };
    run(60);
    CHECK(second.client.IsInGame());
    CHECK(FindClient(game.server, "Anna") && FindClient(game.server, "Anna (2)")); // both want the same name
    CHECK(has(texts(game.client), "Anna (2) has joined"));

    CHECK(has(command(second.client, "say Hello  you"), "Anna (2): Hello  you"));
    CHECK(has(texts(game.client), "Anna (2): Hello  you")); // everybody can read it
    CHECK(has(command(second.client, "name  Bert "), "Anna (2) is now Bert") && FindClient(game.server, "Bert"));
    CHECK(has(command(second.client, "name Anna"), "Bert is now Anna (2)"));
    CHECK(has(command(second.client, "name " + std::string(40, 'x')), "Invalid name"));
    CHECK(has(command(second.client, "name Bert"), "is now Bert"));
    CHECK(has(command(second.client, "nonsense"), "Unknown command"));

    // Only the admin can do this
    const char* admincommands[] = { "kick Anna", "map testlvl/level1", "restart", "set sv_testvar 5" };
    for(const char* cmd : admincommands)
        CHECK(has(command(second.client, cmd), "Only for the admin"));
    CHECK(game.svgame.GetNextLevel() == "" && CLynx::cfg.GetVarAsInt("sv_testvar", 0) == 1);
    CHECK(has(command(second.client, "admin top"), "Wrong password"));
    CHECK(!FindClient(game.server, "Bert")->admin);
    CHECK(has(command(game.client, "admin top secret"), "You are the admin"));
    CHECK(has(command(game.client, "set sv_testvar 5"), "sv_testvar is \"5\""));
    CHECK(CLynx::cfg.GetVarAsInt("sv_testvar", 0) == 5);
    CHECK(has(command(game.client, "set sv_adminpassword"), "secret") && !has(command(game.client, "set sv_adminpassword"), "top"));
    CHECK(has(command(game.client, "set playername x"), "Unknown setting"));
    CHECK(has(command(game.client, "map nonsense"), "testlvl/level1"));

    // Give up
    CClientInfo* bert = FindClient(game.server, "Bert");
    bert->hud.score = 9;
    CHECK(has(command(second.client, "kill"), "Bert has given up") && bert->deaths == 1);
    CHECK(has(command(game.client, "restart"), "starts again"));
    CHECK(bert->hud.score == 0 && bert->deaths == 0);

    // Too fast
    texts(second.client);
    for(int i=0;i<40;i++)
        second.client.AddCommand("say spam");
    run(30);
    const std::string spam = texts(second.client);
    int count = 0;
    for(size_t pos=0;(pos = spam.find("Bert: spam", pos)) != std::string::npos;pos++)
        count++;
    CHECK(count >= 3 && count <= 10 && has(spam, "Too many commands"));

    // Statistics
    const CNetStats& stats = second.client.GetNetStats();
    CHECK(stats.GetSnapshots().size() > 50 && stats.GetLoss() < 0.05f && stats.m_kbin > 0.1f && stats.m_packetsout > 5.0f);

    CHECK(has(command(game.client, "kick Be"), "Bert was kicked"));
    run(50);
    CHECK(!second.client.IsRunning() && second.client.GetDisconnectReason() == DISCONNECT_KICKED);
    CHECK(game.server.GetClientCount() == 1);
    CHECK(has(command(game.client, "map testlvl/level1"), "Next level") && game.svgame.GetNextLevel() == "testlvl/level1.lbsp");
    // An empty name in the menu
    for(const char* name : { "", "  " })
    {
        CLynx::cfg.AddLine(std::string("playername \"") + name + "\"");
        CHECK(CLynx::cfg.GetVarAsStr("playername", "x") == name);
        game.Run(55);
        CHECK(game.client.IsInGame() && FindClient(game.server, "Player"));
        CLynx::cfg.AddLine("playername \"Anna\"");
        game.Run(55);
        CHECK(FindClient(game.server, "Anna"));
    }
    game.server.Shutdown(DISCONNECT_RESTART);
    for(int i=0;i<50 && game.client.IsRunning();i++)
    {
        game.UpdateClient();
        CLynxSys::Delay(10);
    }
    CHECK(!game.client.IsRunning() && game.client.GetDisconnectReason() == DISCONNECT_RESTART);
    CLynx::cfg.AddLine("sv_adminpassword \"\"");
    CLynx::cfg.AddLine("playername \"Player\"");
    CLynx::cfg.AddLine("sv_zombies 3");
}

// Low, medium and high in the menu
static void TestGraphics(const std::string& tmpdir)
{
    const std::filesystem::path old = std::filesystem::current_path();
    std::filesystem::current_path(tmpdir); // not the settings.cfg of the player
    int fog = -1, samples = -1;
    for(int i=0;i<GRAPHICS_COUNT;i++)
    {
        CSettings::SetGraphics((graphics_t)i);
        CHECK(CSettings::GetGraphics() == i);
        CHECK(CLynx::cfg.GetVarAsInt("volumetricfog", -1) > fog && CLynx::cfg.GetVarAsInt("antialiasing", -1) > samples);
        fog = CLynx::cfg.GetVarAsInt("volumetricfog", -1);
        samples = CLynx::cfg.GetVarAsInt("antialiasing", -1);
    }
    std::ifstream file("settings.cfg");
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    CHECK(text.find("antialiasing \"4\"") != std::string::npos && text.find("volumetricfog \"2\"") != std::string::npos);
    CLynx::cfg.AddLine("antialiasing 8"); // from the player
    CHECK(CSettings::GetGraphics() == GRAPHICS_CUSTOM);
    CSettings::SetGraphics(GRAPHICS_CUSTOM); // no change
    CHECK(CLynx::cfg.GetVarAsInt("antialiasing", 0) == 8);
    CSettings::SetGraphics(GRAPHICS_HIGH);
    file.close();
    std::filesystem::remove("settings.cfg");
    std::filesystem::current_path(old);
}

// The port is open for everybody: strangers must not stop the game
static void TestStrangers()
{
    const int port = 29971;
    game_t game(port);
    game.Run(60);
    CHECK(game.client.IsInGame());

    struct stranger_t
    {
        stranger_t(const char* ip, const int port)
        {
            ENetAddress own;
            enet_address_set_host(&own, ip);
            own.port = 0;
            host = enet_host_create(&own, 64, 2, 0, 0);
            CHECK(host != NULL);
            enet_host_compress_with_range_coder(host);
            enet_address_set_host(&address, "127.0.0.1");
            address.port = port;
        }
        ~stranger_t() { enet_host_destroy(host); }
        ENetPeer* Connect() { return enet_host_connect(host, &address, 2, NET_VERSION); }
        void Update()
        {
            ENetEvent event;
            while(enet_host_service(host, &event, 0) > 0)
                if(event.type == ENET_EVENT_TYPE_RECEIVE)
                    enet_packet_destroy(event.packet);
        }
        ENetHost* host;
        ENetAddress address;
    };

    // One address can't get all connections
    {
        stranger_t stranger("127.0.0.2", port);
        for(int i=0;i<40;i++)
            stranger.Connect();
        for(int i=0;i<40;i++)
        {
            stranger.Update();
            game.Run(1);
        }
        CHECK(game.server.GetClientCount() == 1 + SV_CONNECTIONS_PER_IP);
        player2_t second(port);
        for(int i=0;i<60;i++)
        {
            stranger.Update();
            second.Update();
            game.Run(1);
        }
        CHECK(second.client.IsInGame() && game.client.IsInGame());
    }

    // Many addresses. They never answer, like packets with a wrong sender
    {
        std::vector<std::unique_ptr<stranger_t>> strangers;
        for(int i=0;i<10;i++)
            strangers.emplace_back(new stranger_t(("127.0.1." + std::to_string(i + 1)).c_str(), port));
        player2_t second(port);
        for(int i=0;i<150;i++)
        {
            stranger_t& stranger = *strangers[i%strangers.size()];
            ENetPeer* peer = stranger.Connect();
            enet_host_flush(stranger.host);
            if(peer)
                enet_peer_reset(peer);
            second.Update();
            game.Run(1);
        }
        CHECK(second.client.IsInGame() && game.client.IsInGame());
        CHECK(game.server.GetClientCount() <= SV_CONNECTIONS - SV_FREE_CONNECTIONS + 2);
    }

    // Too many messages, and a packet that is too large
    stranger_t stranger("127.0.0.3", port);
    ENetPeer* flood = stranger.Connect();
    ENetPeer* large = stranger.Connect();
    for(int i=0;i<40;i++)
    {
        stranger.Update();
        game.Run(1);
    }
    CHECK(flood->state == ENET_PEER_STATE_CONNECTED && large->state == ENET_PEER_STATE_CONNECTED);
    const int clients = game.server.GetClientCount();
    const std::vector<uint8_t> data(1024*1024);
    enet_peer_send(large, 0, enet_packet_create(data.data(), data.size(), ENET_PACKET_FLAG_RELIABLE));
    for(int i=0;i<5*SV_MAX_MESSAGES;i++)
        enet_peer_send(flood, 0, enet_packet_create(data.data(), 2, ENET_PACKET_FLAG_UNSEQUENCED));
    for(int i=0;i<40;i++)
    {
        stranger.Update();
        game.Run(1);
    }
    CHECK(game.server.GetClientCount() == clients - 1);
    CHECK(enet_list_empty(&large->sentReliableCommands) == 0); // never accepted
    CHECK(game.client.IsInGame());
}

// Password of the server, and a player with a lost connection
static void TestFriendlyFire()
{
    CLynx::cfg.AddLine("sv_waves 0");
    CLynx::cfg.AddLine("sv_zombies 3"); // without zombies, everybody is an enemy
    CLynx::cfg.AddLine("playername \"Anna\"");
    const int port = 29985;
    game_t game(port);
    game.Run(60);
    player2_t second(port);
    const auto run = [&](const int frames) {
        for(int i=0;i<frames;i++)
        {
            second.Update();
            game.Run(1);
        }
    };
    run(60);
    second.client.AddCommand("name Bert");
    run(30);
    CClientInfo* anna = FindClient(game.server, "Anna");
    CClientInfo* bert = FindClient(game.server, "Bert");
    CHECK(anna && bert);
    if(!anna || !bert)
        return;
    for(OBJITER iter=game.worldsv.ObjBegin();iter!=game.worldsv.ObjEnd();++iter)
        if((*iter).second->GetType() == GAME_OBJ_TYPE_ZOMBIE)
            game.worldsv.DelObj((*iter).first); // nobody else is allowed to bite
    CGameObjPlayer* shooter = CGameObjPlayer::Find(&game.worldsv, anna->m_obj);
    CGameObjPlayer* victim = CGameObjPlayer::Find(&game.worldsv, bert->m_obj);
    const auto message = [&]() {
        run(15);
        second.client.TakeMessages();
        std::string text;
        for(const std::string& line : game.client.TakeMessages())
            text += line + "\n";
        return text;
    };
    const auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };
    const auto set = [&](const char* factor, const char* reflect) {
        CLynx::cfg.AddLine(std::string("sv_friendlyfire ") + factor);
        CLynx::cfg.AddLine(std::string("sv_friendlyfire_reflect ") + reflect);
        for(CGameObjPlayer* player : { shooter, victim })
        {
            if(player->IsDead())
                player->Respawn();
            player->SetHealth(100);
        }
        shooter->ActivateWeapon(WEAPON_MP5);
    };
    bool killed;
    const auto shoot = [&](const int damage) {
        victim->DealBulletDamage(damage, victim->GetOrigin(), vec3_t::xAxis, shooter, killed, 1, false);
    };
    message();

    // Part of the damage
    static const struct { const char* factor; const char* reflect; int victim, shooter; } tests[] = {
        { "0.0", "0", 100, 100 }, { "0.2", "0", 92, 100 }, { "1.0", "0", 60, 100 }, { "7", "0", 60, 100 }, { "-1", "0", 100, 100 },
        { "0.0", "1", 100, 100 }, { "0.2", "1", 100, 92 }, { "1.0", "1", 100, 60 } };
    for(const auto& test : tests)
    {
        set(test.factor, test.reflect);
        shoot(40);
        CHECK(!killed && victim->GetHealth() == test.victim && shooter->GetHealth() == test.shooter);
    }

    // An explosion next to both: the own rocket always hurts
    const auto explode = [&]() {
        CGameObjRocket rocket(&game.worldsv);
        rocket.SetOwner(shooter->GetID());
        victim->SetOrigin(shooter->GetOrigin());
        rocket.DealDamageToNearbyObjs(shooter->GetOrigin(), { shooter, victim });
    };
    const uint8_t hits = anna->hud.hits;
    set("0.0", "0");
    explode();
    CHECK(shooter->GetHealth() == 20 && victim->GetHealth() == 100 && anna->hud.hits == hits); // no hit marker
    set("0.5", "0");
    explode();
    CHECK(shooter->GetHealth() == 20 && victim->GetHealth() == 60 && anna->hud.hits == (uint8_t)(hits + 1));

    // A zombie does not care
    set("0.0", "0");
    CGameObjZombie* zombie = new CGameObjZombie(&game.worldsv);
    zombie->SetOrigin(victim->GetOrigin() + vec3_t(0.0f, 500.0f, 0.0f));
    victim->DealDamage(30, victim->GetOrigin(), vec3_t::xAxis, zombie, killed);
    CHECK(victim->GetHealth() == 70);
    message();
    // Bert knows the direction: the attacker is at -x. Anna was not hit
    const CClientHUD::hurt_t& mark = second.world.m_hud.hurtmarks[0];
    CHECK(mark.time > 0.0f && sinf(mark.angle) < -0.99f);
    const CClientHUD& hurthud = second.world.m_hud;
    CHECK(hurthud.hurttime > 0.0f && hurthud.hurtstrength == 1.0f && hurthud.hurtkick == 1.0f); // the screen gets red
    second.world.m_hud.UpdateAim(HURT_TIME); // the renderer does this
    CHECK(mark.time == 0.0f && hurthud.hurttime == 0.0f);
    const uint8_t hurts = bert->hud.hurts;
    bert->hud.AddHurt(vec3_t(0.0f, 1.0f, 0.0f)); // the fire on the floor
    CHECK(bert->hud.hurts == hurts);
    victim->DealDamage(300, victim->GetOrigin(), vec3_t::xAxis, zombie, killed);
    CHECK(killed && has(message(), "Bert was killed by a zombie"));

    // Points and messages
    anna->hud.score = 0;
    set("1.0", "0");
    shoot(300);
    CHECK(killed && bert->deaths == 2 && anna->playerkills == 1 && anna->hud.score == 0); // no points for a teammate
    CHECK(has(message(), "Anna killed teammate Bert (MP5)"));
    set("1.0", "1");
    shoot(300);
    CHECK(!killed && victim->GetHealth() == 100 && bert->deaths == 2 && anna->playerkills == 1 && anna->deaths == 1);
    CHECK(has(message(), "Anna was killed by reflected friendly fire (MP5)"));
    set("0.0", "0");
    shooter->SetHealth(10);
    explode();
    CHECK(anna->deaths == 2 && has(message(), "Anna has killed themselves (Rocket Launcher)"));
    set("0.0", "0");
    zombie->DealBulletDamage(5000, zombie->GetOrigin(), vec3_t::xAxis, shooter, killed, 1, false);
    CHECK(killed && anna->zombiekills == 1 && anna->playerkills == 1);
    delete zombie;

    // The record of the multikills: 1.5 s between two kills are too long
    anna->ResetMultikill();
    for(const uint32_t t : { 1000u, 2400u, 3800u, 5400u, 6800u })
        anna->AddMultikill(t);
    CHECK(anna->multikill == 3);

    // The clients can see it
    run(70);
    const std::vector<CScoreboard::entry_t>& scores = game.worldcl.m_scoreboard.m_entries;
    const auto entry = std::find_if(scores.begin(), scores.end(), [](const CScoreboard::entry_t& e) { return e.name == "Anna"; });
    CHECK(entry != scores.end() && (*entry).zombies == 1 && (*entry).players == 1 && (*entry).deaths == 2 && (*entry).multikill == 3);

    // A deathmatch: no waves and no zombies
    CLynx::cfg.AddLine("sv_waves 0");
    CLynx::cfg.AddLine("sv_zombies 0");
    {
        CWorld world;
        CServer server(&world);
        CGameZombie deathmatch(&world, &server);
        CHECK(deathmatch.InitGame("testlvl/level1.lbsp") && !deathmatch.IsTeammate(shooter, victim));
        CLynx::cfg.AddLine("sv_zombies 3");
        CHECK(deathmatch.IsTeammate(shooter, victim));
    }
    CLynx::cfg.AddLine("sv_friendlyfire_reflect 0");
    CLynx::cfg.AddLine("playername \"Player\"");
}

static void TestLogin()
{
    CLynx::cfg.AddLine("sv_password \"\"");
    CHECK(CLynx::cfg.GetVarAsStr("sv_password", "x") == "");
    CLynx::cfg.AddLine("clientid \"\"");
    CLynx::cfg.AddLine("playername \"Host\"");
    const int port = 29987;
    game_t game(port);
    game.Run(60);
    game.client.SetInputActive(false); // all of them use the same settings here, this one keeps its name
    CLynx::cfg.AddLine("sv_password \"abc\"");
    CLynx::cfg.AddLine("clientid \"id1\"");
    CLynx::cfg.AddLine("playername \"Player\"");
    const auto run = [&](player2_t* player, player2_t* other=NULL) {
        for(int i=0;i<80;i++)
        {
            player->Update();
            if(other)
                other->Update();
            game.Run(1);
        }
        return player->client.IsInGame();
    };
    {
        player2_t wrong(port, "ab"), none(port);
        CHECK(!run(&wrong, &none) && !wrong.client.IsRunning() && !none.client.IsRunning());
        CHECK(wrong.client.GetDisconnectReason() == DISCONNECT_PASSWORD && !wrong.client.WasInGame());
        CHECK(game.server.GetClientCount() == 1);
    }

    std::unique_ptr<player2_t> player(new player2_t(port, "abc"));
    CHECK(run(player.get()));
    CClientInfo* info = FindClient(game.server, "Player");
    CHECK(info && info->clientid == "id1");
    const auto object = [&](CClientInfo* client) { return (CGameObjPlayer*)game.worldsv.GetObj(client->m_obj); };
    object(info)->GiveAllWeapons();
    object(info)->ActivateWeapon(WEAPON_K98);
    object(info)->SetGodMode(true);
    object(info)->SetHealth(42);
    info->hud.score = 12;
    info->deaths = 3;

    // Come back after a disconnect
    player.reset();
    game.Run(20);
    CHECK(game.server.GetClientCount() == 1);
    player.reset(new player2_t(port, "abc"));
    CHECK(run(player.get()));
    info = FindClient(game.server, "Player");
    CHECK(info && info->hud.score == 12 && info->deaths == 3);
    CHECK(info && object(info)->GetWeapon()->type == WEAPON_K98 && object(info)->HasWeapon(WEAPON_SNIPER));
    CHECK(info && object(info)->GetHealth() <= 42);

    // The connection is dead, but the server does not know it yet
    game.Run(170);
    CHECK(game.server.GetClientCount() == 2);
    {
        player2_t back(port, "abc");
        CHECK(run(&back));
        CHECK(game.server.GetClientCount() == 2);
        info = FindClient(game.server, "Player");
        CHECK(info && info->hud.score == 12);

        // A copy of the game with the same settings is another player
        player2_t copy(port, "abc");
        CHECK(run(&copy, &back) && back.client.IsInGame());
        CHECK(game.server.GetClientCount() == 3);
        CHECK(FindClient(game.server, "Player (2)") && FindClient(game.server, "Player (2)")->hud.score == 0);
    }

    // Host: this key is also the password
    game.server.SetHostKey("hostkey");
    CLynx::cfg.AddLine("clientid \"\"");
    CLynx::cfg.AddLine("playername \"Admin\"");
    player2_t host(port, "hostkey");
    CHECK(run(&host) && FindClient(game.server, "Admin") && FindClient(game.server, "Admin")->admin);

    // Full
    std::vector<std::unique_ptr<player2_t>> many;
    for(int i=0;i<MAXCLIENTS;i++)
        many.push_back(std::unique_ptr<player2_t>(new player2_t(port, "abc")));
    for(int i=0;i<100;i++)
    {
        for(const auto& iter : many)
            iter->Update();
        host.Update();
        game.Run(1);
    }
    int full = 0;
    for(const auto& iter : many)
        full += !iter->client.IsRunning() && iter->client.GetDisconnectReason() == DISCONNECT_FULL ? 1 : 0;
    CHECK(full >= 2);
    CHECK(game.server.GetClientCount() <= MAXCLIENTS);
    CLynx::cfg.AddLine("sv_password \"\"");
    CLynx::cfg.AddLine("playername \"Player\"");
}

static void TestNetStats()
{
    CNetStats stats;
    stats.AddSnapshot(1000, 254, 500, 7);
    stats.AddSnapshot(1050, 255, 500, 7);
    CHECK(stats.GetLoss() == 0.0f && stats.GetSnapshots().back().gap == 50);
    stats.AddSnapshot(1150, 1, 500, 7); // 0 is lost
    CHECK(stats.GetSnapshots().size() == 4 && fabsf(stats.GetLoss() - 0.25f) < 0.001f);
    for(int i=2;i<1000;i++)
        stats.AddSnapshot(1150 + 50*i, (uint8_t)i, 500, 7);
    CHECK(stats.GetSnapshots().size() == NETSTATS_HISTORY && stats.GetLoss() == 0.0f);
    stats.Update(1000, 0, 0, 0, 0);
    stats.Update(1500, 1024, 0, 5, 5);
    CHECK(stats.m_kbin == 0.0f); // too early
    stats.Update(3000, 4096, 2048, 40, 20);
    CHECK(fabsf(stats.m_kbin - 2.0f) < 0.01f && fabsf(stats.m_kbout - 1.0f) < 0.01f && fabsf(stats.m_packetsin - 20.0f) < 0.01f);
}

static void TestConsole()
{
    std::vector<std::string> sent;
    bool quit = false, ingame = false, remote = false;
    CConsole console({ [&]() { quit = true; },
                       [&](const std::string& cmd) { if(ingame) sent.push_back(cmd); return ingame; },
                       [&](const std::string& cmd, const std::string& value) { return cmd + "=" + value; },
                       [&]() { return remote; } });
    const auto enter = [&](const char* text) { console.TextInput(text); console.KeyEnter(); };

    enter("iddqd");
    CHECK(sent.empty() && console.GetLine(0) == "Start a game first");
    ingame = true;
    enter("^IDKFA");
    enter("\xc3\xae" "ddqd"); // dead key: ^ and i
    CHECK(sent.size() == 2 && sent[0] == "idkfa" && sent[1] == "iddqd");
    enter("");
    enter("   ");
    CHECK(console.GetLine(1) == "> iddqd" || console.GetLine(0) == "> iddqd");

    CLynx::cfg.AddLine("sv_testvar 1");
    enter("sv_testvar 25");
    CHECK(CLynx::cfg.GetVarAsInt("sv_testvar", 0) == 25);
    remote = true;
    enter("sv_testvar 7");
    CHECK(CLynx::cfg.GetVarAsInt("sv_testvar", 0) == 25);
    CHECK(sent.back() == "set sv_testvar 7"); // maybe we are the admin there
    remote = false;
    enter("SAY  Hello \"you\" ");
    CHECK(sent.back() == "say Hello \"you\"");
    enter("connect 1.2.3.4:5");
    CHECK(console.GetLine(0) == "connect=1.2.3.4:5");
    console.OpenChat();
    CHECK(console.IsOpen() && console.GetInput() == "say ");
    console.TextInput("\xc3\xbc" "x");
    console.KeyBackspace();
    console.KeyBackspace(); // both bytes
    CHECK(console.GetInput() == "say ");
    enter("hi");
    CHECK(!console.IsOpen() && sent.back() == "say hi");
    console.OpenChat();
    console.KeyEnter(); // nothing to say
    CHECK(!console.IsOpen() && sent.back() == "say hi");
    enter("sv_testvar");
    CHECK(console.GetLine(0) == "sv_testvar is \"25\"");
    enter("sv_testvar \"a b\"");
    CHECK(CLynx::cfg.GetVarAsStr("sv_testvar", "") == "a b");
    enter("nonsense 1");
    CHECK(console.GetLine(0) == "Unknown command: nonsense");
    CHECK(CLynx::cfg.GetVar("nonsense", "", false) == NULL);

    // History and completion
    console.KeyHistory(-1);
    console.KeyHistory(-1);
    CHECK(console.GetInput() == "sv_testvar \"a b\"");
    console.KeyHistory(1);
    console.KeyHistory(1);
    console.KeyHistory(1);
    CHECK(console.GetInput() == "");
    console.TextInput("sv_testv");
    console.KeyTab();
    CHECK(console.GetInput() == "sv_testvar ");
    console.Toggle();
    CHECK(console.IsOpen() && console.GetInput() == "");
    console.KeyBackspace();
    console.TextInput("id");
    console.KeyTab(); // iddqd, idkfa
    CHECK(console.GetInput() == "id" && console.GetLine(0) == "iddqd  idkfa  ");
    console.TextInput(std::string(1000, 'x').c_str());
    CHECK(console.GetInput().size() == CONSOLE_MAX_INPUT);
    console.KeyEnter();
    console.TextInput("a");
    for(int i=0;i<CONSOLE_MAX_INPUT;i++)
        console.TextInput("\xc3\xbc");
    CHECK(console.GetInput().size() == CONSOLE_MAX_INPUT-1); // no half character

    for(int i=0;i<1000;i++)
        console.Print("line");
    console.KeyScroll(5000);
    console.KeyScroll(-10000);
    enter("clear");
    CHECK(console.GetLine(0) != "clear" && !quit);
    enter("quit");
    CHECK(quit);
}

// A target that flies from left to right, and back
class CTestTarget : public CGameObjZombie
{
public:
    CTestTarget(CWorld* world) : CGameObjZombie(world), hits(0) {}
    virtual void DealDamage(int, const vec3_t&, const vec3_t&, CGameObj*, bool&) { hits++; }
    int hits;
};

// Shoot at a moving target over a bad connection
static void TestBadNetwork()
{
    CLynx::cfg.AddLine("sv_lagcompensation 1");
    game_t game(29995, 29996);
    CBadNetwork network(29996, 29995, 50, 20, 5); // ping: 100-140 ms, 5% packet loss
    game.UpdateServer(); // now the monsters are in the world
    std::vector<int> ids;
    for(OBJITER iter=game.worldsv.ObjBegin();iter!=game.worldsv.ObjEnd();iter++)
        ids.push_back((*iter).first);
    for(size_t i=0;i<ids.size();i++)
        game.worldsv.DelObj(ids[i]); // no monsters

    CTestTarget* target = new CTestTarget(&game.worldsv);
    target->SetRadius(1.0f);
    target->SetFlags(OBJ_FLAGS_NOGRAVITY);
    game.worldsv.AddObj(target, true);
    const float speed = 20.0f;

    int shots = 0, moved = 0, stalled = 0, frames = 0;
    uint32_t nextshot = 0, lastticks = 0;
    float lastx = 0.0f;
    bool lastvalid = false;
    const uint32_t start = CLynxSys::GetTicks();
    while(CLynxSys::GetTicks() - start < 11000)
    {
        const uint32_t ticks = CLynxSys::GetTicks();
        CGameObjPlayer* player = game.GetPlayer();
        if(player)
        {
            // x = -8..8 relative to the player, 12 m in front of it
            const float way = fmodf(0.001f*speed*(ticks - start), 32.0f);
            const float x = way < 16.0f ? way - 8.0f : 24.0f - way;
            target->SetOrigin(player->GetEyePos() + vec3_t(x, 0.0f, -6.0f));
            target->SetVel(vec3_t(way < 16.0f ? speed : -speed, 0.0f, 0.0f));
        }
        game.UpdateServer();
        network.Update();
        CLynxSys::ReleaseAllKeys();
        CObj* seen = game.worldcl.GetInterpWorld()->GetObj(target->GetID());
        if(ticks - start < 1500)
            CLynxSys::SetKeyState(31 /* SDL_SCANCODE_2 */, true); // MP5, the first shot of the pistol is not immediate
        else if(seen && player)
        {
            const float x = seen->GetOrigin().x - game.worldcl.GetLocalController()->GetOrigin().x;
            if(ticks > nextshot && ticks - start < 10000 && // the last shot needs some time to arrive
               fabsf(x) < 0.4f) // target is in the crosshair
            {
                CLynxSys::SetKeyState(13 /* SDL_SCANCODE_J */, true);
                nextshot = ticks + 1500;
                shots++;
            }
            // is it moving smoothly?
            if(lastvalid && fabsf(x) < 5.0f)
            {
                const float step = fabsf(x - lastx)/(0.001f*speed*(ticks - lastticks));
                frames++;
                if(step < 0.3f)
                    stalled++;
                else if(step < 2.0f)
                    moved++;
            }
            lastx = x;
            lastvalid = true;
        }
        lastticks = ticks;
        game.UpdateClient();
        CLynxSys::Delay(10);
    }
    CLynxSys::ReleaseAllKeys();
    fprintf(stderr, "Bad network: %i of %i shots hit, %i of %i frames smooth, %i stalled, %i packets lost\n",
            target->hits, shots, moved, frames, stalled, network.GetDropped());
    CHECK(network.GetDropped() > 0);
    CHECK(shots >= 5);
    CHECK(target->hits == shots);
    CHECK(moved > frames*9/10);
}

// The server checks the shots of a client, and only the shooter does not get the effects
static void TestShotRules()
{
    CWorld world; // no level
    const uint32_t start = CLynxSys::GetTicks() + 1000;
    uint32_t time = 0;
    CGameObjPlayer* player = AddTestPlayer(&world, vec3_t(0.0f, -1.75f, 0.0f));
    const auto wait = [&](uint32_t ms) { time += ms; world.Update(0.001f*ms, start + time); };
    wait(10);
    player->GiveAllWeapons();
    player->ActivateWeapon(WEAPON_MP5);
    wait(3000);

    // A client that wants to fire every 10 ms is not faster than the weapon
    uint16_t id = 0;
    int shots = 0;
    for(int i=0;i<100;i++)
    {
        shots += player->CmdShot(WEAPON_MP5, AIM_STANDING, ++id);
        wait(10);
    }
    CHECK(shots >= 1000/70 && shots <= 1000/70 + 7); // the tolerance is only there once
    CHECK(player->GetClip() == 30 - shots);

    // Late packets: all shots of 300 ms arrive at once
    player->GiveAllWeapons();
    wait(3000);
    const int clip = player->GetClip();
    for(int i=0;i<4;i++)
        CHECK(player->CmdShot(WEAPON_MP5, AIM_STANDING, ++id));
    CHECK(player->GetClip() == clip - 4);

    CHECK(!player->CmdShot(WEAPON_K98, AIM_STANDING, ++id)); // not in the hand
    wait(3000);
    while(player->GetClip() > 0)
    {
        CHECK(player->CmdShot(WEAPON_MP5, AIM_STANDING, ++id));
        wait(70);
    }
    CHECK(!player->CmdShot(WEAPON_MP5, AIM_STANDING, ++id)); // empty

    // Who gets the muzzle flash?
    player->ActivateWeapon(WEAPON_PISTOL);
    wait(3000);
    CHECK(player->CmdShot(WEAPON_PISTOL, AIM_SIGHTS, ++id));
    wait(10);
    int hidden = 0;
    const world_state_t current = world.GetNetState();
    for(const int viewer : { player->GetID(), player->GetID() + 1000 })
    {
        const snapshot_view_t view = { viewer, player->GetOrigin(), 45.0f, 0 };
        CStream stream;
        stream.SetSize(USHRT_MAX);
        world_state_t known;
        world.WriteSnapshot(&stream, current, NULL, &view, &known);
        CHECK(known.ObjStateExists(player->GetID()));
        for(OBJITER iter=world.ObjBegin();iter!=world.ObjEnd();iter++)
            if((*iter).second->GetHiddenFor() != 0)
            {
                hidden++;
                CHECK(known.ObjStateExists((*iter).first) == (viewer != player->GetID()));
            }
    }
    CHECK(hidden >= 4); // at least the flash and the sound, for two viewers
}

// The client shows the blood without waiting for the server, so both have to hit the same zombies
static void TestShotBlood()
{
    CWorld sv, cl;
    CHECK(sv.LoadLevel(CLynx::GetBaseDirLevel() + "testlvl/level1.lbsp"));
    CHECK(cl.LoadLevel(CLynx::GetBaseDirLevel() + "testlvl/level1.lbsp"));
    CGameObjPlayer* player = AddTestPlayer(&sv, sv.GetBSP()->GetRandomSpawnPoint().point);
    const uint32_t start = CLynxSys::GetTicks() + 1000;
    int shots = 0, hits = 0, wrong = 0;
    for(int n=0;n<400;n++)
    {
        sv.Update(0.01f, start + 5000*n);
        std::map<int, int> ids; // client -> server
        std::vector<CGameObjZombie*> zombies;
        for(int i=0;i<6;i++)
        {
            CGameObjZombie* zombie = new CGameObjZombie(&sv);
            const float angle = CLynx::randfabs()*2.0f*lynxmath::PI, dist = 2.0f + 12.0f*CLynx::randfabs();
            zombie->SetOrigin(player->GetOrigin() + vec3_t(sinf(angle)*dist, CLynx::randfabs() - 0.5f, cosf(angle)*dist));
            zombie->SetRot(quaternion_t(vec3_t::yAxis, CLynx::randfabs()*6.0f));
            zombie->SetHealth(100000);
            sv.AddObj(zombie, true);
            zombies.push_back(zombie);
        }
        const weapon_type_t types[] = { WEAPON_MP5, WEAPON_K98, WEAPON_SHOTGUN, WEAPON_DOUBLE_SHOTGUN };
        const weapon_type_t type = types[n%4];
        player->GiveAllWeapons();
        player->ActivateWeapon(type);
        sv.Update(0.01f, start + 5000*n + 3000);
        for(const CGameObjZombie* zombie : zombies) // they have moved
        {
            CObj* copy = new CObj(&cl);
            copy->SetResource(zombie->GetResource());
            copy->SetScale(zombie->GetScale());
            copy->SetOrigin(zombie->GetOrigin());
            copy->SetRot(zombie->GetRot());
            copy->SetRadius(zombie->GetRadius());
            cl.AddObj(copy, true);
            ids[copy->GetID()] = zombie->GetID();
        }
        const vec3_t target = zombies[0]->GetOrigin() + vec3_t(CLynx::randfabs() - 0.5f, 1.0f + 3.0f*CLynx::randfabs(), CLynx::randfabs() - 0.5f);
        const vec3_t way = target - player->GetEyePos();
        player->SetLookDir(quaternion_t(vec3_t::yAxis, atan2f(-way.x, -way.z))*
                           quaternion_t(vec3_t::xAxis, atan2f(way.y, sqrtf(way.x*way.x + way.z*way.z))));
        vec3_t dir, up, side;
        player->GetLookDir().GetVec3(&dir, &up, &side);
        ownshot_t shot;
        shot.weapon = (uint8_t)type;
        shot.Trace(&cl, 0, n + 1, player->GetEyePos(), -dir, side, up, weapon_t::Get(type)->GetSpread(AIM_STANDING));
        CHECK(player->CmdShot(type, AIM_STANDING, (uint16_t)(n + 1)));
        std::set<int> expected, seen;
        for(CGameObjZombie* zombie : zombies)
            if(zombie->GetHealth() < 100000)
                expected.insert(zombie->GetID());
        for(const ownshot_t::victim_t& victim : shot.victims)
            seen.insert(ids[victim.objid]);
        shots++;
        hits += (int)expected.size();
        wrong += expected != seen;
        for(CGameObjZombie* zombie : zombies)
            sv.DelObj(zombie->GetID());
        for(const auto& id : ids)
            cl.DelObj(id.first);
        cl.Update(0.01f, start + 5000*n);
    }
    fprintf(stderr, "Blood: %i shots, %i zombies hit, %i shots different on the client\n", shots, hits, wrong);
    CHECK(hits > 150);
    CHECK(wrong <= 2); // rounding at the edge of a box
}

// The client fires without waiting for the server. Whatever the network does: every shot that the
// player has seen has to be a shot on the server, only once, and with the same bullets
static void TestShots()
{
    struct net_t
    {
        const char* name;
        int delay, jitter, loss, reorder, twice, stall;
    };
    const net_t nets[] = {
        { "perfect",    0,   0,  0,  0,  0,   0 },
        { "slow",     150,   0,  0,  0,  0,   0 }, // ping 300 ms
        { "jitter",    30, 100,  0,  0,  0,   0 },
        { "loss",      40,  10, 20,  0,  0,   0 },
        { "disorder",  40,  10,  0, 30, 20,   0 },
        { "stalls",    40,  10,  0,  0,  0, 250 },
        { "all",       60,  40, 10, 15, 10, 120 },
    };
    struct player_t
    {
        player_t(const net_t& net, int port) : game(port, port + 1),
            network(port + 1, port, net.delay, net.jitter, net.loss, net.reorder, net.twice, net.stall) {}
        game_t game;
        CBadNetwork network;
        int seen = 0, doubled = 0;
        uint8_t shots = 0;
        std::vector<vec3_t> holes;      // on the client
        std::map<int, vec3_t> impacts;  // on the server
        std::set<int> flashes;          // same, one for every shot
    };
    std::vector<std::unique_ptr<player_t>> players;
    for(const net_t& net : nets)
        players.emplace_back(new player_t(net, 29800 + 2*(int)players.size()));
    for(auto& player : players)
    {
        std::vector<int> ids;
        player->game.UpdateServer();
        for(OBJITER iter=player->game.worldsv.ObjBegin();iter!=player->game.worldsv.ObjEnd();iter++)
            ids.push_back((*iter).first);
        for(const int id : ids) // no monsters
            player->game.worldsv.DelObj(id);
    }

    const uint32_t start = CLynxSys::GetTicks();
    bool armed = false;
    for(uint32_t t=0;t<15000;t=CLynxSys::GetTicks()-start)
    {
        CLynxSys::ReleaseAllKeys();
        const auto key = [](int scancode, bool down) { if(down) CLynxSys::SetKeyState(scancode, true); };
        const int FIRE = 13, MP5 = 31, PISTOL = 30, SHOTGUN = 32, RELOAD = 21; // SDL_SCANCODE_J, 2, 1, 3, R
        key(MP5, t >= 2500 && t < 2600);
        key(FIRE, t >= 3600 && t < 4900);                      // automatic
        key(PISTOL, t >= 4700 && t < 4800);                    // other weapon, the fire key is down
        key(FIRE, t >= 6000 && t < 7500 && t%250 < 60);        // clicks
        key(SHOTGUN, t >= 7600 && t < 7700);
        key(FIRE, t >= 8700 && t < 11500 && t%1000 < 100);
        key(RELOAD, t >= 9900 && t < 10800);                   // also while there is a shot
        key(MP5, t >= 11600 && t < 11700);
        key(FIRE, t >= 12500 && t < 13300);
        if(!armed && t > 2000)
        {
            armed = true;
            for(auto& player : players)
                if(player->game.GetPlayer())
                    player->game.GetPlayer()->GiveAllWeapons();
        }
        for(auto& p : players)
        {
            p->game.UpdateServer();
            p->network.Update();
            p->game.UpdateClient();
            CGameObjPlayer* player = p->game.GetPlayer();
            if(!player)
                continue;
            const CClientHUD& hud = p->game.worldcl.m_hud;
            if(hud.shots != p->shots)
            {
                CHECK((uint8_t)(hud.shots - p->shots) == 1);
                p->shots = hud.shots;
                p->seen++;
                for(const ownshot_t::bullet_t& bullet : hud.ownshot.bullets)
                    if(!bullet.walls.empty() && hud.ownshot.bullets.size() == 1) // a shotgun does not have dust for everything
                        p->holes.push_back(bullet.walls[0].first);
            }
            for(OBJITER iter=p->game.worldsv.ObjBegin();iter!=p->game.worldsv.ObjEnd();iter++)
            {
                const CObj* obj = (*iter).second;
                if(obj->GetHiddenFor() != player->GetID())
                    continue;
                if(obj->GetParticleSystemName().compare(0, 4, "dust") == 0)
                    p->impacts[obj->GetID()] = obj->GetOrigin();
                else if(obj->GetParticleSystemName().compare(0, 4, "muzz") == 0)
                    p->flashes.insert(obj->GetID());
            }
            // The effects are already there, they must not come again from the server
            for(OBJITER iter=p->game.worldcl.ObjBegin();iter!=p->game.worldcl.ObjEnd();iter++)
            {
                const std::string name = (*iter).second->GetParticleSystemName() + (*iter).second->GetResource();
                for(const char* effect : { "dust|", "muzz|", "trai", "sound/weapon/mp5.ogg", "sound/weapon/pistol.ogg", "sound/weapon/shotgun.ogg", "sound/impact" })
                    p->doubled += name.find(effect) != std::string::npos;
            }
        }
        CLynxSys::Delay(5);
    }
    CLynxSys::ReleaseAllKeys();

    for(size_t i=0;i<players.size();i++)
    {
        player_t& p = *players[i];
        float miss = 0.0f;
        for(const vec3_t& hole : p.holes)
        {
            float nearest = 1000.0f;
            for(const auto& impact : p.impacts)
                nearest = std::min(nearest, (impact.second - hole).Abs());
            miss = std::max(miss, nearest);
        }
        fprintf(stderr, "Shots, network %-9s client %i, server %i, %i holes, max. %.3f beside, %i effects twice, %i packets lost, %i in the wrong order\n",
                nets[i].name, p.seen, (int)p.flashes.size(), (int)p.holes.size(), miss, p.doubled, p.network.GetDropped(), p.network.GetOvertaken());
        CHECK(p.game.client.IsInGame());
        CHECK(p.seen >= 25); // with a high ping, another weapon takes longer
        CHECK(p.seen == (int)p.flashes.size());
        CHECK(p.game.GetPlayer() && p.game.worldcl.m_hud.clip == p.game.GetPlayer()->GetClip());
        CHECK(p.holes.size() > 20 && miss < 0.1f);
        CHECK(p.doubled == 0);
        CHECK(nets[i].loss == 0 || p.network.GetDropped() > 0);
        CHECK(nets[i].reorder == 0 || p.network.GetOvertaken() > 0);
    }
}

// A bot that runs and jumps around, with a bad network. This uses its own
// clock, so it is much faster than a real game.
struct movebot_t
{
    movebot_t(const std::string& level, unsigned int seed) : rejected(0), moved(0.0f), random(seed), game(&world, NULL)
    {
        CHECK(world.LoadLevel(CLynx::GetBaseDirLevel() + level));
        obj = AddTestObj(&world, vec3_t::origin, 2.0f);
        Spawn(10000);
    }
    float Random() { random = random*1103515245 + 12345; return ((random >> 16) & 0x7fff)/32768.0f; }
    void Spawn(uint32_t time)
    {
        obj->SetOrigin(world.GetBSP()->GetRandomSpawnPoint().point);
        obj->SetVel(vec3_t::origin);
        world.FindFreePosition(obj);
        check.Reset(obj->GetOrigin(), time);
    }

    // cheat: is called before the position is sent
    template<typename T> void Run(const float seconds, T cheat)
    {
        uint32_t now = 10000, movetime = 0, lastsend = 0, lastarrival = 0;
        std::vector<std::string> cmds;
        while(now < 10000 + (uint32_t)(seconds*1000.0f))
        {
            // the framerate is not constant, and sometimes the game hangs
            const uint32_t frame = Random() < 0.002f ? 300 : 5 + (uint32_t)(Random()*25.0f);
            const float dt = std::min(0.001f*frame, 0.15f);
            now += frame;
            if(Random() < 0.03f) // do something else
            {
                cmds.clear();
                const char* keys[] = { "+mf", "+mb", "+ml", "+mr" };
                for(const char* key : keys)
                    if(Random() < 0.4f)
                        cmds.push_back(key);
                obj->SetRot(quaternion_t(vec3_t::yAxis, Random()*2.0f*lynxmath::PI));
            }
            std::vector<std::string> framecmds(cmds);
            if(Random() < 0.05f)
                framecmds.push_back("+jmp");
            world.ObjMove(obj, dt);
            movetime += (uint32_t)(dt*1000.0f + 0.5f);
            game.ClientMove(obj, framecmds);
            if(obj->GetOrigin().y < -500.0f)
                Spawn(now);
            if(now - lastsend < 50)
                continue;
            lastsend = now;
            if(Random() < 0.05f)
                continue; // packet loss
            vec3_t pos = obj->GetOrigin();
            uint32_t senttime = movetime;
            cheat(this, &pos, &senttime);
            // ping 50-90 ms, sometimes there is a longer lag
            const uint32_t arrival = std::max(lastarrival, now + 50 + (uint32_t)(Random()*40.0f) +
                                                           (Random() < 0.005f ? 600 : 0));
            lastarrival = arrival;
            const vec3_t old = check.GetPos();
            const char* error = check.Move(&world, pos, 2.0f, old, senttime, arrival);
            if(error)
            {
                rejected++;
                obj->SetOrigin(check.GetPos());
                obj->SetVel(vec3_t::origin);
                check.Reset(check.GetPos(), arrival);
            }
            else
                moved += (check.GetPos() - old).Abs();
        }
    }

    int rejected;
    float moved;
    unsigned int random;
    CWorld world;
    CGameZombie game;
    CObj* obj;
    CMoveCheck check;
};

static void TestMoveCheck()
{
    const char* levels[] = { "testlvl/level1.lbsp", "urban/urban.lbsp", "crossing/crossing.lbsp" };
    for(const char* level : levels)
    {
        movebot_t bot(level, 1);
        bot.Run(120.0f, [](movebot_t*, vec3_t*, uint32_t*) {});
        CHECK(bot.rejected <= 1); // very rare, the collision detection is not perfect
        CHECK(bot.moved > 100.0f);
    }

    // Now the cheaters
    struct cheat_t { const char* name; std::function<void(movebot_t*, vec3_t*, uint32_t*)> func; };
    float value = 0.0f;
    const cheat_t cheats[] = {
        { "50 % faster", [](movebot_t* bot, vec3_t* pos, uint32_t*) {
            vec3_t way = *pos - bot->check.GetPos();
            way.y = 0.0f;
            *pos += way*0.5f;
            bot->obj->SetOrigin(*pos); } },
        { "teleport", [&value](movebot_t* bot, vec3_t* pos, uint32_t*) {
            if(bot->Random() < 0.02f)
                *pos = bot->world.GetBSP()->GetRandomSpawnPoint().point + vec3_t(value += 0.01f, 0.0f, 0.0f); } },
        { "hover", [&value](movebot_t* bot, vec3_t* pos, uint32_t*) {
            value = std::max(value, pos->y);
            pos->y = value;
            bot->obj->SetOrigin(*pos); } },
        { "fly up", [](movebot_t* bot, vec3_t* pos, uint32_t*) {
            pos->y = bot->check.GetPos().y + 1.0f;
            bot->obj->SetOrigin(*pos); } },
        { "fast clock", [&value](movebot_t*, vec3_t*, uint32_t* time) {
            *time += (uint32_t)(value += 10.0f); } },
        { "hover with a slow clock", [&value](movebot_t* bot, vec3_t* pos, uint32_t* time) {
            value = std::max(value, pos->y);
            pos->y = value;
            *time = 1000;
            bot->obj->SetOrigin(*pos); } },
    };
    for(const cheat_t& cheat : cheats)
    {
        value = -1000.0f;
        if(std::string(cheat.name) == "fast clock")
            value = 0.0f;
        movebot_t bot("urban/urban.lbsp", 1);
        bot.Run(30.0f, cheat.func);
        CHECK(bot.rejected > 2);
    }

    // Through the floor: shoot down from a spawn point until there is no geometry left
    CWorld world;
    CHECK(world.LoadLevel(CLynx::GetBaseDirLevel() + "urban/urban.lbsp"));
    const vec3_t start = world.GetBSP()->GetRandomSpawnPoint().point;
    CMoveCheck check;
    check.Reset(start, 0);
    CHECK(check.Move(&world, start, 2.0f, start, 50, 50) == NULL);
    CHECK(check.Move(&world, start - vec3_t(0.0f, 40.0f, 0.0f), 2.0f, start, 1050, 1050) != NULL);
    CHECK(check.GetPos() == start);
}

// The server has to use the interval from the config file
static void TestUpdateTime()
{
    const struct { const char* line; int min, max; } tests[] = { {"sv_updatetime 20", 40, 52},
                                                                 {"sv_updatetime 100", 8, 12} };
    for(const auto& test : tests)
    {
        CLynx::cfg.AddLine(test.line);
        game_t game(29994);
        game.Run(50);
        CHECK(game.client.IsInGame());
        int snapshots = 0;
        uint32_t worldid = game.worldcl.GetWorldID();
        const uint32_t start = CLynxSys::GetTicks();
        while(CLynxSys::GetTicks() - start < 1000)
        {
            game.Run(1);
            if(game.worldcl.GetWorldID() != worldid)
                snapshots++;
            worldid = game.worldcl.GetWorldID();
        }
        CHECK(snapshots >= test.min && snapshots <= test.max);
    }
    CLynx::cfg.AddLine("sv_updatetime 50");
}

static void TestServerClock()
{
    CServerClock clock;
    // server time = local time - 1000, 50 ms latency and up to 40 ms jitter
    uint32_t last = 0;
    for(uint32_t t=0;t<10000;t+=50)
    {
        const uint32_t latency = (t < 5000 ? 50 : 120) + (t*7919/50)%41; // the ping gets worse
        const uint32_t local = 1000 + t + latency;
        clock.AddSample(local, t);
        const uint32_t server = clock.GetServerTime(local + 10);
        if(t > 0)
            CHECK((int32_t)(server - last) > 0); // time does not run backwards
        last = server;
        if((t > 1000 && t < 5000) || t > 8000)
        {
            const int32_t error = (int32_t)(local + 10 - 1000 - (t < 5000 ? 50 : 120) - server);
            CHECK(error >= 20 && error <= 41); // most of the jitter is covered
        }
    }
}

static void TestLagCompensation()
{
    CWorld world; // no level
    CObj* obj = AddTestObj(&world, vec3_t::origin, 1.0f);
    CLagCompensation lag;
    const uint32_t start = CLynxSys::GetTicks() + 1000;
    for(int i=0;i<=20;i++) // 1 s with 20 m/s
    {
        obj->SetOrigin(vec3_t((float)i, 0.0f, 0.0f));
        obj->SetVel(vec3_t(20.0f, 0.0f, 0.0f));
        world.Update(0.05f, start + i*50);
        lag.Record(&world);
    }
    const uint32_t now = world.GetLeveltime();

    const struct { uint32_t age; float x; } expected[] = { {0, 20.0f}, {50, 19.0f}, {125, 17.5f}, {500, 10.0f},
                                                           {900, 10.0f} /* limit */ };
    for(const auto& e : expected)
    {
        for(int i=-1;i<=1;i++)
        {
            world_obj_trace_t trace;
            trace.start = vec3_t(e.x + i*1.2f, 0.0f, 10.0f);
            trace.dir = vec3_t(0.0f, 0.0f, -1.0f);
            trace.excludeobj_id = 0;
            CHECK(lag.TraceObj(&world, &trace, 100.0f, now - e.age) == (i == 0));
        }
        CHECK(obj->GetOrigin() == vec3_t(20.0f, 0.0f, 0.0f)); // everything is back
    }
    // nonsense from the client: use the current position
    world_obj_trace_t trace;
    trace.start = vec3_t(20.0f, 0.0f, 10.0f);
    trace.dir = vec3_t(0.0f, 0.0f, -1.0f);
    trace.excludeobj_id = 0;
    CHECK(lag.TraceObj(&world, &trace, 100.0f, 0));
    CHECK(lag.TraceObj(&world, &trace, 100.0f, now + 12345));
}

// Is there a hit? Returns the hit object
static CObj* Shoot(CWorld* world, const vec3_t& from, const vec3_t& to, float maxdist=100.0f)
{
    world_obj_trace_t trace;
    trace.start = from;
    trace.dir = to - from;
    trace.excludeobj_id = 0;
    return world->TraceObj(&trace, maxdist) ? trace.hitobj : NULL;
}

static void TestHitBox()
{
    CWorld world; // no level
    CObj* obj = AddTestObj(&world, vec3_t(0.0f, 2.0f, 0.0f), 2.0f); // the feet are at y = 0
    const vec3_t eye(0.0f, 2.0f, 10.0f);

    CHECK(Shoot(&world, eye, vec3_t(1.5f, 2.0f, 0.0f)) == obj); // sphere
    CHECK(Shoot(&world, eye, vec3_t(0.0f, 4.5f, 0.0f)) == NULL);

    obj->SetHitBox(vec3_t(-0.5f, 0.0f, -2.0f), vec3_t(0.5f, 5.0f, 2.0f));
    CHECK(Shoot(&world, eye, vec3_t(0.0f, 4.5f, 0.0f)) == obj); // head
    CHECK(Shoot(&world, eye, vec3_t(0.0f, 7.0f, 0.0f)) == NULL); // above
    CHECK(Shoot(&world, eye, vec3_t(1.5f, 2.0f, 0.0f)) == NULL); // next to it
    CHECK(Shoot(&world, eye, vec3_t(0.0f, 2.0f, 20.0f)) == NULL); // behind us
    CHECK(Shoot(&world, eye, vec3_t(0.0f, 2.0f, 0.0f), 7.0f) == NULL); // out of range
    CHECK(Shoot(&world, eye, vec3_t(0.0f, 2.0f, 0.0f), 8.5f) == obj); // the center is out of range, the body is not

    // the box turns with the object
    obj->SetRot(quaternion_t(vec3_t::yAxis, lynxmath::PI*0.5f));
    CHECK(Shoot(&world, eye, vec3_t(1.5f, 2.0f, 0.0f)) == obj);

    // we are inside of the monster: every direction is a hit
    for(int i=0;i<8;i++)
        CHECK(Shoot(&world, vec3_t(0.0f, 2.0f, 0.0f), vec3_t(sinf(i*0.8f), 2.0f, cosf(i*0.8f))) == obj);

    // point of impact
    world_obj_trace_t trace;
    trace.start = eye;
    trace.dir = vec3_t(0.0f, 0.0f, -3.0f); // not normalized
    trace.excludeobj_id = 0;
    CHECK(world.TraceObj(&trace, 100.0f));
    CHECK(trace.hitpoint.Equals(vec3_t(0.0f, 2.0f, 0.5f), 0.001f));
    CHECK(trace.hitnormal.Equals(vec3_t::zAxis, 0.001f));
}

static void TestSeparation()
{
    CWorld world;
    CHECK(world.LoadLevel(CLynx::GetBaseDirLevel() + "testlvl/level1.lbsp"));
    const vec3_t pos = world.GetBSP()->GetRandomSpawnPoint().point;
    CGameObjPlayer* player = AddTestPlayer(&world, pos);
    CGameObjZombie* zombies[3]; // everyone at the same place
    for(int i=0;i<3;i++)
    {
        zombies[i] = new CGameObjZombie(&world);
        zombies[i]->SetOrigin(pos);
        zombies[i]->currenttarget = player->GetID();
        world.AddObj(zombies[i], true);
    }
    const uint32_t start = CLynxSys::GetTicks();
    for(int t=0;t<3000;t+=10)
    {
        world.Update(0.01f, start + t);
        for(int i=0;i<3;i++)
        {
            zombies[i]->m_think.DoThink(world.GetLeveltime());
            world.ObjMove(zombies[i], 0.01f);
        }
        player->SetOrigin(pos); // ignore the respawn
    }
    for(int i=0;i<3;i++)
        CHECK((zombies[i]->GetOrigin() - pos).Abs() > zombies[i]->GetBodyRadius());
}

// Somebody who can be shot
class CTestBody : public CGameObj
{
public:
    CTestBody(CWorld* world, const vec3_t& origin) : CGameObj(world), damage(0), hits(0)
    {
        SetOrigin(origin);
        SetRadius(2.0f);
        SetHitBox(vec3_t(-0.8f, 0.0f, -0.5f), vec3_t(0.8f, 4.0f, 0.5f));
        SetHeadBox(vec3_t(-0.4f, 3.3f, -0.4f), vec3_t(0.4f, 4.0f, 0.4f));
        SetHealth(100000);
        world->AddObj(this, true);
    }
    virtual int GetType() const { return GAME_OBJ_TYPE_ZOMBIE; }
    virtual void DealDamage(int dmg, const vec3_t&, const vec3_t&, CGameObj*, bool&) { damage += dmg; hits++; }
    int damage, hits;
};

static void TestWeapons()
{
    CWorld world; // no level
    const uint32_t start = CLynxSys::GetTicks() + 1000;
    uint32_t time = 0;
    CGameObjPlayer* player = AddTestPlayer(&world, vec3_t(0.0f, -1.75f, 0.0f)); // the eyes are at the origin and look in the direction of -z
    CTestBody* bodies[3];
    for(int i=0;i<3;i++)
        bodies[i] = new CTestBody(&world, vec3_t(0.0f, 0.0f, -8.0f - 4.0f*i));
    const auto run = [&](uint32_t ms, bool fire) {
        for(uint32_t t=0;t<ms;t+=10)
        {
            time += 10;
            world.Update(0.01f, start + time);
            player->CmdFire(fire);
        }
    };
    const auto select = [&](weapon_type_t type) {
        player->GiveAllWeapons();
        player->ActivateWeapon(type);
        run(3000, false);
        for(CTestBody* body : bodies)
            body->damage = body->hits = 0;
    };

    select(WEAPON_PISTOL); // one click = one shot
    run(1000, true);
    CHECK(bodies[0]->hits == 1 && bodies[0]->damage == 45 && bodies[1]->hits == 0);
    run(10, false);
    run(10, true);
    CHECK(bodies[0]->hits == 2 && player->GetClip() == 15);
    player->CmdReload();
    run(1800, false); // the shot has to be finished before the reload
    CHECK(player->GetClip() == 17 && player->GetReserve() == -1);

    // Even the fastest finger does not get more than one shot every 200 ms
    select(WEAPON_PISTOL);
    for(int i=0;i<50;i++)
    {
        run(10, true);
        run(10, false);
    }
    CHECK(player->GetClip() >= 17 - 6 && player->GetClip() <= 17 - 4);
    run(300, false); // the last click still counts

    // Every fast click is a shot, also if it is a bit too early, or if the server doesn't
    // see the key up
    select(WEAPON_PISTOL);
    for(int i=0;i<4;i++)
    {
        run(10, true);
        run(190, false);
    }
    run(300, false);
    CHECK(player->GetClip() == 13 && bodies[0]->hits == 4);
    run(500, true);
    CHECK(player->GetClip() == 12);
    player->CmdFire(true, true);
    CHECK(player->GetClip() == 11);
    run(300, true);
    CHECK(player->GetClip() == 11);

    // The pistol doesn't wait for the bolt of the rifle, but the rifle still has to
    select(WEAPON_K98);
    run(10, true);
    player->ActivateWeapon(WEAPON_PISTOL);
    run(200, false);
    bodies[0]->hits = 0;
    run(10, true);
    CHECK(bodies[0]->hits == 0); // it is not in front of the eyes
    run(SIDEARM_DRAW_TIME, false);
    CHECK(bodies[0]->hits == 1);
    run(200, false);
    run(10, true);
    CHECK(bodies[0]->hits == 2); // now it is
    run(10, false);
    player->ActivateWeapon(WEAPON_K98);
    run(500, true);
    CHECK(player->GetClip() == 4);
    run(1000, true);
    CHECK(player->GetClip() == 3);

    // The weapon before the pistol
    player->SwitchSidearm();
    CHECK(player->GetWeapon()->type == WEAPON_PISTOL);
    player->SwitchSidearm();
    CHECK(player->GetWeapon()->type == WEAPON_K98);
    player->SwitchSidearm();
    player->ResetWeapons(); // the K98 is gone
    player->SwitchSidearm();
    CHECK(player->GetWeapon()->type == WEAPON_MP5);
    player->GiveAllWeapons();

    // Mouse wheel: only the weapons of the player, and around at the end
    player->ResetWeapons();
    player->ActivateWeapon(WEAPON_MP5);
    player->SwitchWeapon(1);
    CHECK(player->GetWeapon()->type == WEAPON_PISTOL);
    player->SwitchWeapon(-1);
    CHECK(player->GetWeapon()->type == WEAPON_MP5);
    player->GiveAllWeapons();
    for(int i=0;i<WEAPON_COUNT-1;i++)
    {
        CHECK(player->GetWeapon()->type == (WEAPON_MP5 - 1 + i) % (WEAPON_COUNT - 1) + 1);
        player->SwitchWeapon(1);
    }
    CHECK(player->GetWeapon()->type == WEAPON_MP5);

    // It is loaded after 10 s in the holster
    select(WEAPON_PISTOL);
    run(10, true);
    run(SIDEARM_DRAW_TIME, false);
    player->ActivateWeapon(WEAPON_MP5);
    run(9000, false);
    player->ActivateWeapon(WEAPON_PISTOL);
    CHECK(player->GetClip() == 16);
    player->ActivateWeapon(WEAPON_MP5);
    run(10100, false);
    player->ActivateWeapon(WEAPON_PISTOL);
    CHECK(player->GetClip() == 17);

    // A short click with the MP5 is one shot. Whoever holds the key gets the full rate
    select(WEAPON_MP5);
    for(int i=1;i<=3;i++)
    {
        run(SINGLE_SHOT_TIME - 20, true);
        run(100, false);
        CHECK(player->GetClip() == 30 - i);
    }
    run(SINGLE_SHOT_TIME + 10*70 + 10, true);
    CHECK(player->GetClip() >= 27 - 13 && player->GetClip() <= 27 - 11);

    // The drum of the grenade launcher turns with the shot, but never back
    {
        CModelMD5 model;
        CHECK(model.Load((CLynx::GetBaseDirModel() + weapon_t::Get(WEAPON_GRENADE)->resource).c_str(), NULL, false));
        md5_state_t state;
        state.blendtime = 0.12f;
        const int drum = model.FindJoint("thingy");
        model.SetAnimation(&state, ANIMATION_IDLE);
        model.Animate(&state, 0.5f);
        CHECK(drum >= 0);
        const quaternion_t rest = state.skel[drum].orient;
        const auto angle = [&]() {
            const quaternion_t& q = state.skel[drum].orient;
            return 2.0f*acosf(std::min(1.0f, fabsf(q.x*rest.x + q.y*rest.y + q.z*rest.z + q.w*rest.w)))*lynxmath::RADTODEG;
        };
        model.SetAnimation(&state, ANIMATION_FIRE);
        float last = 180.0f;
        for(int i=0;i<33;i++)
        {
            model.Animate(&state, 0.01f);
            CHECK(i < 8 || angle() < last + 8.0f); // the recoil moves everything a bit
            CHECK(i > 6 || angle() > 95.0f);
            last = angle();
        }
        CHECK(last < 8.0f);
    }

    // The arms and legs of a zombie keep their length during a change of the animation
    {
        CModelMD5 model;
        CHECK(model.Load((CLynx::GetBaseDirModel() + "zombie/zombie.md5mesh").c_str(), NULL, false));
        const animation_t anims[] = { ANIMATION_IDLE, ANIMATION_RUN, ANIMATION_ATTACK, ANIMATION_DEATH, ANIMATION_DEATH_FRONT };
        for(animation_t from : anims)
        for(animation_t to : anims)
        for(int start=0;start<20;start++)
        {
            md5_state_t state;
            model.SetAnimation(&state, from);
            for(int i=0;i<start*4;i++)
                model.Animate(&state, 0.02f);
            const std::vector<md5_joint_t> before = state.skel;
            state.blendtime = 0.12f;
            state.blendrelative = true;
            model.SetAnimation(&state, to);
            float error = 0.0f;
            for(int i=0;i<8;i++)
            {
                model.Animate(&state, 0.02f);
                for(size_t j=0;j<before.size();j++)
                {
                    const int parent = before[j].parent;
                    if(parent > 0) // the hips move freely
                        error = std::max(error, fabsf((state.skel[j].pos - state.skel[parent].pos).Abs() -
                                                      (before[j].pos - before[parent].pos).Abs()));
                }
            }
            CHECK(error < 1.5f); // an arm is 10 units long
        }
    }

    // The animations have to match the times of the server
    for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
    {
        const weapon_t* weapon = weapon_t::Get(i);
        CModelMD5 model;
        CHECK(model.Load((CLynx::GetBaseDirModel() + weapon->resource).c_str(), NULL, false));
        CHECK(model.HasAnimation(ANIMATION_IDLE) && model.HasAnimation(ANIMATION_FIRE));
        for(bool empty : { false, true })
        for(const reloadsound_t* sound = weapon->GetReloadSounds(empty); sound && sound->time > 0; sound++)
        {
            CHECK(sound->time < weapon->reloadtime && (sound[1].time == 0 || sound[1].time > sound->time));
            CHECK(CFiles::Exists(CLynx::GetBaseDirSound() + "weapon/" + weapon->sound + sound->suffix + ".ogg"));
        }
        if(i != WEAPON_ROCKET)
            CHECK(model.HasAnimation(ANIMATION_RELOAD) && model.HasAnimation(ANIMATION_RAISE));
        for(animation_t anim : { ANIMATION_RELOAD, ANIMATION_RELOAD_EMPTY, ANIMATION_RAISE })
        {
            if(!model.HasAnimation(anim))
                continue;
            const uint32_t length = anim != ANIMATION_RAISE ? weapon->reloadtime : weapon->raisetime;
            const float speed = CClientHUD::GetAnimationSpeed(&model, anim, weapon);
            CHECK(speed > 0.6f && speed < (weapon->IsSidearm() ? 4.0f : 1.6f)); // does not look strange
            md5_state_t state; // plays once, then the weapon is quiet again
            model.SetAnimation(&state, anim);
            for(uint32_t t=0;t<length*8/10;t+=10)
                model.Animate(&state, 0.01f*speed);
            CHECK(state.animation == anim);
            for(uint32_t t=0;t<length*2/10+20;t+=10)
                model.Animate(&state, 0.01f*speed);
            CHECK(state.animation == ANIMATION_IDLE);
        }
    }

    select(WEAPON_MP5); // 75 ms per shot, even if the frames are 10 ms
    run(1510, true);
    CHECK(bodies[0]->hits >= 20 && bodies[0]->hits <= 21);
    player->CmdFire(false);
    const int autohits = bodies[0]->hits;
    player->CmdZoom(true);
    run(1000, true); // aimed: every shot needs a new click
    CHECK(bodies[0]->hits == autohits + 1);
    player->CmdZoom(false);
    run(4000, true); // magazine is empty after 2.25 s, the reload starts automatically
    CHECK(player->GetReserve() == 150);
    CHECK(bodies[0]->hits > 30);

    select(WEAPON_SHOTGUN);
    run(10, true);
    CHECK(bodies[0]->hits == 1 && bodies[0]->damage > 60); // most of the bullets
    CHECK(player->GetClip() == 7);
    player->CmdReload();
    run(1000, false);
    CHECK(player->GetClip() == 7);
    run(500, false);
    CHECK(player->GetClip() == 8 && player->GetReserve() == weapon_t::Get(WEAPON_SHOTGUN)->reserve - 1 && !player->IsReloading());

    select(WEAPON_DOUBLE_SHOTGUN);
    run(10, true);
    CHECK(player->GetClip() == 0 && bodies[0]->damage > 100);

    // Without the game logic, nobody removes the old effects
    for(OBJITER iter=world.ObjBegin();iter!=world.ObjEnd();iter++)
        if((*iter).second->GetParticleSystemName().compare(0, 6, "trail|") == 0)
            world.DelObj((*iter).first);
    select(WEAPON_K98); // everyone in a line
    player->CmdZoom(true);
    run(10, true);
    for(const CTestBody* body : bodies)
        CHECK(body->hits == 1 && body->damage == 130);

    // Only the rifles have a bullet trail, up to the end of the shot
    const auto trails = [&]() {
        std::vector<CObj*> list;
        for(OBJITER iter=world.ObjBegin();iter!=world.ObjEnd();iter++)
            if((*iter).second->GetParticleSystemName().compare(0, 6, "trail|") == 0)
                list.push_back((*iter).second);
        return list;
    };
    run(10, false); // now the new objects are in the world
    CHECK(trails().size() == 1);
    if(trails().size() == 1)
    {
        const CObj* trail = trails()[0];
        CHECK(trail->GetOrigin().z < bodies[2]->GetOrigin().z && fabsf(trail->GetOrigin().x) < 0.1f); // behind the last one
        PROPERTYMAP properties;
        CParticleSystem::SetPropertyMap(trail->GetParticleSystemName().substr(6), properties);
        CHECK(properties["id"] == player->GetID() && fabsf(properties["s"] - player->GetWeapon()->trail) < 0.01f);
        CHECK(fabsf(properties["z"] - trail->GetOrigin().z) < 0.1f); // the eyes are at the origin
    }
    player->CmdZoom(false);
    select(WEAPON_MP5);
    run(300, true);
    run(10, false);
    CHECK(bodies[0]->hits > 1 && trails().size() <= 1); // no new one

    // Head: 1.6 m above the center, 7.6 m away
    player->SetLookDir(quaternion_t(vec3_t::xAxis, atanf(1.6f/7.6f)));
    select(WEAPON_SNIPER);
    player->CmdZoom(true);
    run(10, true);
    CHECK(bodies[0]->damage == 150*HEADSHOT_FACTOR);
    CHECK(weapon_t::Get(WEAPON_SNIPER)->pierce == 10 && weapon_t::Get(WEAPON_K98)->pierce == 4);
    player->SetLookDir(quaternion_t());

    // Running makes no difference, but without the scope there is a spread
    int hits[2] = { 0, 0 };
    for(int zoom=0;zoom<2;zoom++)
    {
        for(int i=0;i<3;i++)
            bodies[i]->SetOrigin(vec3_t(0.0f, 0.0f, -60.0f - 4.0f*i));
        for(int i=0;i<300;i++)
        {
            select(i%2 ? WEAPON_SNIPER : WEAPON_PISTOL);
            if(i%2 == 0)
                continue;
            player->CmdZoom(zoom == 1);
            player->SetVel(vec3_t(PLAYER_SPEED, 0.0f, 0.0f));
            run(10, true);
            hits[zoom] += bodies[0]->hits;
        }
    }
    fprintf(stderr, "Sniper rifle: %i of 150 hits without the scope\n", hits[0]);
    CHECK(hits[1] == 150 && hits[0] < 40);

    // Only the sniper rifle is worse while running, and only without the scope
    for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
    {
        select((weapon_type_t)i);
        player->CmdZoom(false);
        player->SetVel(vec3_t::origin);
        const float still = player->GetSpread();
        player->SetVel(vec3_t(0.0f, -20.0f, 0.0f)); // falling is not running
        CHECK(player->GetSpread() == still && (i == WEAPON_PISTOL || still == weapon_t::Get(i)->spread));
        player->SetVel(vec3_t(PLAYER_SPEED, 0.0f, 0.0f));
        CHECK(i == WEAPON_SNIPER ? player->GetSpread() > 3.0f*still : player->GetSpread() == still);
        player->CmdZoom(true);
        CHECK(player->GetSpread() == weapon_t::Get(i)->aimspread);
    }
}

static void TestScoreboard()
{
    CScoreboard board, copy;
    for(int i=0;i<SCOREBOARD_MAX_PLAYERS;i++)
        board.m_entries.push_back({ (uint32_t)i + 1, "player" + std::to_string(i), (int16_t)(i%5 - 1), (uint16_t)i, (uint16_t)(i*3), (uint16_t)(i%4), (uint16_t)(1000*i), 100, 20 });
    for(int i=0;i<SCOREBOARD_MAX_PLAYERS;i++)
        board.m_entries[i].multikill = (uint16_t)(2*i);
    board.Sort();
    CHECK(board.m_entries[0].score == 3 && board.m_entries[0].deaths == 4); // fewer deaths are better
    CHECK(board.m_entries.back().score == -1);

    CStream stream;
    stream.SetSize(4096);
    board.Write(&stream);
    const int size = stream.GetBytesWritten();
    CHECK(copy.Read(&stream));
    CHECK(copy.m_entries.size() == board.m_entries.size());
    CHECK(copy.m_entries[5].name == board.m_entries[5].name && copy.m_entries[5].score == board.m_entries[5].score);
    CHECK(copy.m_entries[5].zombies == board.m_entries[5].zombies && copy.m_entries[5].players == board.m_entries[5].players &&
          copy.m_entries[5].headshots == board.m_entries[5].headshots && copy.m_entries[5].multikill == board.m_entries[5].multikill && copy.m_entries[5].deaths == board.m_entries[5].deaths);

    // Incomplete data: keep the old list
    std::vector<uint8_t> data(stream.GetBuffer(), stream.GetBuffer() + size);
    for(int len=0;len<size;len++)
    {
        CStream part;
        std::vector<uint8_t> buffer(data.begin(), data.begin() + len);
        buffer.push_back(0); // a valid pointer for len = 0
        part.SetBuffer(&buffer[0], len, len);
        CHECK(!copy.Read(&part));
    }
    CHECK(copy.m_entries.size() == board.m_entries.size());
}

// Number of objects with this particle system
static int CountEffects(CWorld* world, const std::string& name)
{
    int count = 0;
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
        count += (*iter).second->GetParticleSystemName().compare(0, name.size() + 1, name + "|") == 0;
    return count;
}

// Cracks, stains and posters on the walls: the same for every player, not on windows
static void TestGrime()
{
    for(const char* path : { "urban/urban.lbsp", "crossing/crossing.lbsp" })
    {
        CBSPLevel level;
        CHECK(level.Load(CLynx::GetBaseDirLevel() + path, NULL));
        CGrime grime, same;
        grime.Create(&level);
        rand(); // has no influence
        same.Create(&level);
        const std::vector<CGrime::spot_t>& spots = grime.GetSpots();
        CHECK(spots.size() > 100 && spots.size() == same.GetSpots().size());
        int count[5] = {};
        for(size_t i=0;i<spots.size() && i<same.GetSpots().size();i++)
        {
            const CGrime::spot_t& spot = spots[i];
            CHECK(spot.pos == same.GetSpots()[i].pos && spot.type == same.GetSpots()[i].type);
            CHECK(level.GetSurface(spot.pos, spot.normal) != SURFACE_WOOD);
            CHECK(!spot.vertices.empty() && spot.vertices.size() % 3 == 0);
            for(const draw_vertex_t& v : spot.vertices)
                CHECK((v.pos - spot.pos).Abs() < spot.radius + 0.2f && v.u >= -0.001f && v.u <= 1.001f && v.v >= -0.001f && v.v <= 1.001f);
            CHECK(spot.type != CGrime::POSTER || fabsf(spot.normal.y) < 0.3f);
            CHECK(spot.type != CGrime::BLOOD || spot.normal.y > 0.3f || spot.normal.y < -0.3f);
            count[spot.type]++;
        }
        for(const int n : count)
            CHECK(n > 5);
    }
}

// The barrel gets hot, but only from many shots
static void TestHotBarrel()
{
    CHotBarrel barrel;
    const auto wait = [&barrel](const float time) {
        for(int i=0;i<(int)(time*100.0f);i++)
            barrel.Cool(0.01f);
    };
    const weapon_t* mp5 = weapon_t::Get(WEAPON_MP5);
    float glow[3];
    for(float& g : glow) // magazines
    {
        for(int i=0;i<mp5->clip;i++)
        {
            barrel.Shoot(WEAPON_MP5);
            wait(0.001f*mp5->firespeed);
        }
        g = barrel.GetGlow(WEAPON_MP5);
        wait(0.001f*mp5->reloadtime);
    }
    CHECK(glow[0] < 0.25f && glow[1] > 0.4f && glow[2] > glow[1] && glow[2] <= 1.0f);
    CHECK(barrel.GetHeat(WEAPON_PISTOL) == 0.0f);

    for(int i=0;i<100;i++)
        barrel.Shoot(WEAPON_SHOTGUN);
    CHECK(barrel.GetHeat(WEAPON_SHOTGUN) < 1.5f && barrel.GetGlow(WEAPON_SHOTGUN) == 1.0f);
    for(int i=0;i<100;i++)
        barrel.Shoot(WEAPON_ROCKET);
    CHECK(barrel.GetHeat(WEAPON_ROCKET) > 0.5f && barrel.GetGlow(WEAPON_ROCKET) == 0.0f); // only smoke

    barrel.Smoke(0.1f, WEAPON_SHOTGUN, vec3_t::origin, vec3_t::origin, 1.0f);
    CHECK(barrel.GetParticleCount() == 0); // still shooting
    wait(0.5f);
    barrel.Smoke(0.1f, WEAPON_SHOTGUN, vec3_t::origin, vec3_t::origin, 0.0f);
    barrel.Smoke(0.1f, WEAPON_PISTOL, vec3_t::origin, vec3_t::origin, 1.0f);
    CHECK(barrel.GetParticleCount() == 0); // in the scope, or cold
    barrel.Smoke(0.1f, WEAPON_SHOTGUN, vec3_t::origin, vec3_t::origin, 1.0f);
    CHECK(barrel.GetParticleCount() > 0);

    wait(20.0f);
    CHECK(barrel.GetGlow(WEAPON_MP5) == 0.0f && barrel.GetHeat(WEAPON_SHOTGUN) < 0.2f);
    barrel.Shoot(WEAPON_MP5);
    barrel.Reset();
    CHECK(barrel.GetHeat(WEAPON_MP5) == 0.0f);

    // The slow ones: nothing after one shot, but after some magazines as fast as possible
    for(const int type : { WEAPON_SHOTGUN, WEAPON_DOUBLE_SHOTGUN, WEAPON_SNIPER, WEAPON_K98 })
    {
        const weapon_t* weapon = weapon_t::Get(type);
        float length, radius;
        CHotBarrel::GetSize(type, &length, &radius);
        CHECK(length > 0.0f && radius > 0.0f);
        barrel.Reset();
        barrel.Shoot(type);
        CHECK(barrel.GetGlow(type) == 0.0f);
        barrel.Reset();
        const int shots = weapon->clip/weapon->pershot;
        for(int i=0;i<4*shots;i++)
        {
            barrel.Shoot(type);
            wait(0.001f*weapon->firespeed);
            if(i % shots == shots - 1 && i < 4*shots - 1)
                wait(0.001f*weapon->reloadtime*(weapon->reloadsingle ? weapon->clip : 1));
        }
        CHECK(barrel.GetGlow(type) > 0.25f);
    }
}

// Who starts on the street stands in the fog. The others are in a building or in a pit
static void TestGroundFog()
{
    for(const char* path : { "urban/urban.lbsp", "crossing/crossing.lbsp" })
    {
        CBSPLevel level;
        CHECK(level.Load(CLynx::GetBaseDirLevel() + path, NULL));
        const level_lights_t lights = level_lights_t::Load(CLynx::GetDirectory(CLynx::GetBaseDirLevel() + path) + "lights.txt");
        CHECK(lights.active && lights.fogdensity > 0.0f && lights.groundfogdensity > 0.0f);
        int count = 0;
        for(int i=0;i<level.GetSpawnPointCount();i++)
        {
            bsp_sphere_trace_t trace;
            trace.start = level.GetSpawnPoint(i).point;
            trace.dir = vec3_t(0.0f, -20.0f, 0.0f);
            trace.radius = 0.05f;
            level.TraceSphere(&trace);
            if(trace.f < 1.0f && fabsf(trace.start.y + trace.dir.y*trace.f - lights.groundfogheight) < 1.0f)
                count++;
        }
        CHECK(count >= 5);
    }
}

// The wind in the ground fog has to stop at the same walls as the players
static void TestFogFlow()
{
    for(const char* path : { "urban/urban.lbsp", "crossing/crossing.lbsp" })
    {
        CBSPLevel level;
        CHECK(level.Load(CLynx::GetBaseDirLevel() + path, NULL));
        const level_lights_t lights = level_lights_t::Load(CLynx::GetDirectory(CLynx::GetBaseDirLevel() + path) + "lights.txt");
        const float height = lights.groundfogheight + 0.9f;
        const std::vector<vec3_t> lines = CFogFlow::Slice(&level, height);
        CHECK(lines.size() > 200 && lines.size() % 2 == 0);
        for(const vec3_t& point : lines)
            CHECK(fabsf(point.y - height) < 0.01f);

        int walls = 0;
        for(int i=0;i<level.GetSpawnPointCount();i++)
        {
            for(int j=0;j<8;j++)
            {
                bsp_sphere_trace_t trace;
                trace.start = level.GetSpawnPoint(i).point;
                trace.start.y = height;
                trace.dir = vec3_t(cosf(j*0.785f), 0.0f, sinf(j*0.785f))*60.0f;
                trace.radius = 0.01f;
                level.TraceSphere(&trace);
                if(trace.f <= 0.001f || trace.f >= 1.0f)
                    continue;
                const vec3_t hit = trace.start + trace.dir*trace.f;
                float best = 1000.0f;
                for(size_t k=0;k<lines.size();k+=2)
                {
                    const vec3_t way = lines[k+1] - lines[k];
                    const float t = std::max(0.0f, std::min(1.0f, ((hit - lines[k])*way)/std::max(way.AbsSquared(), 0.0001f)));
                    best = std::min(best, (lines[k] + way*t - hit).Abs());
                }
                CHECK(best < 0.2f);
                walls++;
            }
        }
        CHECK(walls > 20);
    }
}

// Paper and leaves: on the floor, until there is wind, an explosion, somebody who walks or a fire
static void TestLitter()
{
    for(const char* path : { "urban/urban.lbsp", "crossing/crossing.lbsp" })
    {
        CBSPLevel level;
        CHECK(level.Load(CLynx::GetBaseDirLevel() + path, NULL));
        CLitter litter;
        litter.Create(&level);
        const std::vector<CLitter::piece_t>& pieces = litter.GetPieces();
        CHECK(pieces.size() > 500);
        int types[3] = {};
        const auto onfloor = [&](const CLitter::piece_t& piece) {
            bsp_sphere_trace_t trace;
            trace.start = piece.pos + vec3_t(0.0f, 0.5f, 0.0f);
            trace.dir = vec3_t(0.0f, -1.0f, 0.0f);
            trace.radius = 0.01f;
            level.TraceSphere(&trace);
            return trace.f > 0.3f && trace.f < 0.7f;
        };
        for(const CLitter::piece_t& piece : pieces)
        {
            CHECK(piece.state == CLitter::LYING && piece.outside && onfloor(piece));
            types[piece.type]++;
        }
        CHECK(types[CLitter::LEAF] > 0 && types[CLitter::NOTE] > 0 && types[CLitter::NEWSPAPER] > 0);

        const auto count = [&](const CLitter::state_t state) {
            return std::count_if(pieces.begin(), pieces.end(), [&](const CLitter::piece_t& piece) { return piece.state == state; });
        };
        // An explosion next to one of them
        const vec3_t place = pieces[pieces.size()/2].pos;
        const float dt = 0.016f;
        litter.Move(dt, 0.0f, &level, place);
        CHECK(pieces[pieces.size()/2].state == CLitter::LYING);
        litter.AddBurst(place + vec3_t(0.5f, 0.5f, 0.0f), 6.0f);
        CHECK(pieces[pieces.size()/2].state == CLitter::FLYING && pieces[pieces.size()/2].vel.y > 1.0f);

        // Some minutes of wind: they fly, they land again and nothing leaves the level
        int flying = 0;
        float time = 0.0f;
        for(;time<120.0f;time+=dt)
        {
            litter.Move(dt, time, &level, place);
            flying = std::max(flying, (int)count(CLitter::FLYING));
        }
        CHECK(flying > 5);
        int wrong = 0;
        for(const CLitter::piece_t& piece : pieces)
        {
            CHECK(piece.pos.AbsSquared() < 1e7f && piece.rot.IsNormalized());
            wrong += piece.state == CLitter::LYING && !onfloor(piece);
        }
        CHECK(wrong <= (int)pieces.size()/100);
        CHECK(count(CLitter::GONE) < 10); // only the ones that burnt

        // Nobody walks: nothing happens. Then somebody runs through them
        const auto next = std::find_if(pieces.begin(), pieces.end(), [&](const CLitter::piece_t& piece) {
            return piece.state == CLitter::LYING && (piece.pos - place).Abs() < 60.0f; });
        CHECK(next != pieces.end());
        litter.AddMotion(next->pos, vec3_t(0.5f, 0.0f, 0.0f), 1.3f, dt);
        CHECK(next->state == CLitter::LYING);
        for(int i=0;i<200 && next->state == CLitter::LYING;i++)
            litter.AddMotion(next->pos, vec3_t(8.0f, 0.0f, 0.0f), 1.3f, dt);
        CHECK(next->state == CLitter::FLYING && next->vel.x > 0.0f);

        // The double shotgun: only the pieces in front of it, and not behind a wall
        const auto target = std::find_if(pieces.begin(), pieces.end(), [&](const CLitter::piece_t& piece) {
            return piece.state == CLitter::LYING && &piece != &*next; });
        CHECK(target != pieces.end());
        const vec3_t gun = target->pos + vec3_t(0.0f, 3.0f, 0.0f);
        litter.AddBlast(&level, gun, vec3_t(0.0f, 1.0f, 0.0f));
        CHECK(target->state == CLitter::LYING);
        // Somebody stands above one piece, another one is behind a wall
        int hidden = 0, open = 0;
        for(size_t i=0;i<pieces.size() && (hidden < 5 || open < 5);i++)
        {
            const vec3_t start = pieces[i].pos + vec3_t(0.0f, 3.0f, 0.0f);
            for(size_t j=0;j<pieces.size();j++)
            {
                const vec3_t diff = pieces[j].pos - start;
                if(pieces[j].state != CLitter::LYING || diff.Abs() < 5.0f || diff.Abs() > 12.0f)
                    continue;
                bsp_sphere_trace_t trace;
                trace.start = start;
                trace.dir = diff + vec3_t(0.0f, 0.1f, 0.0f);
                trace.radius = 0.01f;
                level.TraceSphere(&trace);
                const bool wall = trace.f < 1.0f;
                if((wall ? hidden : open) >= 5)
                    continue;
                CLitter other;
                other.Create(&level); // the same pieces, nothing has moved
                const std::vector<CLitter::piece_t>& others = other.GetPieces();
                if(others.size() != pieces.size() || (others[j].pos - pieces[j].pos).Abs() > 0.001f)
                    continue;
                other.AddBlast(&level, start, diff.Normalized());
                CHECK(others[j].state == (wall ? CLitter::LYING : CLitter::FLYING));
                (wall ? hidden : open)++;
                break;
            }
        }
        CHECK(hidden > 0 && open > 0);
        const auto before = count(CLitter::FLYING);
        litter.AddBlast(&level, gun, vec3_t(0.0f, -1.0f, 0.0f));
        CHECK(target->state == CLitter::FLYING && target->vel.y > 1.0f);
        CHECK(count(CLitter::FLYING) > before && count(CLitter::FLYING) < before + (int)pieces.size()/10);

        // Fire
        const vec3_t fire = next->pos;
        litter.AddFire(fire, 1.0f, dt);
        for(int i=0;i<200;i++)
            litter.Move(dt, time, &level, place);
        CHECK(next->state == CLitter::GONE);
    }
}

// A quarter of the memory, and nobody should see it
static void TestTextureCompression()
{
    const auto error = [](const uint8_t a[16][4], int* largest) {
        uint8_t block[16], b[16][4];
        CTextureCompress::CompressBlock(a, block);
        CTextureCompress::DecompressBlock(block, b);
        int sum = 0;
        for(int i=0;i<16;i++)
            for(int c=0;c<4;c++)
            {
                const int diff = abs(a[i][c] - b[i][c]);
                sum += diff*diff;
                *largest = std::max(*largest, diff);
            }
        return sum;
    };
    uint8_t pixels[16][4];
    for(int value=0;value<256;value++) // one color
    {
        for(int i=0;i<16;i++)
        {
            pixels[i][0] = (uint8_t)value;
            pixels[i][1] = (uint8_t)(255 - value);
            pixels[i][2] = (uint8_t)(value/2);
            pixels[i][3] = 255;
        }
        int largest = 0;
        error(pixels, &largest);
        CHECK(largest <= 1);
    }
    for(int flip=0;flip<2;flip++) // from one color to another one, in both directions
    {
        for(int i=0;i<16;i++)
        {
            const int step = flip ? 15 - i : i;
            pixels[i][0] = (uint8_t)(20 + 12*step);
            pixels[i][1] = (uint8_t)(200 - 9*step);
            pixels[i][2] = (uint8_t)(90 + 2*step);
            pixels[i][3] = 255;
        }
        int largest = 0;
        error(pixels, &largest);
        CHECK(largest <= 3);
        uint8_t block[16], result[16][4];
        CTextureCompress::CompressBlock(pixels, block);
        CTextureCompress::DecompressBlock(block, result);
        for(int i=0;i<16;i++)
            CHECK(result[i][3] == 255); // not transparent
    }

    // All sizes down to 1x1, also if they are odd
    for(const auto& size : { std::make_pair(256, 256), std::make_pair(313, 100), std::make_pair(1, 7) })
    {
        const std::vector<uint8_t> image(size.first*size.second*3, 100);
        const auto levels = CTextureCompress::Compress(image.data(), size.first, size.second, 3);
        int width = size.first, height = size.second;
        for(size_t i=0;i<levels.size();i++)
        {
            CHECK(levels[i].width == width && levels[i].height == height);
            CHECK(levels[i].blocks.size() == (size_t)((width + 3)/4)*((height + 3)/4)*16);
            for(size_t j=0;j<levels[i].blocks.size();j+=16)
            {
                CTextureCompress::DecompressBlock(&levels[i].blocks[j], pixels);
                for(int k=0;k<16;k++)
                    CHECK(abs(pixels[k][0] - 100) <= 1 && abs(pixels[k][2] - 100) <= 1 && pixels[k][3] == 255);
            }
            width = std::max(1, width/2);
            height = std::max(1, height/2);
        }
        CHECK(!levels.empty() && levels.back().width == 1 && levels.back().height == 1);
    }
}

// The slowest frame, but not while a level is loading
static void TestWorstFrame()
{
    CNetGraph graph;
    uint32_t time = 1000;
    const auto run = [&](const uint32_t ms, const uint32_t frame, const bool playing) {
        for(uint32_t end=time+ms;time<end;)
            graph.Update(time += frame, playing, NULL, NULL);
    };
    run(3000, 10, false);
    graph.Update(time += 4000, false, NULL, NULL); // loading
    CHECK(graph.GetWorst() == 0);
    run(1000, 10, true);
    graph.Update(time += 300, true, NULL, NULL); // the first picture
    run(3000, 10, true);
    CHECK(graph.GetWorst() == 10 && graph.GetWorstRecent() == 10);
    graph.Update(time += 50, true, NULL, NULL);
    CHECK(graph.GetWorst() == 50 && graph.GetWorstRecent() == 50);
    run(5000, 10, true);
    CHECK(graph.GetWorstRecent() == 50);
    run(7000, 10, true);
    CHECK(graph.GetWorst() == 50 && graph.GetWorstRecent() == 10);
    graph.Update(time += 5000, false, NULL, NULL); // the next level
    run(4000, 10, true);
    CHECK(graph.GetWorst() == 10 && graph.GetWorstRecent() == 10);
}

// After a fire: black floor, coals that go out one after another, and black bodies
static void TestCoals()
{
    CBSPLevel level;
    CHECK(level.Load(CLynx::GetBaseDirLevel() + "urban/urban.lbsp", NULL));
    bsp_sphere_trace_t trace;
    trace.start = level.GetRandomSpawnPoint().point;
    trace.dir = vec3_t(0.0f, -20.0f, 0.0f);
    trace.radius = 0.05f;
    level.TraceSphere(&trace);
    CHECK(trace.f < 1.0f);

    decal_t fire;
    fire.type = decal_t::SCORCH;
    fire.pos = trace.start + trace.dir*trace.f;
    fire.size = 7.0f;
    CCoals coals;
    coals.Add(&level, fire); // an explosion, nothing is burning
    CHECK(coals.GetCount() == 0);

    fire.time = 7.0f;
    fire.places = { vec3_t(0.0f, 0.0f, 0.0f), vec3_t(1.5f, 0.0f, 0.0f), vec3_t(0.0f, 500.0f, 0.0f) };
    CDecals decals;
    decals.Add(&level, fire);
    CHECK(decals.GetCount() >= 2); // everything around it, and the shape of the fire
    coals.Add(&level, fire);
    CHECK(coals.GetCount() == 2); // not in the air
    CHECK(coals.GetHeat() == 0.0f);
    float time = 0.0f;
    float last = 1.0f;
    for(;time<60.0f && coals.GetCount()>0;time+=0.1f)
    {
        coals.Update(0.1f, 0, vec3_t::origin, true);
        if(time > 2.0f && time < 6.5f)
            CHECK(coals.GetHeat() == 1.0f && coals.GetParticleCount() == 0); // the flames have the smoke
        if(time > 7.5f)
        {
            CHECK(coals.GetHeat() < last);
            last = coals.GetHeat();
        }
    }
    CHECK(time > 15.0f && time < 34.0f);

    for(int i=0;i<200;i++)
        coals.Add(&level, fire);
    CHECK(coals.GetCount() == 200);

    md5_state_t body;
    body.Burn(false, 1.0f);
    CHECK(body.burnt == 0.0f && body.heat == 0.0f);
    for(int i=0;i<10;i++)
        body.Burn(true, 0.1f);
    CHECK(body.burnt > 0.2f && body.burnt < 0.5f && body.heat > 0.2f);
    for(int i=0;i<50;i++)
        body.Burn(true, 0.1f);
    CHECK(body.burnt == 1.0f && body.heat == 1.0f);
    for(int i=0;i<200;i++)
        body.Burn(false, 0.1f);
    CHECK(body.burnt == 1.0f && body.heat == 0.0f); // cold, but it stays black

    // A client: the zombie runs, burns, attacks, dies. It is the same body all the time
    CWorldClient world;
    for(const char* name : { "zombie/zombie.md5mesh", "zombie/fat.md5mesh" })
    {
        CModelMD5* model = new CModelMD5();
        CHECK(model->Load((CLynx::GetBaseDirModel() + name).c_str(), NULL, false));
        world.GetResourceManager()->AddModel(CLynx::GetBaseDirModel() + name, model);
    }
    CObj source(&world), zombie(&world);
    source.SetResource(CLynx::GetBaseDirModel() + "zombie/zombie.md5mesh");
    source.SetAnimation(ANIMATION_RUN);
    zombie.CopyObjStateFrom(&source);
    const auto look = [&zombie]() { return (md5_state_t*)zombie.GetMeshState(); };
    CHECK(look() && look()->burnt == 0.0f);
    for(int i=0;i<50;i++)
        look()->Burn(true, 0.1f);
    look()->wounds.assign(4, 1.0f);
    for(const animation_t animation : { ANIMATION_ATTACK, ANIMATION_IDLE, ANIMATION_DEATH })
    {
        if(animation == ANIMATION_DEATH)
            source.AddFlags(OBJ_FLAGS_BODY);
        source.SetAnimation(animation);
        zombie.CopyObjStateFrom(&source);
        CHECK(look()->animation == animation && look()->burnt == 1.0f && look()->heat == 1.0f && look()->wounds.size() == 4);
        CHECK(look()->blend > 0.0f); // a smooth change
        zombie.Animate(0.3f);
    }
    source.SetResource(CLynx::GetBaseDirModel() + "zombie/fat.md5mesh"); // somebody else
    zombie.CopyObjStateFrom(&source);
    CHECK(look()->burnt == 0.0f && look()->wounds.empty());
    look()->wounds.assign(4, 1.0f);
    source.RemoveFlags(OBJ_FLAGS_BODY); // a player who was revived
    zombie.CopyObjStateFrom(&source);
    CHECK(look()->wounds.empty());
}

// Every zombie has its own colors, but the same ones for every player
static void TestZombieLooks()
{
    std::set<std::vector<float> > looks;
    int mirrored = 0;
    for(int id=1;id<=100;id++)
    {
        const md5_look_t look = md5_look_t::Create(id, "zombie/zombie.md5mesh");
        const md5_look_t same = md5_look_t::Create(id, "zombie/zombie.md5mesh");
        std::vector<float> values;
        for(const float* color : { look.skin, look.shirt, look.pants })
            for(int i=0;i<4;i++)
            {
                CHECK(color[i] > 0.0f && color[i] <= 1.0f);
                values.push_back(color[i]);
            }
        CHECK(look.dirt[3] > 0.0f && look.dirt[3] <= 1.0f);
        CHECK(memcmp(&look, &same, offsetof(md5_look_t, mirror)) == 0 && look.mirror == same.mirror); // without the padding
        looks.insert(values);
        const md5_look_t burnt = md5_look_t::Create(id, "zombie/burnt.md5mesh"); // stays black, but dirty
        CHECK(burnt.skin[3] == 0.0f && burnt.shirt[3] == 0.0f && burnt.pants[3] == 0.0f && burnt.dirt[3] > 0.0f);
        mirrored += look.mirror;
    }
    CHECK(looks.size() == 100);
    CHECK(mirrored > 30 && mirrored < 70);

    // A mirrored body: the right hand is on the other side, and so are the bullet holes
    CModelMD5 model;
    CHECK(model.Load((CLynx::GetBaseDirModel() + "zombie/zombie.md5mesh").c_str(), NULL, false));
    md5_state_t state, mirror;
    mirror.look.mirror = true;
    vec3_t hand, mirrorhand;
    for(md5_state_t* s : { &state, &mirror })
    {
        model.SetAnimation(s, ANIMATION_RUN);
        model.Animate(s, 0.2f);
    }
    CHECK(model.GetJoint(&state, "handR", &hand) && model.GetJoint(&mirror, "handR", &mirrorhand));
    CHECK(fabsf(hand.x) > 0.1f && (vec3_t(-hand.x, hand.y, hand.z) - mirrorhand).Abs() < 0.001f);
    CHECK(model.AddWound(&state, vec3_t(0.2f, 2.5f, -5.0f), vec3_t(0.0f, 0.0f, 1.0f), true));
    CHECK(model.AddWound(&mirror, vec3_t(-0.2f, 2.5f, -5.0f), vec3_t(0.0f, 0.0f, 1.0f), true));
    CHECK(state.wounds.size() == 4 && mirror.wounds.size() == 4);
    for(size_t i=0;i<4 && i<state.wounds.size() && i<mirror.wounds.size();i++)
        CHECK(fabsf(state.wounds[i] - mirror.wounds[i]) < 0.01f);
}

static void TestSurfaces()
{
    CBSPLevel level;
    CHECK(level.Load(CLynx::GetBaseDirLevel() + "crossing/crossing.lbsp", NULL));
    int count[3] = {};
    for(uint32_t i=0;i<level.GetTriangleCount();i++)
    {
        vec3_t v[3];
        level.GetTriangle(i, v);
        const vec3_t normal = ((v[1]-v[0]) ^ (v[2]-v[0])).Normalized();
        count[level.GetSurface((v[0]+v[1]+v[2])*(1.0f/3.0f), normal)]++;
    }
    CHECK(count[SURFACE_STONE] > 100 && count[SURFACE_METAL] > 100 && count[SURFACE_WOOD] > 20);
    CHECK(level.GetSurface(vec3_t(0.0f, 5000.0f, 0.0f), vec3_t::yAxis) == SURFACE_STONE);

    // Sparks on metal, they stay above the floor. No sparks on wood
    CWorld world;
    const vec3_t pos(0.0f, 1.0f, 0.0f);
    int particles[3];
    for(const surface_t surface : { SURFACE_STONE, SURFACE_METAL, SURFACE_WOOD })
    {
        const std::unique_ptr<CParticleSystem> hit(CParticleSystem::CreateSystem("dust", PROPERTYMAP(), world.GetResourceManager(), pos));
        CHECK(hit->GetParticleCount() == 0);
        hit->HitSurface(pos, surface, 0.0f);
        particles[surface] = hit->GetParticleCount();
        for(int i=0;i<150;i++)
            hit->Update(0.01f, 0, pos, false);
        CHECK(hit->GetParticleCount() == 0);
    }
    CHECK(particles[SURFACE_METAL] > particles[SURFACE_STONE] && particles[SURFACE_STONE] >= particles[SURFACE_WOOD]);
}

static void TestPuddles()
{
    const char* levels[] = { "urban/urban.lbsp", "crossing/crossing.lbsp", "testlvl/level1.lbsp" };
    for(const char* name : levels)
    {
        CBSPLevel level;
        CHECK(level.Load(CLynx::GetBaseDirLevel() + name, NULL));
        const std::vector<CPuddles::puddle_t> puddles = CPuddles::FindPlaces(&level);
        const std::vector<CPuddles::puddle_t> again = CPuddles::FindPlaces(&level);
        CHECK(!puddles.empty() && puddles.size() <= 24);
        CHECK(puddles.size() == again.size()); // always the same places
        int indoor = 0;
        for(size_t i=0;i<puddles.size();i++)
        {
            const CPuddles::puddle_t& puddle = puddles[i];
            CHECK(i >= again.size() || (puddle.pos == again[i].pos && puddle.radius == again[i].radius));
            indoor += puddle.outdoor ? 0 : 1;
            bsp_sphere_trace_t trace; // on the floor
            trace.start = puddle.pos + vec3_t(0.0f, 0.5f, 0.0f);
            trace.dir = vec3_t(0.0f, -1.0f, 0.0f);
            trace.radius = 0.01f;
            level.TraceSphere(&trace);
            CHECK(fabsf(trace.f - 0.5f) < 0.05f && trace.p.m_n.y > 0.99f);
            for(size_t j=0;j<i;j++)
                CHECK((puddles[j].pos - puddle.pos).Abs() > puddles[j].radius + puddle.radius);
        }
        CHECK(indoor <= 3);
    }

    CBSPLevel empty;
    CHECK(CPuddles::FindPlaces(&empty).empty());
}

static void TestGibs()
{
    CWorld world;
    CHECK(world.LoadLevel(CLynx::GetBaseDirLevel() + "testlvl/level1.lbsp"));
    const vec3_t pos = world.GetBSP()->GetRandomSpawnPoint().point;
    const uint32_t start = CLynxSys::GetTicks();
    const vec3_t dir(1.0f, 0.0f, 0.0f);

    // Only too much damage tears the body apart
    const struct { int damage; bool gibs; } tests[] = { { 100, false }, { 139, false }, { 140, true }, { 300, true } };
    for(const auto& test : tests)
    {
        CGameObjZombie* zombie = new CGameObjZombie(&world);
        zombie->SetOrigin(pos);
        world.AddObj(zombie, true);
        zombie->SetHealth(100);
        bool killed;
        zombie->DealDamage(test.damage, pos, dir, NULL, killed);
        CHECK(killed);
        CHECK(((zombie->GetFlags() & OBJ_FLAGS_GHOST) != 0) == test.gibs);
        zombie->SpawnParticleRetroBlood(pos, dir);
        world.Update(0.01f, start + 10);
        CHECK(CountEffects(&world, "gibs") == (test.gibs ? 1 : 0));
        CHECK(CountEffects(&world, "retro") == 1);
        CHECK(CountEffects(&world, "blood") == (test.gibs ? 0 : 1)); // the client creates it
        while(world.GetObjCount() > 0)
        {
            world.DelObj((*world.ObjBegin()).first);
            world.Update(0.0f, start + 10);
        }
    }

    // The setting of the client
    for(const int blood : { 0, 1, 2 })
    {
        CLynx::cfg.AddLine("blood " + std::to_string(blood));
        CGibs gibs;
        gibs_t message;
        message.dir = dir;
        message.count = 12;
        gibs.Add(pos, message);
        CHECK(gibs.GetParticleCount() > 0);
        CHECK(blood == 0 ? gibs.GetCount() == 0 : blood == 1 ? gibs.GetCount() == 3 : gibs.GetCount() == 60);
    }
    CLynx::cfg.AddLine("blood 99");
    CHECK(CSettings::GetBlood() == BLOOD_NORMAL);
    CLynx::cfg.AddLine("blood 2");

    // The pieces have to stay in the level, even if the frames are long
    for(const float dt : { 0.004f, 0.016f, 0.15f })
    {
        CGibs gibs;
        CDecals decals;
        gibs_t message;
        message.dir = dir;
        message.count = 20;
        for(int i=0;i<12;i++)
            gibs.Add(pos, message);
        CHECK(gibs.GetCount() - gibs.GetSplinterCount() == 160); // the limit
        CHECK(gibs.GetSplinterCount() > 200 && gibs.GetSplinterCount() <= 300);
        for(float t=0.0f;t<5.0f;t+=dt)
            gibs.Move(dt, world.GetBSP(), &decals);
        CHECK(gibs.GetCount() == 160); // the splinters are gone
        CHECK(gibs.GetRestingCount() > 150);
        for(float t=0.0f;t<13.0f;t+=dt)
            gibs.Move(dt, world.GetBSP(), &decals);
        CHECK(gibs.GetCount() == 0);
    }

    // Tiny bits: they stick to the wall, and not too many of them
    {
        int count[3] = { 0, 0, 0 };
        for(int i=0;i<1000;i++)
        {
            count[0] += CGameObjZombie::GetBits(false, false, i*0.001f);
            count[1] += CGameObjZombie::GetBits(false, true, i*0.001f);
            count[2] += CGameObjZombie::GetBits(true, false, i*0.001f);
        }
        CHECK(count[0] > 150 && count[0] < 300 && count[1] > 2*count[0] && count[2] > count[1] && count[2] < 4000);
        CHECK(CGameObjZombie::GetBits(false, false, 0.5f) == 0);
        for(const int bits : { 0, 4 })
        {
            const std::unique_ptr<CParticleSystem> blood([&]() {
                PROPERTYMAP properties;
                CParticleSystem::SetPropertyMap(CParticleSystemBlood::GetConfigString(dir, 2.6f, 7, 1, false, bits), properties);
                return CParticleSystem::CreateSystem("blood", properties, world.GetResourceManager(), pos); }());
            gibs_t message;
            CHECK(blood->TakeGibs(&message) == (bits > 0));
            CHECK(bits == 0 || (message.bits && message.count == bits && (message.dir - dir).Abs() < 0.01f));
        }
        for(const float dt : { 0.004f, 0.016f, 0.05f })
            for(const int blood : { 0, 1, 2 })
            {
                CLynx::cfg.AddLine("blood " + std::to_string(blood));
                CGibs gibs;
                CDecals decals;
                gibs_t message;
                message.dir = dir;
                message.count = 4;
                for(int i=0;i<10;i++)
                    gibs.AddBits(pos, message);
                const int all = blood == 0 ? 0 : blood == 1 ? 10 : 40;
                CHECK(gibs.GetCount() == all && gibs.GetSplinterCount() == all);
                for(float t=0.0f;t<4.0f;t+=dt)
                    gibs.Move(dt, world.GetBSP(), &decals);
                CHECK(gibs.GetCount() == all && gibs.GetRestingCount() == all); // everywhere is a wall or a floor
                CHECK(blood == 0 || gibs.GetParticleCount() > 0); // the trail
                for(float t=0.0f;t<5.1f;t+=dt)
                    gibs.Move(dt, world.GetBSP(), &decals);
                CHECK(gibs.GetCount() == 0);
            }
    }

    // The pieces take over the speed of the body
    for(const float speed : { 0.0f, 20.0f })
    {
        const std::string config = CParticleSystemGibs::GetConfigString(dir, 9, speed);
        PROPERTYMAP properties;
        CParticleSystem::SetPropertyMap(config, properties);
        CHECK((int)properties["n"] == 9 && fabsf(properties["v"] - speed) < 0.1f);
    }

    // Empty cases: they come to rest on the floor, and disappear
    for(const float dt : { 0.004f, 0.016f, 0.15f })
    {
        CCasings casings;
        for(int i=0;i<100;i++)
            casings.Add(pos, vec3_t(CLynx::randfabs()*8.0f - 4.0f, 5.0f, CLynx::randfabs()*8.0f - 4.0f), quaternion_t());
        CHECK(casings.GetCount() == 80);
        for(float t=0.0f;t<5.0f;t+=dt)
            casings.Move(dt, world.GetBSP());
        CHECK(casings.GetCount() == 80 && casings.GetRestingCount() > 75);
        for(float t=0.0f;t<3.0f;t+=dt)
            casings.Move(dt, world.GetBSP());
        CHECK(casings.GetCount() == 0);
    }
}

// Build a level out of quads. The files are in the temp folder, or two tests at the same time destroy them
class CTestLevel
{
public:
    CTestLevel() : m_dir(GetTempDir() + "/"), m_count(0) { m_file = fopen((m_dir + "test.obj").c_str(), "w"); fprintf(m_file, "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nvn 0 1 0\nusemtl a.jpg\nspawn 0 2.1 5\n"); }
    void Quad(const vec3_t& a, const vec3_t& b, const vec3_t& c, const vec3_t& d)
    {
        const vec3_t v[4] = { a, b, c, d };
        for(int i=0;i<4;i++)
            fprintf(m_file, "v %f %f %f\n", v[i].x, v[i].y, v[i].z);
        const int i = m_count + 1;
        fprintf(m_file, "f %i/1/1 %i/2/1 %i/3/1\nf %i/1/1 %i/3/1 %i/4/1\n", i, i+1, i+2, i, i+2, i+3);
        m_count += 4;
    }
    // A step up in the direction -z
    void Step(const float y, const float height, const float z, const float depth)
    {
        Quad(vec3_t(-20,y,z), vec3_t(20,y,z), vec3_t(20,y+height,z), vec3_t(-20,y+height,z));
        Quad(vec3_t(-20,y+height,z), vec3_t(20,y+height,z), vec3_t(20,y+height,z-depth), vec3_t(-20,y+height,z-depth));
    }
    void Texture(const char* name) { fprintf(m_file, "usemtl %s\n", name); }
    void Spawn(const vec3_t& pos) { fprintf(m_file, "spawn %f %f %f\n", pos.x, pos.y, pos.z); }
    void Load(CWorld* world)
    {
        fclose(m_file);
        CKDTree tree;
        CHECK(tree.Load(m_dir + "test.obj", "nolightmap.obj") && tree.WriteToBinary(m_dir + "test.lbsp"));
        if(m_ladders != "")
            std::ofstream(m_dir + "ladders.txt") << m_ladders;
        CHECK(world->LoadLevel(m_dir + "test.lbsp"));
        remove((m_dir + "ladders.txt").c_str());
        remove((m_dir + "test.obj").c_str());
        remove((m_dir + "test.lbsp").c_str());
    }
    void Ladder(const vec3_t& min, const vec3_t& max) // in the direction -z
    {
        std::ostringstream line;
        line << "ladder " << min.x << " " << min.y << " " << min.z << " " << max.x << " " << max.y << " " << max.z << " 0 -1\n";
        m_ladders += line.str();
    }
private:
    std::string m_dir;
    FILE* m_file;
    int m_count;
    std::string m_ladders;
};

// Eyes, gravity, own rockets and the keys
static void TestPlayer()
{
    CWorld world;
    CTestLevel level;
    level.Quad(vec3_t(-40,0,40), vec3_t(40,0,40), vec3_t(40,0,-40), vec3_t(-40,0,-40));
    level.Load(&world);
    CGameZombie game(&world, NULL);
    CObj* obj = AddTestObj(&world, vec3_t(0.0f, 2.05f, 0.0f), 2.0f);
    CHECK(obj->GetEyePos().y - 0.05f > 3.6f && obj->GetEyePos().y - 0.05f < 4.0f); // 1.65 m of 1.8 m

    // Height and duration of a jump, also with the cheat for low gravity
    float height[2], duration[2];
    for(int i=0;i<2;i++)
    {
        world.SetGravity(CWorld::DefaultGravity()*(i ? 0.25f : 1.0f));
        for(int j=0;j<200;j++)
            world.ObjMove(obj, 0.01f);
        CMoveCheck check;
        uint32_t time = 1000;
        check.Reset(obj->GetOrigin(), time);
        height[i] = duration[i] = 0.0f;
        const float floor = obj->GetOrigin().y;
        game.ClientMove(obj, std::vector<std::string>(1, "+jmp"));
        do
        {
            world.ObjMove(obj, 0.01f);
            duration[i] += 0.01f;
            time += 10;
            height[i] = std::max(height[i], obj->GetOrigin().y - floor);
            CHECK(check.Move(&world, obj->GetOrigin(), 2.0f, obj->GetOrigin(), time, time) == NULL);
        } while(!obj->locGetIsOnGround() && duration[i] < 10.0f);
        game.ClientMove(obj, std::vector<std::string>());
    }
    CHECK(height[0] > 4.5f && height[0] < 5.8f && duration[0] < 0.7f);
    CHECK(height[1] > 18.0f && duration[1] > 2.0f);
    world.SetGravity(CWorld::DefaultGravity());

    world.DelObj(obj->GetID());
    world.Update(0.01f, CLynxSys::GetTicks());

    // A rocket does not hit its owner, even if the owner is faster
    for(int own=0;own<2;own++)
    {
        CGameObjPlayer* player = AddTestPlayer(&world, vec3_t(0.0f, 20.0f, 0.0f));
        player->AddFlags(OBJ_FLAGS_NOGRAVITY);
        CGameObjRocket* rocket = new CGameObjRocket(&world);
        rocket->SetOrigin(vec3_t(0.0f, 20.0f, 6.0f));
        rocket->SetVel(vec3_t(0.0f, 0.0f, -40.0f));
        rocket->SetOwner(own ? player->GetID() : 0);
        world.AddObj(rocket, true);
        for(int i=0;i<30;i++)
            game.Update(0.01f, 100000 + 10*i);
        CHECK((player->GetHealth() == GAME_OBJ_BASE_HEALTH) == (own == 1));
        world.DelObj(player->GetID());
        world.DelObj(rocket->GetID());
        world.Update(0.01f, CLynxSys::GetTicks());
    }

    // Field of view: horizontal in the settings, vertical in the engine. The speed
    // of the mouse only depends on the scope.
    CClientHUD hud;
    CLynx::cfg.AddLine("fov 121");
    // Multikill: only kills shortly after each other count, and not the score of an old game
    {
        CClientHUD server, client;
        const auto send = [&](const int score) {
            server.score = (int16_t)score;
            CStream stream;
            stream.SetSize(USHRT_MAX);
            server.Serialize(true, &stream, NULL);
            client.Serialize(false, &stream, NULL);
        };
        send(12);
        CHECK(client.killtime == 0.0f);
        send(13);
        client.UpdateAim(1.0f);
        send(14);
        CHECK(client.kills == 2 && client.killtime == KILL_TIME);
        client.UpdateAim(1.0f);
        send(14);
        send(17); // one rocket
        CHECK(client.kills == 5 && client.killtime == KILL_TIME);
        client.UpdateAim(2.0f);
        send(18);
        CHECK(client.kills == 1);
        send(0); // a new game
        CHECK(client.killtime == 0.0f);
    }
    // Headshots in a row: a miss or another hit ends it
    {
        CClientInfo server(NULL, "", 0);
        CClientHUD client;
        const auto shoot = [&](const int heads, const int bodies) {
            server.AddShot(heads, bodies);
            CStream stream;
            stream.SetSize(USHRT_MAX);
            server.hud.Serialize(true, &stream, NULL);
            client.Serialize(false, &stream, NULL);
        };
        shoot(0, 1);
        shoot(1, 0);
        shoot(1, 0);
        CHECK(client.headrow == 2 && client.headrowtime == HEADROW_TIME);
        client.UpdateAim(1.0f);
        CHECK(client.headrowtime < HEADROW_TIME && client.headrowtime > 0.0f);
        shoot(2, 0); // one bullet, two heads
        CHECK(client.headrow == 4 && client.headrowtime == HEADROW_TIME);
        for(const int body : { 0, 1 }) // a miss, and a hit in the body
        {
            shoot(1, 0);
            shoot(body, body);
            CHECK(client.headrow == 0 && client.headrowtime == 0.0f);
        }
        for(int i=0;i<300;i++)
            shoot(1, 0);
        CHECK(client.headrow == 255); // it does not start again with 0
    }
    CHECK(fabsf(hud.GetFOV() - 90.0f) < 1.0f && hud.GetMouseScale() == 1.0f);
    CLynx::cfg.AddLine("fov 500");
    CHECK(CClientHUD::GetFOVSetting() == FOV_MAX);
    CLynx::cfg.AddLine("fov 90");
    CHECK(fabsf(hud.GetFOV() - 58.7f) < 0.1f && hud.GetMouseScale() == 1.0f);
    hud.zoom = 1;
    CHECK(hud.GetFOV() == 35.0f && hud.GetMouseScale() < 0.5f);

    // Aiming is a light zoom, but not for the sniper rifle, and not while reloading
    hud.zoom = 0;
    hud.health = 100;
    hud.weapon = WEAPON_MP5;
    const float fov = hud.GetFOV();
    hud.aimkey = true;
    for(int i=0;i<30;i++)
        hud.UpdateAim(0.01f);
    CHECK(hud.aim == 1.0f && hud.GetFOV() < 0.9f*fov && hud.GetFOV() > 0.6f*fov && hud.GetMouseScale() < 0.8f);
    const float aimfov = hud.GetFOV(), aimmouse = hud.GetMouseScale();
    hud.weapon = WEAPON_K98; // more zoom
    CHECK(hud.GetFOV() < 0.85f*aimfov && hud.GetFOV() > 0.5f*aimfov && hud.GetMouseScale() < aimmouse);
    hud.weapon = WEAPON_MP5;
    hud.reloading = 1;
    for(int i=0;i<30;i++)
        hud.UpdateAim(0.01f);
    CHECK(hud.aim == 0.0f && hud.GetFOV() == fov && hud.GetMouseScale() == 1.0f);
    hud.reloading = 0;
    for(const int type : { WEAPON_DOUBLE_SHOTGUN, WEAPON_SNIPER, WEAPON_ROCKET, WEAPON_GRENADE })
    {
        hud.weapon = type;
        hud.UpdateAim(1.0f);
        CHECK(hud.aim == 0.0f && hud.aimzoom == 0.0f && hud.GetFOV() == fov);
    }

    // After a shot, the pistol aims without the key, but the view doesn't change
    hud.aimkey = false;
    hud.weapon = WEAPON_PISTOL;
    hud.aimhold = 0.5f;
    for(int i=0;i<30;i++)
        hud.UpdateAim(0.01f);
    CHECK(hud.aim == 1.0f && hud.GetFOV() == fov && hud.GetMouseScale() == 1.0f);
    for(int i=0;i<60;i++)
        hud.UpdateAim(0.01f);
    CHECK(hud.aim == 0.0f);
    for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
        CHECK(weapon_t::Get(i)->aimspread <= weapon_t::Get(i)->spread);

    // Every action has its own key, and every key survives the config file
    std::set<int> keys;
    for(int i=0;i<ACTION_COUNT;i++)
        keys.insert(CSettings::GetKey((action_t)i));
    CHECK(keys.size() == ACTION_COUNT && keys.count(0) == 0);
    CHECK(CSettings::IsBound(CSettings::GetKey(ACTION_JUMP)) && !CSettings::IsBound(500));
    CLynx::cfg.AddLine("bind_zoom \"key50\""); // SDL_SCANCODE_NONUSHASH, the name would be a comment
    CSettings::UpdateKeys();
    CHECK(CSettings::GetKey(ACTION_ZOOM) == 50);
    CLynx::cfg.AddLine("bind_zoom \"mouse3\"");
    CSettings::UpdateKeys();
    CHECK(CSettings::GetKey(ACTION_ZOOM) == CSettings::KEY_MOUSE + 3);
    CHECK(CSettings::GetKey(ACTION_NEXTWEAPON) == CSettings::KEY_WHEELDOWN && !CSettings::IsReserved(CSettings::KEY_WHEELDOWN));
    CLynxSys::MouseClick(CSettings::KEY_WHEELDOWN - CSettings::KEY_MOUSE);
    CHECK(CSettings::GetState(ACTION_NEXTWEAPON) == 1 && CSettings::GetState(ACTION_PREVWEAPON) == 0 && CSettings::GetState(ACTION_FIRE) == 0);
    CLynxSys::ClearMouseClicks(); // the next frame
    CHECK(CSettings::GetState(ACTION_NEXTWEAPON) == 0);
}

static void TestStairs()
{
    const struct { float height, depth; bool climb; } stairs[] = {
        { 0.57f, 1.14f, true }, { 0.57f, 0.57f, true }, { 1.14f, 1.14f, true }, { 1.14f, 2.3f, true },
        { 1.35f, 4.0f, true }, { 1.45f, 1.45f, true }, { 1.45f, 4.0f, true }, { 2.3f, 4.0f, false } };
    for(const auto& test : stairs)
    {
        CWorld world;
        CTestLevel level;
        level.Quad(vec3_t(-20,0,40), vec3_t(20,0,40), vec3_t(20,0,-5), vec3_t(-20,0,-5));
        for(int i=0;i<10;i++)
            level.Step(i*test.height, test.height, -5.0f - i*test.depth, i == 9 ? 100.0f : test.depth);
        level.Load(&world);

        for(const float dt : { 0.002f, 0.007f, 0.016f, 0.05f })
        {
            CObj obj(&world);
            obj.SetRadius(2.0f);
            obj.SetOrigin(vec3_t(0.0f, 2.1f, 5.0f));
            float highest = 0.0f;
            for(float t=0.0f;t<4.0f;t+=dt)
            {
                obj.SetVel(vec3_t(0.0f, obj.GetVel().y, -22.0f));
                world.ObjMove(&obj, dt);
                highest = std::max(highest, obj.GetOrigin().y - 2.0f);
            }
            if(test.climb) // up, but without a jump at the end
                CHECK(obj.GetOrigin().z < -50.0f && highest > 10.0f*test.height - 0.1f && highest < 10.0f*test.height + (dt > 0.02f ? 0.6f : 0.2f));
            else
                CHECK(obj.GetOrigin().z > -5.0f && highest < 0.5f);
        }
    }
}

// A player on a roof is not safe
// Bullets and rockets just disappear in the sky
static void TestSky()
{
    CWorld world;
    CTestLevel level;
    level.Quad(vec3_t(-20,0,40), vec3_t(20,0,40), vec3_t(20,0,-40), vec3_t(-20,0,-40));
    level.Quad(vec3_t(20,0,40), vec3_t(-20,0,40), vec3_t(-20,30,40), vec3_t(20,30,40)); // wall
    level.Texture("city_sky1");
    level.Quad(vec3_t(-20,0,-40), vec3_t(20,0,-40), vec3_t(20,30,-40), vec3_t(-20,30,-40));
    level.Load(&world);

    for(const float z : { -1.0f, 1.0f }) // sky, wall
    {
        const vec3_t dir(0.0f, 0.0f, z);
        world_obj_trace_t trace;
        trace.start = vec3_t(0.0f, 10.0f, 0.0f);
        trace.dir = dir;
        trace.excludeobj_id = 0;
        CHECK(world.TraceObj(&trace, 100.0f) && !trace.hitobj && trace.sky == (z < 0.0f));

        const vec3_t axis[3] = { vec3_t(1,0,0), vec3_t(0,1,0), -dir };
        const float half[3] = { 0.5f, 0.5f, 0.5f };
        std::vector<vec3_t> triangles;
        world.GetBSP()->GetTrianglesInBox(trace.hitpoint, axis, half, &triangles);
        CHECK(triangles.empty() == (z < 0.0f));

        CGameObjRocket* rocket = new CGameObjRocket(&world);
        rocket->SetOrigin(vec3_t(0.0f, 10.0f, z*30.0f));
        rocket->SetVel(dir*rocket->GetRocketSpeed());
        world.AddObj(rocket, true);
        for(int i=0;i<200 && !(rocket->GetFlags() & OBJ_FLAGS_GHOST);i++)
            world.ObjMove(rocket, 0.01f);
        CHECK(rocket->GetFlags() & OBJ_FLAGS_GHOST);
        world.Update(0.01f, CLynxSys::GetTicks() + 1000); // adds the new objects
        int explosions = 0;
        for(OBJITER iter=world.ObjBegin();iter!=world.ObjEnd();iter++)
            explosions += (*iter).second->GetResource().find("explosion") != std::string::npos;
        CHECK(explosions == (z < 0.0f ? 0 : 1));
    }
}

// Someone who runs against a wall during a jump has to fall down like everyone else
static void TestWallFall()
{
    CWorld world;
    CTestLevel level;
    level.Quad(vec3_t(-20,0,40), vec3_t(20,0,40), vec3_t(20,0,-5), vec3_t(-20,0,-5));
    level.Step(0.0f, 60.0f, -5.0f, 40.0f);
    level.Load(&world);
    const auto jump = [&world](const float z, const vec3_t& run, const float dt)
    {
        CObj obj(&world);
        obj.SetRadius(2.0f);
        obj.SetOrigin(vec3_t(0.0f, 2.1f, z));
        obj.SetVel(vec3_t(0.0f, 60.0f, 0.0f));
        float t = 0.0f;
        do
        {
            obj.SetVel(vec3_t(run.x, obj.GetVel().y, run.z));
            world.ObjMove(&obj, dt);
            t += dt;
        } while(t < 5.0f && !obj.locGetIsOnGround());
        return t;
    };
    for(const float dt : { 0.002f, 0.007f, 0.010f, 0.016f, 0.05f })
    {
        const float free = jump(20.0f, vec3_t::origin, dt);
        CHECK(free > 0.9f && free < 1.15f); // 2*60/120
        CHECK(fabsf(jump(-2.9f, vec3_t(0.0f, 0.0f, -20.0f), dt) - free) < 0.12f);
        CHECK(fabsf(jump(-2.9f, vec3_t(3.0f, 0.0f, -20.0f), dt) - free) < 0.12f);
    }
}

static void TestZombieJump()
{
    CWorld world;
    CTestLevel level;
    level.Quad(vec3_t(-20,0,40), vec3_t(20,0,40), vec3_t(20,0,-5), vec3_t(-20,0,-5));
    level.Step(0.0f, 9.0f, -5.0f, 40.0f);
    level.Spawn(vec3_t(0.0f, 11.1f, -20.0f)); // or else nobody knows that the roof exists
    level.Load(&world);
    CNavGrid nav;
    nav.Build(&world, 2.0f);

    CGameObjPlayer* player = new CGameObjPlayer(&world);
    player->SetRadius(2.0f);
    player->SetOrigin(vec3_t(0.0f, 11.1f, -20.0f));
    world.AddObj(player);
    CGameObjZombie* zombie = new CGameObjZombie(&world);
    zombie->Respawn(vec3_t(0.0f, 2.1f, 20.0f), quaternion_t());
    zombie->SetNavGrid(&nav);
    zombie->SetReplace(false);
    world.AddObj(zombie);
    nav.Update(std::vector<vec3_t>(1, player->GetOrigin()));

    const float dt = 0.016f;
    float dist = 1e6f;
    uint32_t ticks = CLynxSys::GetTicks();
    for(int i=0;i<1000 && dist > 7.0f;i++)
    {
        ticks += 16;
        world.Update(dt, ticks);
        zombie->m_think.DoThink(world.GetLeveltime());
        world.ObjMove(zombie, dt);
        dist = (zombie->GetOrigin() - player->GetOrigin()).Abs();
    }
    CHECK(dist <= 7.0f);
}

// Moves a player like a real client and checks every position like the server
struct climber_t
{
    climber_t(CWorld* w, const vec3_t& pos) : world(w), game(w, NULL), obj(AddTestObj(w, pos, 2.0f)), time(1000), sent(0), errors(0)
    {
        check.Reset(pos, time);
    }
    ~climber_t() { world->DelObj(obj->GetID()); }
    // yaw, pitch: view in degree. Returns the time in s until done is true, or < 0
    template<typename T> float Run(const float seconds, const uint32_t frame, const float yaw, const float pitch,
                                   const std::vector<std::string>& keys, T done)
    {
        obj->SetRot(quaternion_t(vec3_t::yAxis, yaw*lynxmath::DEGTORAD)*quaternion_t(vec3_t::xAxis, pitch*lynxmath::DEGTORAD));
        for(uint32_t t=0;t<(uint32_t)(seconds*1000.0f);t+=frame)
        {
            game.ClientMove(obj, keys);
            world->ObjMove(obj, 0.001f*frame);
            time += frame;
            if(time - sent >= 50)
            {
                sent = time;
                const char* error = check.Move(world, obj->GetOrigin(), 2.0f, obj->GetOrigin(), time, time);
                if(error)
                {
                    if(errors++ == 0)
                        fprintf(stderr, "climber: %s\n", error);
                    obj->SetOrigin(check.GetPos());
                    check.Reset(check.GetPos(), time);
                }
            }
            if(done())
                return 0.001f*t;
        }
        return -1.0f;
    }
    CWorld* world;
    CGameZombie game;
    CObj* obj;
    CMoveCheck check;
    uint32_t time, sent;
    int errors;
};

static void TestLadder()
{
    const float height = 30.0f; // too high for a jump
    CWorld world;
    CTestLevel level;
    level.Quad(vec3_t(-20,0,40), vec3_t(20,0,40), vec3_t(20,0,-5), vec3_t(-20,0,-5));
    level.Step(0.0f, height, -5.0f, 40.0f);
    level.Ladder(vec3_t(-1.8f, 0.7f, -5.0f), vec3_t(1.8f, height + 0.5f, -4.3f));
    level.Load(&world);
    CHECK(world.GetBSP()->GetLadders().size() == 1);
    CHECK(world.GetBSP()->GetLadders()[0].dir == vec3_t(0.0f, 0.0f, -1.0f));
    const std::vector<std::string> none, forward(1, "+mf"), back(1, "+mb"), jump(1, "+jmp");
    const auto never = []() { return false; };

    for(const uint32_t frame : { 2, 7, 16, 50 })
    {
        climber_t player(&world, vec3_t(0.0f, 2.1f, 5.0f));
        CObj* obj = player.obj;
        const auto y = [obj]() { return obj->GetOrigin().y; };
        // up and over the edge
        CHECK(player.Run(5.0f, frame, 0.0f, 0.0f, forward, [&]() { return obj->GetOrigin().z < -9.0f; }) > 1.5f);
        CHECK(y() > height + 1.9f && y() < height + 3.5f);
        // walk over the edge without holding the ladder: 30 m need less than one second
        player.Run(0.5f, frame, 0.0f, 0.0f, none, never);
        CHECK(player.Run(3.0f, frame, 180.0f, 0.0f, forward, [&]() { return y() < 3.0f; }) >= 0.0f);
        CHECK(obj->GetOrigin().z > -4.0f);

        // Halfway up: stop, look around, down, and jump off
        CHECK(player.Run(3.0f, frame, 0.0f, 60.0f, forward, [&]() { return y() > 18.0f; }) > 0.0f);
        const float stop = y();
        player.Run(1.0f, frame, 0.0f, 0.0f, none, never);
        player.Run(1.0f, frame, 180.0f, -40.0f, none, never);
        CHECK(fabsf(y() - stop) < 1.0f);
        player.Run(0.5f, frame, 0.0f, -60.0f, forward, never);
        CHECK(y() < stop - 5.0f && y() > stop - 9.0f);
        const float low = y();
        player.Run(0.2f, frame, 0.0f, 0.0f, back, never); // the same without looking down
        CHECK(y() < low - 1.5f);
        player.Run(0.4f, frame, 0.0f, 0.0f, forward, never);
        player.Run(0.1f, frame, 0.0f, 0.0f, jump, never);
        player.Run(1.4f, frame, 0.0f, 0.0f, none, never);
        CHECK(y() < 2.5f && obj->GetOrigin().z > -2.0f);
        CHECK(player.errors == 0);
    }

    // A ladder without a floor behind it: wait at the upper end, and go sideways
    {
        CWorld free;
        CTestLevel yard;
        yard.Quad(vec3_t(-20,0,40), vec3_t(20,0,40), vec3_t(20,0,-40), vec3_t(-20,0,-40));
        yard.Ladder(vec3_t(-1.8f, 0.7f, -5.0f), vec3_t(1.8f, 20.0f, -4.3f));
        yard.Load(&free);
        climber_t player(&free, vec3_t(0.0f, 2.1f, 5.0f));
        player.Run(4.0f, 16, 0.0f, 0.0f, forward, never);
        CHECK(player.obj->GetOrigin().y > 21.0f && player.obj->GetOrigin().z > -4.3f);
        CHECK(player.Run(2.0f, 16, 0.0f, 0.0f, std::vector<std::string>(1, "+mr"),
                         [&]() { return player.obj->GetOrigin().x > 1.9f; }) > 0.0f);
        CHECK(player.obj->GetOrigin().y > 21.0f && player.errors == 0);
    }

    // Flying next to the ladder and climbing too fast are not allowed
    for(const float speed : { 1.0f, 1.5f })
    {
        const vec3_t start(speed > 1.0f ? 0.0f : 8.0f, 2.1f, -2.2f);
        CMoveCheck check;
        check.Reset(start, 1000);
        int errors = 0;
        for(int i=1;i<=40;i++)
            errors += check.Move(&world, start + vec3_t(0.0f, i*0.05f*CLIMB_SPEED*speed, 0.0f), 2.0f, start, 1000 + i*50, 1000 + i*50) != NULL;
        CHECK(errors > 0);
    }

    // The zombies have to find the ladder, and a player on the ladder is not safe
    CNavGrid nav;
    nav.Build(&world, 2.0f);
    uint32_t ticks = CLynxSys::GetTicks(); // the time never goes back
    for(const vec3_t& goal : { vec3_t(0.0f, height + 2.1f, -25.0f), vec3_t(0.0f, height + 2.1f, -7.1f),
                               vec3_t(0.0f, 20.0f, -2.2f) })
    {
        CGameObjPlayer* player = AddTestPlayer(&world, goal);
        CGameObjZombie* zombie = new CGameObjZombie(&world);
        zombie->Respawn(vec3_t(8.0f, 2.1f, 20.0f), quaternion_t());
        zombie->SetNavGrid(&nav);
        zombie->SetReplace(false);
        world.AddObj(zombie, true);
        nav.Update(std::vector<vec3_t>(1, goal));
        for(int i=0;i<2000 && player->GetHealth() == 100;i++)
        {
            ticks += 16;
            world.Update(0.016f, ticks);
            zombie->m_think.DoThink(world.GetLeveltime());
            world.ObjMove(zombie, 0.016f);
        }
        CHECK(player->GetHealth() < 100);
        world.DelObj(player->GetID());
        world.DelObj(zombie->GetID());
        world.Update(0.016f, ticks + 16);
    }
}

// Run to a player who stands still
struct arcrun_t
{
    float time;  // s, < 0: it did not get there
    float side;  // signed, farthest distance from the straight line
};

static arcrun_t RunArc(CWorld* world, const CNavGrid& nav, CGameObjPlayer* player, const vec3_t& start, const float arc)
{
    static uint32_t ticks = CLynxSys::GetTicks(); // the time never goes back
    player->SetHealth(100);
    CGameObjZombie* zombie = new CGameObjZombie(world);
    zombie->Respawn(start, quaternion_t());
    zombie->SetNavGrid(&nav);
    zombie->SetReplace(false);
    zombie->SetSpeed(10.0f);
    zombie->SetArc(arc);
    world->AddObj(zombie, true);
    vec3_t line = player->GetOrigin() - start;
    line.y = 0.0f;
    line.Normalize();
    const vec3_t right = line^vec3_t::yAxis;
    arcrun_t run = { -1.0f, 0.0f };
    for(int i=0;i<1500 && run.time < 0.0f;i++)
    {
        ticks += 20;
        world->Update(0.02f, ticks);
        zombie->m_think.DoThink(world->GetLeveltime());
        world->ObjMove(zombie, 0.02f);
        const float side = (zombie->GetOrigin() - start)*right;
        if(fabsf(side) > fabsf(run.side))
            run.side = side;
        if(player->GetHealth() < 100)
            run.time = 0.02f*i;
    }
    world->DelObj(zombie->GetID());
    world->Update(0.02f, ticks += 20);
    return run;
}

// Some zombies run in an arc to a player they can see. They still have to get there, from everywhere
static void TestZombieArc()
{
    int count = 0;
    for(int i=0;i<1000;i++)
    {
        const float arc = CGameZombie::GetRandomArc(6, i/1000.0f, (i%200)*0.01f - 1.0f);
        count += arc != 0.0f;
        CHECK(arc == 0.0f || (fabsf(arc) > 0.34f && fabsf(arc) < 0.71f));
        CHECK(CGameZombie::GetRandomArc(1, i/1000.0f, 0.5f) == 0.0f); // the first wave is easy
    }
    CHECK(count == 400);
    CHECK(CGameZombie::GetRandomArc(100, 0.69f, 0.5f) > 0.0f && CGameZombie::GetRandomArc(100, 0.71f, 0.5f) == 0.0f);

    const vec3_t start(0.0f, 2.1f, 25.0f), goal(0.0f, 2.1f, -25.0f);
    for(const float width : { 50.0f, 5.0f }) // a large place, and a bridge: nobody falls down
    {
        CWorld world;
        CTestLevel level;
        level.Quad(vec3_t(-width,0,40), vec3_t(width,0,40), vec3_t(width,0,-40), vec3_t(-width,0,-40));
        level.Load(&world);
        CNavGrid nav;
        nav.Build(&world, 2.0f);
        CGameObjPlayer* player = AddTestPlayer(&world, goal);
        nav.Update(std::vector<vec3_t>(1, goal));
        const arcrun_t straight = RunArc(&world, nav, player, start, 0.0f);
        CHECK(straight.time > 0.0f && fabsf(straight.side) < 2.0f);
        for(const float arc : { -0.7f, -0.35f, 0.35f, 0.7f })
        {
            const arcrun_t run = RunArc(&world, nav, player, start, arc);
            CHECK(run.time > 0.0f && run.time < 1.5f*straight.time);
            if(width > 10.0f)
                CHECK(fabsf(run.side) > 5.0f && fabsf(run.side) < 20.0f && run.side*arc < 0.0f);
        }
    }

    // Who gets there on the straight way, gets there in an arc
    for(const char* level : { "urban/urban.lbsp", "crossing/crossing.lbsp" })
    {
        CWorld world;
        CHECK(world.LoadLevel(CLynx::GetBaseDirLevel() + level));
        CNavGrid nav;
        nav.Build(&world, 2.0f);
        int runs = 0;
        float time = 0.0f, arctime = 0.0f;
        for(int k=0;k<24;k++)
        {
            CGameObjPlayer* player = AddTestPlayer(&world, world.GetBSP()->GetSpawnPoint(k % world.GetBSP()->GetSpawnPointCount()).point);
            nav.Update(std::vector<vec3_t>(1, player->GetOrigin()));
            for(int i=0;i<nav.GetNodeCount();i++)
            {
                const int n = (int)((i*7919LL + k*1237) % nav.GetNodeCount());
                if(nav.GetNodeDistance(n) < 30.0f || nav.GetNodeDistance(n) > 100.0f)
                    continue;
                const arcrun_t straight = RunArc(&world, nav, player, nav.GetNodePos(n), 0.0f);
                if(straight.time > 0.0f)
                {
                    const arcrun_t run = RunArc(&world, nav, player, nav.GetNodePos(n), k % 2 ? 0.7f : -0.7f);
                    CHECK(run.time > 0.0f);
                    time += straight.time;
                    arctime += run.time;
                    runs++;
                }
                break;
            }
            world.DelObj(player->GetID());
        }
        CHECK(runs > 12 && arctime < 1.3f*time);
    }
}

static void TestNavGrid()
{
    const struct { const char* level; int min; } levels[] = { { "urban/urban.lbsp", 3000 }, { "testlvl/level1.lbsp", 500 },
                                                              { "crossing/crossing.lbsp", 500 } };
    for(const auto& test : levels)
    {
        CWorld world;
        CHECK(world.LoadLevel(CLynx::GetBaseDirLevel() + test.level));
        CNavGrid nav;
        nav.Build(&world, 2.0f);
        CHECK(nav.GetNodeCount() > test.min && nav.GetNodeCount() < NAV_MAX_NODES);
        nav.Update(std::vector<vec3_t>(1, world.GetBSP()->GetSpawnPoint(0).point));

        // Follow the way: every step has to be closer to the goal
        int reachable = 0, arrived = 0;
        for(int i=0;i<nav.GetNodeCount();i+=37)
        {
            CHECK(!world.GetBSP()->IsBodyStuck(nav.GetNodePos(i), 2.0f));
            if(nav.GetNodeDistance(i) < 0.0f)
                continue;
            reachable++;
            vec3_t pos = nav.GetNodePos(i);
            CNavGrid::step_t next;
            float dist = nav.GetNodeDistance(i);
            for(int steps=0;steps<2000 && dist > 0.0f;steps++)
            {
                if(!nav.GetNext(pos, &next) || nav.GetDistance(next.pos) >= dist)
                    break;
                pos = next.pos;
                dist = nav.GetDistance(pos);
            }
            arrived += dist <= 0.0f;
        }
        CHECK(reachable > 10 && arrived == reachable);
        nav.Update(std::vector<vec3_t>()); // nobody is alive
        CHECK(nav.GetDistance(world.GetBSP()->GetSpawnPoint(0).point) < 0.0f);
    }
}

// Has to be fast: this uses its own clock
struct wavegame_t
{
    wavegame_t(const char* level) : server(&world), game(&world, &server), time(CLynxSys::GetTicks())
    {
        CHECK(game.InitGame(level));
    }
    void Run(const float seconds)
    {
        for(int i=0;i<(int)(seconds*50.0f);i++)
        {
            time += 20;
            world.Update(0.02f, time);
            game.Update(0.02f, time);
        }
    }
    std::vector<CGameObjZombie*> GetZombies()
    {
        std::vector<CGameObjZombie*> list;
        for(OBJITER iter=world.ObjBegin();iter!=world.ObjEnd();iter++)
            if((*iter).second->GetType() == GAME_OBJ_TYPE_ZOMBIE && ((CGameObj*)(*iter).second)->GetHealth() > 0)
                list.push_back((CGameObjZombie*)(*iter).second);
        return list;
    }
    void KillAll()
    {
        for(CGameObjZombie* zombie : GetZombies())
        {
            bool killed;
            zombie->DealDamage(1000, zombie->GetOrigin(), vec3_t::xAxis, NULL, killed);
        }
    }
    CWorld world;
    CServer server;
    CGameZombie game;
    uint32_t time;
};

static std::vector<CGameObjItem*> GetItems(CWorld* world, const item_type_t type)
{
    std::vector<CGameObjItem*> list;
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();iter++)
        if((*iter).second->GetType() == GAME_OBJ_TYPE_ITEM && ((CGameObjItem*)(*iter).second)->GetItemType() == type)
            list.push_back((CGameObjItem*)(*iter).second);
    return list;
}

// Kill everything until the next pause starts. The items are not touched
static void RunToPause(wavegame_t& g, CGameObjPlayer* player)
{
    for(int i=0;i<4000 && g.game.GetWaveState() != WAVE_FIGHT;i++)
        g.Run(0.021f);
    CHECK(g.game.GetWaveState() == WAVE_FIGHT);
    for(int i=0;i<4000 && g.game.GetWaveState() != WAVE_PAUSE;i++)
    {
        g.KillAll();
        g.Run(0.021f);
        player->SetHealth(100);
    }
    CHECK(g.game.GetWaveState() == WAVE_PAUSE);
}

static void PutOnItem(CGameObjPlayer* player, const CObj* item)
{
    player->SetOrigin(item->GetOrigin() + vec3_t(0.0f, player->GetRadius() - item->GetRadius() + 0.1f, 0.0f));
    player->SetVel(vec3_t::origin);
}

static void TestAmmo()
{
    CLynx::cfg.AddLine("sv_waves 1");
    CLynx::cfg.AddLine("sv_zombies 1");
    CLynx::cfg.AddLine("sv_ammoboxes 3");
    CLynx::cfg.AddLine("sv_healthpacks 1");
    CLynx::cfg.AddLine("sv_weapons 2");
    std::vector<std::string> levels = { "urban/urban.lbsp", "testlvl/level1.lbsp" };
    const char* extra = getenv("LYNX_TEST_LEVEL"); // one that is not in the repository
    if(extra)
        levels = { extra };
    for(const std::string& level : levels)
    {
        wavegame_t g(level.c_str());
        const vec3_t spawn = g.world.GetBSP()->GetSpawnPoint(0).point;
        CGameObjPlayer* player = AddTestPlayer(&g.world, spawn);
        player->SetClientID(&g.game, -1);
        player->ActivateWeapon(WEAPON_MP5);
        const int full = player->GetReserve();
        const auto all = [&g]()
        {
            std::vector<CGameObjItem*> items;
            for(const item_type_t type : { ITEM_AMMO, ITEM_HEALTH, ITEM_WEAPON })
                for(CGameObjItem* item : GetItems(&g.world, type))
                    items.push_back(item);
            return items;
        };
        std::set<int> known, weapons;
        int taken = 0, healed = 0, found = 0, rare = 0, behind = 0;
        for(int wave=0;wave<25;wave++)
        {
            for(int i=WEAPON_NONE+1;i<WEAPON_COUNT;i++)
                CHECK(wave > 0 || player->HasWeapon(i) == (i == WEAPON_PISTOL || i == WEAPON_MP5));
            // The player was somewhere else in the last wave: a lost box has been replaced there
            for(const CGameObjItem* item : all())
                known.insert(item->GetID());
            for(int j=0;j<650;j++) // 13 seconds of the pause
            {
                g.Run(0.021f);
                for(const CGameObjItem* item : all())
                {
                    if(!known.insert(item->GetID()).second)
                        continue;
                    // A new one: nobody is here, and nobody has seen it
                    CHECK((item->GetOrigin() - player->GetOrigin()).Abs() > 14.0f);
                    const bool visible = g.world.IsVisible(player->GetEyePos(), item->GetOrigin());
                    vec3_t dir;
                    player->GetLookDir().GetVec3(&dir, NULL, NULL);
                    CHECK(!visible || dir*(item->GetOrigin() - player->GetEyePos()) < 0.0f);
                    behind += visible;
                    CHECK(!g.world.GetBSP()->IsSphereStuck(item->GetOrigin(), 0.95f*item->GetRadius()));
                }
            }
            CHECK(g.game.GetWaveState() == WAVE_PAUSE);
            std::vector<CGameObjItem*> boxes = GetItems(&g.world, ITEM_AMMO);
            for(const CGameObjItem* box : boxes) // nobody needs ammo without the weapon
                CHECK(player->UsesAmmo(box->GetAmmoType()) && box->GetAmmoType() != WEAPON_PISTOL && box->m_ammo > 0);
            std::stable_sort(boxes.begin(), boxes.end(), [](const CGameObjItem* a, const CGameObjItem* b) {
                return a->GetAmmoType() == WEAPON_MP5 && b->GetAmmoType() != WEAPON_MP5; });
            CHECK(!boxes.empty() && boxes[0]->GetAmmoType() == WEAPON_MP5);
            for(const weapon_type_t type : { WEAPON_ROCKET, WEAPON_GRENADE }) // not often, and only one
            {
                const int count = (int)std::count_if(boxes.begin(), boxes.end(), [type](const CGameObjItem* box) { return box->GetAmmoType() == type; });
                CHECK(count <= 1);
                rare += count;
            }
            const std::vector<CGameObjItem*> kits = GetItems(&g.world, ITEM_HEALTH);
            const std::vector<CGameObjItem*> guns = GetItems(&g.world, ITEM_WEAPON);
            CHECK(boxes.size() == 3 && kits.size() == 1 && guns.size() <= 5 && (!guns.empty() || weapons.size() == 6));
            if(boxes.empty() || kits.empty())
                break;

            // Shots go through it
            const vec3_t boxpos = boxes[0]->GetOrigin();
            world_obj_trace_t trace;
            trace.start = boxpos + vec3_t(0.0f, 1.5f, 0.0f);
            trace.dir = vec3_t(0.0f, -1.0f, 0.0f);
            trace.radius = 0.0f;
            trace.excludeobj_id = player->GetID();
            trace.excludelist = NULL;
            g.world.TraceObj(&trace, 1.4f);
            CHECK(!trace.hitobj || trace.hitobj->GetType() != GAME_OBJ_TYPE_ITEM);

            // Nothing happens with full pockets
            const int id = boxes[0]->GetID();
            player->RefillAmmo();
            player->ActivateWeapon(WEAPON_MP5);
            PutOnItem(player, boxes[0]);
            g.Run(0.1f);
            CHECK(g.world.GetObj(id) != NULL && player->GetReserve() == full);
            player->SetOrigin(spawn);

            // Weapons: a new one is in the hand, a known one stays there
            if(!guns.empty())
            {
                const CGameObjItem* gun = *std::max_element(guns.begin(), guns.end(), [&](const CGameObjItem* a, const CGameObjItem* b)
                    { return player->HasWeapon(a->GetWeaponType()) && !player->HasWeapon(b->GetWeaponType()); });
                const int gunid = gun->GetID(), type = gun->GetWeaponType();
                CHECK(type != WEAPON_PISTOL && type != WEAPON_MP5);
                const bool isnew = !player->HasWeapon(type);
                PutOnItem(player, gun);
                g.Run(0.1f);
                CHECK((g.world.GetObj(gunid) == NULL) == isnew);
                if(isnew)
                {
                    CHECK(player->HasWeapon(type) && player->GetWeaponType() == type);
                    const int second = type == WEAPON_SHOTGUN || type == WEAPON_DOUBLE_SHOTGUN ? player->HasWeapon(WEAPON_SHOTGUN) && player->HasWeapon(WEAPON_DOUBLE_SHOTGUN) : 0;
                    const int reserve = weapon_t::Get(type)->reserve;
                    CHECK(player->GetReserve() == (second ? reserve : reserve/2)); // the second shotgun adds its shells
                    weapons.insert(type);
                    found++;
                    CHECK(!player->GiveWeapon((weapon_type_t)type) && player->GetReserve() == (second ? reserve : reserve/2));
                }
                CHECK(weapons.size() == 6 || isnew); // at first the missing ones
            }

            // Shoot and reload in the sky
            player->ActivateWeapon(WEAPON_MP5);
            while(player->GetReserve() == full)
            {
                player->SetOrigin(boxpos + vec3_t(0.0f, 50.0f, 0.0f));
                player->SetVel(vec3_t::origin);
                player->CmdFire(true);
                g.Run(0.02f);
            }
            player->CmdFire(false);
            PutOnItem(player, g.world.GetObj(id));
            g.Run(0.1f);
            CHECK(g.world.GetObj(id) == NULL && player->GetReserve() == full);
            taken++;

            // It is not replaced, and there is nothing new in the fight
            player->SetOrigin(spawn);
            g.Run(3.0f);
            CHECK(GetItems(&g.world, ITEM_AMMO).size() == 2);
            for(int i=0;i<2000 && g.game.GetWaveState() != WAVE_FIGHT;i++)
                g.Run(0.021f);
            // Medkits: they are still there in the fight, for the wounded
            const std::vector<CGameObjItem*> left = GetItems(&g.world, ITEM_HEALTH);
            CHECK(left.size() == 1);
            if(!left.empty())
            {
                const int kit = left[0]->GetID();
                for(const int health : { 100, 30 })
                {
                    player->SetGodMode(false);
                    player->SetHealth(health);
                    PutOnItem(player, left[0]);
                    g.Run(0.1f);
                    CHECK((g.world.GetObj(kit) != NULL) == (health == 100));
                    CHECK(health == 100 || player->GetHealth() > 60);
                }
                healed++;
            }
            player->SetOrigin(spawn + vec3_t(0.0f, 200.0f, 0.0f)); // away from the items
            const size_t before = all().size();
            std::set<int> old;
            for(const CGameObjItem* item : all())
                old.insert(item->GetID());
            for(int i=0;i<250;i++)
            {
                g.Run(0.021f);
                player->SetHealth(100);
                player->SetOrigin(spawn + vec3_t(0.0f, 200.0f, 0.0f));
                for(const CGameObjItem* item : all())
                    CHECK(old.count(item->GetID()));
            }
            CHECK(g.game.GetWaveState() == WAVE_FIGHT && all().size() == before);

            player->SetHealth(100);
            player->SetOrigin(spawn);
            for(const CGameObjItem* box : GetItems(&g.world, ITEM_AMMO)) // somebody has used the others
                if(box->GetAmmoType() != WEAPON_MP5)
                    g.world.DelObj(box->GetID());
            RunToPause(g, player);
        }
        CHECK(rare >= 1 && rare <= 20); // now and then, but not in every pause
        fprintf(stderr, "Items in %s: %i (%i behind the player), %i boxes, %i medkits, %i weapons, %i types, %i boxes with rockets or grenades\n", level.c_str(),
                (int)known.size(), behind, taken, healed, found, (int)weapons.size(), rare);
        CHECK(taken == 25 && healed == 25 && weapons.size() == 6 && found == 6);

        // Without these settings, there is nothing
        for(const char* name : { "sv_ammoboxes", "sv_healthpacks", "sv_weapons" })
            CLynx::cfg.AddLine(std::string(name) + " 0");
        RunToPause(g, player);
        for(CGameObjItem* item : all())
            g.world.DelObj(item->GetID());
        g.Run(3.0f);
        CHECK(all().empty());
        CLynx::cfg.AddLine("sv_ammoboxes 3");
        CLynx::cfg.AddLine("sv_healthpacks 1");
        CLynx::cfg.AddLine("sv_weapons 2");
    }
    CLynx::cfg.AddLine("sv_waves 0");
}

static CGameObjZombie* AddTestZombie(CWorld* world, const char* type, const vec3_t& pos)
{
    CLynx::cfg.AddLine(std::string("sv_monster ") + type);
    CGameObjZombie* zombie = new CGameObjZombie(world);
    CLynx::cfg.AddLine("sv_monster zombie");
    zombie->SetOrigin(pos);
    world->AddObj(zombie, true);
    return zombie;
}

static int CountBodies(CWorld* world, int* alive)
{
    int bodies = 0;
    *alive = 0;
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();iter++)
        if((*iter).second->GetType() == GAME_OBJ_TYPE_ZOMBIE)
            ((*iter).second->GetFlags() & OBJ_FLAGS_BODY ? bodies : *alive)++;
    return bodies;
}

// An object with a model, but without a client
class CTestObj : public CObj
{
public:
    CTestObj(CWorld* world, CModel* model) : CObj(world) { m_mesh = model; m_mesh_state = new md5_state_t(); }
    void Play(const animation_t animation) { state.animation = animation; m_mesh->SetAnimation(m_mesh_state, animation); }
};

static void TestZombieModel(CWorld* world, const char* path)
{
    // The dead stay on the floor, the animation is not a loop
    CModelMD5 model;
    CHECK(model.Load((CLynx::GetBaseDirModel() + path).c_str(), NULL, false));
    CTestObj obj(world, &model);
    for(const animation_t death : { ANIMATION_DEATH, ANIMATION_DEATH_FRONT })
    {
        CHECK(model.HasAnimation(death));
        if(!model.HasAnimation(death))
            return;
        CHECK(model.GetAnimationTime(death) < 6.5f);
        obj.Play(death);
        const md5_state_t* state = (const md5_state_t*)obj.GetMeshState();
        vec3_t head;
        for(float t=0.0f;t<20.0f;t+=0.011f)
        {
            obj.Animate(0.011f);
            CHECK(model.GetJoint(state, "head", &head));
            CHECK(t < 1.5f || head.y < 1.0f);
        }
        CHECK(state->animation == death && state->curr_frame == state->next_frame);
    }

    // The steps are as fast as the zombie
    CHECK(model.HasAnimation(ANIMATION_ATTACK) && model.GetMoveSpeed(ANIMATION_RUN) > 0.0f);
    for(const float speed : { 5.0f, 10.0f, 15.0f })
    {
        obj.Play(ANIMATION_IDLE);
        obj.Animate(0.01f);
        obj.Play(ANIMATION_RUN);
        for(int i=0;i<1000;i++)
        {
            obj.SetOrigin(obj.GetOrigin() + vec3_t(speed*0.01f, 0.0f, 0.0f));
            obj.Animate(0.01f);
        }
        const float steps = 10.0f*speed/model.GetMoveSpeed(ANIMATION_RUN)/model.GetAnimationTime(ANIMATION_RUN);
        CHECK(fabsf(obj.GetMeshState()->play_count - steps) <= 1.5f + 0.06f*steps);
    }
}

// A body lies on the floor, until the server wants to remove it
static void TestBodyRest(CWorld* world)
{
    CModelMD5 model;
    CHECK(model.Load((CLynx::GetBaseDirModel() + "zombie/zombie.md5mesh").c_str(), NULL, false));
    for(const bool early : { false, true }) // is it removed while it is still falling?
    {
        CTestObj obj(world, &model);
        const auto height = [&]()
        {
            vec3_t head;
            CHECK(model.GetJoint((const md5_state_t*)obj.GetMeshState(), "head", &head));
            return head.y;
        };
        obj.AddFlags(OBJ_FLAGS_BODY);
        obj.Play(ANIMATION_DEATH);
        for(float t=0.0f;t<(early ? 1.6f : 30.0f);t+=0.011f)
            obj.Animate(0.011f);
        CHECK(height() > 0.0f && height() < 1.0f && obj.GetSunk() == 0.0f);
        obj.AddFlags(OBJ_FLAGS_SINK);
        float half = 0.0f; // height when it is half transparent
        for(float t=0.0f;t<0.001f*BODY_SINK_TIME;t+=0.011f)
        {
            obj.Animate(0.011f);
            if(obj.GetSunk() < 0.5f)
                half = height();
        }
        CHECK(height() < -0.3f && obj.GetSunk() == 1.0f && half > -0.4f);
    }
}

// It is harder to walk through zombies than away from them
static void TestCrowd()
{
    CLynx::cfg.AddLine("sv_waves 0");
    CLynx::cfg.AddLine("sv_zombies 0");
    wavegame_t g("testlvl/level1.lbsp");
    const vec3_t pos = g.world.GetBSP()->GetSpawnPoint(0).point;
    CTestObj player(&g.world, NULL);
    player.SetOrigin(pos);
    const auto speed = [&](const char* key)
    {
        CGameLogic logic(&g.world, NULL);
        player.SetVel(vec3_t::origin);
        logic.ClientMove(&player, std::vector<std::string>(1, key));
        return player.GetVel().Abs();
    };
    CHECK(fabsf(speed("+mf") - PLAYER_SPEED) < 0.01f);
    {
        CGameLogic logic(&g.world, NULL);
        logic.ClientMove(&player, { "+mf", "+zoom" }); // slower while aiming
        CHECK(fabsf(player.GetVel().Abs() - AIM_SPEED*PLAYER_SPEED) < 0.01f);
    }
    CGameObjZombie* zombie = AddTestZombie(&g.world, "zombie/zombie", pos + vec3_t(0.0f, 0.0f, -1.0f)); // in front of us
    CHECK(speed("+mf") < 0.75f*PLAYER_SPEED && speed("+mf") > 0.6f*PLAYER_SPEED);
    CHECK(fabsf(speed("+mb") - PLAYER_SPEED) < 0.01f);
    for(int i=0;i<10;i++) // never stuck
        AddTestZombie(&g.world, "zombie/zombie", pos + vec3_t(0.1f*i, 0.0f, -1.0f));
    CHECK(speed("+mf") > 0.6f*PLAYER_SPEED);
    for(CGameObjZombie* other : g.GetZombies())
        other->SetOrigin(pos + vec3_t(0.0f, 0.0f, -5.0f));
    CHECK(fabsf(speed("+mf") - PLAYER_SPEED) < 0.01f);
    zombie->SetOrigin(pos + vec3_t(0.0f, 5.0f, -1.0f)); // on the next floor
    CHECK(fabsf(speed("+mf") - PLAYER_SPEED) < 0.01f);
    zombie->SetOrigin(pos + vec3_t(0.0f, 0.0f, -1.0f));
    zombie->AddFlags(OBJ_FLAGS_BODY);
    CHECK(fabsf(speed("+mf") - PLAYER_SPEED) < 0.01f);

    // Slow ones, normal ones and runners
    int slow = 0, fast = 0;
    for(int i=0;i<1000;i++)
    {
        const float pace = CGameZombie::GetRandomPace(10, i/1000.0f, 0.5f);
        slow += pace < 0.75f;
        fast += pace > 1.3f;
    }
    CHECK(slow > 200 && slow < 300 && fast > 200 && fast < 280);
    CHECK(CGameZombie::GetRandomPace(1, 0.1f, 0.5f) < 1.2f); // nearly no runners in the first wave
}

static void TestBodies()
{
    CLynx::cfg.AddLine("sv_waves 0");
    CLynx::cfg.AddLine("sv_zombies 0");
    wavegame_t g("testlvl/level1.lbsp");
    const vec3_t pos = g.world.GetBSP()->GetSpawnPoint(0).point;
    bool killed;
    int alive;

    // From behind: always on the face. From the front: normally on the back
    int back = 0;
    for(int i=0;i<60;i++)
    {
        CGameObjZombie* zombie = AddTestZombie(&g.world, "zombie/zombie", pos);
        vec3_t dir;
        zombie->GetRot().GetVec3(&dir, NULL, NULL); // the zombie looks to -dir
        zombie->DealDamage(65, pos, i < 30 ? -dir : dir, NULL, killed);
        CHECK(killed);
        if(i < 30)
            CHECK(zombie->GetAnimation() == ANIMATION_DEATH_FRONT);
        else
            back += zombie->GetAnimation() == ANIMATION_DEATH;
        zombie->SetReplace(false);
    }
    CHECK(back > 12);
    g.Run(0.1f);
    CHECK(CountBodies(&g.world, &alive) == 60 && alive == 0);
    CLynx::cfg.AddLine("sv_bodies 40"); // the limit
    g.Run(1.0f);
    CHECK(CountBodies(&g.world, &alive) == 60); // still falling
    g.Run(2.2f);
    CHECK(CountBodies(&g.world, &alive) == 40);
    g.Run(50.0f);
    CHECK(CountBodies(&g.world, &alive) == 40);
    g.Run(10.0f);
    CHECK(CountBodies(&g.world, &alive) == 0);

    // A body stays, does not stop a shot, does not slide away and has a successor
    CGameObjZombie* zombie = AddTestZombie(&g.world, "zombie/zombie", pos);
    world_obj_trace_t trace;
    trace.start = pos + vec3_t(0.0f, 0.0f, 6.0f);
    trace.dir = vec3_t(0.0f, 0.0f, -1.0f);
    trace.excludeobj_id = 0;
    CHECK(g.world.TraceObj(&trace, 100.0f) && trace.hitobj == zombie);
    zombie->DealDamage(65, pos, vec3_t::xAxis, NULL, killed);
    CHECK(killed && !(zombie->GetFlags() & OBJ_FLAGS_GHOST));
    zombie->DealDamage(65, pos, vec3_t::xAxis, NULL, killed);
    CHECK(!killed);
    g.world.TraceObj(&trace, 100.0f);
    CHECK(trace.hitobj != zombie);
    g.Run(0.3f);
    CHECK(CountBodies(&g.world, &alive) == 1 && alive == 0);
    g.Run(1.7f);
    CHECK(CountBodies(&g.world, &alive) == 1 && alive == 1);
    const vec3_t place = zombie->GetOrigin();
    CHECK(vec3_t(place.x - pos.x, 0.0f, place.z - pos.z).Abs() < 8.0f);
    g.Run(20.0f);
    CHECK((zombie->GetOrigin() - place).Abs() < 0.1f && !(zombie->GetFlags() & OBJ_FLAGS_SINK));
    zombie->Sink();
    g.Run(0.5f);
    CHECK(CountBodies(&g.world, &alive) == 1);
    g.Run(1.0f);
    CHECK(CountBodies(&g.world, &alive) == 0 && alive == 1); // only one successor

    TestBodyRest(&g.world);

    // The crawler is small: the shot has to be low
    zombie = AddTestZombie(&g.world, "crawler", pos);
    const vec3_t feet = pos - vec3_t(0.0f, 2.0f, 0.0f);
    for(const float height : { 0.5f, 1.4f, 3.0f })
    {
        trace.start = feet + vec3_t(0.0f, height, -6.0f); // it looks to -z
        trace.dir = vec3_t(0.0f, 0.0f, 1.0f);
        g.world.TraceObj(&trace, 100.0f);
        CHECK((trace.hitobj == zombie) == (height < 2.5f));
        CHECK(trace.headshot == (height == 1.4f));
    }
    g.world.DelObj(zombie->GetID());

    // There is no body, if it was torn apart
    zombie = AddTestZombie(&g.world, "crawler", pos);
    zombie->SetReplace(false);
    const int id = zombie->GetID();
    zombie->DealDamage(500, pos, vec3_t::xAxis, NULL, killed);
    CHECK(killed && (zombie->GetFlags() & OBJ_FLAGS_GHOST));
    g.Run(0.6f);
    CHECK(g.world.GetObj(id) == NULL);

    for(const char* path : { "zombie/zombie.md5mesh", "crawler/crawler.md5mesh" })
        TestZombieModel(&g.world, path);
    CLynx::cfg.AddLine("sv_monster \"\"");
}

// Tall ones have more health, and a single bullet can take the head
static void TestZombieSizes()
{
    CLynx::cfg.AddLine("sv_waves 0");
    CLynx::cfg.AddLine("sv_zombies 0");
    wavegame_t g("testlvl/level1.lbsp");
    const vec3_t pos = g.world.GetBSP()->GetSpawnPoint(0).point;
    bool killed;

    CLynx::cfg.AddLine("sv_zombiesizes 1");
    float smallest = 10.0f, tallest = 0.0f;
    int healthsmall = 0, healthtall = 0;
    for(int i=0;i<300;i++)
    {
        CGameObjZombie* zombie = AddTestZombie(&g.world, "zombie/zombie", pos);
        const float scale = zombie->GetScale();
        CHECK(scale >= 0.84f && scale <= 1.18f && zombie->GetRadius() == 2.0f);
        if(scale < smallest)
            healthsmall = zombie->GetHealth();
        if(scale > tallest)
            healthtall = zombie->GetHealth();
        smallest = std::min(smallest, scale);
        tallest = std::max(tallest, scale);

        // The boxes have the same size as the model
        const float height = 3.9f*scale;
        for(const float y : { height - 0.1f, height + 0.1f })
        {
            world_obj_trace_t trace;
            trace.start = pos + vec3_t(0.0f, y - 2.0f, -6.0f); // it looks to -z
            trace.dir = vec3_t(0.0f, 0.0f, 1.0f);
            trace.excludeobj_id = 0;
            g.world.TraceObj(&trace, 100.0f);
            CHECK((trace.hitobj == zombie) == (y < height));
            CHECK(trace.headshot == (y < height));
        }
        const vec3_t local(0.3f, 2.0f, -0.5f);
        CHECK((zombie->ToLocal(zombie->ToWorld(local)) - local).Abs() < 0.001f);
        CHECK((zombie->ToWorld(vec3_t::origin) - (pos - vec3_t(0.0f, 2.0f, 0.0f))).Abs() < 0.001f);
        g.world.DelObj(zombie->GetID());
        g.Run(0.021f);
    }
    CHECK(smallest < 0.92f && tallest > 1.10f && healthsmall < 55 && healthtall > 66);
    CLynx::cfg.AddLine("sv_zombiesizes 0");

    // bullets, headshot, damage: does it lose the head, is there anything left?
    const struct { int bullets; bool head; int damage; bool headless, ghost; } tests[] =
        { { 1, true, 65, true, false }, { 1, true, 300, true, false }, { 1, false, 65, false, false },
          { 1, false, 300, false, true }, { 12, true, 80, true, false }, { 12, true, 250, true, false }, { 12, true, 400, false, true },
          { 1, true, 30, false, false } };
    // Pistol and MP5 kill, but everything stays where it is
    CHECK(weapon_t::Get(WEAPON_PISTOL)->splatter < 1.0f && weapon_t::Get(WEAPON_MP5)->splatter < 1.0f);
    for(const bool head : { false, true })
    {
        CGameObjZombie* zombie = AddTestZombie(&g.world, "zombie/zombie", pos);
        zombie->DealBulletDamage(300, pos, vec3_t::xAxis, NULL, killed, 1, head, 0.0f, 0.55f);
        CHECK(killed && !(zombie->GetFlags() & (OBJ_FLAGS_HEADLESS | OBJ_FLAGS_GHOST)));
        zombie->SetReplace(false);
        g.world.DelObj(zombie->GetID());
        g.Run(0.021f);
    }
    for(const char* type : { "zombie/zombie", "crawler" })
        for(const auto& test : tests)
        {
            CGameObjZombie* zombie = AddTestZombie(&g.world, type, pos);
            const int damage = test.damage == 65 ? 80 : test.damage;
            zombie->DealBulletDamage(damage, pos, vec3_t::xAxis, NULL, killed, test.bullets, test.head);
            CHECK(killed == (test.damage > 30));
            CHECK(((zombie->GetFlags() & OBJ_FLAGS_HEADLESS) != 0) == test.headless);
            CHECK(((zombie->GetFlags() & OBJ_FLAGS_GHOST) != 0) == test.ghost);
            // The clients know where the holes are
            zombie->SetReplace(false);
            g.Run(0.021f);
            bool message = false;
            for(OBJITER iter=g.world.ObjBegin();iter!=g.world.ObjEnd();iter++)
            {
                const std::string& name = (*iter).second->GetParticleSystemName();
                if(name.compare(0, 6, "blood|") != 0)
                    continue;
                PROPERTYMAP properties;
                CParticleSystem::SetPropertyMap(name.substr(6), properties);
                message |= (int)properties["obj"] == zombie->GetID() && (int)properties["n"] == test.bullets &&
                           (properties["head"] > 0.0f) == test.headless;
            }
            CHECK(message == !test.ghost);
        }

    // Rifles and shotguns throw a monster back, more if it is dead. Others don't
    float way[3];
    for(int i=0;i<3;i++)
    {
        CGameObjZombie* zombie = AddTestZombie(&g.world, "zombie/zombie", pos);
        zombie->SetReplace(false);
        g.Run(0.3f); // it stands on the floor
        const vec3_t start = zombie->GetOrigin();
        zombie->DealBulletDamage(i == 2 ? 70 : 10, start, vec3_t::xAxis, NULL, killed, 1, false,
                                 i == 0 ? 0.0f : weapon_t::Get(WEAPON_K98)->push);
        CHECK(killed == (i == 2) && zombie->IsStaggered(g.world.GetLeveltime()) == (i == 1));
        g.Run(0.4f);
        way[i] = (zombie->GetOrigin() - start)*vec3_t::xAxis;
        CHECK(!g.world.GetBSP()->IsBodyStuck(zombie->GetOrigin(), 0.9f*zombie->GetRadius()));
        g.world.DelObj(zombie->GetID());
        g.Run(0.021f);
    }
    fprintf(stderr, "Thrown back: %.2f %.2f %.2f\n", way[0], way[1], way[2]);
    CHECK(way[1] > way[0] + 0.5f && way[2] > way[1] + 0.3f && way[2] < 9.0f);

    // Hit at the side: the body turns with the bullet. In the middle: it does not
    for(const float side : { -0.7f, 0.0f, 0.7f })
    {
        CGameObjZombie* zombie = AddTestZombie(&g.world, "zombie/zombie", pos);
        zombie->SetReplace(false);
        zombie->SetRot(quaternion_t(vec3_t::yAxis, 0.5f*lynxmath::PI));
        g.Run(0.3f);
        const auto angle = [&]()
        {
            vec3_t back;
            zombie->GetRot().GetVec3(&back, NULL, NULL);
            return atan2f(back.x, back.z); // > 0: from z to x
        };
        const float before = angle();
        zombie->DealBulletDamage(100, zombie->GetOrigin() + vec3_t(0.0f, 1.0f, side), vec3_t::xAxis, NULL, killed, 12, false,
                                 weapon_t::Get(WEAPON_SHOTGUN)->push);
        CHECK(killed && !(zombie->GetFlags() & OBJ_FLAGS_GHOST));
        g.Run(0.1f);
        const float early = angle() - before;
        CHECK(side == 0.0f ? fabsf(early) < 0.01f : early*side > 0.1f);
        g.Run(1.9f);
        const float rest = angle();
        g.Run(0.5f);
        CHECK(fabsf(angle() - rest) < 0.01f); // it lies still
        g.world.DelObj(zombie->GetID());
        g.Run(0.021f);
    }

    // The holes are on the model, at the side of the shooter
    for(const char* path : { "zombie/zombie.md5mesh", "zombie/fat.md5mesh", "crawler/crawler.md5mesh" })
    {
        CModelMD5 model;
        CHECK(model.Load((CLynx::GetBaseDirModel() + path).c_str(), NULL, false));
        const bool crawler = strstr(path, "crawler") != NULL;
        md5_state_t state;
        model.SetAnimation(&state, ANIMATION_IDLE);
        CHECK(model.AddWound(&state, vec3_t(0.0f, crawler ? 1.2f : 2.5f, -5.0f), vec3_t(0.0f, 0.0f, 1.0f), false));
        CHECK(model.AddWound(&state, vec3_t(0.0f, crawler ? 1.2f : 2.5f, 5.0f), vec3_t(0.0f, 0.0f, -1.0f), false));
        CHECK(state.wounds.size() == 8);
        // x is forward in this coordinate system
        CHECK(state.wounds.size() == 8 && state.wounds[0] > state.wounds[4] + 2.0f);
        CHECK(!model.AddWound(&state, vec3_t(0.0f, 9.0f, -5.0f), vec3_t(0.0f, 0.0f, 1.0f), true)); // much too high
        CHECK(!model.AddWound(&state, vec3_t(0.0f, 4.4f, -5.0f), vec3_t(0.0f, 0.0f, 1.0f), false));
        CHECK(crawler || model.AddWound(&state, vec3_t(0.0f, 4.4f, -5.0f), vec3_t(0.0f, 0.0f, 1.0f), true));
        for(int i=0;i<40;i++)
            model.AddWound(&state, vec3_t(0.0f, crawler ? 1.2f : 2.5f, -5.0f), vec3_t(0.0f, 0.0f, 1.0f), true);
        CHECK(state.wounds.size() == 4*MAX_WOUNDS);
    }
    CLynx::cfg.AddLine("sv_monster \"\"");
}

// Close to the double barrel, nobody survives, not even at the side. Far away it is only noise
static void TestDoubleShotgun()
{
    CWorld world; // no level
    const float distance[] = { 5.0f, 8.0f, 11.0f, 14.0f, 25.0f, 40.0f };
    const int count = sizeof(distance)/sizeof(distance[0]);
    const int shots = 200;
    float damage[count] = {}, side = 0.0f;
    int killed[count] = {};
    const uint32_t start = CLynxSys::GetTicks() + 1000;
    CGameObjPlayer* player = AddTestPlayer(&world, vec3_t(0.0f, 0.0f, 0.0f));
    uint32_t time = 0;
    for(int i=0;i<2*shots;i++)
    {
        // First the crowd, then one alone
        const int alone = i < shots ? -1 : 4 + i%2;
        std::vector<CGameObjZombie*> zombies;
        for(int j=0;j<count;j++)
            if(alone < 0 ? j < 4 : j == alone)
                zombies.push_back(AddTestZombie(&world, "zombie/zombie", vec3_t(0.0f, 0.0f, -distance[j])));
            else
                zombies.push_back(NULL);
        CGameObjZombie* neighbour = AddTestZombie(&world, "zombie/zombie", vec3_t(1.7f, 0.0f, -8.0f));
        player->GiveAllWeapons();
        player->ActivateWeapon(WEAPON_DOUBLE_SHOTGUN);
        time += 5000;
        world.Update(0.01f, start + time);
        player->CmdFire(false);
        player->CmdFire(true);
        for(int j=0;j<count;j++)
        {
            if(!zombies[j])
                continue;
            damage[j] += (60 - zombies[j]->GetHealth())/(float)(j < 4 ? shots : shots/2);
            killed[j] += zombies[j]->GetHealth() <= 0;
            world.DelObj(zombies[j]->GetID());
        }
        side += (60 - neighbour->GetHealth())/(2.0f*shots);
        world.DelObj(neighbour->GetID());
        world.Update(0.01f, start + time + 10);
    }
    for(int j=0;j<count;j++)
        fprintf(stderr, "Double shotgun: %.0f m: damage %.0f, killed %.0f %%\n", distance[j], damage[j], 100.0f*killed[j]/(j < 4 ? shots : shots/2));
    fprintf(stderr, "Double shotgun: neighbour at 8 m: damage %.0f\n", side);
    CHECK(killed[0] == shots && killed[1] > 0.92f*shots && killed[2] > 0.7f*shots && killed[3] > 0.28f*shots);
    CHECK(damage[4] < 40.0f && damage[5] < 12.0f && side > 100.0f);
}

// Bullets go through thin walls, and hurt legs make a zombie slow
static void TestWallShots()
{
    // Four walls in a big room, each one has a front and a back. The last one is a box
    // inside of another box: the inner one must not be the way out
    const float thickness[] = { 0.1f, 0.3f, 0.6f, 1.2f };
    CWorld world;
    CTestLevel level;
    const auto room = [&level](const float x0, const float x1, const float z0, const float z1, const bool inside)
    {
        const vec3_t p[4] = { vec3_t(x0,0,z0), vec3_t(x0,0,z1), vec3_t(x1,0,z1), vec3_t(x1,0,z0) }; // around the box
        const vec3_t up(0.0f, 10.0f, 0.0f);
        for(int i=0;i<4;i++)
        {
            const vec3_t &a = p[i], &b = p[(i+1)%4];
            if(inside)
                level.Quad(b, a, a + up, b + up);
            else
                level.Quad(a, b, b + up, a + up);
        }
    };
    level.Quad(vec3_t(-60,0,60), vec3_t(60,0,60), vec3_t(60,0,-60), vec3_t(-60,0,-60));
    room(-60.0f, 60.0f, -60.0f, 60.0f, true);
    for(int i=0;i<4;i++)
        room(-30.0f + 15.0f*i, -20.0f + 15.0f*i, -10.0f - thickness[i]*UNITS_PER_METER, -10.0f, false);
    room(30.0f, 40.0f, -10.0f - 0.25f*UNITS_PER_METER, -10.0f, false);
    room(30.0f, 40.0f, -10.0f - 1.2f*UNITS_PER_METER, -10.0f - 0.1f*UNITS_PER_METER, false);
    level.Load(&world);

    const vec3_t dir(0.0f, 0.0f, -1.0f);
    vec3_t exit, normal;
    for(int i=0;i<4;i++)
    {
        const vec3_t hit(-25.0f + 15.0f*i, 4.0f, -10.0f);
        CHECK(!world.GetBSP()->FindExit(hit, vec3_t(0.0f, 0.0f, 1.0f), dir, 0.9f*thickness[i]*UNITS_PER_METER, &exit, &normal));
        CHECK(world.GetBSP()->FindExit(hit, vec3_t(0.0f, 0.0f, 1.0f), dir, 1.2f*thickness[i]*UNITS_PER_METER, &exit, &normal));
        CHECK(fabsf((exit - hit).Abs() - thickness[i]*UNITS_PER_METER) < 0.05f && normal*dir > 0.99f);
    }
    CHECK(!world.GetBSP()->FindExit(vec3_t(35.0f, 4.0f, -10.0f), vec3_t(0.0f, 0.0f, 1.0f), dir, 0.5f*UNITS_PER_METER, &exit, &normal));
    CHECK(!world.GetBSP()->FindExit(vec3_t(0.0f, 4.0f, -60.0f), vec3_t(0.0f, 0.0f, 1.0f), dir, 5.0f, &exit, &normal)); // out of the level

    const uint32_t start = CLynxSys::GetTicks() + 1000;
    uint32_t time = 0;
    CGameObjPlayer* player = AddTestPlayer(&world, vec3_t(0.0f, 2.1f, 0.0f));
    player->GiveAllWeapons();
    const float bodyheight = 2.2f; // a bit higher, so the head covers the whole spread of the MP5
    CTestBody* body = new CTestBody(&world, vec3_t(0.0f, bodyheight, -16.0f));
    const auto shoot = [&](const int wall, const weapon_type_t type)
    {
        const float x = -25.0f + 15.0f*wall;
        player->RefillAmmo();
        player->ActivateWeapon(type);
        player->SetOrigin(vec3_t(x, 2.1f, 0.0f));
        player->SetVel(vec3_t::origin);
        body->SetOrigin(vec3_t(x, bodyheight, -16.0f));
        body->damage = 0;
        for(int t=0;t<300;t++)
        {
            time += 10;
            player->CmdZoom(true);
            player->CmdFire(t == 250);
            world.Update(0.01f, start + time);
        }
        return body->damage;
    };
    const struct { weapon_type_t type; int walls; } weapons[] = { // how many of them are thin enough
        { WEAPON_PISTOL, 1 }, { WEAPON_MP5, 1 }, { WEAPON_K98, 2 }, { WEAPON_SNIPER, 3 } };
    for(const auto& weapon : weapons)
    {
        const int full = weapon_t::Get(weapon.type)->damage;
        int last = full;
        for(int wall=0;wall<4;wall++)
        {
            const int damage = shoot(wall, weapon.type)/HEADSHOT_FACTOR; // the eyes are as high as the head
            CHECK(wall < weapon.walls ? damage > 0 && damage < last && damage >= 0.35f*full : damage == 0);
            last = damage;
        }
    }

    // Legs
    CLynx::cfg.AddLine("sv_zombiesizes 0");
    CGameObjZombie* zombie = AddTestZombie(&world, "zombie/zombie", vec3_t(0.0f, 2.1f, 20.0f));
    zombie->m_think.RemoveAll();
    CGameObjZombie* other = AddTestZombie(&world, "zombie/zombie", vec3_t(-20.0f, 2.1f, 20.0f));
    other->m_think.RemoveAll();
    CLynx::cfg.AddLine("sv_zombiesizes 1");
    const float speed = zombie->GetSpeed();
    const auto hit = [&](const CGameObjZombie* target, const float height) // above the feet
    {
        const vec3_t pos = target->GetOrigin();
        const float y = pos.y - 2.0f + height;
        player->ActivateWeapon(WEAPON_MP5);
        player->SetOrigin(vec3_t(pos.x, 2.1f, 10.0f));
        player->SetVel(vec3_t::origin);
        const vec3_t way = vec3_t(pos.x, y, pos.z - 1.3f) - player->GetEyePos();
        player->SetLookDir(quaternion_t(vec3_t::yAxis, lynxmath::PI)*quaternion_t(vec3_t::xAxis, atan2f(way.y, way.z)));
        for(int t=0;t<100;t++)
        {
            time += 10;
            player->CmdFire(t == 90);
            world.Update(0.01f, start + time);
        }
    };
    hit(other, 2.6f); // chest
    CHECK(other->GetHealth() < 60 && other->GetHealth() > 0 && !other->IsLimping() && other->GetSpeed() == speed);
    hit(zombie, 0.7f);
    CHECK(zombie->GetHealth() < 60 && zombie->GetHealth() > 0 && zombie->IsLimping());
    CHECK(fabsf(zombie->GetSpeed() - LIMP_FACTOR*speed) < 0.01f);
    zombie->Respawn(zombie->GetOrigin(), quaternion_t());
    CHECK(!zombie->IsLimping() && zombie->GetSpeed() == speed);
}

// Direction of a sound: level, time and high frequencies of both ears
static void TestEars()
{
    const int freq = 48000;
    struct result_t { float power[2]; int delay; };
    const auto listen = [&](const float angle, const float hz)
    {
        CEars ears;
        ears.SetAngle(angle);
        std::vector<float> pcm(2*freq/4);
        for(size_t i=0;i<pcm.size();i++)
            pcm[i] = sinf(2.0f*lynxmath::PI*hz*(i/2)/freq);
        for(size_t i=0;i<pcm.size();i+=2*500) // like the audio thread, in small parts
            ears.Process(&pcm[i], (int)std::min<size_t>(500, (pcm.size() - i)/2), freq);
        result_t result = { { 0.0f, 0.0f }, 0 };
        for(size_t i=pcm.size()/2;i<pcm.size();i++)
            result.power[i%2] += 8.0f*pcm[i]*pcm[i]/pcm.size();
        float best = -1.0f;
        for(int delay=-50;delay<=50;delay++) // how much later is the left ear?
        {
            float sum = 0.0f;
            for(int i=2000;i<8000;i++)
                sum += pcm[2*(i + delay)]*pcm[2*i + 1];
            if(sum > best)
            {
                best = sum;
                result.delay = delay;
            }
        }
        return result;
    };
    const float pi = lynxmath::PI;
    const result_t front = listen(0.0f, 300.0f), right = listen(0.5f*pi, 300.0f), left = listen(-0.5f*pi, 300.0f);
    CHECK(front.delay == 0 && fabsf(front.power[0] - front.power[1]) < 0.001f);
    CHECK(right.delay > 25 && right.delay < 45 && left.delay == -right.delay); // 0.5 to 0.9 ms
    CHECK(right.power[1] > 2.0f*right.power[0] && right.power[0] > 0.1f); // quiet, but not silent
    CHECK(fabsf(left.power[0] - right.power[1]) < 0.001f && fabsf(left.power[1] - right.power[0]) < 0.001f);
    for(int i=0;i<16;i++) // nobody is louder, only because of the direction
    {
        const result_t result = listen(i*pi/8.0f, 300.0f);
        CHECK(fabsf(result.power[0] + result.power[1] - 1.0f) < 0.15f);
    }
    const result_t fronthigh = listen(0.0f, 6000.0f), behind = listen(pi, 300.0f), behindhigh = listen(pi, 6000.0f);
    CHECK(fabsf(behind.power[0] - front.power[0]) < 0.05f && behindhigh.power[0] < 0.5f*fronthigh.power[0]);
    CHECK(listen(0.5f*pi, 6000.0f).power[0] < 0.1f*right.power[0]);

    // Turn around quickly: no crackling
    CEars ears;
    float last = 0.0f, step = 0.0f;
    for(int block=0;block<100;block++)
    {
        float pcm[2*480];
        for(int i=0;i<480;i++)
            pcm[2*i] = pcm[2*i + 1] = sinf(2.0f*pi*200.0f*(block*480 + i)/freq);
        ears.SetAngle(block % 20 < 10 ? 0.5f*pi : -0.5f*pi);
        ears.Process(pcm, 480, freq);
        for(int i=0;i<480;i++)
        {
            step = std::max(step, fabsf(pcm[2*i] - last));
            last = pcm[2*i];
        }
    }
    CHECK(step < 0.04f); // the sine alone has 0.026
}

static void TestRain()
{
    // Some days: showers with dry pauses, and nothing changes from one moment to the next
    const double start = 1.8e9;
    CRain::weather_t last = CRain::GetWeather(start);
    int raining = 0, dry = 0, showers = 0;
    const int count = 400000;
    for(int i=1;i<=count;i++)
    {
        const CRain::weather_t weather = CRain::GetWeather(start + 0.5*i);
        CHECK(weather.rain >= 0.0f && weather.rain <= 1.0f && weather.wet >= 0.0f && weather.wet <= 1.0f);
        CHECK(fabsf(weather.rain - last.rain) < 0.07f && fabsf(weather.wet - last.wet) < 0.03f);
        raining += weather.rain > 0.0f;
        dry += weather.wet <= 0.0f;
        showers += weather.rain > 0.0f && last.rain <= 0.0f;
        last = weather;
    }
    CHECK(raining > count/5 && raining < count/2 && dry > count/5);
    CHECK(showers > 500 && showers < 850);

    // Lightning: only now and then near, and only in a shower. The thunder is later, and nothing
    // is brighter for a long time
    int bright = 0, close = 0, distant = 0, flashes = 0;
    double thunder = 0.0;
    float light = 0.0f;
    for(int i=0;i<count;i++)
    {
        const double time = start + 0.02*i;
        const CRain::lightning_t lightning = CRain::GetLightning(time);
        CHECK(lightning.flash >= 0.0f && lightning.flash < 2.0f && lightning.light >= 0.0f && lightning.light <= 1.0f);
        CHECK(lightning.dir.IsNormalized() || lightning.dir == vec3_t::yAxis);
        CHECK(lightning.light == 0.0f || (lightning.strength > 0.0f && lightning.thunder > time));
        bright += lightning.light > 0.1f;
        flashes += lightning.light > 0.1f && light <= 0.1f;
        light = lightning.light;
        if(lightning.thunder == thunder)
            continue;
        thunder = lightning.thunder;
        close += lightning.strength > 0.0f;
        distant += thunder > 0.0 && lightning.strength <= 0.0f;
        // Nobody misses the thunder, and the shower is still there
        CHECK(thunder == 0.0 || CRain::GetLightning(thunder + 0.5).thunder == thunder);
        CHECK(lightning.strength <= 0.0f || CRain::GetWeather(time).rain > 0.0f);
    }
    fprintf(stderr, "Lightning in %.1f h: %i near, %i far, %i flashes, %.3f %% of the time\n", 0.02*count/3600.0, close, distant, flashes, 100.0f*bright/count);
    CHECK(close > 10 && distant > close && close < 80 && flashes <= 2*close && bright < count/100);

    // Not without a level, and not if it is switched off
    CBSPLevel level;
    CHECK(CRain::GetWeather(&level).rain == 0.0f);
    CHECK(level.Load(CLynx::GetBaseDirLevel() + "urban/urban.lbsp", NULL));
    CHECK(level.HasSky());
    CHECK(CRain::GetWeather(&level).rain == 0.0f);
    CLynx::cfg.AddLine("rain 2");
    CHECK(CRain::GetWeather(&level).rain > 0.5f && CRain::GetWeather(&level).wet == 1.0f);
    CLynx::cfg.AddLine("lightning 2");
    CHECK(CRain::GetLightning(&level).flash == 1.0f); // without lamps, there is no light on the street
    CLynx::cfg.AddLine("lightning 0");
    CHECK(CRain::GetLightning(&level).flash == 0.0f);
    CLynx::cfg.AddLine("lightning 1");

    // The places with litter are on the street
    CLitter litter;
    litter.Create(&level);
    const std::vector<CLitter::piece_t>& pieces = litter.GetPieces();
    const vec3_t street = pieces[pieces.size()/2].pos;
    CHECK(CRain::IsOpenSky(&level, street + vec3_t(0.0f, 0.5f, 0.0f)));

    // Wet paper stays where it is
    const auto blown = [&](const float wet) {
        litter.Create(&level);
        int flying = 0;
        for(float time=0.0f;time<60.0f;time+=0.05f)
        {
            litter.Move(0.05f, time, &level, street, wet);
            flying += (int)std::count_if(pieces.begin(), pieces.end(), [](const CLitter::piece_t& piece) { return piece.state == CLitter::FLYING; });
        }
        return flying;
    };
    CHECK(blown(0.0f) > 100 && blown(1.0f) == 0);

    // The coals go out earlier
    decal_t fire;
    fire.type = decal_t::SCORCH;
    fire.pos = street;
    fire.size = 7.0f;
    fire.time = 1.0f;
    fire.places = { vec3_t(0.0f, 0.0f, 0.0f), vec3_t(0.5f, 0.0f, 0.0f) };
    float life[2];
    for(int i=0;i<2;i++)
    {
        CCoals coals;
        coals.Add(&level, fire);
        CHECK(coals.GetCount() > 0);
        coals.SetRain((float)i);
        for(life[i]=0.0f;life[i]<60.0f && coals.GetCount()>0;life[i]+=0.1f)
            coals.Update(0.1f, 0, vec3_t::origin, true);
    }
    CHECK(life[0] > 9.0f && life[1] < 9.5f);

    // A Molotov cocktail burns shorter, but not in a building. The clients get the time from the server
    const CPuddles::puddle_t* indoor = NULL;
    const std::vector<CPuddles::puddle_t> puddles = CPuddles::FindPlaces(&level);
    for(const CPuddles::puddle_t& puddle : puddles)
        if(!puddle.outdoor)
            indoor = &puddle;
    CHECK(indoor && !CRain::IsOpenSky(&level, indoor->pos + vec3_t(0.0f, 0.5f, 0.0f)));
    wavegame_t g("urban/urban.lbsp");
    const auto burntime = [&](const vec3_t& pos) {
        CGameObjFire* obj = new CGameObjFire(&g.world, pos + vec3_t(0.0f, 1.0f, 0.0f), 0);
        PROPERTYMAP properties;
        CParticleSystem::SetPropertyMap(obj->GetParticleSystemName().substr(5), properties);
        g.world.AddObj(obj, true);
        const int id = obj->GetID();
        float time = 0.0f;
        for(;time<10.0f && g.world.GetObj(id);time+=0.1f)
            g.Run(0.1f);
        CHECK(fabsf(time - properties["t"]) < 1.0f);
        return properties["t"];
    };
    CHECK(burntime(street) < 4.0f && burntime(street) > 2.0f);
    if(indoor)
        CHECK(burntime(indoor->pos) == 7.0f);
    CLynx::cfg.AddLine("rain 0");
    CHECK(burntime(street) == 7.0f);
}

static CGameObjFire* FindFire(CWorld* world)
{
    for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();iter++)
        if(CGameObjFire* fire = dynamic_cast<CGameObjFire*>((*iter).second))
            return fire;
    return NULL;
}

static void TestThrowables()
{
    CLynx::cfg.AddLine("sv_waves 0");
    CLynx::cfg.AddLine("sv_zombies 0");
    wavegame_t g("testlvl/level1.lbsp");
    const vec3_t pos = g.world.GetBSP()->GetSpawnPoint(0).point;
    CGameObjPlayer* player = AddTestPlayer(&g.world, pos);
    g.Run(1.0f);

    const auto find = [&]() {
        for(OBJITER iter=g.world.ObjBegin();iter!=g.world.ObjEnd();iter++)
            if((*iter).second->GetType() == GAME_OBJ_TYPE_PROJECTILE)
                return (CGameObjProjectile*)(*iter).second;
        return (CGameObjProjectile*)NULL;
    };
    const auto wait = [&]() { // until it is a ghost
        CGameObjProjectile* projectile = find();
        CHECK(projectile != NULL);
        float time = 0.0f;
        for(;projectile && !(projectile->GetFlags() & OBJ_FLAGS_GHOST) && time < 10.0f;time+=0.02f)
        {
            player->SetHealth(100);
            g.Run(0.021f);
        }
        return time;
    };

    // One per click, with a pause, and the supply is limited
    for(int type=0;type<THROW_COUNT;type++)
    {
        const throw_type_t t = (throw_type_t)type;
        const int max = throwable_t::Get(type)->max;
        const bool supply = throwable_t::Get(type)->supply;
        CHECK(player->GetThrowables(t) == (supply ? max : 0));
        if(!supply) // it has to be found
        {
            continue;
        }
        for(int i=0;i<200;i++)
        {
            player->CmdThrow(t, true);
            g.Run(0.021f);
        }
        CHECK(player->GetThrowables(t) == max - 1);
        for(int i=0;i<300;i++)
        {
            player->CmdThrow(t, i%2 == 0);
            g.Run(0.021f);
            CHECK(player->GetThrowables(t) >= 0);
        }
        CHECK(player->GetThrowables(t) == 0);
        player->SetHealth(100);
        CHECK(player->GiveThrowable(t) && player->GetThrowables(t) == 1);
        player->RefillAmmo();
        CHECK(!player->GiveThrowable(t) && player->GetThrowables(t) == max);
        g.Run(12.0f);
        CHECK(find() == NULL && FindFire(&g.world) == NULL);
    }

    // A grenade jumps, comes to rest and explodes after its time. Throw it in
    // all directions: it never leaves the level
    float farthest = 0.0f;
    player->GiveAllWeapons();
    player->ActivateWeapon(WEAPON_GRENADE);
    for(int i=0;i<24;i++)
    {
        player->SetOrigin(pos);
        player->SetVel(vec3_t::origin);
        player->RefillAmmo();
        player->SetLookDir(quaternion_t(vec3_t::yAxis, i*lynxmath::PI/12.0f)*quaternion_t(vec3_t::xAxis, 0.35f*(i%3 - 1)));
        g.Run(1.0f);
        player->CmdFire(false);
        player->CmdFire(true);
        player->CmdFire(false);
        g.Run(0.021f);
        CGameObjProjectile* grenade = find();
        const float time = wait();
        CHECK(time > 2.4f && time < 2.75f);
        CHECK(grenade && !g.world.GetBSP()->IsSphereStuck(grenade->GetOrigin(), 0.9f*grenade->GetRadius()));
        if(grenade)
            farthest = std::max(farthest, (grenade->GetOrigin() - pos).Abs());
        g.Run(1.5f);
        CHECK(find() == NULL);
    }
    CHECK(farthest > 15.0f);

    // Its light shows where it is
    {
        const std::unique_ptr<CParticleSystem> glow(CParticleSystem::CreateSystem("glow", PROPERTYMAP(), g.world.GetResourceManager(), pos));
        dynlight_t light;
        for(int i=0;i<20;i++)
            glow->Update(0.02f, i*20, pos + vec3_t(1.0f*i, 0.0f, 0.0f), true);
        CHECK(glow->GetLight(pos, &light) && light.radius > 1.0f && light.color.x > 0.3f);
    }

    // Three shots within a second, then it needs new ones. Fire is held down
    player->SetOrigin(pos);
    player->SetLookDir(quaternion_t(vec3_t::xAxis, 0.6f));
    player->RefillAmmo();
    for(int i=0;i<56;i++)
    {
        player->CmdFire(true);
        player->SetHealth(100);
        g.Run(0.02f);
    }
    CHECK(player->GetClip() == 0 && player->IsReloading() && player->GetReserve() == 18);
    for(int i=0;i<130;i++)
    {
        player->CmdFire(false);
        player->SetHealth(100);
        g.Run(0.02f);
    }
    CHECK(player->GetClip() == 3 && player->GetReserve() == 15);
    player->ActivateWeapon(WEAPON_MP5);
    player->SetOrigin(pos + vec3_t(0.0f, 0.0f, 60.0f)); // not in the way
    g.Run(3.0f);

    CGameObjGrenade* grenade = new CGameObjGrenade(&g.world);
    grenade->SetOrigin(pos);
    g.world.AddObj(grenade, true);
    float highest = -1e6f, floor = 1e6f;
    for(int i=0;i<85;i++)
    {
        const bool falling = grenade->GetVel().y < 0.0f;
        g.Run(0.021f);
        floor = std::min(floor, grenade->GetOrigin().y);
        if(floor < pos.y - 1.0f && !falling)
            highest = std::max(highest, grenade->GetOrigin().y);
    }
    CHECK(highest > floor + 0.15f); // it has jumped
    CHECK(grenade->locGetIsOnGround() && grenade->GetVel().Abs() < 2.0f);
    g.Run(3.0f);

    // The explosion tears a horde apart
    player->SetOrigin(pos + vec3_t(0.0f, 0.0f, 60.0f));
    grenade = new CGameObjGrenade(&g.world);
    grenade->SetOrigin(pos);
    g.world.AddObj(grenade, true);
    CGameObjZombie* zombie = AddTestZombie(&g.world, "zombie/zombie", pos + vec3_t(3.0f, 0.0f, 0.0f));
    zombie->SetReplace(false);
    zombie->m_think.RemoveAll(); // it is waiting
    g.Run(2.5f);
    CHECK(zombie->GetHealth() == 60);
    g.Run(0.2f);
    CHECK(zombie->GetHealth() < 0 && (zombie->GetFlags() & OBJ_FLAGS_GHOST));
    g.Run(3.0f);

    // A direct hit does not wait. Whoever fires at the own feet gets hurt, but lives
    zombie = AddTestZombie(&g.world, "fat", pos + vec3_t(0.0f, 0.0f, 0.5f));
    zombie->SetReplace(false);
    zombie->m_think.RemoveAll();
    grenade = new CGameObjGrenade(&g.world);
    grenade->SetOrigin(zombie->GetOrigin() + vec3_t(5.0f, 0.0f, 0.0f));
    grenade->SetVel(vec3_t(-CGameObjGrenade::GetLaunchSpeed(), 0.0f, 0.0f));
    grenade->SetOwner(player->GetID());
    player->SetOrigin(pos + vec3_t(5.0f, 0.0f, 0.5f));
    player->SetHealth(100);
    g.world.AddObj(grenade, true);
    g.Run(0.2f);
    CHECK(zombie->GetHealth() < 0 && (zombie->GetFlags() & OBJ_FLAGS_GHOST));
    CHECK(player->GetHealth() < 80 && player->GetHealth() > 20);
    g.Run(3.0f);

    // Molotov cocktail: burning floor, nothing at the place of the impact is
    // inside of a wall
    player->SetOrigin(pos);
    player->SetVel(vec3_t::origin);
    player->RefillAmmo();
    player->SetLookDir(quaternion_t(vec3_t::xAxis, -0.6f));
    player->CmdThrow(THROW_MOLOTOV, false);
    player->CmdThrow(THROW_MOLOTOV, true);
    g.Run(0.021f);
    CHECK(wait() < 1.5f);
    g.Run(0.1f);
    CGameObjFire* fire = FindFire(&g.world);
    CHECK(fire != NULL);
    if(!fire)
        return;
    CHECK(fire->GetFlames().size() >= 5 && fire->GetFlames().size() <= 14);
    for(const vec3_t& flame : fire->GetFlames())
    {
        const vec3_t above = flame + vec3_t(0.0f, 0.3f, 0.0f);
        CHECK(!g.world.GetBSP()->IsSphereStuck(above, 0.15f) && g.world.IsVisible(above, fire->GetOrigin() + vec3_t(0.0f, 1.0f, 0.0f)));
    }
    // The client has got the same flames
    PROPERTYMAP properties;
    CParticleSystem::SetPropertyMap(fire->GetParticleSystemName().substr(5), properties);
    CHECK(properties["n"] == fire->GetFlames().size() && properties["t"] == 7.0f);
    {
        // Hot air above the flames, until the fire is out
        const std::unique_ptr<CParticleSystem> flames(CParticleSystem::CreateSystem("fire", properties, g.world.GetResourceManager(), fire->GetOrigin()));
        std::vector<haze_t> hazes;
        flames->Update(1.0f, 0, fire->GetOrigin(), false);
        flames->GetHaze(fire->GetOrigin(), hazes);
        CHECK(hazes.size() == 1 && hazes[0].strength > 0.0f && hazes[0].pos.y > fire->GetOrigin().y);
        hazes.clear();
        flames->Update(7.0f, 0, fire->GetOrigin(), false);
        flames->GetHaze(fire->GetOrigin(), hazes);
        CHECK(hazes.empty());

        // The shock wave is short
        const std::unique_ptr<CParticleSystem> explosion(CParticleSystem::CreateSystem("expl", PROPERTYMAP(), g.world.GetResourceManager(), pos));
        explosion->GetHaze(pos, hazes);
        CHECK(hazes.size() == 2 && hazes[0].front > 0.0f);
        hazes.clear();
        explosion->Update(1.0f, 0, pos, false);
        explosion->GetHaze(pos, hazes);
        CHECK(hazes.size() == 1 && hazes[0].front == 0.0f);
    }

    // Whoever goes through it, burns for some time
    const vec3_t center = fire->GetOrigin();
    CGameObjZombie* zombies[3];
    const char* types[] = { "zombie/zombie", "fat", "crawler" };
    for(int i=0;i<3;i++)
    {
        zombies[i] = AddTestZombie(&g.world, types[i], center + vec3_t(0.0f, 2.1f, 0.0f));
        zombies[i]->SetReplace(false);
        zombies[i]->m_think.RemoveAll();
    }
    player->SetOrigin(center + vec3_t(0.0f, 2.1f, 0.0f));
    player->SetHealth(100);
    g.Run(0.5f);
    CHECK(player->GetHealth() < 100 && player->GetHealth() >= 80);
    for(CGameObjZombie* z : zombies)
    {
        CHECK(z->IsBurning() && z->GetHealth() > 0);
        z->SetOrigin(pos); // out of the fire
    }
    player->SetOrigin(pos);
    player->SetHealth(100);
    const bool away = (pos - center).Abs() > 8.0f;
    CHECK(away);
    g.Run(2.8f);
    CHECK(player->GetHealth() == 100);
    CHECK(zombies[0]->GetHealth() <= 0 && zombies[2]->GetHealth() <= 0);
    CHECK((zombies[0]->GetFlags() & OBJ_FLAGS_BODY) && !(zombies[0]->GetFlags() & OBJ_FLAGS_GHOST));
    CHECK(!zombies[0]->GetParticleSystemName().empty()); // the body is still burning
    g.Run(1.0f);
    CHECK(zombies[1]->GetHealth() > 0 && !zombies[1]->IsBurning() && zombies[1]->GetParticleSystemName().empty());
    g.Run(4.0f);
    CHECK(FindFire(&g.world) == NULL); // the fire is out
    g.world.DelObj(zombies[1]->GetID());
    g.Run(0.1f);

    // Whatever leaves the level is gone. Without waves there is a new zombie
    int alive;
    for(int replace=0;replace<2;replace++)
    {
        CountBodies(&g.world, &alive);
        CHECK(alive == 0);
        zombie = AddTestZombie(&g.world, "zombie/zombie", vec3_t(0.0f, -501.0f, 0.0f));
        const int id = zombie->GetID();
        zombie->SetReplace(replace == 1);
        g.Run(0.1f);
        CHECK(g.world.GetObj(id) == NULL);
        CountBodies(&g.world, &alive);
        CHECK(alive == replace);
    }
    player->SetOrigin(vec3_t(0.0f, -501.0f, 0.0f));
    g.Run(0.1f);
    CHECK(player->GetOrigin().y > -100.0f);
}

// More players: more zombies, and they come faster
static void TestTeamWaves()
{
    CHECK(CGameZombie::GetTeamFactor(0) == 1.0f && CGameZombie::GetTeamFactor(1) == 1.0f);
    for(const int count : { 1, 2, 4 })
    {
        CLynx::cfg.AddLine("sv_waves 1");
        CLynx::cfg.AddLine("sv_zombies 10");
        wavegame_t g("urban/urban.lbsp");
        std::vector<CGameObjPlayer*> players;
        const auto add = [&]() {
            players.push_back(AddTestPlayer(&g.world, g.world.GetBSP()->GetSpawnPoint(0).point));
            players.back()->SetClientID(&g.game, -1);
        };
        for(int i=0;i<count;i++)
            add();
        for(int i=0;i<2000 && g.game.GetWaveState() != WAVE_FIGHT;i++)
            g.Run(0.02f);
        add(); // too late, this wave does not change
        size_t seen = 0;
        float last = 0.0f; // s until all of them are there
        for(int i=0;i<300;i++)
        {
            g.Run(0.02f);
            if(g.GetZombies().size() > seen)
            {
                seen = g.GetZombies().size();
                last = 0.02f*i;
            }
            for(CGameObjPlayer* player : players)
                player->SetHealth(100);
        }
        CHECK(seen == (size_t)(count == 1 ? 10 : count == 2 ? 16 : 28));
        CHECK(last > 3.0f && last < 5.0f); // the wave is not longer than for a single player
    }
    CLynx::cfg.AddLine("sv_waves 0");
}

static void TestWaves()
{
    CLynx::cfg.AddLine("sv_waves 1");
    CLynx::cfg.AddLine("sv_zombies 10");
    for(const char* level : { "urban/urban.lbsp", "testlvl/level1.lbsp" })
    {
        wavegame_t g(level);
        g.Run(10.0f);
        CHECK(g.game.GetWave() == 0 && g.GetZombies().empty()); // nobody is here

        CGameObjPlayer* player = AddTestPlayer(&g.world, g.world.GetBSP()->GetSpawnPoint(0).point);
        player->SetClientID(&g.game, -1);
        player->GiveAllWeapons();
        player->ActivateWeapon(WEAPON_K98);
        for(int wave=1;wave<=3;wave++)
        {
            g.Run(wave == 1 ? 14.0f : 24.0f);
            CHECK(g.game.GetWaveState() == WAVE_PAUSE && g.GetZombies().empty());
            int alive;
            CHECK(CountBodies(&g.world, &alive) == 0); // time to clean up
            // New zombies are never in sight, and all of them are coming
            size_t seen = 0;
            for(int i=0;i<300 && g.game.GetWaveState() != WAVE_FIGHT;i++)
                g.Run(0.02f);
            for(int i=0;i<450;i++)
            {
                const size_t before = g.GetZombies().size();
                g.Run(0.02f);
                const std::vector<CGameObjZombie*> zombies = g.GetZombies();
                if(zombies.size() > before) // the highest id is the new one
                {
                    const CGameObjZombie* zombie = *std::max_element(zombies.begin(), zombies.end(),
                        [](const CGameObjZombie* a, const CGameObjZombie* b) { return a->GetID() < b->GetID(); });
                    CHECK((zombie->GetOrigin() - player->GetOrigin()).Abs() > 8.0f);
                }
                seen = std::max(seen, zombies.size());
                player->SetHealth(100);
            }
            CHECK(g.game.GetWaveState() == WAVE_FIGHT && g.game.GetWave() == wave);
            CHECK(seen == (size_t)(10 + 4*(wave-1)));
            CGameObjZombie* victim = g.GetZombies()[0];
            bool dead;
            victim->DealDamage(victim->GetHealth(), victim->GetOrigin(), vec3_t::xAxis, NULL, dead);
            CHECK(dead && CountBodies(&g.world, &alive) == 1);
            for(int i=0;i<60*5;i++)
            {
                g.Run(0.2f);
                player->SetHealth(100);
            }
            CHECK(CountBodies(&g.world, &alive) == 1); // it stays until the end of the wave
            int nearby = 0;
            for(const CGameObjZombie* zombie : g.GetZombies())
                nearby += (zombie->GetOrigin() - player->GetOrigin()).Abs() < 20.0f;
            fprintf(stderr, "Wave %i in %s: %i of %i zombies have found the player\n", wave, level, nearby, (int)seen);
            CHECK(nearby >= (int)seen*9/10);
            // Nobody is healed after a wave, only with sv_waveheal or without medkits
            CLynx::cfg.AddLine(std::string("sv_waveheal ") + (wave == 2 ? "20" : "0"));
            CLynx::cfg.AddLine(std::string("sv_healthpacks ") + (wave == 3 ? "0" : "2"));
            CGameObjPlayer* other = AddTestPlayer(&g.world, g.world.GetBSP()->GetSpawnPoint(0).point);
            other->SetClientID(&g.game, -1);
            bool killed;
            other->DealDamage(1000, other->GetOrigin(), vec3_t::xAxis, NULL, killed);
            CHECK(other->IsDead());
            player->SetHealth(30);
            g.KillAll();
            g.Run(0.1f);
            CHECK(g.game.GetWaveState() == WAVE_PAUSE);
            CHECK(player->GetHealth() == (wave == 1 ? 30 : wave == 2 ? 50 : 100));
            CHECK(!other->IsDead() && other->GetHealth() == (wave == 3 ? 100 : 50)); // back again
            g.world.DelObj(other->GetID());
            CLynx::cfg.AddLine("sv_waveheal 0");
            CLynx::cfg.AddLine("sv_healthpacks 2");
        }

        // Now the player loses
        g.Run(28.0f);
        CHECK(g.game.GetWaveState() == WAVE_FIGHT && g.game.GetWave() == 4);
        for(int i=0;i<120*5 && !player->IsDead();i++)
            g.Run(0.2f);
        CHECK(player->IsDead() && player->IsDown() && !(player->GetFlags() & OBJ_FLAGS_GHOST));
        g.Run(0.1f);
        CHECK(g.game.GetWaveState() == WAVE_GAMEOVER);
        g.Run(8.0f);
        CHECK(g.game.GetWaveState() == WAVE_PAUSE && g.game.GetWave() == 0 && g.GetZombies().empty());
        CHECK(player->GetHealth() == 100 && !(player->GetFlags() & OBJ_FLAGS_GHOST));
    }
    CLynx::cfg.AddLine("sv_waves 0");
}

// Zombies run away from a flare, and come back
static void TestFlare()
{
    CLynx::cfg.AddLine("sv_waves 0");
    CLynx::cfg.AddLine("sv_zombies 0");
    wavegame_t g("testlvl/level1.lbsp");
    const vec3_t pos = g.world.GetBSP()->GetSpawnPoint(0).point;
    CGameObjPlayer* player = AddTestPlayer(&g.world, pos);
    g.Run(1.0f);
    for(int i=0;i<3;i++)
    {
        CGameObjZombie* zombie = new CGameObjZombie(&g.world);
        zombie->SetOrigin(player->GetOrigin() + vec3_t(4.0f*(i - 1), 0.5f, i == 1 ? 5.0f : 3.0f));
        g.world.AddObj(zombie);
    }
    g.Run(3.0f);
    CHECK(player->GetHealth() < 100); // they are hungry
    vec3_t center = pos;
    const auto nearest = [&]() {
        float dist = 1e6f;
        for(const CGameObjZombie* zombie : g.GetZombies())
            dist = std::min(dist, (zombie->GetOrigin() - center).Abs());
        return dist;
    };

    player->CmdThrow(THROW_FLARE, true);
    player->CmdThrow(THROW_FLARE, false);
    CHECK(nearest() < 9.0f && player->GiveThrowable(THROW_FLARE) && !player->GiveThrowable(THROW_FLARE));
    player->SetLookDir(quaternion_t(vec3_t::xAxis, -1.5f)); // to the feet
    player->CmdThrow(THROW_FLARE, true);
    CHECK(player->GetThrowables(THROW_FLARE) == 0);
    g.Run(0.4f);
    player->SetHealth(100);
    player->SetOrigin(pos);
    CGameObjFlare* flare = NULL;
    for(OBJITER iter=g.world.ObjBegin();iter!=g.world.ObjEnd();iter++)
        if((*iter).second->GetType() == GAME_OBJ_TYPE_PROJECTILE)
            flare = dynamic_cast<CGameObjFlare*>((*iter).second);
    CHECK(flare && flare->IsBurning());
    if(!flare)
        return;
    const int id = flare->GetID();
    g.Run(2.5f);
    CHECK((flare->GetOrigin() - pos).Abs() < 14.0f && flare->locGetIsOnGround());
    center = flare->GetOrigin();
    const float away = nearest();
    g.Run(4.0f);
    fprintf(stderr, "Flare: zombies %.1f and %.1f away, health %i\n", away, nearest(), player->GetHealth());
    CHECK(away > 0.9f*CGameObjFlare::GetFearRadius() && nearest() > 0.9f*CGameObjFlare::GetFearRadius() && player->GetHealth() == 100);
    g.Run(1.3f);
    CHECK(!flare->IsBurning());
    g.Run(2.0f);
    CHECK(player->GetHealth() < 100 && g.world.GetObj(id) == NULL); // they are back

    // The player is outside of the light, and a zombie is very close: it does not attack, until the flare is dark
    for(CGameObjZombie* zombie : g.GetZombies())
        g.world.DelObj(zombie->GetID());
    player->SetHealth(100);
    player->SetOrigin(pos);
    g.Run(0.5f);
    CGameObjFlare* second = new CGameObjFlare(&g.world);
    second->SetOrigin(pos);
    g.world.AddObj(second);
    g.Run(1.0f);
    vec3_t place;
    bool found = false;
    for(int i=0;i<32 && !found;i++)
    {
        const vec3_t way(sinf(0.2f*i), 0.0f, cosf(0.2f*i));
        place = second->GetOrigin() + vec3_t(0.0f, 2.0f, 0.0f) + way*(CGameObjFlare::GetFearRadius() + 8.0f);
        found = g.world.IsVisible(second->GetOrigin() + vec3_t(0.0f, 0.5f, 0.0f), place) &&
                g.world.IsVisible(place, place + way*5.0f) && !g.world.IsVisible(place, place - vec3_t(0.0f, 6.0f, 0.0f));
        if(found)
        {
            player->SetOrigin(place);
            CGameObjZombie* zombie = new CGameObjZombie(&g.world);
            zombie->SetOrigin(place + way*4.0f);
            g.world.AddObj(zombie);
        }
    }
    CHECK(found);
    g.Run(5.0f);
    CHECK(second->IsBurning() && player->GetHealth() == 100 && g.GetZombies().size() == 1);
    g.Run(5.0f);
    CHECK(player->GetHealth() < 100);

    const std::unique_ptr<CParticleSystem> light(CParticleSystem::CreateSystem("flare", PROPERTYMAP(), g.world.GetResourceManager(), pos));
    dynlight_t red;
    for(int i=0;i<100;i++)
        light->Update(0.02f, i*20, pos, true);
    CHECK(light->GetLight(pos, &red) && red.color.x > 1.0f && red.color.y < 0.4f);
    for(int i=0;i<350;i++)
        light->Update(0.02f, 2000 + i*20, pos, true);
    CHECK(!light->GetLight(pos, &red));
}

// Dead players are lying on the floor, and somebody with a defibrillator can help
static void TestRevive()
{
    CLynx::cfg.AddLine("sv_waves 1");
    CLynx::cfg.AddLine("sv_zombies 1");
    CLynx::cfg.AddLine("sv_ammoboxes 0");
    CLynx::cfg.AddLine("sv_healthpacks 0");
    CLynx::cfg.AddLine("sv_weapons 0");
    CLynx::cfg.AddLine("sv_molotovs 0");
    CLynx::cfg.AddLine("sv_flares 0");
    CLynx::cfg.AddLine("sv_sample 0");
    CLynx::cfg.AddLine("sv_defibs 0");
    CLynx::cfg.AddLine("sv_revive 20");
    {
        wavegame_t g("testlvl/level1.lbsp");
        const vec3_t pos = g.world.GetBSP()->GetSpawnPoint(0).point;
        CGameObjPlayer* helper = AddTestPlayer(&g.world, pos);
        CGameObjPlayer* victim = AddTestPlayer(&g.world, pos + vec3_t(0.0f, 0.0f, -3.5f));
        for(CGameObjPlayer* player : { helper, victim })
            player->SetClientID(&g.game, -1);
        g.Run(0.5f);
        const vec3_t place = victim->GetOrigin();
        CGameObjZombie* zombie = new CGameObjZombie(&g.world);
        zombie->SetOrigin(place + vec3_t(3.0f, 0.0f, 0.0f));
        const auto use = [&](const float seconds) {
            for(int i=0;i<(int)(50.0f*seconds);i++)
            {
                helper->CmdUse(true);
                helper->UpdateRevive();
                g.Run(0.021f);
            }
        };
        const auto look = [&]() { // to the body
            helper->SetOrigin(place + vec3_t(0.0f, 0.0f, 3.5f));
            helper->SetLookDir(quaternion_t(vec3_t::xAxis, -0.8f));
        };

        CHECK(!victim->HasDefib() && victim->GiveDefib() && !victim->GiveDefib() && victim->GiveThrowable(THROW_FLARE));
        victim->GiveWeapon(WEAPON_K98);
        victim->ActivateWeapon(WEAPON_K98);
        bool killed;
        victim->DealDamage(500, place, vec3_t::xAxis, zombie, killed);
        CHECK(killed && victim->IsDead() && victim->IsDown() && victim->GetWeaponType() == WEAPON_NONE);
        CHECK((victim->GetFlags() & (OBJ_FLAGS_BODY|OBJ_FLAGS_GHOST)) == OBJ_FLAGS_BODY);
        CHECK(!victim->HasDefib() && victim->GetThrowables(THROW_FLARE) == 0);
        g.Run(0.1f);
        CHECK(victim->GetAnimation() == ANIMATION_DEATH && !victim->GiveDefib() && !victim->GiveThrowable(THROW_FLARE));
        // Both things are next to the body now, and the helper takes them
        for(const item_type_t type : { ITEM_DEFIB, ITEM_FLARE })
        {
            const std::vector<CGameObjItem*> items = GetItems(&g.world, type);
            CHECK(items.size() == 1 && !g.world.GetBSP()->IsSphereStuck(items[0]->GetOrigin(), 0.9f*CGameObjItem::Radius()));
            if(items.empty())
                return;
            look();
            use(0.2f); // not possible without it
            CHECK(victim->IsDead());
            helper->CmdUse(false);
            helper->UpdateRevive();
            helper->SetOrigin(items[0]->GetOrigin() + vec3_t(0.0f, 1.5f, 0.0f));
            g.Run(0.1f);
            CHECK(GetItems(&g.world, type).empty());
            if(type == ITEM_DEFIB)
                helper->UpdateRevive();
        }
        CHECK(helper->HasDefib() && helper->GetThrowables(THROW_FLARE) == 1);

        // Too short, looking away, too far away
        look();
        use(1.0f);
        const int clip = helper->GetClip();
        helper->CmdFire(true); // both hands are busy
        helper->CmdFire(false);
        CHECK(helper->GetClip() == clip && victim->IsDead());
        helper->CmdUse(false);
        helper->UpdateRevive();
        use(1.0f);
        CHECK(victim->IsDead() && helper->HasDefib());
        helper->CmdUse(false);
        helper->UpdateRevive();
        helper->SetLookDir(quaternion_t(vec3_t::yAxis, lynxmath::PI));
        use(2.0f);
        CHECK(victim->IsDead() && helper->HasDefib());
        look();
        helper->SetOrigin(place + vec3_t(0.0f, 0.0f, 9.0f));
        use(2.0f);
        CHECK(victim->IsDead() && helper->HasDefib());

        // Now it works, and the zombie next to them is thrown back
        g.world.AddObj(zombie, true);
        look();
        for(int i=0;i<100 && victim->IsDead();i++)
        {
            zombie->SetOrigin(place + vec3_t(3.0f, 0.0f, 0.0f));
            helper->SetHealth(100);
            use(0.021f);
        }
        CHECK(!victim->IsDead() && !victim->IsDown() && !helper->HasDefib());
        CHECK(victim->GetHealth() == 50 && victim->GetWeaponType() == WEAPON_K98 && victim->HasWeapon(WEAPON_K98));
        CHECK(!(victim->GetFlags() & (OBJ_FLAGS_BODY|OBJ_FLAGS_GHOST)) && (victim->GetOrigin() - place).Abs() < 1.0f);
        CHECK(zombie->GetVel().x > 5.0f);
        victim->DealDamage(40, place, vec3_t::xAxis, zombie, killed);
        CHECK(victim->GetHealth() == 50);
        g.world.DelObj(zombie->GetID());
        g.Run(2.2f);
        victim->DealDamage(40, place, vec3_t::xAxis, NULL, killed);
        CHECK(victim->GetHealth() == 10);

        // Nobody has helped in time. With the help in the last second, there is a bit more time
        helper->GiveDefib();
        victim->Kill();
        CHECK(victim->IsDown());
        g.Run(18.9f);
        look();
        helper->CmdUse(false);
        helper->UpdateRevive();
        CHECK(victim->IsDown());
        use(1.7f);
        CHECK(!victim->IsDead());
        victim->Kill();
        for(int i=0;i<210;i++)
        {
            helper->SetHealth(100); // the next wave is here
            g.Run(0.1f);
        }
        CHECK(victim->IsDead() && !victim->IsDown() && (victim->GetFlags() & OBJ_FLAGS_GHOST));
        helper->GiveDefib();
        look();
        use(2.0f);
        CHECK(victim->IsDead() && helper->HasDefib());
        victim->Respawn();
        CHECK(!victim->IsDead() && !(victim->GetFlags() & (OBJ_FLAGS_BODY|OBJ_FLAGS_GHOST)) && !victim->HasWeapon(WEAPON_K98));

        // Switched off
        CLynx::cfg.AddLine("sv_revive 0");
        victim->Kill();
        CHECK(victim->IsDead() && !victim->IsDown() && (victim->GetFlags() & OBJ_FLAGS_GHOST));
        CLynx::cfg.AddLine("sv_revive 20");
    }

    // What is left in a box is for the others, and nobody can take a weapon twice
    {
        wavegame_t g("testlvl/level1.lbsp");
        const vec3_t pos = g.world.GetBSP()->GetSpawnPoint(0).point;
        CGameObjPlayer* first = AddTestPlayer(&g.world, pos);
        CGameObjPlayer* second = AddTestPlayer(&g.world, pos + vec3_t(0.0f, 0.0f, -6.0f));
        for(CGameObjPlayer* player : { first, second })
            player->SetClientID(&g.game, -1);
        g.Run(0.5f);
        const vec3_t away = second->GetOrigin(), place = first->GetOrigin();
        const auto put = [&](const item_type_t type, const weapon_type_t weapon) {
            CGameObjItem* item = new CGameObjItem(&g.world, type, weapon);
            item->SetOrigin(place - vec3_t(0.0f, 1.4f, 0.0f));
            g.world.AddObj(item, true);
            return item;
        };
        const auto visit = [&](CGameObjPlayer* player, const int id) { // is it still there?
            (player == first ? second : first)->SetOrigin(away);
            player->SetOrigin(place);
            g.Run(0.1f);
            return g.world.GetObj(id) != NULL;
        };
        first->GiveWeapon(WEAPON_SHOTGUN);
        first->GiveWeapon(WEAPON_GRENADE);
        second->GiveWeapon(WEAPON_GRENADE);
        const int full = weapon_t::Get(WEAPON_GRENADE)->reserve; // 18, a box has 12, and both have 9
        const int box = put(ITEM_AMMO, WEAPON_GRENADE)->GetID();
        CHECK(visit(first, box) && ((CGameObjItem*)g.world.GetObj(box))->m_ammo == 2*full/3 - full/2);
        first->ActivateWeapon(WEAPON_GRENADE);
        CHECK(first->GetReserve() == full);
        CHECK(!visit(second, box)); // it is empty
        second->ActivateWeapon(WEAPON_GRENADE);
        CHECK(second->GetReserve() == 2*full/3);
        // Nobody else has a shotgun, so the rest is not needed
        const int shells = put(ITEM_AMMO, WEAPON_SHOTGUN)->GetID();
        CHECK(visit(second, shells) && !visit(first, shells));
        // Both shotguns use the same shells
        second->GiveWeapon(WEAPON_DOUBLE_SHOTGUN);
        second->ActivateWeapon(WEAPON_DOUBLE_SHOTGUN);
        const int max = weapon_t::Get(WEAPON_SHOTGUN)->reserve, before = second->GetReserve();
        CHECK(before == max/2 && weapon_t::Get(WEAPON_DOUBLE_SHOTGUN)->reserve == max);
        const int red = put(ITEM_AMMO, WEAPON_DOUBLE_SHOTGUN)->GetID();
        CHECK(((CGameObjItem*)g.world.GetObj(red))->GetAmmoType() == WEAPON_SHOTGUN);
        CHECK(visit(second, red) && second->GetReserve() == max); // the rest is for the other shotgun
        CHECK(((CGameObjItem*)g.world.GetObj(red))->m_ammo == 2*max/3 - max/2);
        second->GiveWeapon(WEAPON_SHOTGUN);
        g.world.DelObj(red); // or it fills the reserve again
        for(int i=0;i<220;i++) // fire both shells and reload
        {
            second->CmdFire(i == 0 || i == 40);
            if(i == 80)
                second->CmdReload();
            second->SetHealth(100);
            g.Run(0.021f);
        }
        const int left = second->GetReserve();
        CHECK(left < max);
        second->ActivateWeapon(WEAPON_SHOTGUN);
        CHECK(second->GetWeapon()->type == WEAPON_SHOTGUN && second->GetReserve() == left);

        // Molotovs are not in the boxes
        first->CmdThrow(THROW_MOLOTOV, true);
        const int molotov = put(ITEM_MOLOTOV, WEAPON_NONE)->GetID();
        CHECK(visit(second, molotov) && !visit(first, molotov) && first->GetThrowables(THROW_MOLOTOV) == 2);

        const int gun = put(ITEM_WEAPON, WEAPON_SHOTGUN)->GetID();
        CHECK(visit(first, gun) && visit(second, gun)); // both have it
        const int rifle = put(ITEM_WEAPON, WEAPON_K98)->GetID();
        first->GiveWeapon(WEAPON_K98);
        CHECK(visit(first, rifle) && !visit(second, rifle) && second->HasWeapon(WEAPON_K98));
    }

    // Defibrillators are only for teams, a flare is for everybody
    CLynx::cfg.AddLine("sv_flares 1");
    CLynx::cfg.AddLine("sv_defibs 1");
    for(const int players : { 1, 2 })
    {
        wavegame_t g("urban/urban.lbsp");
        for(int i=0;i<players;i++)
            AddTestPlayer(&g.world, g.world.GetBSP()->GetSpawnPoint(i).point)->SetClientID(&g.game, -1);
        g.Run(8.0f);
        CHECK(GetItems(&g.world, ITEM_FLARE).size() == 1);
        CHECK(GetItems(&g.world, ITEM_DEFIB).size() == (size_t)(players - 1));
    }

    // The virus sample: one is hidden, it stays until somebody finds it, and the next wave is smaller
    CLynx::cfg.AddLine("sv_flares 0");
    CLynx::cfg.AddLine("sv_defibs 0");
    CLynx::cfg.AddLine("sv_sample 1");
    CLynx::cfg.AddLine("sv_zombies 10");
    CHECK(CGameZombie::GetLuckyWaveSize(10, SAMPLE_NONE) == 10 && CGameZombie::GetLuckyWaveSize(10, SAMPLE_GREEN) == 7);
    CHECK(CGameZombie::GetLuckyWaveSize(10, SAMPLE_YELLOW) == 5 && CGameZombie::GetLuckyWaveSize(10, SAMPLE_RED) == 3);
    CHECK(CGameZombie::GetLuckyWaveSize(1, SAMPLE_RED) == 1);
    for(int i=SAMPLE_NONE+1;i<SAMPLE_COUNT;i++) // a server has no models, so look for the files
    {
        const std::string path = CLynx::GetBaseDirModel() + CGameObjItem::GetSampleResource((sample_t)i);
        CHECK(std::ifstream(path).good());
        for(int k=i+1;k<SAMPLE_COUNT;k++)
            CHECK(CGameObjItem::GetSampleResource((sample_t)i) != CGameObjItem::GetSampleResource((sample_t)k));
    }
    {
        int colors[SAMPLE_COUNT] = { 0 };
        for(int i=0;i<100;i++)
            colors[CGameZombie::GetSampleColor(i)]++;
        CHECK(colors[SAMPLE_NONE] == 0 && colors[SAMPLE_GREEN] == 65 && colors[SAMPLE_YELLOW] == 25 && colors[SAMPLE_RED] == 10);
    }
    for(const char* level : { "urban/urban.lbsp", "crossing/crossing.lbsp" })
        for(const bool found : { false, true })
        {
            wavegame_t g(level);
            CGameObjPlayer* player = AddTestPlayer(&g.world, g.world.GetBSP()->GetSpawnPoint(0).point);
            player->SetClientID(&g.game, -1);
            g.Run(3.0f);
            const std::vector<CGameObjItem*> samples = GetItems(&g.world, ITEM_SAMPLE);
            CHECK(samples.size() == 1 && g.game.GetFoundSample() == SAMPLE_NONE);
            if(samples.size() != 1)
                continue;
            const vec3_t place = samples[0]->GetOrigin();
            const sample_t color = samples[0]->GetSample();
            CHECK(color != SAMPLE_NONE);
            CHECK(!g.world.IsVisible(player->GetEyePos(), place));
            CHECK(!g.world.GetBSP()->IsSphereStuck(place, 0.3f));
            if(found)
            {
                // As close as a player can get
                vec3_t dir;
                samples[0]->GetRot().GetVec3(&dir, NULL, NULL);
                player->SetOrigin(place - dir*1.2f + vec3_t(0.0f, player->GetRadius() - CGameObjItem::Radius() + 0.1f, 0.0f));
                g.Run(0.2f);
                CHECK(GetItems(&g.world, ITEM_SAMPLE).empty() && g.game.GetFoundSample() == color);
            }
            for(int i=0;i<40 && g.game.GetWave() < 1;i++)
            {
                player->SetHealth(100);
                g.Run(0.5f);
            }
            CHECK(g.game.GetWave() == 1 && g.game.GetFoundSample() == SAMPLE_NONE); // only for one wave
            for(int i=0;i<12;i++) // they appear one after another
            {
                player->SetHealth(100);
                g.Run(0.5f);
            }
            CHECK(g.GetZombies().size() == (size_t)CGameZombie::GetLuckyWaveSize(10, found ? color : SAMPLE_NONE));
            CHECK(GetItems(&g.world, ITEM_SAMPLE).size() == (found ? 0u : 1u));
        }
    CLynx::cfg.AddLine("sv_sample 0");
    CLynx::cfg.AddLine("sv_zombies 1");

    // With clients: keys, HUD, scoreboard
    CLynx::cfg.AddLine("sv_flares 0");
    CLynx::cfg.AddLine("sv_sample 0");
    CLynx::cfg.AddLine("sv_defibs 0");
    CLynx::cfg.AddLine("playername \"Anna\"");
    {
        const int port = 29984;
        game_t game(port);
        game.Run(60);
        player2_t second(port);
        const auto run = [&](const int frames) {
            for(int i=0;i<frames;i++)
            {
                second.Update();
                game.Run(1);
            }
        };
        run(60);
        second.client.AddCommand("name Bert");
        run(30);
        CClientInfo* anna = FindClient(game.server, "Anna");
        CClientInfo* bert = FindClient(game.server, "Bert");
        CHECK(anna && bert);
        if(!anna || !bert)
            return;
        CGameObjPlayer* helper = CGameObjPlayer::Find(&game.worldsv, anna->m_obj);
        CGameObjPlayer* victim = CGameObjPlayer::Find(&game.worldsv, bert->m_obj);
        const vec3_t place = game.worldsv.GetBSP()->GetSpawnPoint(0).point;
        victim->Teleport(place);
        run(30);
        helper->GiveDefib();
        helper->GiveThrowable(THROW_FLARE);
        victim->Kill();
        const vec3_t body = victim->GetOrigin();
        helper->Teleport(body + vec3_t(0.5f, 0.0f, 0.5f)); // so close, the direction does not matter
        run(120);
        const CClientHUD& hud = game.worldcl.m_hud;
        CHECK(hud.defib == 1 && hud.throwables[THROW_FLARE] == 1 && hud.revive == 0 && hud.downtime == 0);
        CHECK(second.world.m_hud.downtime >= 17 && second.world.m_hud.downtime <= 20 && second.world.m_hud.health == 0);
        CHECK(fabsf(victim->GetOrigin().x - body.x) < 0.1f && fabsf(victim->GetOrigin().z - body.z) < 0.1f);
        for(const CScoreboard::entry_t& entry : game.worldcl.m_scoreboard.m_entries)
        {
            CHECK(entry.items == (entry.name == "Anna" ? CScoreboard::ENTRY_FLARE | CScoreboard::ENTRY_DEFIB : 0));
            CHECK((entry.downtime > 0) == (entry.name == "Bert"));
        }
        second.client.TakeMessages();
        CLynxSys::SetKeyState(8 /* SDL_SCANCODE_E */, true);
        run(80);
        CHECK(hud.revive > 10 && hud.revive < 100 && second.world.m_hud.revive > 10);
        run(110);
        CLynxSys::ReleaseAllKeys();
        CHECK(!victim->IsDead() && hud.defib == 0);
        run(50);
        CHECK(hud.revive == 0 && second.world.m_hud.revive == 0 && second.world.m_hud.downtime == 0 && second.world.m_hud.health == 50);
        std::string text;
        for(const std::string& line : second.client.TakeMessages())
            text += line + "\n";
        CHECK(text.find("Anna has revived Bert") != std::string::npos);

        // Everybody can read who has found something, but only once and not for ammo
        game.client.TakeMessages();
        helper->Teleport(place + vec3_t(0.0f, 60.0f, 0.0f)); // out of reach
        for(int i=0;i<2;i++)
            for(const item_type_t type : { ITEM_WEAPON, ITEM_DEFIB, ITEM_AMMO })
            {
                CGameObjItem* item = new CGameObjItem(&game.worldsv, type, type == ITEM_WEAPON ? WEAPON_SHOTGUN : WEAPON_MP5);
                item->SetOrigin(victim->GetOrigin() - vec3_t(0.0f, 1.4f, 0.0f));
                game.worldsv.AddObj(item);
            }
        run(30);
        std::string finder, other;
        for(const std::string& line : second.client.TakeMessages())
            finder += line + "\n";
        for(const std::string& line : game.client.TakeMessages())
            other += line + "\n";
        CHECK(victim->HasDefib() && victim->HasWeapon(WEAPON_SHOTGUN));
        CHECK(std::count(finder.begin(), finder.end(), '\n') == 2 && finder.find("You have found a Shotgun\n") != std::string::npos);
        CHECK(std::count(other.begin(), other.end(), '\n') == 2 && other.find("Bert picked up a Shotgun\n") != std::string::npos);
        CHECK(other.find("Bert picked up a defibrillator\n") != std::string::npos);
    }
    CLynx::cfg.AddLine("playername \"Player\"");
}

// The game helps those who are in trouble, and does not get boring for the others
static void TestDirector()
{
    CDirector director;
    std::map<int, int> health = { { 7, 100 }, { 9, 100 } };
    const auto wave = [&](const int hits, const int end) { // both players lose half of their health so many times, and find a medkit
        health[7] = health[9] = 100;
        director.StartWave(health);
        for(int i=0;i<2*hits;i++)
        {
            health[7] = health[9] = i % 2 ? 100 : 50;
            director.Update(health);
        }
        health[7] = health[9] = end;
        director.EndWave(health);
        return director.GetMood();
    };
    CHECK(director.GetMood() == 0.0f && director.GetItems(4, 1.0f, 0.5f) == 4 && director.GetItems(0, 1.0f, 0.5f) == 0);
    CHECK(fabsf(wave(0, 50)) < 0.01f && fabsf(director.GetLost() - 0.5f) < 0.01f); // just right
    float last = 0.0f;
    for(int i=0;i<8;i++) // too easy, but it takes some waves
    {
        const float mood = wave(0, 100);
        CHECK(mood > last && mood <= 1.0f && (i > 0 || mood < 0.6f));
        last = mood;
    }
    CHECK(last > 0.95f && director.GetItems(2, 1.0f, 0.5f) == 1 && director.GetItems(1, 1.0f, 0.5f) == 1);
    for(int i=0;i<8;i++)
    {
        const float mood = wave(0, 0); // nearly everybody is dead
        CHECK(mood < last && mood >= -1.0f);
        last = mood;
    }
    CHECK(last < -0.95f && director.GetItems(2, 1.0f, 0.5f) == 4);
    director.Reset();
    CHECK(director.GetMood() == 0.0f);
    wave(10, 100); // 10 times 50 health, and always a medkit
    CHECK(director.GetMood() < 0.0f && director.GetLost() > 4.9f);

    // One has left the game, and one was not there at the beginning
    director.Reset();
    director.StartWave({ { 1, 100 }, { 2, 100 } });
    director.EndWave({ { 1, 100 }, { 3, 0 } });
    CHECK(director.GetMood() > 0.49f && director.GetLost() == 0.0f);
    const float mood = director.GetMood();
    director.StartWave({ { 1, 100 } });
    director.EndWave({ { 5, 10 } }); // nobody is left
    CHECK(director.GetMood() == mood);

    // More strong or more weak zombies, but still all types
    {
        CWorld world;
        CHECK(world.LoadLevel(CLynx::GetBaseDirLevel() + "testlvl/level1.lbsp"));
        CLynx::cfg.AddLine("sv_monster \"\"");
        CLynx::cfg.AddLine("sv_zombiesizes 0");
        int strong[3] = { 0, 0, 0 };
        for(int k=0;k<3;k++)
        {
            std::map<std::string, int> types;
            for(int i=0;i<3000;i++)
            {
                const CGameObjZombie zombie(&world, INT_MAX, k - 1.0f);
                types[zombie.GetResource()]++;
                strong[k] += zombie.GetHealth() >= 75;
            }
            CHECK(types.size() == 6);
            for(int i=0;i<200;i++) // not in the first wave
                CHECK(CGameObjZombie(&world, 70, k - 1.0f).GetHealth() <= 70);
        }
        CHECK(strong[0] > 200 && strong[0] < 500 && strong[1] > 850 && strong[1] < 1150 && strong[2] > 1500 && strong[2] < 1850);
    }

    // In the game: the same wave without a scratch, and with a hard fight
    CLynx::cfg.AddLine("sv_waves 1");
    CLynx::cfg.AddLine("sv_zombies 1");
    CLynx::cfg.AddLine("sv_healthpacks 2");
    CLynx::cfg.AddLine("sv_ammoboxes 4");
    CLynx::cfg.AddLine("sv_molotovs 2");
    size_t medkits[2], ammo[2];
    for(const bool hard : { false, true })
    {
        CLynx::cfg.AddLine("sv_director 1");
        wavegame_t g("urban/urban.lbsp");
        CGameObjPlayer* player = AddTestPlayer(&g.world, g.world.GetBSP()->GetSpawnPoint(0).point);
        player->SetClientID(&g.game, -1);
        for(int wave=1;wave<=3;wave++)
        {
            g.world.Update(0.02f, g.time += 20);
            for(OBJITER iter=g.world.ObjBegin();iter!=g.world.ObjEnd();iter++) // take all of them
                if((*iter).second->GetType() == GAME_OBJ_TYPE_ITEM)
                    g.world.DelObj((*iter).first);
            for(int i=0;i<3000 && g.game.GetWave() < wave;i++)
                g.Run(0.02f);
            CHECK(g.game.GetWave() == wave);
            player->SetHealth(100);
            g.Run(0.1f);
            player->SetHealth(hard ? 5 : 100);
            g.Run(0.1f);
            for(int i=0;i<100 && g.game.GetWaveState() == WAVE_FIGHT;i++)
            {
                g.KillAll();
                g.Run(0.1f);
            }
        }
        CHECK(hard ? g.game.GetDirector().GetMood() < -0.7f : g.game.GetDirector().GetMood() > 0.8f);
        g.Run(4.0f);
        medkits[hard] = GetItems(&g.world, ITEM_HEALTH).size();
        ammo[hard] = GetItems(&g.world, ITEM_AMMO).size();
    }
    CHECK(medkits[0] == 1 && medkits[1] == 4);
    CHECK(ammo[0] == 3 && ammo[1] >= 5);
    CLynx::cfg.AddLine("sv_director 0");
}

static void TestPainkillers()
{
    CLynx::cfg.AddLine("sv_waves 1");
    CLynx::cfg.AddLine("sv_zombies 1");
    CLynx::cfg.AddLine("sv_painkillers 1");
    wavegame_t g("testlvl/level1.lbsp");
    CGameObjPlayer* player = AddTestPlayer(&g.world, g.world.GetBSP()->GetSpawnPoint(0).point);
    player->SetClientID(&g.game, -1);
    const auto wait = [&](const int ms) { // only the painkillers, without the rest of the game
        for(int i=0;i<ms/20;i++)
        {
            g.world.Update(0.02f, g.time += 20);
            player->UpdatePainkillers();
        }
    };
    const auto hurt = [&](const int damage) {
        bool killed;
        player->DealDamage(damage, player->GetOrigin(), vec3_t::xAxis, NULL, killed);
    };
    wait(20);
    CHECK(!player->GivePainkillers() && player->GetTempHealth() == 0); // not hurt
    player->SetHealth(40);
    CHECK(player->GivePainkillers() && player->GetHealth() == 70 && player->GetTempHealth() == 20);
    wait(1900);
    CHECK(player->GetHealth() == 70);
    wait(8200);
    CHECK(player->GetHealth() == 65 && player->GetTempHealth() == 15 && player->TakeFaded() == 5 && player->TakeFaded() == 0);
    hurt(10); // the painkillers first
    CHECK(player->GetHealth() == 55 && player->GetTempHealth() == 5);
    const player_state_t state = player->GetState(); // for a reconnect
    wait(40000);
    CHECK(player->GetHealth() == 50 && player->GetTempHealth() == 0); // a bit more than before
    player->SetState(state);
    CHECK(player->GetHealth() == 55 && player->GetTempHealth() == 5);
    hurt(20);
    CHECK(player->GetHealth() == 35 && player->GetTempHealth() == 0);

    // Nobody dies from it, and a medkit is for the real health
    player->SetHealth(1);
    CHECK(player->GivePainkillers() && player->GetHealth() == 31);
    wait(70000);
    CHECK(player->GetHealth() == 11 && !player->IsDead());
    for(int i=0;i<3;i++)
        CHECK(player->GivePainkillers());
    CHECK(player->GetHealth() == 100 && player->GetTempHealth() == 59 && !player->GivePainkillers());
    CHECK(player->GiveHealth() && player->GetHealth() == 100 && player->GetTempHealth() == 9);
    CHECK(player->GiveHealth() && player->GetHealth() == 100 && player->GetTempHealth() == 0 && !player->GiveHealth());
    player->SetHealth(50);
    player->GivePainkillers();
    player->Respawn();
    CHECK(player->GetHealth() == 100 && player->GetTempHealth() == 0);

    // The client: it is no hit if they get weaker, and it shows what we have taken
    CClientHUD server, client;
    const auto send = [&]() {
        CStream stream;
        stream.SetSize(1024);
        server.Serialize(true, &stream, NULL);
        stream.ResetReadPosition();
        client.Serialize(false, &stream, NULL);
    };
    server.health = 70;
    server.pickups = 7; // from the last game
    send();
    CHECK(client.lastpickups[0].time == 0.0f);
    server.health--;
    server.faded++;
    send();
    CHECK(client.hurttime == 0.0f && client.hurtkick == 0.0f && client.pains == 0); // no red screen and no sound
    server.health -= 9;
    server.faded++; // at the same time
    send();
    CHECK(client.hurttime > 0.0f && client.hurtstrength == 0.5f && client.pains == 1);
    server.AddPickup(ITEM_AMMO, WEAPON_MP5, 300);
    send();
    send(); // only once
    server.AddPickup(ITEM_PAINKILLERS, 0, 30);
    send();
    const CClientHUD::pickup_t* last = client.lastpickups;
    CHECK(last[0].type == ITEM_PAINKILLERS && last[0].count == 30 && last[0].time > 0.0f);
    CHECK(last[1].type == ITEM_AMMO && last[1].detail == WEAPON_MP5 && last[1].count == 300 && last[2].time == 0.0f);
    client.UpdateAim(PICKUP_SHOW + 0.1f);
    CHECK(last[0].time == 0.0f && last[1].time == 0.0f);
    CHECK(CGameObjItem::GetPickupText(ITEM_AMMO, WEAPON_MP5, 300) == "+300 MP5 ammo");
    for(int i=0;i<ITEM_COUNT;i++)
        CHECK(!CGameObjItem::GetPickupText(i, 1, 1).empty());
    CHECK(CGameObjItem::GetPickupText(255, 255, 1).empty() && !CGameObjItem::GetPickupText(ITEM_AMMO, 255, 1).empty()); // from a broken server

    // The director knows that this is no damage
    CDirector director;
    director.StartWave({ { 1, 100 } });
    director.Fade(1, 20);
    director.Update({ { 1, 80 } });
    director.Fade(2, 20); // unknown
    director.EndWave({ { 1, 70 } });
    CHECK(fabsf(director.GetLost() - 0.1f) < 0.001f);

    // In the game: it is in the level, and the player takes it
    wavegame_t g2("testlvl/level1.lbsp");
    player = AddTestPlayer(&g2.world, g2.world.GetBSP()->GetSpawnPoint(0).point);
    player->SetClientID(&g2.game, -1);
    g2.Run(5.0f);
    std::vector<CGameObjItem*> pills = GetItems(&g2.world, ITEM_PAINKILLERS);
    CHECK(pills.size() == 1);
    if(pills.empty())
        return;
    CHECK(CFiles::Exists(CLynx::GetBaseDirModel() + "painkillers/painkillers.md5mesh") && CFiles::Exists(CLynx::GetBaseDirSound() + "pills.ogg"));
    player->SetHealth(50);
    player->SetOrigin(pills[0]->GetOrigin() + vec3_t(0.0f, player->GetRadius(), 0.0f));
    g2.Run(0.1f);
    CHECK(GetItems(&g2.world, ITEM_PAINKILLERS).empty() && player->GetHealth() == 80);
    g2.Run(4.1f);
    CHECK(player->GetHealth() == 78); // the game logic does it
    CLynx::cfg.AddLine("sv_waves 0");
    CLynx::cfg.AddLine("sv_zombies 3");
}

int main(int argc, char** argv)
{
    CLynx::cfg.AddLine("bind_fire \"J\"");
    CSettings::UpdateKeys();
    CFiles::MountAll(CLynx::GetBaseDir());
    const std::string tmpdir = GetTempDir();
    std::filesystem::create_directories(tmpdir);

    CLynx::cfg.AddLine("sv_zombiesizes 0"); // everyone needs the same number of hits
    CLynx::cfg.AddLine("sv_waves 0"); // the other tests need a constant number of zombies
    CLynx::cfg.AddLine("sv_zombies 3");
    CLynx::cfg.AddLine("sv_director 0"); // the same number of items in every wave, see TestDirector
    CLynx::cfg.AddLine("rain 0"); // it depends on the clock, see TestRain
    const std::vector<std::pair<std::string, std::function<void()>>> tests = {
        { "Math", TestMath },
        { "Stream", TestStream },
        { "VarInt", TestVarInt },
        { "Think", TestThink },
        { "Files", [&]() { TestFiles(tmpdir); } },
        { "Levels", [&]() { TestLevels(tmpdir); } },
        { "Snapshots", TestSnapshots },
        { "Delta", TestDelta },
        { "FarObjects", TestFarObjects },
        { "Teleport", TestTeleport },
        { "Interpolation", TestInterpolation },
        { "SmoothPlayers", TestSmoothPlayers },
        { "Physics", TestPhysics },
        { "Collision", [&]() { TestCollision(tmpdir); } },
        { "Damage", TestDamage },
        { "HitBox", TestHitBox },
        { "Separation", TestSeparation },
        { "Weapons", TestWeapons },
        { "Player", TestPlayer },
        { "Scoreboard", TestScoreboard },
        { "Gibs", TestGibs },
        { "Grime", TestGrime },
        { "HotBarrel", TestHotBarrel },
        { "GroundFog", TestGroundFog },
        { "FogFlow", TestFogFlow },
        { "Litter", TestLitter },
        { "TextureCompression", TestTextureCompression },
        { "WorstFrame", TestWorstFrame },
        { "Ears", TestEars },
        { "Rain", TestRain },
        { "Coals", TestCoals },
        { "ZombieLooks", TestZombieLooks },
        { "Surfaces", TestSurfaces },
        { "Puddles", TestPuddles },
        { "Stairs", TestStairs },
        { "WallFall", TestWallFall },
        { "Sky", TestSky },
        { "ZombieJump", TestZombieJump },
        { "Ladder", TestLadder },
        { "NavGrid", TestNavGrid },
        { "Bodies", TestBodies },
        { "Crowd", TestCrowd },
        { "ZombieArc", TestZombieArc },
        { "Painkillers", TestPainkillers },
        { "Director", TestDirector },
        { "ZombieSizes", TestZombieSizes },
        { "DoubleShotgun", TestDoubleShotgun },
        { "Throwables", TestThrowables },
        { "Flare", TestFlare },
        { "Revive", TestRevive },
        { "WallShots", TestWallShots },
        { "Waves", TestWaves },
        { "TeamWaves", TestTeamWaves },
        { "Ammo", TestAmmo },
        { "ServerClock", TestServerClock },
        { "MoveCheck", TestMoveCheck },
        { "LagCompensation", TestLagCompensation },
        { "Console", TestConsole },
        { "Cheats", TestCheats },
        { "Commands", TestCommands },
        { "FriendlyFire", TestFriendlyFire },
        { "Login", TestLogin },
        { "Strangers", TestStrangers },
        { "Graphics", [&]() { TestGraphics(tmpdir); } },
        { "NetStats", TestNetStats },
        { "Network", TestNetwork },
        { "BadNetwork", TestBadNetwork },
        { "Shots", TestShots },
        { "ShotRules", TestShotRules },
        { "ShotBlood", TestShotBlood },
        { "UpdateTime", TestUpdateTime },
    };
    // Without arguments: all tests. "lynxtest Stairs Ladder" runs only these two.
    for(int i=1;i<argc;i++)
        CHECK(std::any_of(tests.begin(), tests.end(), [&](const auto& test) { return test.first == argv[i]; }));
    for(const auto& test : tests)
    {
        if(argc > 1 && std::find(argv + 1, argv + argc, test.first) == argv + argc)
            continue;
        const uint32_t start = CLynxSys::GetTicks();
        srand(1); // the result must not depend on the tests before
        test.second();
        fprintf(stderr, "Test %s: %u ms\n", test.first.c_str(), (unsigned)(CLynxSys::GetTicks() - start));
    }

    std::filesystem::remove_all(tmpdir);
    fprintf(stderr, "%s", g_failures.c_str());
    fprintf(stderr, g_failed ? "%i checks FAILED\n" : "All tests passed\n", g_failed);
    return g_failed ? 1 : 0;
}
