#pragma once

/**
    Lets a sound come from a direction, for somebody with headphones: it reaches
    the other ear a bit later, and the head swallows the high frequencies there.
    Sounds from behind are duller, because of the shape of the ear.
 */
class CEars
{
public:
    CEars();

    /// Start with a new sound
    void Reset();
    /// angle: 0 = front, PI/2 = right, PI = behind [rad]
    void SetAngle(const float angle);
    /// Left and right, one after the other. Only the left input is used: the sounds are mono
    void Process(float* stereo, const int frames, const int freq);

private:
    enum { HISTORY = 256 }; ///< samples, enough for the longest way around the head at 192 kHz

    struct ear_t
    {
        float gain;
        float high;     ///< gain of the high frequencies, on top of it
        float delay;    ///< in s
    };
    ear_t m_ears[2];    ///< changes smoothly ...
    ear_t m_target[2];  ///< ... to this value
    float m_low[2];     ///< low-pass filter of both ears
    float m_behind, m_newbehind; ///< 0 = front, 1 = behind
    float m_behindlow;
    float m_history[HISTORY];
    int   m_pos;
    bool  m_start;      ///< nothing to hear so far: no smooth change
};
