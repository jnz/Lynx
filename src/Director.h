#pragma once
#include <map>

/// Keeps the game between too easy and too hard. After every wave it looks at how the players
/// are doing. Are they in trouble, they find more in the pause and the next zombies are weaker.
/// If everything is easy for them, it is the other way round. The size of a wave does not change.
class CDirector
{
public:
    CDirector() { Reset(); }
    void    Reset(); ///< a new game

    /// health: object ID and health of every player. Who comes later does not count in this wave
    void    StartWave(const std::map<int, int>& health);
    /// Call this all the time during a wave
    void    Update(const std::map<int, int>& health);
    /// The painkillers of a player get weaker: this is not damage. Call it before Update
    void    Fade(const int player, const int health);
    /// Before the dead players are back
    void    EndWave(const std::map<int, int>& health);

    /// -1: they nearly lose, 0: just right, 1: too easy
    float   GetMood() const { return m_mood; }
    /// Part of their health that the players have lost in the last wave. Can be more than 1, because of medkits
    float   GetLost() const { return m_lost; }

    /// Number of things to find in the pause. normal: without the director. At least one, if normal is not 0
    /// @param more  so many times more if the mood is -1, e.g. 1 = twice as much
    /// @param less  so much less if the mood is 1, e.g. 0.5 = half of it
    int     GetItems(const int normal, const float more, const float less) const;

private:
    std::map<int, int> m_health; ///< players of this wave: object ID, last health
    int     m_damage; ///< of all players in this wave
    float   m_lost;
    float   m_mood;
};
