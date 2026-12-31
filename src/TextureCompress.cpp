#include <algorithm>
#include <atomic>
#include <math.h>
#include <string.h>
#include <system_error>
#include <thread>
#include "TextureCompress.h"

#define MAX_THREADS     16
#define REFINE_STEPS    2

// Only mode 6 of BC7: one line through the colors of the block, with 16 steps. The
// end points have 7 bits for each channel, and one more bit for all channels.
static const int g_weights[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };

struct endpoints_t
{
    int color[2][4]; // 0..127
    int low[2];      // the common lowest bit
    int Get(const int end, const int channel) const { return color[end][channel]*2 + low[end]; }
};

static void Quantize(const float* color, const bool opaque, const int end, endpoints_t* result)
{
    float best = 1e20f;
    for(int low=opaque ? 1 : 0;low<2;low++) // alpha has to be exactly 255 without transparency
    {
        int q[4];
        float error = 0.0f;
        for(int c=0;c<4;c++)
        {
            q[c] = std::max(0, std::min(127, (int)((color[c] - low)*0.5f + 0.5f)));
            const float diff = color[c] - (q[c]*2 + low);
            error += diff*diff;
        }
        if(error >= best)
            continue;
        best = error;
        memcpy(result->color[end], q, sizeof(q));
        result->low[end] = low;
    }
}

// The best step for every pixel. Returns the squared error
static int FindSteps(const uint8_t pixels[16][4], const endpoints_t& ends, int* steps)
{
    int palette[16][4];
    float axis[4], start = 0.0f, length = 0.0f;
    for(int c=0;c<4;c++)
    {
        const int a = ends.Get(0, c), b = ends.Get(1, c);
        for(int i=0;i<16;i++)
            palette[i][c] = (a*(64 - g_weights[i]) + b*g_weights[i] + 32) >> 6;
        axis[c] = (float)(b - a);
        start += axis[c]*a;
        length += axis[c]*axis[c];
    }
    const float scale = length > 0.0f ? 15.0f/length : 0.0f;
    int sum = 0;
    for(int i=0;i<16;i++)
    {
        const uint8_t* p = pixels[i];
        const float along = p[0]*axis[0] + p[1]*axis[1] + p[2]*axis[2] + p[3]*axis[3] - start;
        const int step = std::max(0, std::min(15, (int)(along*scale + 0.5f)));
        int best = 1 << 30;
        // The steps are not exactly regular
        for(int j=std::max(0, step - 1);j<=std::min(15, step + 1);j++)
        {
            int error = 0;
            for(int c=0;c<4;c++)
                error += (p[c] - palette[j][c])*(p[c] - palette[j][c]);
            if(error < best)
            {
                best = error;
                steps[i] = j;
            }
        }
        sum += best;
    }
    return sum;
}

