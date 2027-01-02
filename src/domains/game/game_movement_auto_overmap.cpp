#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"

#include <array>
#include <string>
#include <vector>

#include "activities/activity_item_handling.h"
#include "activities/actor_defs_wait_service.h"
#include "activities/player_activity.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/player_session_state.h"
#include "domains/crafting/butchery.h"
#include "domains/crafting/recipe_tracking.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/game/sim_world.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/pickup.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/weather.h"
#include "item.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_riding( "riding" );
static const ter_str_id ter_t_rock( "t_rock" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );

namespace
{

enum class auto_pulp_area : int { center, adjacent };
enum class auto_pulp_type : int { butcher_quick, pulp, pulp_or_dismember };
enum class auto_pulp_who : int { all, zombies };

struct auto_pulp_mode {
    const char *name;
    auto_pulp_area area;
    auto_pulp_type type;
    auto_pulp_who who;
};

void dispatch_corpse_auto_action( ccb::sim::WorldRuntime &world, Character &u,
                                  std::vector<item_location> &corpses,
                                  const auto_pulp_type type )
{
    if( type == auto_pulp_type::butcher_quick ) {
        std::vector<butchery_data> butchery_list;
        butchery_list.reserve( corpses.size() );
        for( item_location &corpse : corpses ) {
            butchery_list.emplace_back( corpse, butcher_type::QUICK );
        }
        if( !butchery_list.empty() ) {
            u.assign_activity( butchery_activity_actor( butchery_list ) );
        }
        return;
    }
    if( type == auto_pulp_type::pulp ) {
        u.assign_activity( pulp_activity_actor( corpses ) );
        return;
    }
    std::vector<item_location> to_be_pulped;
    std::vector<butchery_data> to_be_butchered;
    to_be_pulped.reserve( corpses.size() );
    to_be_butchered.reserve( corpses.size() );
    for( item_location &loc : corpses ) {
        if( ccb::domains::game::can_pulp_corpse(
                world, u, *ccb::domains::items::get_mtype( *loc.get_item() ) ) ) {
            to_be_pulped.emplace_back( loc );
        } else {
            to_be_butchered.emplace_back( loc, butcher_type::DISMEMBER );
        }
    }
    if( !to_be_butchered.empty() ) {
        u.assign_activity( player_activity( butchery_activity_actor( to_be_butchered ) ) );
    }
    if( !to_be_pulped.empty() ) {
        u.assign_activity( player_activity( pulp_activity_actor( to_be_pulped ) ) );
    }
}

void autopulp_or_butcher( Character &u )
{
    ccb::sim::WorldRuntime *const world = u.world();
    const std::string pulp_butcher = options_manager::get_option<std::string>(
                                         world != nullptr ? world->options() : nullptr,
                                         "AUTO_PULP_BUTCHER" );
    if( pulp_butcher == "off" || world == nullptr ) {
        return;
    }
    static constexpr std::array<auto_pulp_mode, 9> modes = { {
            { "butcher", auto_pulp_area::center, auto_pulp_type::butcher_quick, auto_pulp_who::all },
            { "pulp", auto_pulp_area::center, auto_pulp_type::pulp, auto_pulp_who::all },
            { "pulp_adjacent", auto_pulp_area::adjacent, auto_pulp_type::pulp, auto_pulp_who::all },
            { "pulp_zombie_only", auto_pulp_area::center, auto_pulp_type::pulp, auto_pulp_who::zombies },
            { "pulp_adjacent_zombie_only", auto_pulp_area::adjacent, auto_pulp_type::pulp, auto_pulp_who::zombies },
            { "pulp_or_dismember", auto_pulp_area::center, auto_pulp_type::pulp_or_dismember, auto_pulp_who::all },
            { "pulp_or_dismember_adjacent", auto_pulp_area::adjacent, auto_pulp_type::pulp_or_dismember, auto_pulp_who::all },
            { "pulp_or_dismember_zombies_only", auto_pulp_area::center, auto_pulp_type::pulp_or_dismember, auto_pulp_who::zombies },
            { "pulp_or_dismember_zombies_only_adjacent", auto_pulp_area::adjacent, auto_pulp_type::pulp_or_dismember, auto_pulp_who::zombies },
        }
    };

    map &here = world->active_map_context() != nullptr ? world->current_map() : *world->primary_map();
    auto_pulp_area area{};
    auto_pulp_type type{};
    auto_pulp_who who{};
    for( const auto_pulp_mode &m : modes ) {
        if( pulp_butcher == m.name ) {
            area = m.area;
            type = m.type;
            who = m.who;
            break;
        }
    }

    std::vector<tripoint_bub_ms> target;
    if( area == auto_pulp_area::center ) {
        target.push_back( u.pos_bub() );
    } else {
        target.reserve( eight_horizontal_neighbors.size() );
        for( const tripoint &dir : eight_horizontal_neighbors ) {
            target.emplace_back( u.pos_bub() + dir );
        }
    }

    std::vector<item_location> corpses;
    for( const tripoint_bub_ms &pos : target ) {
        for( item &it : here.i_at( pos ) ) {
            if( !ccb::domains::items::can_revive( it ) ) {
                continue;
            }
            if( who == auto_pulp_who::zombies &&
                !ccb::domains::items::get_mtype( it )->has_flag( mon_flag_REVIVES ) ) {
                continue;
            }
            corpses.emplace_back( map_cursor( here, pos ), &it );
        }
    }
    if( !corpses.empty() ) {
        dispatch_corpse_auto_action( *world, u, corpses, type );
    }
}

void run_auto_forage( map &here, Character &who )
{
    static constexpr std::array<direction, 8> adjacentDir = {
        direction::NORTH, direction::NORTHEAST, direction::EAST, direction::SOUTHEAST,
        direction::SOUTH, direction::SOUTHWEST, direction::WEST, direction::NORTHWEST
    };
    const ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
    const std::string forage_type = options_manager::get_option<std::string>(
                                        world != nullptr ? world->options() : nullptr,
                                        "AUTO_FORAGING" );
    if( forage_type == "off" ) {
        return;
    }
    const bool forage_everything = forage_type == "all";
    const bool forage_bushes = forage_everything || forage_type == "bushes";
    const bool forage_trees = forage_everything || forage_type == "trees";
    const bool forage_crops = forage_everything || forage_type == "crops";
    for( const direction &elem : adjacentDir ) {
        const tripoint_bub_ms pos = who.pos_bub() + displace_XY( elem );
        const ter_t &xter_t = *here.ter( pos );
        const furn_t &xfurn_t = *here.furn( pos );
        if( !xter_t.can_examine( here, pos ) && !xfurn_t.can_examine( here, pos ) ) {
            continue;
        }
        if( ( forage_bushes && xter_t.has_examine( iexamine::shrub_marloss ) ) ||
            ( forage_bushes && xter_t.has_examine( iexamine::shrub_wildveggies ) ) ||
            ( forage_bushes && xter_t.has_examine( iexamine::harvest_ter_nectar ) ) ||
            ( forage_trees && xter_t.has_examine( iexamine::tree_marloss ) ) ||
            ( forage_trees && xter_t.has_examine( iexamine::harvest_ter ) ) ||
            ( forage_trees && xter_t.has_examine( iexamine::harvest_ter_nectar ) ) ||
            ( forage_crops && xter_t.has_examine( iexamine::harvest_plant_ex ) ) ) {
            xter_t.examine( who, pos );
        } else if( ( forage_everything && xfurn_t.has_examine( iexamine::harvest_furn ) ) ||
                   ( forage_everything && xfurn_t.has_examine( iexamine::harvest_furn_nectar ) ) ||
                   ( forage_crops && xfurn_t.has_examine( iexamine::harvest_plant_ex ) ) ) {
            xfurn_t.examine( who, pos );
        }
    }
}

} // namespace

