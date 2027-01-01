#include "Ears.h"
#include "math/mathconst.h"
#include <math.h>
#include <algorithm>

#define HEAD_TIME       0.000255f   // s, radius of the head / speed of sound
#define HEAD_CUTOFF     1250.0f     // Hz, the head stops what is above
#define BEHIND_CUTOFF   1000.0f     // Hz, zombies have nearly nothing above 3000
#define BEHIND_HIGH     0.35f       // this is left of the high frequencies
#define SMOOTH_TIME     0.02f       // s, when the player turns around

CEars::CEars()
{
    Reset();
}

void CEars::Reset()
{
    for(int i=0;i<2;i++)
    {
        m_ears[i] = m_target[i] = { 1.0f, 1.0f, 0.0f };
        m_low[i] = 0.0f;
    }
    m_behind = m_newbehind = m_behindlow = 0.0f;
    std::fill(m_history, m_history + HISTORY, 0.0f);
    m_pos = 0;
    m_start = true;
}

void CEars::SetAngle(const float angle)
{
    const float right = std::max(-1.0f, std::min(sinf(angle), 1.0f));
    for(int i=0;i<2;i++)
    {
        const float side = i == 0 ? -right : right; // 1 = directly at this ear, -1 = at the other one
        ear_t& ear = m_target[i];
        // The sum of both ears has the same power for every direction
        ear.gain = 0.707f*(1.0f + (side > 0.0f ? 0.27f : 0.35f)*side);
        ear.high = 1.0f + (side > 0.0f ? 0.3f : 0.8f)*side;
        ear.delay = side < 0.0f ? HEAD_TIME*(asinf(-side) - side) : 0.0f; // around the head
    }
    m_newbehind = std::max(0.0f, -cosf(angle));
}

void CEars::Process(float* stereo, const int frames, const int freq)
{
    if(m_start)
    {
        m_start = false;
        m_ears[0] = m_target[0];
        m_ears[1] = m_target[1];
        m_behind = m_newbehind;
    }
    const float smooth = 1.0f - expf(-1.0f/(SMOOTH_TIME*freq));
    const float head = 1.0f - expf(-2.0f*lynxmath::PI*HEAD_CUTOFF/freq);
    const float behind = 1.0f - expf(-2.0f*lynxmath::PI*BEHIND_CUTOFF/freq);
    for(int n=0;n<frames;n++)
    {
        float in = stereo[2*n];
        m_behind += smooth*(m_newbehind - m_behind);
        m_behindlow += behind*(in - m_behindlow);
        in += (1.0f - BEHIND_HIGH)*m_behind*(m_behindlow - in);

        m_pos = (m_pos + 1) % HISTORY;
        m_history[m_pos] = in;
        for(int i=0;i<2;i++)
        {
            ear_t& ear = m_ears[i];
            const ear_t& target = m_target[i];
            ear.gain += smooth*(target.gain - ear.gain);
            ear.high += smooth*(target.high - ear.high);
            ear.delay += smooth*(target.delay - ear.delay);

            const float delay = std::min(ear.delay*freq, HISTORY - 2.0f);
            const int whole = (int)delay;
            const float a = m_history[(m_pos - whole + HISTORY) % HISTORY];
            const float b = m_history[(m_pos - whole - 1 + HISTORY) % HISTORY];
            const float sample = a + (b - a)*(delay - whole);
            m_low[i] += head*(sample - m_low[i]);
            stereo[2*n + i] = ear.gain*(m_low[i] + ear.high*(sample - m_low[i]));
        }
    }
}
