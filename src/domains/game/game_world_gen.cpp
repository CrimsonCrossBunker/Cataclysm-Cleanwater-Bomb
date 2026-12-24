#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_session_state.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "domains/systems/achievement.h"
#include "activities/activity_item_handling.h"
#include "domains/systems/auto_note.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/debug_menu.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/systems/game_constants.h"
#include "domains/game/gamemode.h"
#include "domains/map/gates.h"
#include "domains/systems/get_version.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/combat/kill_statistics.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monexamine.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/map/power_network.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "domains/systems/safemode_ui.h"
#include "domains/systems/scenario.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/stats_tracker.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/game/sim_world.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const dimension_id dimension_world_default( "default" );
static const efftype_id effect_pet( "pet" );
static const mongroup_id GROUP_BLACK_ROAD( "GROUP_BLACK_ROAD" );
static const overmap_special_id overmap_special_world( "world" );

namespace
{

tripoint_abs_omt find_starting_omt(
    Character &u, const start_location &start_loc, overmapbuffer &omb, mapbuffer &mb,
    std::unordered_map<std::string, std::string> &associated_parameters )
{
    tripoint_abs_omt omtstart = tripoint_abs_omt::invalid;
    if( u.world() != nullptr && u.world()->mp_hooks() != nullptr &&
        u.world()->mp_hooks()->is_client_mode( *u.world() ) ) {
        const ccb::protocol::world_coord wc =
            u.world()->mp_hooks()->mp_client_spawn_omt( *u.world() );
        omtstart = tripoint_abs_omt( wc.x, wc.y, wc.z );
    }
    const bool select_starting_city = options_manager::get_option<bool>(
                                          u.world() != nullptr ? u.world()->options() : nullptr, "SELECT_STARTING_CITY" );
    do {
        if( !omtstart.is_invalid() ) {
            break;
        }
        if( select_starting_city && !north_america::active( u.world() ) && !city::get_all().empty() ) {
            if( !u.identity().starting_city.has_value() ) {
                u.identity().starting_city = random_entry( u.world(),  city::get_all() );
                u.identity().world_origin = u.identity().starting_city->pos_om;
            }
            auto ret = u.identity().start_outskirts ?
                       start_loc.find_player_initial_location( u.world(),
                               u.identity().starting_city->pos_om, true ) :
                       start_loc.find_player_initial_location( u.world(), *u.identity().starting_city );
            omtstart = ret.first;
            associated_parameters = ret.second;
        } else {
            auto ret = start_loc.find_player_initial_location(
                           u.world(),
                           u.identity().world_origin.value_or( point_abs_om() ),
                           u.identity().start_outskirts );
            omtstart = ret.first;
            associated_parameters = ret.second;
        }
        if( omtstart.is_invalid() ) {
            mb.clear();
            omb.clear();
            omb.init_region_layout();

            if( !ccb::sim::prompts::confirm_gameplay_yn(
                    "game::start_game_retry_loc",
                    _( "Try again?\n\nIt may require several attempts until the game finds a valid starting location." ) ) ) {
                return tripoint_abs_omt::invalid;
            }
        }
    } while( omtstart.is_invalid() );

    return omtstart;
}

bool prepare_starting_map_and_player(
    ccb::sim::WorldRuntime &wr, const start_location &start_loc, const tripoint_abs_omt &omtstart,
    const std::unordered_map<std::string, std::string> &associated_parameters, overmapbuffer &omb )
{
    ccb::sim::SimWorld &world = ccb::internal::game_split::sim_world_ref( wr );
    // Set parameter(s) if specified in chosen start_loc
    start_loc.set_parameters( omb, omtstart, associated_parameters );

    start_loc.prepare_map( &wr, omtstart );

    if( world.scen->has_map_extra() ) {
        // Map extras can add monster spawn points and similar and should be done before the main
        // map is loaded.
        start_loc.add_map_extra( &wr, omtstart, world.scen->get_map_extra() );
    }

    tripoint_abs_sm lev = project_to<coords::sm>( omtstart );
    // The player is centered in the map, but lev[xyz] refers to the top left point of the map
    lev -= point( HALF_MAPSIZE, HALF_MAPSIZE );
    ccb::domains::game::load_map( wr, lev, /*pump_events=*/true );

    start_loc.place_player( world.u, omtstart );
    WORLD *cur = wr.current_world();
    if( !world.weather.climate_origin && cur != nullptr && cur->world_saves.empty() ) {
        world.weather.climate_origin = world.u.pos_abs().xy();
    }
    world.weather.update_solar_location();
    // Set spawn location for starting items (maps need it to be readable)
    const tripoint_abs_ms player_pos = world.u.pos_abs();
    world.u.visit_items( [&player_pos]( item * it, item * ) {
        ccb::domains::items::preserve_location( *( it ), player_pos );
        return VisitResponse::NEXT;
    } );
    map &here = world.m;
    int level = here.get_abs_sub().z();
    // Rebuild map cache because we want visibility cache to avoid spawning monsters in sight
    here.invalidate_map_cache( level );
    ccb::domains::maps::build_map_cache( here, level );
    // Start the overmap with out immediate neighborhood visible, this needs to be after place_player
    const bool atlas_start = north_america::active( &wr );
    const auto reveal_start = [atlas_start, &omb]( const tripoint_abs_omt & center, int radius ) {
        omb.reveal( center, radius, []( const oter_id & ) {
            return true;
        }, atlas_start );
    };
    reveal_start( tripoint_abs_omt( world.u.pos_abs_omt().xy(), 0 ),
                  wr.scenario()->get_distance_initial_visibility() );

    const int city_size = omb.get_settings( world.u.pos_abs_omt() ).get_settings_city().city_size;
    if( wr.scenario()->get_reveal_locale() && city_size > 0 ) {
        city_reference nearest_city = omb.closest_city( here.get_abs_sub() );
        const tripoint_abs_omt city_center_omt = project_to<coords::omt>( nearest_city.abs_sm_pos );
        // Very necessary little hack: We look for roads around our start, and path from the closest. Because the most common start(evac shelter) cannot be pathed through...
        const tripoint_abs_omt nearest_road = omb.find_closest( omtstart, "road", 3, false,
                                              ot_match_type::type, atlas_start );
        // Reveal route to closest city and a 3 tile radius around the route
        omb.reveal_route( nearest_road, city_center_omt, 3, false, atlas_start );
        // Reveal destination city (scaling with city size setting)
        reveal_start( city_center_omt, city_size );
    }

    world.u.set_moves( 0 );
    if( !world.u.process_turn() ) { // process_turn adds the initial move points
        return false;
    }
    world.u.set_stamina( world.u.get_stamina_max() );
    world.weather.temperature = SPRING_TEMPERATURE;
    world.weather.update_weather();
    world.u.body_state().next_climate_control_check =
        calendar::before_time_starts; // Force recheck at startup
    world.u.body_state().last_climate_control_ret = false;

    //Reset character safe mode/pickup rules
    get_auto_pickup().clear_character_rules();
    get_safemode( wr ).clear_character_rules();
    get_auto_notes_settings().clear();
    get_auto_notes_settings().default_initialize();
    return true;
}

void spawn_starting_monsters( ccb::sim::WorldRuntime &wr, map &here,
                              const start_location &start_loc, const tripoint_abs_omt &omtstart )
{
    ccb::sim::SimWorld &world = ccb::internal::game_split::sim_world_ref( wr );
    // Spawn the monsters
    // Surrounded start ones
    std::vector<std::pair<mongroup_id, float>> surround_groups =
            wr.scenario()->surround_groups();
    const bool surrounded_start_scenario = !surround_groups.empty();
    const bool surrounded_start_options = options_manager::get_option<bool>
                                          ( wr.options(), "BLACK_ROAD" );
    if( surrounded_start_options && !surrounded_start_scenario ) {
        surround_groups.emplace_back( GROUP_BLACK_ROAD, 70.0f );
    }
    const bool spawn_near = surrounded_start_options || surrounded_start_scenario;
    if( spawn_near ) {
        for( const std::pair<mongroup_id, float> &sg : surround_groups ) {
            start_loc.surround_with_monsters( omtstart, sg.first, sg.second, &wr );
        }
    }

    here.spawn_monsters( !spawn_near ); // Static monsters

    // Make sure that no monsters are near the player
    // This can happen in lab starts
    if( !spawn_near ) {
        for( monster &critter : ccb::domains::game::all_monsters( wr ) ) {
            if( rl_dist( critter.pos_bub(), world.u.pos_bub() ) <= 5 ||
                here.clear_path( critter.pos_bub(), world.u.pos_bub(), 40, 1, 100 ) ) {
                ccb::domains::game::remove_zombie( wr, critter );
            }
        }
    }
}

namespace
{
void place_heli_crash_start( ccb::sim::SimWorld &world, map &here, const start_location &start_loc )
{
    start_loc.handle_heli_crash( world.u );
    for( wrapped_vehicle &v : here.get_vehicles() ) {
        if( v.v->type.str().find( "helicopter" ) == std::string::npos ) {
            continue;
        }
        bool placed = false;
        for( const vpart_reference &vp : v.v->get_any_parts( VPFLAG_CONTROLS ) ) {
            world.u.setpos( vp.pos_abs() );
            for( const int sp : v.v->parts_at_relative( vp.mount_pos3(), true ) ) {
                vpart_reference( *v.v, sp ).items().clear();
            }
            if( auto mons = world.critter_tracker->find( world.u.pos_abs() ) ) {
                world.critter_tracker->remove( *mons );
            }
            placed = true;
            break;
        }
        if( placed ) {
            v.v->name = "Bird Wreckage";
            break;
        }
    }
}
} // namespace

void apply_starting_scenario_world_effects( ccb::sim::WorldRuntime &wr, map &here,
        const start_location &start_loc, const tripoint_abs_omt &omtstart )
{
    ccb::sim::SimWorld &world = ccb::internal::game_split::sim_world_ref( wr );
    if( world.scen->has_flag( "FIRE_START" ) ) {
        start_loc.burn( &wr, omtstart, 3, 3 );
    }
    if( world.scen->has_flag( "HELI_CRASH" ) ) {
        place_heli_crash_start( world, here, start_loc );
    }
    if( world.scen->has_flag( "BORDERED" ) ) {
        const point_abs_omt p_player = world.u.pos_abs_omt().xy();
        point_abs_om om;
        point_om_omt omt;
        std::tie( om, omt ) = project_remain<coords::om>( p_player );

        // The Wall is supposed to be a 100x100 rectangle centered on player,
        // but if player is spawned next to edges of the overmap we need to make it smaller so it doesn't overlap the overmap's borders
        int left_x = omt.x() < 50 ? 1 : omt.x() - 50;
        int right_x = omt.x() > 129 ? 179 : omt.x() + 50;
        int up_y = omt.y() < 50 ? 1 : omt.y() - 50;
        int down_y = omt.y() > 129 ? 179 : omt.y() + 50;

        overmap &starting_om = ccb::domains::game::get_cur_om( wr );

        for( int x = left_x; x <= right_x; x++ ) {
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
                starting_om.place_special_forced( overmap_special_world, { x, up_y, z },
                                                  om_direction::type::north );
            }
        }

        for( int x = left_x; x <= right_x; x++ ) {
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
                starting_om.place_special_forced( overmap_special_world, { x, down_y, z },
                                                  om_direction::type::north );
            }
        }