namespace ccb::internal::game_split
{

void run_place_character_auto_actions( ccb::sim::WorldRuntime &wr, map &here, Character &who,
                                       const bool quick )
{
    ccb::sim::SimWorld &sw = sim_world_ref( wr );
    const character_action_guard lifetime( who );
    if( &who != &sw.u || quick || who.is_mounted() || !lifetime ) {
        return;
    }
    if( options_manager::get_option<bool>( wr.options(), "AUTO_FEATURES" ) &&
        sw.mostseen == 0 ) {
        run_auto_forage( here, who );
        if( !lifetime ) {
            return;
        }
        autopulp_or_butcher( who );
    }
    if( !lifetime || who.is_hauling() ) {
        return;
    }
    const monster_visible_info *const mvi = who.get_mon_visible_ptr();
    const bool danger_nearby = mvi != nullptr && mvi->has_dangerous_creature_in_proximity;
    const bool global_auto_pickup =
        options_manager::get_option<bool>( wr.options(), "AUTO_PICKUP" );
    const bool allow_global =
        global_auto_pickup &&
        ( !options_manager::get_option<bool>( wr.options(), "AUTO_PICKUP_SAFEMODE" ) ||
          !danger_nearby );
    const bool allow_tracked =
        !danger_nearby && ccb::domains::crafting::has_autopickup_tracked_recipes( who );
    if( !( allow_global || allow_tracked ) ) {
        return;
    }
    const bool check_adjacent =
        allow_global && options_manager::get_option<bool>( wr.options(), "AUTO_PICKUP_ADJACENT" );
    if( here.has_items( who.pos_bub() ) || check_adjacent ) {
        Pickup::autopickup( wr, who.pos_bub(), allow_global );
    }
}

} // namespace ccb::internal::game_split

