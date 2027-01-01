#include <algorithm>
#include "Director.h"
#include "GameObj.h"

#define DIRECTOR_SPEED      0.5f    // so much counts the last wave, the rest are the waves before

void CDirector::Reset()
{
    m_health.clear();
    m_damage = 0;
    m_lost = 0.0f;
    m_mood = 0.0f;
}

void CDirector::StartWave(const std::map<int, int>& health)
{
    m_health = health;
    m_damage = 0;
}

void CDirector::Update(const std::map<int, int>& health)
{
    for(auto& player : m_health)
    {
        const auto now = health.find(player.first);
        if(now == health.end())
            continue;
        const int current = std::max(0, now->second);
        m_damage += std::max(0, player.second - current);
        player.second = current; // a medkit is no excuse for the damage before
    }
}

void CDirector::Fade(const int player, const int health)
{
    const auto iter = m_health.find(player);
    if(iter != m_health.end())
        iter->second = std::max(0, iter->second - health);
}

void CDirector::EndWave(const std::map<int, int>& health)
{
    Update(health);
    int count = 0, left = 0;
    for(const auto& player : m_health)
    {
        if(health.find(player.first) == health.end()) // has left the game
            continue;
        count++;
        left += std::min(player.second, GAME_OBJ_BASE_HEALTH);
    }
    if(count < 1)
        return;
    const float all = (float)(count*GAME_OBJ_BASE_HEALTH);
    m_lost = m_damage/all;
    // Half of the health is just right: one medkit
    const float score = 0.6f*std::max(-1.0f, 1.0f - 2.0f*m_lost) + 0.4f*(2.0f*left/all - 1.0f);
    m_mood += DIRECTOR_SPEED*(score - m_mood);
}

int CDirector::GetItems(const int normal, const float more, const float less) const
{
    if(normal < 1)
        return 0;
    return std::max(1, (int)(normal*(1.0f - m_mood*(m_mood < 0.0f ? more : less)) + 0.5f));
}