void CTextureCompress::CompressBlock(const uint8_t pixels[16][4], uint8_t block[16])
{
    float mean[4] = {}, low[4], high[4];
    bool opaque = true;
    for(int i=0;i<16;i++)
    {
        for(int c=0;c<4;c++)
            mean[c] += pixels[i][c]/16.0f;
        opaque = opaque && pixels[i][3] == 255;
    }

    // Direction with the largest differences
    float cov[4][4] = {};
    for(int i=0;i<16;i++)
    {
        float d[4];
        for(int c=0;c<4;c++)
            d[c] = pixels[i][c] - mean[c];
        for(int a=0;a<4;a++)
            for(int b=0;b<4;b++)
                cov[a][b] += d[a]*d[b];
    }
    int widest = 0;
    for(int c=1;c<4;c++)
        if(cov[c][c] > cov[widest][widest])
            widest = c;
    float axis[4];
    memcpy(axis, cov[widest], sizeof(axis));
    for(int i=0;i<6;i++)
    {
        float next[4], size = 0.0f;
        for(int a=0;a<4;a++)
        {
            next[a] = cov[a][0]*axis[0] + cov[a][1]*axis[1] + cov[a][2]*axis[2] + cov[a][3]*axis[3];
            size = std::max(size, fabsf(next[a]));
        }
        if(size <= 0.0f)
            break;
        for(int a=0;a<4;a++)
            axis[a] = next[a]/size;
    }
    const float length = axis[0]*axis[0] + axis[1]*axis[1] + axis[2]*axis[2] + axis[3]*axis[3];
    float first = 0.0f, last = 0.0f;
    for(int i=0;i<16 && length > 0.0f;i++)
    {
        float along = 0.0f;
        for(int c=0;c<4;c++)
            along += (pixels[i][c] - mean[c])*axis[c];
        first = std::min(first, along/length);
        last = std::max(last, along/length);
    }
    for(int c=0;c<4;c++)
    {
        low[c] = mean[c] + axis[c]*first;
        high[c] = mean[c] + axis[c]*last;
    }

    endpoints_t ends;
    int steps[16];
    Quantize(low, opaque, 0, &ends);
    Quantize(high, opaque, 1, &ends);
    int error = FindSteps(pixels, ends, steps);

    // Better end points for these steps (least squares)
    for(int n=0;n<REFINE_STEPS && error > 0;n++)
    {
        float aa = 0.0f, ab = 0.0f, bb = 0.0f, pa[4] = {}, pb[4] = {};
        for(int i=0;i<16;i++)
        {
            const float b = g_weights[steps[i]]/64.0f, a = 1.0f - b;
            aa += a*a;
            ab += a*b;
            bb += b*b;
            for(int c=0;c<4;c++)
            {
                pa[c] += a*pixels[i][c];
                pb[c] += b*pixels[i][c];
            }
        }
        const float det = aa*bb - ab*ab;
        if(det < 0.001f)
            break;
        for(int c=0;c<4;c++)
        {
            low[c] = (pa[c]*bb - pb[c]*ab)/det;
            high[c] = (pb[c]*aa - pa[c]*ab)/det;
        }
        endpoints_t newends;
        int newsteps[16];
        Quantize(low, opaque, 0, &newends);
        Quantize(high, opaque, 1, &newends);
        const int newerror = FindSteps(pixels, newends, newsteps);
        if(newerror >= error)
            break;
        error = newerror;
        ends = newends;
        memcpy(steps, newsteps, sizeof(steps));
    }

    // The highest bit of the first step is not stored, it has to be 0
    if(steps[0] >= 8)
    {
        std::swap(ends.color[0], ends.color[1]);
        std::swap(ends.low[0], ends.low[1]);
        for(int& step : steps)
            step = 15 - step;
    }

    uint64_t bits[2] = {};
    int pos = 0;
    const auto write = [&](const uint64_t value, const int count) {
        bits[pos/64] |= value << (pos%64);
        if(pos%64 + count > 64)
            bits[1] |= value >> (64 - pos%64);
        pos += count;
    };
    write(1 << 6, 7); // mode 6
    for(int c=0;c<4;c++)
        for(int end=0;end<2;end++)
            write(ends.color[end][c], 7);
    write(ends.low[0], 1);
    write(ends.low[1], 1);
    for(int i=0;i<16;i++)
        write(steps[i], i == 0 ? 3 : 4);
    for(int i=0;i<16;i++)
        block[i] = (uint8_t)(bits[i/8] >> (8*(i%8)));
}

void CTextureCompress::DecompressBlock(const uint8_t block[16], uint8_t pixels[16][4])
{
    int pos = 7;
    const auto read = [&](const int count) {
        int value = 0;
        for(int i=0;i<count;i++,pos++)
            value |= ((block[pos/8] >> (pos%8)) & 1) << i;
        return value;
    };
    endpoints_t ends;
    for(int c=0;c<4;c++)
        for(int end=0;end<2;end++)
            ends.color[end][c] = read(7);
    ends.low[0] = read(1);
    ends.low[1] = read(1);
    for(int i=0;i<16;i++)
    {
        const int weight = g_weights[read(i == 0 ? 3 : 4)];
        for(int c=0;c<4;c++)
            pixels[i][c] = (uint8_t)((ends.Get(0, c)*(64 - weight) + ends.Get(1, c)*weight + 32) >> 6);
    }
}

typedef std::vector<uint8_t> pixels_t; // RGBA