namespace ccb::domains::game
{

void place_player_overmap( ccb::sim::WorldRuntime &wr, const tripoint_abs_omt &om_dest,
                           bool move_player, bool debug_landing )
{
    const bool atlas = north_america::elevation_active( &wr );
    if( atlas &&
        !north_america::within_altitude_limits( north_america::altitude_at( &wr, om_dest ) ) ) {
        ccb::sim::messages::push(
            &wr, m_bad, _( "The destination is outside the supported elevation range." ) );
        return;
    }
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    if( sw.u.is_mounted() ) {
        sw.u.remove_effect( effect_riding );
        sw.u.body_state().mounted_creature->remove_effect( effect_ridden );
        sw.u.body_state().mounted_creature = nullptr;
    }
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool hosting = hooks != nullptr && hooks->is_hosting( wr ) &&
                         here.is_reality_bubble();
    if( hosting ) {
        hooks->refresh_resident_regions( wr, true );
    }
    if( !hosting || !hooks->has_regions( wr ) ) {
        unload_npcs( wr );
        for( monster &critter : all_monsters( wr ) ) {
            despawn_monster( wr, critter );
        }
    }
    if( sw.u.body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( here, sw.u.pos_bub() );
    }
    for( int z = here.min_z(); z <= here.max_z(); z++ ) {
        ccb::domains::maps::clear_vehicle_list( here, z );
    }
    ccb::domains::maps::rebuild_vehicle_level_caches( here );
    here.access_cache( here.get_abs_sub().z() ).map_memory_cache_dec.reset();
    here.access_cache( here.get_abs_sub().z() ).map_memory_cache_ter.reset();
    here.access_cache( here.get_abs_sub().z() ).map_memory_cache_itm.reset();
    ccb::sim::session::ScopedLoadingProgress loading_guard( "Loading area...", 0, MAPSIZE );
    const tripoint_abs_sm map_sm_pos = project_to<coords::sm>( om_dest ) - point( HALF_MAPSIZE,
                                       HALF_MAPSIZE );
    const tripoint_bub_ms previous_local_pos( sw.u.pos_bub().xy(), map_sm_pos.z() );
    load_map( wr, map_sm_pos );
    const tripoint_bub_ms player_pos = atlas && debug_landing ?
                                       here.get_bub( project_to<coords::ms>( om_dest ) + point( SEEX, SEEY ) ) :
                                       previous_local_pos;
    if( move_player ) {
        sw.u.setpos( here, player_pos, false );
    }
    if( hosting ) {
        unload_creatures_outside_resident_maps( wr );
    }
    load_npcs( wr );
    if( hosting ) {
        hooks->spawn_monsters_with_regions( wr, here );
    } else {
        here.spawn_monsters( true );
    }
    if( move_player ) {
        if( debug_landing && atlas && om_dest.z() < -OVERMAP_DEPTH &&
            here.ter( player_pos ) == ter_t_rock.id() ) {
            here.ter_set( player_pos, ter_t_rock_floor.id() );
        }
        if( debug_landing ) {
            if( const shared_ptr_fast<monster> blocker = sw.critter_tracker->find( here.get_abs(
                        player_pos ) ) ) {
                remove_zombie( wr, *blocker );
            }
        }
        place_player( wr, player_pos );
    }
    update_overmap_seen( wr );
    sw.weather.set_nextweather( calendar::now( wr ) );
}

} // namespace ccb::domains::game
