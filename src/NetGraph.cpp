#include "lynx.h"
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <GL/glew.h>
#include "Client.h"
#include "Draw.h"
#include "Font.h"
#include "NetGraph.h"
#include "Renderer.h"

#define WARMUP_TIME     2000    // ms after the start of a level, the first frames are always slow
#define LOW_VRAM        300     // MB

CNetGraph::CNetGraph()
{
    m_start = m_last = 0;
    m_frames = m_fps = 0;
    m_longest = m_frametime = 0;
    m_lagsum = m_sizesum = 0;
    m_samples = 0;
    m_lag = m_size = 0;
    m_objects = m_newobjects = 0;
    m_playing = false;
    m_playstart = m_worst = 0;
    std::fill(m_recent, m_recent + HISTORY, 0);
    m_second = 0;
    m_vramused = m_vramfree = -1;
}

uint32_t CNetGraph::GetWorstRecent() const
{
    return *std::max_element(m_recent, m_recent + HISTORY);
}

bool CNetGraph::GetVideoMemory(int* used, int* available)
{
    *used = *available = -1;
    GLint total = 0, current[4] = {}; // in KB
    if(GLEW_NVX_gpu_memory_info) // NVIDIA, and Mesa
    {
        glGetIntegerv(GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX, &total);
        glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, current);
        if(total > 0 && current[0] > 0 && current[0] <= total)
        {
            *used = (total - current[0])/1024;
            *available = current[0]/1024;
            return true;
        }
    }
    if(GLEW_ATI_meminfo) // AMD, only the free memory
    {
        glGetIntegerv(GL_TEXTURE_FREE_MEMORY_ATI, current);
        if(current[0] > 0)
        {
            *available = current[0]/1024;
            return true;
        }
    }
    return false;
}

void CNetGraph::Update(const uint32_t ticks, const bool playing, const CClient* client, CWorldClient* world)
{
    if(client && world && !client->GetNetStats().GetSnapshots().empty())
    {
        m_lagsum += client->GetNetStats().m_lagcompensation;
        m_sizesum += client->GetNetStats().GetSnapshots().back().size;
        if(m_samples == 0) // once per second is enough
            m_newobjects = client->GetNetStats().GetSnapshots().back().objects;
        m_samples++;
    }
    const uint32_t frame = m_last != 0 ? ticks - m_last : 0;
    m_longest = std::max(m_longest, frame);
    if(playing && !m_playing) // a new level
    {
        m_playstart = ticks;
        m_worst = 0;
        std::fill(m_recent, m_recent + HISTORY, 0);
    }
    else if(playing && ticks - m_playstart > WARMUP_TIME)
    {
        m_worst = std::max(m_worst, frame);
        m_recent[m_second] = std::max(m_recent[m_second], frame);
    }
    m_playing = playing;
    m_last = ticks;
    m_frames++;
    if(ticks - m_start < 1000)
        return;
    m_fps = (int)(1000.0f*m_frames/(ticks - m_start) + 0.5f);
    m_frametime = m_longest;
    if(m_samples > 0)
    {
        m_lag = (uint32_t)(m_lagsum/m_samples);
        m_size = (uint32_t)(m_sizesum/m_samples);
        m_objects = m_newobjects;
    }
    m_lagsum = m_sizesum = 0;
    m_samples = 0;
    m_start = ticks;
    m_frames = 0;
    m_longest = 0;
    m_second = (m_second + 1)%HISTORY;
    m_recent[m_second] = 0;
    if(CLynx::cfg.GetVarAsInt("showfps", 0) || CLynx::cfg.GetVarAsInt("netgraph", 0))
        GetVideoMemory(&m_vramused, &m_vramfree);
}

static void AddBar(const float x, const float y, const float width, const float height,
                   const vec3_t& color, const float alpha)
{
    const draw_vertex_t quad[4] = {
        { vec3_t(x,         y + height, 0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} },
        { vec3_t(x + width, y + height, 0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} },
        { vec3_t(x + width, y,          0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} },
        { vec3_t(x,         y,          0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} } };
    CDraw::AddQuad(quad);
}