        for( int y = up_y; y <= down_y; y++ ) {
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
                starting_om.place_special_forced( overmap_special_world, { left_x, y, z },
                                                  om_direction::type::north );
            }
        }

        for( int y = up_y; y <= down_y; y++ ) {
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
                starting_om.place_special_forced( overmap_special_world, { right_x, y, z },
                                                  om_direction::type::north );
            }
        }
    }
}

void assign_starting_missions( const ccb::sim::WorldRuntime &wr, Character &u,
                               const scenario &scen )
{
    mission_store *const missions = ( u.world() != nullptr ? u.world() : &wr )->missions();
    // Assign all of this scenario's missions to the player.
    for( const mission_type_id &m : scen.missions() ) {
        mission *new_mission = missions->reserve_new( m, character_id() );
        new_mission->assign( u );
    }

    // Same for profession missions
    if( !!u.identity().prof ) {
        for( const mission_type_id &m : u.identity().prof->missions() ) {
            mission *new_mission = missions->reserve_new( m, character_id() );
            new_mission->assign( u );
        }
    }
    // ... and for hobbies
    for( const profession *hby : u.identity().hobbies ) {
        if( !!hby ) {
            for( const mission_type_id &m : hby->missions() ) {
                mission *new_mission = missions->reserve_new( m, character_id() );
                new_mission->assign( u );
            }
        }
    }
}

