#pragma once

#include <list>
#include <string>
#include <vector>
#include "Draw.h"
#include "ParticleSystem.h"

class CBSPLevel;
class CResourceManager;

/*
    Decals are stains on the level geometry: bullet holes, scorch marks and blood.
    They only exist on the client. A decal is a copy of the level triangles
    around the impact, with its own texture coordinates. This way it also fits
    on edges and curved walls.
*/
class CDecals
{
public:
    void Add(const CBSPLevel* level, const decal_t& decal);
    // A body was torn apart: blood on every wall around it, most of it in the direction of dir
    void AddSplatter(const CBSPLevel* level, const vec3_t& pos, const vec3_t& dir, const int count);
    // Draws everything, the matrix of CDraw has to be set
    void Render(const float dt, const CBSPLevel* level, CResourceManager* resman);
    // Adds the triangles of the level around pos, with texture coordinates from 0 to 1 and a random rotation
    static void Project(const CBSPLevel* level, const vec3_t& pos, const vec3_t& normal, const float size,
                        std::vector<draw_vertex_t>* vertices);

    int  GetCount() const { return (int)m_decals.size(); }

private:
    struct instance_t
    {
        int   type;
        float age;    // in [s]
        float fadein; // in [s], > 0: a fire makes it slowly black
        std::vector<draw_vertex_t> vertices;
    };

    void AddBlood(const CBSPLevel* level, const decal_t& decal);
    void AddScorch(const CBSPLevel* level, const decal_t& decal);
    void AddToWall(const CBSPLevel* level, const decal_t& decal);
    void AddInstance(const instance_t& instance);

    std::list<instance_t> m_decals; // the oldest one first
    std::string m_level; // the decals belong to this level
};
