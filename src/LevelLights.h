#pragma once

#include <string>
#include <vector>
#include "math/vec3.h"

// Point light, e.g. a rocket, an explosion or a lamp
struct dynlight_t
{
    vec3_t pos;
    vec3_t color;  // can be larger than 1.0
    float  radius; // no light beyond this distance
};

// "lights.txt" in the folder of a level (optional). Every line is one of:
//   light x y z radius r g b
//   ambient brightness          the light map is only used as indirect light
//   fog density r g b           density per meter
//   glass texture               surfaces with this texture have no shadow
struct level_lights_t
{
    level_lights_t() : active(false), ambient(1.0f), fogdensity(0.0f) {}

    bool    active; // is there a lights.txt
    float   ambient;
    float   fogdensity;
    vec3_t  fogcolor;
    std::vector<dynlight_t> lights;
    std::vector<std::string> glass;
};
