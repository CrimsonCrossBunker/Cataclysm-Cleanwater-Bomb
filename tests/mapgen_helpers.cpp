#include "mapgen_helpers.h"

#include <map>
#include <memory>
#include <string>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "game.h"
#include "domains/map/map.h"
#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_functions.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/weighted_list.h"

static const oter_str_id oter_field( "field" );

void common_mapgen_prep( tripoint_abs_omt const &pos, fprep_t const &prep )
{
    if( prep ) {
        tinymap tm( &g->runtime() );
        tm.load( pos, true );
        prep( *tm.cast_to_map() );
    }
}

void manual_update_mapgen( tripoint_abs_omt const &pos, update_mapgen_id const &id )
{
    // make sure we don't rotate the update
    overmap_buffer.ter_set( pos, oter_field.id() );
    run_mapgen_update_func( id, pos, {}, nullptr, false );
}

void manual_nested_mapgen( tripoint_abs_omt const &pos, nested_mapgen_id const &id )
{
    tinymap tm( &g->runtime() );
    tm.load( pos, true );
    mapgendata md( pos, *tm.cast_to_map(), 0.0f, calendar::turn, nullptr );
    const auto &ptr = nested_mapgens[id].funcs().pick( rng_bits() );
    ( *ptr )->nest( md, tripoint_rel_ms::zero, "test" );
}
