#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "game.h"
#include "item.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map_helpers.h"
#include "domains/map/mapdata.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "options_helpers.h"
#include "legacy_frontends/output.h"
#include "player_helpers.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/game/worldfactory.h"
#include "domains/items/item_display_ops.h"

static const efftype_id effect_bleed( "bleed" );
static const faction_id faction_your_followers( "your_followers" );
static const furn_str_id furn_f_chair( "f_chair" );
static const itype_id itype_rock( "rock" );
static const mod_id MOD_INFORMATION_dda( "dda" );
static const mtype_id mon_zombie( "mon_zombie" );
static const ter_str_id ter_t_grass( "t_grass" );
static const vproto_id vehicle_prototype_car( "car" );

TEST_CASE( "mod_source_display_follows_option_without_debug_mode", "[mod_source]" )
{
    const bool enabled = GENERATE( false, true );
    const override_option source_option( "SHOW_OVERMAP_MOD_SOURCE", enabled ? "true" : "false" );
    restore_on_out_of_scope restore_debug( debug_mode );
    debug_mode = GENERATE( false, true );
    CAPTURE( enabled, debug_mode );
    clear_avatar();
    clear_map();
    const mod_manager *const mman = g->runtime().worlds() != nullptr
                                    ? &g->runtime().worlds()->get_mod_manager() : nullptr;

    SECTION( "item_info_respects_both_option_and_requested_parts" ) {
        const item rock( itype_rock );
        REQUIRE_FALSE( rock.type->src.empty() );
        const std::string origin = get_origin( rock.type->src, mman );
        std::vector<iteminfo> info;
        const iteminfo_query source_query( { iteminfo_parts::BASE_MOD_SRC } );
        ccb::domains::items::basic_info( rock, info, &source_query, 1, false, &g->runtime() );
        CHECK( ( format_item_info( info, {} ).find( origin ) != std::string::npos ) == enabled );

        // Comparisons and other callers requesting only weight must not gain an origin line.
        info.clear();
        const iteminfo_query weight_query( { iteminfo_parts::BASE_WEIGHT } );
        ccb::domains::items::basic_info( rock, info, &weight_query, 1, false, &g->runtime() );
        CHECK( format_item_info( info, {} ).find( origin ) == std::string::npos );
    }

    SECTION( "monster_description_keeps_internal_ids_debug_only" ) {
        monster zombie( mon_zombie );
        zombie.bind_world( &g->runtime() );
        REQUIRE_FALSE( zombie.type->src.empty() );
        const std::vector<std::string> info = zombie.monster::extended_description();
        const std::string origin = get_origin( zombie.type->src, mman );
        CHECK( ( std::find( info.begin(), info.end(), origin ) != info.end() ) == enabled );
        const std::string internal_id = colorize( mon_zombie.str(), c_white );
        CHECK( ( std::find( info.begin(), info.end(), internal_id ) != info.end() ) == debug_mode );
    }

    SECTION( "terrain_and_furniture_descriptions" ) {
        REQUIRE_FALSE( ter_t_grass->src.empty() );
        const std::string terrain_origin = get_origin( ter_t_grass->src, mman );
        const std::vector<std::string> terrain_info = ter_t_grass->ter_t::extended_description(
                    calendar::turn, &get_avatar() );
        CHECK( ( std::find( terrain_info.begin(), terrain_info.end(), terrain_origin ) !=
                 terrain_info.end() ) == enabled );

        REQUIRE_FALSE( furn_f_chair->src.empty() );
        const std::string furniture_origin = get_origin( furn_f_chair->src, mman );
        const std::vector<std::string> furniture_info = furn_f_chair->furn_t::extended_description(
                    calendar::turn, &get_avatar() );
        CHECK( ( std::find( furniture_info.begin(), furniture_info.end(), furniture_origin ) !=
                 furniture_info.end() ) == enabled );
    }

    SECTION( "effect_description" ) {
        const effect bleeding( &effect_bleed.obj() );
        const std::vector<std::pair<efftype_id, mod_id>> source = { { effect_bleed, MOD_INFORMATION_dda } };
        CHECK( bleeding.disp_mod_source_info( mman ) == ( enabled ? get_origin( source, mman ) : "" ) );
    }

    SECTION( "vehicle_description_handles_missing_prototype" ) {
        vehicle car( vehicle_prototype_car, &g->runtime() );
        REQUIRE( car.part_count() > 0 );
        car.owner = faction_your_followers;
        const optional_vpart_position part( vpart_position( car, 0 ) );
        REQUIRE_FALSE( car.type->src.empty() );
        const std::string origin = get_origin( car.type->src, mman );
        const std::vector<std::string> info = part.extended_description();
        CHECK( ( std::find( info.begin(), info.end(), origin ) != info.end() ) == enabled );

        // Player-built vehicles do not necessarily retain a valid prototype.
        car.type = vproto_id::NULL_ID();
        const std::vector<std::string> custom_info = part.extended_description();
        REQUIRE_FALSE( custom_info.empty() );
        CHECK( custom_info.front().find( car.name ) != std::string::npos );
    }
}