void spawn_starting_pets_and_vehicle( ccb::sim::WorldRuntime &wr, Character &u )
{
    for( const mtype_id &elem : ccb::domains::character::starting_pets( u ) ) {
        if( monster *const mon = ccb::domains::game::place_critter_around( wr, elem, u.pos_bub(), 5 ) ) {
            mon->friendly = -1;
            mon->add_effect( effect_pet, 1_turns, true );
        } else {
            add_msg_debug( debugmode::DF_GAME, "cannot place starting pet, no space!" );
        }
    }
    if( ccb::domains::character::starting_vehicle( u ) &&
        !ccb::domains::game::place_vehicle_nearby( wr, ccb::domains::character::starting_vehicle( u ),
                u.pos_abs_omt().xy(), 1, 30, std::vector<std::string> {} ) ) {
        debugmsg( "could not place starting vehicle" );
    }
}

void finalize_new_game_session( ccb::sim::WorldRuntime &wr, overmapbuffer &omb )
{
    ccb::sim::SimWorld &world = ccb::internal::game_split::sim_world_ref( wr );
    ccb::domains::game::bind_local_player_control( wr );
    if( ccb::sim::scripting::domain_script_port( &wr ).is_enabled() ) {
        ccb::sim::scripting::domain_script_port( &wr ).on_world_ready( &wr, true );
    }
    wr.events()->send<event_type::game_start>( getVersionString() );
    wr.events()->send<event_type::game_avatar_new>( /*is_new_game=*/true, /*is_debug=*/false,
            world.u.getID(), world.u.identity().name, world.u.identity().custom_profession );
    world.time_played_at_last_load = std::chrono::seconds( 0 );
    world.time_of_last_load = std::chrono::steady_clock::now();
    tripoint_abs_omt abs_omt = world.u.pos_abs_omt();
    const oter_id &cur_ter = omb.ter( abs_omt );
    wr.events()->send<event_type::avatar_enters_omt>( abs_omt.raw(), cur_ter );

    ccb::domains::character::init_new_character( world.u );
    if( debug_menu::is_debug_character( &wr ) ) {
        debug_menu::do_debug_quick_setup( &wr );
        ccb::sim::messages::push( omb.world(),  m_good,
                                  _( "Debug character detected.  Quick setup applied, good luck on the testing!" ) );
    }
}

} // namespace

