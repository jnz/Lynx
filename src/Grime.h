#pragma once

#include <string>
#include <vector>
#include "Draw.h"

class CBSPLevel;
class CResourceManager;
struct CFrustum;

/*
    Traces of the time before the zombies: cracks, dirty water, old blood and
    posters on the walls and floors of the level. The places are random, but
    always the same for a level, so nothing has to be stored or sent.
*/
class CGrime
{
public:
    enum type_t { CRACK = 0, STREAK, STAIN, BLOOD, POSTER };

    struct spot_t
    {
        type_t type;
        vec3_t pos, normal;
        float  radius;
        std::vector<draw_vertex_t> vertices; // triangles
    };

    void Create(const CBSPLevel* level);
    // The matrix of CDraw has to be set
    void Render(const CBSPLevel* level, const CFrustum& frustum, const vec3_t& campos, CResourceManager* resman);

    const std::vector<spot_t>& GetSpots() const { return m_spots; }

private:
    struct wall_t
    {
        vec3_t v[3];
        vec3_t normal;
        float  area; // of this one and all before
    };
    bool IsWall(const vec3_t& pos, const vec3_t& normal) const; // and not a window
    // axis: right, up and normal. false: there is not enough space
    bool Add(const CBSPLevel* level, const type_t type, const int picture, const vec3_t& pos, const vec3_t axis[3],
             const float width, const float height, const float alpha);

    std::vector<wall_t> m_walls; // only used by Create
    std::vector<spot_t> m_spots;
    std::string m_level; // the spots belong to this level
};
