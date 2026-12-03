#include "legacy_frontends/legacy_world_globals.h"

#include "game.h"
#include "map.h"
#include "mapbuffer.h"
#include "sim/world/world_runtime.h"
#include "worldfactory.h"

mapbuffer MAPBUFFER;
std::unique_ptr<worldfactory> world_generator;

map &reality_bubble()
{
    return *g->runtime().primary_map();
}