namespace ccb::domains::game
{

void clear_chargen_transient_state( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    ccb::sim::messages::clear( &wr );
    if( wr.stats() != nullptr ) {
        wr.stats()->clear();
    }
    ccb::domains::character::get_kill_statistics( sw.u ).clear();
    if( wr.memorial() != nullptr ) {
        wr.memorial()->clear();
    }
    sw.achievements_tracker_ptr->clear();
}

// Set up all default values for a new game
bool start_game( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( !sw.gamemode ) {
        sw.gamemode = std::make_unique<special_game>();
    }

    sw.new_game = true;
    start_calendar( wr );
    sw.weather.nextweather = calendar::now( wr );
    sw.safe_mode = options_manager::get_option<bool>( wr.options(),
                   "SAFEMODEDEFAULTSTATE" ) ? SAFE_MODE_ON : SAFE_MODE_OFF;
    sw.mostseen = 0; // ...and mostseen is 0, we haven't seen any monsters yet.
    get_safemode( wr ).load_global();

    init_autosave( wr );
    //Needs to be explicitly reset so a previously loaded world state doesn't leak into the new game
    sw.dimension_prefix = dimension_world_default;
    overmapbuffer &omb = *wr.overmaps();
    omb.init_region_layout();

    ccb::sim::prompts::ScopedGameplayWorldGenWait world_gen_wait(
        _( "Please wait as we build your world" ) );

    if( !load_master( wr ) ) {
        return false;
    }
    if( north_america::offer_starting_city( &wr ) ) {
        sw.north_america_world = true;
        north_america::prewarm_static_atlases_async();
    }
    if( wr.mp_hooks() != nullptr ) {
        wr.mp_hooks()->mp_client_prepare_spawn( wr );
    }
    ccb::domains::character::setID( sw.u,
                                    assign_npc_id( wr ) ); // should be as soon as possible, but *after* load_master
    // A template can carry a previous world's profile. Starting a new game
    // creates a new local player even when its character was imported.
    ccb::domains::character::assign_new_player_id( sw.u );
    bind_local_player_control( wr );

    // Make sure the items are added after the calendar is started
    ccb::domains::character::add_profession_items( sw.u );
    // Move items from the raw inventory to item_location s. See header TODO.
    ccb::domains::character::migrate_items_to_storage( sw.u, true );
    // Discard messages, stats, and memorial/achievement events emitted while toggling traits,
    // learning/forgetting spells, or equipping starting items during character creation.
    clear_chargen_transient_state( wr );

    const start_location &start_loc = sw.u.identity().random_start_location ?
                                      sw.scen->random_start_location( omb.world() ).obj() :
                                      sw.u.identity().start_location.obj();
    std::unordered_map<std::string, std::string> associated_parameters;
    const tripoint_abs_omt omtstart = find_starting_omt( sw.u, start_loc, omb,
                                      *wr.submaps(), associated_parameters );
    if( omtstart.is_invalid() ) {
        return false;
    }

    if( !prepare_starting_map_and_player( wr, start_loc, omtstart, associated_parameters, omb ) ) {
        return false;
    }

    // spawn the starting NPC, assuming it's not disallowed by the scenario
    if( !wr.scenario()->has_flag( "LONE_START" ) ) {
        create_starting_npcs( wr );
    }
    //Load NPCs. Set nearby npcs to active.
    load_npcs( wr );
    map &here = sw.m;
    spawn_starting_monsters( wr, here, start_loc, omtstart );

    //Create mutation_category_level
    ccb::domains::character::calc_mutation_levels( sw.u );
    //Calculate mutation drench protection stats
    ccb::domains::character::drench_mut_calc( sw.u );
    apply_starting_scenario_world_effects( wr, here, start_loc, omtstart );

    for( item *&e : sw.u.inv_dump() ) {
        e->set_owner( sw.u );
    }
    // Now that we're done handling coordinates, ensure the player's submap is in the center of the map
    update_map( wr, sw.u );
    spawn_starting_pets_and_vehicle( wr, sw.u );
    assign_starting_missions( wr, sw.u, *sw.scen );
    finalize_new_game_session( wr, omb );
    return true;
}

vehicle *place_vehicle_nearby(
    ccb::sim::WorldRuntime &wr, const vproto_id &id, const point_abs_omt &origin,
    int min_distance, int max_distance, const std::vector<std::string> &omt_search_types )
{
    map &here = wr.current_map();

    std::vector<std::string> search_types = omt_search_types;
    // The large airship spans more than one overmap tile. A 24x24 tinymap
    // treats the rest of its footprint as blocked, so every placement fails.
    int radius = 0;
    const int scale = std::max( 1, id->blueprint->grid_scale );
    for( const vpart_reference &part : id->blueprint->get_all_parts() ) {
        radius = std::max( { radius, divide_round_up( std::abs( part.part().mount.x() ), scale ),
                             divide_round_up( std::abs( part.part().mount.y() ), scale ) } );
    }
    const int map_size = 2 * divide_round_up( radius + 1, SEEX );
    if( map_size > MAPSIZE ) {
        return nullptr;
    }
    class vehicle_spawn_map : public map
    {
        public:
            explicit vehicle_spawn_map( int size, ccb::sim::WorldRuntime *w ) : map( size, false ) {
                bind_world( w );
            }
    };
    if( search_types.empty() ) {
        const vehicle &veh = *id->blueprint;
        std::vector<std::string> water_types = { "river", "lake", "ocean" };
        std::vector<std::string> land_types = { "road", "field" };
        if( ccb::domains::vehicles::kinematics::max_ground_velocity( veh,  here ) == 0 &&
            veh.can_float( here ) ) {
            search_types.insert( search_types.end(), water_types.begin(), water_types.end() );
            search_types.insert( search_types.end(), land_types.begin(), land_types.end() );
        } else {
            search_types.insert( search_types.end(), land_types.begin(), land_types.end() );
            search_types.insert( search_types.end(), water_types.begin(), water_types.end() );
        }
    }
    overmapbuffer &omb = *wr.overmaps();
    for( const std::string &search_type : search_types ) {
        omt_find_params find_params;
        find_params.types.emplace_back( search_type, ot_match_type::type );
        // find nearest road
        find_params.min_distance = min_distance;
        find_params.search_range = max_distance;
        // if player spawns underground, park their car on the surface.
        const tripoint_abs_omt omt_origin( origin, 0 );
        for( const tripoint_abs_omt &goal : omb.find_all( omt_origin, find_params ) ) {
            // try place vehicle there.
            vehicle_spawn_map target_map( map_size, &wr );
            const int offset = map_size / 2 - 1;
            target_map.load( project_to<coords::sm>( goal ) - tripoint( offset, offset, 0 ), false );
            // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
            swap_map swap( target_map );
            const tripoint_bub_ms map_center( map_size / 2 * SEEX, map_size / 2 * SEEY, goal.z() );
            static constexpr std::array<units::angle, 4> angles = {{
                    0_degrees, 90_degrees, 180_degrees, 270_degrees
                }
            };
            vehicle *veh = target_map.add_vehicle( id, map_center, random_entry( here.world(),  angles ),
                                                   ccb::sim::random::range( here.world(),  50, 80 ), veh_spawn_status::UNDAMAGED, false );
            if( veh ) {
                const tripoint_abs_ms abs_local = target_map.get_abs( map_center );
                tripoint_abs_sm quotient;
                point_sm_ms remainder;
                std::tie( quotient, remainder ) = coords::project_remain<coords::sm>( abs_local );
                veh->sm_pos = quotient;
                veh->pos = remainder;

                ccb::domains::vehicles::interaction::unlock( *( veh ) );        // always spawn unlocked
                veh->toggle_tracking(); // always spawn tracked

                target_map.save();
                return veh;
            }
        }
    }
    return nullptr;
}

} // namespace ccb::domains::game
