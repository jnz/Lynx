#pragma once
#include <stdint.h>
#include <utility>
#include <vector>
#include "math/vec3.h"
#include "Weapon.h"

#define BLOOD_HIT           (4.0f) ///< size of the splatter if somebody is still alive, for weapon_t::splatter 1
#define MAX_DUST_PER_SHOT   8 ///< not every pellet of a shotgun

class CWorld;
class CStream;

/// The client tells the server about a shot, this is a part of client_input_t
struct shot_input_t
{
    uint8_t  weapon = 0; ///< weapon_type_t, 0 = there was no shot
    uint8_t  aim = 0;    ///< aim_t
    uint16_t id = 0;     ///< increased for every shot, see CShotRandom

    bool     IsShot() const { return weapon != 0; }
    void     Write(CStream* stream) const;
    bool     Read(CStream* stream); ///< false: invalid
};

/// The spread of the bullets is random, but the client and the server get the same numbers
/// for the same shot. So the client knows where its bullets go.
class CShotRandom
{
public:
    explicit CShotRandom(const uint32_t shotid);
    float    Get(); ///< 0..1
    /// Direction of the next bullet: same probability everywhere in the circle
    /// @param spread max. deviation in degree
    vec3_t   GetBulletDir(const vec3_t& dir, const vec3_t& side, const vec3_t& up, const float spread);
private:
    uint32_t m_state;
};

/// A shot of our own weapon. The client shows it at once, without the delay of the network.
/// The server calculates the same shot, and only it decides who was hit.
struct ownshot_t
{
    struct bullet_t
    {
        vec3_t end;
        std::vector<std::pair<vec3_t, vec3_t>> walls; ///< position and normal of the bullet holes
    };
    struct victim_t
    {
        int    objid;
        vec3_t pos;
        vec3_t dir;
    };
    uint8_t               weapon = 0; ///< weapon_type_t
    vec3_t                start;
    std::vector<bullet_t> bullets;
    std::vector<victim_t> victims; ///< zombies that seem to be hit, only for the blood

    /// Follow all bullets through the level
    /// @param world  with the other objects, as the player sees them
    /// @param own    object ID of the player
    void     Trace(CWorld* world, const int own, const uint32_t shotid, const vec3_t& eye,
                   const vec3_t& dir, const vec3_t& side, const vec3_t& up, const float spread);
};
