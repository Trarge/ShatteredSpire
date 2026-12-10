#ifndef MAP_GENERATOR_H
#define MAP_GENERATOR_H

#include "Map/Map.h"

class MapGenerator
{
public:
    static MapGraph generate(std::uint32_t runSeed, const MapConfig& config = {});
};

#endif // MAP_GENERATOR_H