void CNetGraph::Render(const CFont& font, const int width, const int height, const CClient* client, CWorldClient* world,
                       const CRenderer* renderer) const
{
    const bool netgraph = CLynx::cfg.GetVarAsInt("netgraph", 0) != 0 && client && world;
    const bool showfps = netgraph || CLynx::cfg.GetVarAsInt("showfps", 0) != 0;
    if(!showfps)
        return;

    const float size = std::max(14.0f, floorf(height/40.0f));
    const float right = width - 0.6f*size;
    const vec3_t white(1.0f, 1.0f, 1.0f), yellow(1.0f, 0.8f, 0.2f), red(1.0f, 0.3f, 0.22f), blue(0.35f, 0.65f, 0.95f);
    float y = 0.4f*size;

    matrix_t projection;
    projection.Ortho(0.0f, (float)width, (float)height, 0.0f, 0.0f, 1.0f);
    CDraw::SetMatrix(projection);
    glDisable(GL_DEPTH_TEST);

    const auto print = [&](const vec3_t& color, const char* text) {
        font.DrawGL(right - font.GetWidth(text, size), y, size, text, color);
        y += 1.1f*size;
    };
    char text[256];
    if(showfps)
    {
        snprintf(text, sizeof(text), "%i FPS, max. %u ms", m_fps, m_frametime);
        print(m_fps < 50 ? yellow : white, text);
        if(m_playing && m_worst > 0)
        {
            const auto fps = [](const uint32_t ms) { return (int)(1000.0f/std::max(ms, 1u) + 0.5f); };
            const uint32_t recent = GetWorstRecent();
            snprintf(text, sizeof(text), "Worst: %i FPS (%u ms), last %i s: %i FPS",
                     fps(m_worst), m_worst, HISTORY, fps(recent > 0 ? recent : m_worst));
            print(fps(recent) < 30 ? red : fps(recent) < 50 ? yellow : white, text);
        }
        if(m_vramfree >= 0)
        {
            if(m_vramused >= 0)
                snprintf(text, sizeof(text), "VRAM: %.1f GB used, %.1f GB free", m_vramused/1024.0f, m_vramfree/1024.0f);
            else
                snprintf(text, sizeof(text), "VRAM: %.1f GB free", m_vramfree/1024.0f);
            print(m_vramfree < LOW_VRAM ? yellow : white, text);
        }
    }
    if(netgraph)
    {
        const CNetStats& stats = client->GetNetStats();
        const auto& snapshots = stats.GetSnapshots();
        const float loss = 100.0f*stats.GetLoss();
        const uint32_t ping = client->GetPing();
        snprintf(text, sizeof(text), "Ping %u ms (+/- %u)", ping, client->GetPingVariance());
        print(ping > 200 ? red : ping > 100 ? yellow : white, text);
        snprintf(text, sizeof(text), "Loss: in %.0f %%, out %i %%", loss, stats.m_lossout);
        print(loss > 5.0f || stats.m_lossout > 5 ? red : loss > 0.0f || stats.m_lossout > 0 ? yellow : white, text);
        snprintf(text, sizeof(text), "In %.1f KB/s, %.0f packets/s", stats.m_kbin, stats.m_packetsin);
        print(white, text);
        snprintf(text, sizeof(text), "Out %.1f KB/s, %.0f packets/s", stats.m_kbout, stats.m_packetsout);
        print(white, text);
        if(!snapshots.empty())
        {
            snprintf(text, sizeof(text), "Snapshot: %u bytes, %i objects", m_size, m_objects);
            print(white, text);
        }
        const uint32_t delay = world->GetRenderDelay();
        snprintf(text, sizeof(text), "Interpolation %u ms", delay);
        print(white, text);
        if(m_lag > delay)
            snprintf(text, sizeof(text), "Lag compensation %u ms (%u + %u)", m_lag, delay, m_lag - delay);
        else
            snprintf(text, sizeof(text), "Lag compensation %u ms", m_lag);
        print(white, text);

        const vec3_t pos = world->GetLocalController()->GetOrigin();
        snprintf(text, sizeof(text), "Position %.1f %.1f %.1f, view %.0f %.0f", pos.x, pos.y, pos.z, client->GetLon(), client->GetLat());
        print(white, text);
        if(CLynx::cfg.GetVarAsInt("netgraph", 0) > 1 && renderer)
        {
            const CObj* player = world->GetLocalController();
            const vec3_t vel = player->GetVel();
            snprintf(text, sizeof(text), "Speed %.1f, vertical %.1f, %s", vec3_t(vel.x, 0.0f, vel.z).Abs(), vel.y,
                     player->locGetIsOnGround() ? "on the ground" : "in the air");
            print(white, text);
            int alive = 0, bodies = 0, items = 0, others = 0; // the client does not know more about them
            for(OBJITER iter=world->ObjBegin();iter!=world->ObjEnd();++iter)
            {
                const CObj* obj = (*iter).second;
                if(obj->GetFlags() & OBJ_FLAGS_ITEM)
                    items++;
                else if(!obj->GetMesh() || (obj->GetFlags() & OBJ_FLAGS_GHOST))
                    others++;
                else if(obj->GetFlags() & OBJ_FLAGS_BODY)
                    bodies++;
                else
                    alive++;
            }
            snprintf(text, sizeof(text), "Objects: %i alive, %i bodies, %i items, %i others", alive, bodies, items, others);
            print(white, text);
            const render_stats_t& stats = renderer->GetStats();
            snprintf(text, sizeof(text), "Level: %u of %u blocks, %uk of %uk triangles, %u calls", stats.level.chunks,
                     world->GetBSP()->GetChunkCount(), stats.level.triangles/1000, world->GetBSP()->GetTriangleCount()/1000, stats.level.calls);
            print(white, text);
            snprintf(text, sizeof(text), "Shadows: %i lights, %i new, %uk triangles, %u calls", stats.lights,
                     stats.shadowmaps, stats.shadows.triangles/1000, stats.shadows.calls);
            print(white, text);
            snprintf(text, sizeof(text), "Renderer: %.1f ms (CPU)", stats.time);
            print(white, text);
        }

        // The size of the last snapshots. Red: lost, yellow: late
        const float barwidth = std::max(2.0f, floorf(size/8.0f)), graphheight = 3.0f*size;
        const float left = right - NETSTATS_HISTORY*barwidth;
        uint32_t largest = 1000;
        for(const auto& snapshot : snapshots)
            largest = std::max(largest, snapshot.size);
        AddBar(left, y, NETSTATS_HISTORY*barwidth, graphheight, vec3_t(0.0f, 0.0f, 0.0f), 0.5f);
        float x = right - snapshots.size()*barwidth;
        for(const auto& snapshot : snapshots)
        {
            const bool lost = snapshot.size == 0;
            const float h = lost ? graphheight : std::max(1.0f, graphheight*snapshot.size/largest);
            AddBar(x, y + graphheight - h, barwidth, h, lost ? red : snapshot.gap > 100 ? yellow : blue, 0.85f);
            x += barwidth;
        }
        CDraw::Flush(0);
        y += graphheight + 0.1f*size;
        snprintf(text, sizeof(text), "max. %u bytes", largest);
        print(white, text);
    }
    glEnable(GL_DEPTH_TEST);
}