// Half of the size. A side with an odd length needs three pixels for a new one
static pixels_t Shrink(const pixels_t& image, const int width, const int height, const int newwidth, const int newheight)
{
    struct tap_t { int pos[3]; int weight[3]; int sum; };
    const auto taps = [](const int size, const int newsize) {
        std::vector<tap_t> result(newsize);
        for(int i=0;i<newsize;i++)
        {
            tap_t& t = result[i];
            if(size == 1)
                t = { { 0, 0, 0 }, { 1, 0, 0 }, 1 };
            else if(size%2 == 0)
                t = { { 2*i, 2*i + 1, 2*i }, { 1, 1, 0 }, 2 };
            else
                t = { { 2*i, 2*i + 1, 2*i + 2 }, { newsize - i, newsize, i + 1 }, size };
        }
        return result;
    };
    const std::vector<tap_t> columns = taps(width, newwidth), rows = taps(height, newheight);
    pixels_t result((size_t)newwidth*newheight*4);
    for(int y=0;y<newheight;y++)
    {
        for(int x=0;x<newwidth;x++)
        {
            const tap_t& column = columns[x];
            const tap_t& row = rows[y];
            int64_t sum[4] = {};
            for(int j=0;j<3;j++)
            {
                if(row.weight[j] == 0)
                    continue;
                const uint8_t* line = &image[(size_t)row.pos[j]*width*4];
                for(int i=0;i<3;i++)
                    for(int c=0;c<4;c++)
                        sum[c] += (int64_t)row.weight[j]*column.weight[i]*line[column.pos[i]*4 + c];
            }
            const int64_t total = (int64_t)row.sum*column.sum;
            for(int c=0;c<4;c++)
                result[((size_t)y*newwidth + x)*4 + c] = (uint8_t)((sum[c] + total/2)/total);
        }
    }
    return result;
}

std::vector<CTextureCompress::level_t> CTextureCompress::Compress(const uint8_t* image, const int width, const int height, const int channels)
{
    std::vector<level_t> levels;
    std::vector<pixels_t> pixels;
    struct job_t { int level, row; }; // one row of blocks
    std::vector<job_t> jobs;

    pixels.emplace_back((size_t)width*height*4);
    for(size_t i=0;i<(size_t)width*height;i++)
        for(int c=0;c<4;c++)
            pixels[0][i*4 + c] = c < channels ? image[i*channels + c] : 255;
    for(int w=width,h=height;;)
    {
        level_t level;
        level.width = w;
        level.height = h;
        level.blocks.resize((size_t)((w + 3)/4)*((h + 3)/4)*16);
        for(int row=0;row<(h + 3)/4;row++)
            jobs.push_back({ (int)levels.size(), row });
        levels.push_back(std::move(level));
        if(w == 1 && h == 1)
            break;
        const int neww = std::max(1, w/2), newh = std::max(1, h/2);
        pixels.push_back(Shrink(pixels.back(), w, h, neww, newh));
        w = neww;
        h = newh;
    }

    std::atomic<size_t> next(0);
    const auto work = [&]() {
        for(size_t i=next++;i<jobs.size();i=next++)
        {
            level_t& level = levels[jobs[i].level];
            const pixels_t& source = pixels[jobs[i].level];
            const int columns = (level.width + 3)/4;
            for(int column=0;column<columns;column++)
            {
                uint8_t block[16][4];
                for(int j=0;j<16;j++) // the last pixels are repeated at the border
                {
                    const int x = std::min(column*4 + j%4, level.width - 1);
                    const int y = std::min(jobs[i].row*4 + j/4, level.height - 1);
                    memcpy(block[j], &source[((size_t)y*level.width + x)*4], 4);
                }
                CompressBlock(block, &level.blocks[((size_t)jobs[i].row*columns + column)*16]);
            }
        }
    };
    std::vector<std::thread> threads;
    const int count = std::min({ (int)std::thread::hardware_concurrency(), MAX_THREADS, width*height/16384 });
    try
    {
        for(int i=1;i<count;i++)
            threads.emplace_back(work);
    }
    catch(const std::system_error&) {} // then with fewer of them
    work();
    for(std::thread& thread : threads)
        thread.join();
    return levels;
}
