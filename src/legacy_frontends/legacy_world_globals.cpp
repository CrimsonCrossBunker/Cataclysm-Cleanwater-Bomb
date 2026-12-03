#include "legacy_frontends/legacy_world_globals.h"

#include "avatar.h"
#include "character.h"
#include "clzones.h"
#include "computer.h"
#include "creature.h"
#include "game.h"
#include "item_location.h"
#include "map.h"
#include "mapbuffer.h"
#include "npc.h"
#include "overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "talker.h"
#include "vehicle.h"
#include "viewer.h"
#include "worldfactory.h"

mapbuffer MAPBUFFER;
overmapbuffer overmap_buffer;
std::unique_ptr<worldfactory> world_generator;

map &reality_bubble()
{
    return *g->runtime().primary_map();
}

map &get_map()
{
    return g->runtime().current_map();
}

viewer &get_player_view()
{
    return *g->runtime().player_view();
}

avatar &get_avatar()
{
    return g->runtime().u();
}

Character &get_player_character()
{
    return g->runtime().player();
}

std::unique_ptr<talker> get_talker_for( Creature &me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( Creature *me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( avatar &me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( avatar *me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( npc &guy )
{
    return talker::create( guy );
}

std::unique_ptr<talker> get_talker_for( npc *guy )
{
    return talker::create( guy );
}

std::unique_ptr<talker> get_talker_for( item_location &it )
{
    return talker::create( it );
}

std::unique_ptr<talker> get_talker_for( item_location *it )
{
    return talker::create( it );
}

std::unique_ptr<talker> get_talker_for( vehicle &me )
{
    return talker::create( me );
}

std::unique_ptr<const_talker> get_talker_for( const vehicle &me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( vehicle *me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( zone_data &me )
{
    return talker::create( me );
}

std::unique_ptr<const_talker> get_talker_for( const zone_data &me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( zone_data *me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( computer &me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( computer *me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( const std::vector<std::string> &topics )
{
    return talker::create( topics );
}
