#pragma once

#include "domains/vehicles/radio_car_control.h"
#include "cata_catch.h"

#include <algorithm>
#include <climits>
#include <functional>
#include <limits>
#include <memory>
#include <sstream>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_item_handling.h"
#include "domains/game/action.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionic_water_activity.h"
#include "domains/systems/cached_options.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/martial_style_selection.h"
#include "domains/character/martialarts.h"
#include "domains/map/field_type.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_attire.h"
#include "domains/systems/memory_fast.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/construction.h"
#include "domains/character/bodypart.h"
#include "domains/character/effect.h"
#include "domains/combat/explosion.h"
#include "domains/systems/magic.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/character/player_session_state.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/game_constants.h"
#include "domains/map/clzones.h"
#include "domains/map/zone_edit.h"
#include "domains/map/zone_work.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fireplace.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/stook.h"
#include "domains/crafting/autoclave.h"
#include "domains/crafting/mill.h"
#include "domains/iexamine/iexamine_actors.h"
#include "domains/items/furniture_reload.h"
#include "domains/crafting/keg.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/items/item_move.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/debug.h"
#include "domains/items/handle_liquid.h"
#include "item.h"
#include "domains/iexamine/iexamine.h"
#include "options_helpers.h"
#include "domains/items/item_activation.h"
#include "activities/tool_activity_target.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/items/item_components.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_consumption.h"
#include "domains/character/player_control.h"
#include "domains/items/flag.h"
#include "domains/npc/faction.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_unload.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_selector.h"
#include "session/multiplayer/mp_npc_trade.h"
#include "domains/npc/npctalk.h"
#include "domains/systems/messages.h"
#include "domains/systems/message_routing.h"
#include "session/multiplayer/mp_player_feedback.h"
#include "sim/world/message_sink.h"
#include "sim/world/world_mutation_log.h"
#include "mp_test_helpers.h"
#include "domains/game/viewer.h"
#include "session/multiplayer/mp_actor_binding.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_item_source.h"
#include "session/multiplayer/mp_pickup.h"
#include "session/multiplayer/mp_player_view.h"
#include "session/multiplayer/mp_queue.h"
#include "session/multiplayer/mp_unload.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc.h"
#include "domains/dialogue/talker.h"
#include "player_helpers.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/sleep.h"
#include "domains/systems/sounds.h"
#include "sim/world/world_runtime.h"
#include "domains/character/world_ui_session.h"
#include "domains/systems/units.h"
#include "legacy_frontends/uistate.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_appliance.h"
#include "domains/vehicles/vehicle_power_connection.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_heating.h"
#include "domains/vehicles/vehicle_toolstation.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/vehicles/vehicle_turret_control.h"
#include "domains/vehicles/vehicle_harness.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/items/gun_mode.h"
#include "activities/hacksaw_activity.h"
#include "domains/map/deployed_furniture.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/systems/safecracking.h"
#include "domains/map/map_viewpoint.h"
#include "domains/game/view_action.h"
#include "legacy_frontends/menus/surroundings_menu.h"
#include "domains/systems/translation.h"
#include "domains/items/itype.h"
#include "domains/movement/grab.h"
#include "domains/items/hauling.h"
#include "domains/movement/walking.h"
#include "domains/movement/vertical_movement.h"
#include "activities/repair_activity.h"
#include "activities/activity_helpers.h"
#include "activities/fill_liquid_activity.h"
#include "activities/repair_item_activity.h"
#include "domains/crafting/disassembly.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vehicle_electronics.h"
#include "domains/map/level_cache.h"
#include "domains/vehicles/veh_utils.h"
#include "activities/remote_vehicle_activity.h"
#include "domains/vehicles/vpart_range.h"
#include "legacy_frontends/menus/veh_interact.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/map/submap.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"


#include "domains/vehicles/vehicle_turret_control.h"
#include "domains/vehicles/vehicle_control.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include <filesystem>
#include <variant>
#include "domains/systems/cata_path.h"
#include "domains/items/inventory.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "lua_platform_test_support.h"
#include "domains/systems/path_info.h"
#include "sim/world/world_runtime.h"
#include "domains/game/worldfactory.h"
#endif


struct grabbed_vehicle_test_access {
    static bool move( game &world, Character &who, const tripoint_rel_ms &delta ) {
        return world.grabbed_veh_move( who, delta );
    }
};

namespace mp_inventory_test
{
struct reload_fixture {
    cata_mp::inventory_activity_host_state reload;
    cata_mp::pickup_host_state inventory;
    int64_t sequence = 0;
    restore_on_out_of_scope<cata_default_random_engine> rng{ rng_get_engine() };

    reload_fixture() {
        clear_avatar();
        clear_map();
        g->multiplayer_session().reset();
    }
    ~reload_fixture() {
        g->multiplayer_session().reset();
        cata_mp::get_mp_queue().clear();
        clear_npcs();
        clear_avatar();
        clear_map();
    }
    npc &remote() {
        tripoint_bub_ms spawn( 60, 60, 0 );
        for( const tripoint_bub_ms &candidate : get_map().points_in_radius( spawn, 5 ) ) {
            if( !get_map().veh_at( candidate ) ) {
                spawn = candidate;
                break;
            }
        }
        npc &who = spawn_npc( spawn.xy(), "test_talker" );
        clear_character( who, true );
        who.set_value( "mp_proxy", std::string( "1" ) );
        who.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
        who.set_moves( 100 );
        return who;
    }
    std::string request( Character &who, const std::string &operation,
                         const std::function<void( JsonOut & )> &extra = {},
                         std::optional<std::string> activity = std::nullopt ) {
        std::ostringstream stream;
        JsonOut out( stream );
        out.start_object();
        out.member( "request", ++sequence );
        out.member( "operation", operation );
        out.member( "activity", activity.value_or( std::to_string( who.mind().activity.identity_generation() ) ) );
        out.member( "inventory_revision", inventory.revision );
        if( extra ) {
            extra( out );
        }
        out.end_object();
        return stream.str();
    }
    std::string run( Character &who, const std::string &wire, bool authorized = true ) {
        JsonValue value = json_loader::from_string( wire );
        JsonObject input = value.get_object();
        input.allow_omitted_members();
        return cata_mp::execute_inventory_activity_request( who, get_map(), input, reload, inventory,
                authorized );
    }
    std::string start( Character &who, const item_location &target, const item_location &ammo,
                       int quantity ) {
        std::vector<item::reload_option> options;
        who.list_ammo( target, options, true, true );
        const auto selected = std::find_if( options.begin(),
        options.end(), [&]( const item::reload_option & opt ) {
            return opt.ammo == ammo;
        } );
        REQUIRE( selected != options.end() );
        return run( who, request( who, "start", [&]( JsonOut & out ) {
            out.member( "selected", cata_mp::capture_item_source( who, target ) );
            out.member( "target", cata_mp::capture_item_source( who, selected->target ) );
            out.member( "ammo", cata_mp::capture_item_source( who, ammo ) );
            out.member( "quantity", quantity );
            out.member( "pocket", selected->pocket_index );
        } ) );
    }
};

class reload_events : public event_subscriber
inline {
    public:
        using event_subscriber::notify;

        int starts = 0;
        int finishes = 0;
        std::optional<cata_default_random_engine> rng_at_finish;
        reload_events() {
            get_event_bus().subscribe( this );
        }
        void notify( const cata::event &event ) override {
            if( event.type() == event_type::character_starts_activity ) {
                ++starts;
            }
            if( event.type() == event_type::character_finished_activity ) {
                ++finishes;
                rng_at_finish = rng_get_engine();
            }
        }
};

inline void assign_authoritative_activity( Character &who, const activity_actor &actor )
inline {
    player_activity activity( actor );
    activity.set_execution( activity_execution::authoritative );
    who.assign_activity( activity );
}

inline void save_activity( Character &who )
inline {
    REQUIRE( who.mind().activity );
    const auto type = who.mind().activity.id();
    const auto execution = who.mind().activity.execution();
    const bool owned = cata_mp::owns_inventory_activity( who );
    const int moves_left = who.mind().activity.moves_left;
    const int moves_total = who.mind().activity.moves_total;
    std::ostringstream encoded;
    JsonOut out( encoded );
    who.mind().activity.serialize( out );
    JsonValue value = json_loader::from_string( encoded.str() );
    value.bind_world( &g->runtime() );
    player_activity restored;
    restored.deserialize( value.get_object() );
    who.mind().activity = std::move( restored );
    REQUIRE( who.mind().activity.id() == type );
    REQUIRE( who.mind().activity.execution() == execution );
    REQUIRE( cata_mp::owns_inventory_activity( who ) == owned );
    REQUIRE( who.mind().activity.moves_left == moves_left );
    REQUIRE( who.mind().activity.moves_total == moves_total );
}

inline void save_reload_activity( Character &who )
inline {
    save_activity( who );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
}

inline item_location loose_ammo( Character &who, int quantity )
inline {
    return get_map().add_item_or_charges_ret_loc( who.pos_bub(),
            item( itype_id( "556" ), calendar::turn, quantity ) );
}

inline std::string start_unload( reload_fixture &fixture, Character &who,
inline                           const item_location &root, const unload_selection &selection,
inline                           const std::vector<unload_liquid_choice> &liquids = {} )
inline {
    const auto intent = cata_mp::make_unload_intent( who, root, selection, liquids );
    return fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "unload" );
        out.member( "unload", intent );
    } ) );
}

inline std::string insert_request( reload_fixture &fixture, Character &who,
inline                             const item_location &destination, const drop_locations &items )
inline {
    const insert_selection selection = capture_insert_selection( who, destination, items, true );
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "insert" );
        out.member( "insert", selection );
    } );
}

inline int container_quantity( const item_location &container, const itype_id &type )
inline {
    int total = 0;
    for( const item *inside : container->all_items_top( pocket_type::CONTAINER ) ) {
        if( inside->typeId() == type ) {
            total += inside->count();
        }
    }
    return total;
}

struct consumption_fixture : reload_fixture {
    restore_on_out_of_scope<time_point> restore_turn{ calendar::turn };
    player_control_registry controls;
    std::optional<player_control> control;
    npc &remote() {
        npc &who = reload_fixture::remote();
        control.emplace( controls.claim( cata_mp::player_id( std::string( 32, '6' ) ), who ) );
        REQUIRE( controls.controlled( who ) );
        who.metabolism().stomach.empty();
        who.metabolism().guts.empty();
        who.set_hunger( 100 );
        who.set_thirst( 100 );
        return who;
    }
};

class consumption_events : public event_subscriber
inline {
    public:
        using event_subscriber::notify;

        std::vector<character_id> actors;
        consumption_events() {
            get_event_bus().subscribe( this );
        }
        void notify( const cata::event &event ) override {
            if( event.type() == event_type::character_consumes_item ) {
                actors.push_back( event.get<character_id>( "character" ) );
            }
        }
};

inline item_location drinking_source( Character &who )
inline {
    item bottle( itype_id( "bottle_plastic" ) );
    REQUIRE( bottle.put_in( item( itype_id( "water_clean" ), calendar::turn, 2 ),
                            pocket_type::CONTAINER ).success() );
    who.set_wielded_item( bottle );
    item_location root = who.get_wielded_item();
    return item_location( root, root->all_items_top().front() );
}

inline std::string consume_request( reload_fixture &fixture, Character &who,
inline                              const item_location &source, bool consequences = false )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "consume" );
        out.member( "source", capture_item_source( who, source ) );
        out.member( "allow_consequences", consequences );
    } );
}

struct consumption_completion {
    std::string request;
    std::string response;
};

inline consumption_completion finish_consumption( Character &who, reload_fixture *fixture = nullptr )
inline {
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_CONSUME" ) );
    consumption_completion result;
    // Player-controlled bodies advance time-based activities once per world turn.
    for( int turn = 0; who.mind().activity && turn < 1000; ++turn ) {
        calendar::turn += 1_seconds;
        who.set_moves( 100 );
        if( fixture ) {
            result.request = fixture->request( who, "step" );
            result.response = fixture->run( who, result.request );
        } else {
            who.mind().activity.do_turn( who );
        }
    }
    REQUIRE_FALSE( who.mind().activity );
    return result;
}

inline std::string needs_state( const Character &who )
inline {
    std::ostringstream text;
    JsonOut out( text );
    ccb::domains::character::store_needs_state( who,  out );
    return text.str();
}

inline std::string firstaid_request( reload_fixture &fixture, Character &healer, Character &patient,
inline                               const item_location &source, const std::string &part = "arm_l" )
inline {
    return fixture.request( healer, "start", [&]( JsonOut & out ) {
        out.member( "kind", "firstaid" );
        out.member( "source", cata_mp::capture_item_source( healer, source ) );
        out.member( "self", &healer == &patient );
        out.member( "target", patient.pos_abs() );
        out.member( "target_player", cata_mp::partner_identity( patient.getID() ).str() );
        out.member( "target_npc", patient.getID().get_value() );
        out.member( "bodypart", part );
    } );
}

inline std::string practice_state( const Character &who )
inline {
    std::ostringstream text;
    JsonOut out( text );
    ccb::domains::character::store_practice_state( who,  out );
    return text.str();
}

inline unsigned int prepare_targeted_bionic( Character &who, const bionic_id &id )
inline {
    who.add_bionic( bionic_id( "bio_power_storage" ) );
    const unsigned int uid = who.add_bionic( id );
    ccb::domains::character::set_max_power_level( who,  200_kJ );
    who.set_power_level( 200_kJ );
    who.set_moves( 100 );
    return uid;
}
inline void prepare_bionic_target( map &here, const tripoint_bub_ms &target, const bionic_id &id )
inline {
    if( id == bionic_id( "bio_lockpick" ) ) {
        here.ter_set( target, ter_str_id( "t_door_locked" ) );
    } else if( id == bionic_id( "bio_lighter" ) ) {
        here.add_item_or_charges( target, item( itype_id( "2x4" ) ) );
        REQUIRE( ccb::domains::maps::is_flammable( here,  target ) );
    } else {
        here.furn_set( target, furn_str_id( "f_console" ) );
        REQUIRE( here.has_flag( ter_furn_flag::TFLAG_CONSOLE, target ) );
    }
}
inline std::string bionic_request( reload_fixture &fixture, Character &who, unsigned int uid,
inline                             const bionic_id &id, const tripoint_abs_ms &target )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "bionic_activation" );
        out.member( "bionic_uid", uid );
        out.member( "bionic_type", id );
        out.member( "target", target );
    } );
}

inline std::string bionic_switch_request( reload_fixture &fixture, Character &who, unsigned int uid,
inline                                    const bionic_id &id, bool enabled )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", enabled ? "bionic_activation" : "bionic_deactivation" );
        out.member( "bionic_uid", uid );
        out.member( "bionic_type", id );
    } );
}

inline cata_mp::remote_player_session &bind_feedback_player( npc &actor, char id, uint64_t peer )
inline {
    auto &recipient = make_test_remote( g->multiplayer_session(), peer );
    recipient.connected = true;
    recipient.credentials.id = player_id( std::string( 32, id ) );
    actor.set_value( "mp_proxy", std::string( "1" ) );
    actor.set_value( "mp_player_id", recipient.credentials.id.str() );
    recipient.actor.bind_player( actor, recipient.credentials.id, g->npc_lifetimes(),
                                 g->player_controls().claim( recipient.credentials.id, actor ) );
    return recipient;
}

inline std::string martial_choice_request( reload_fixture &fixture, Character &who,
inline                                     const martial_style_choice &choice )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "martial_style" );
        out.member( "martial_style", choice );
    } );
}

inline std::string cqb_choice_request( reload_fixture &fixture, Character &who, unsigned int uid,
inline                                 const martial_style_choice &choice )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "bionic_activation" );
        out.member( "bionic_uid", uid );
        out.member( "bionic_type", "bio_cqb" );
        out.member( "martial_style", choice );
    } );
}

inline void add_magnet_test_item( map &here, const tripoint_bub_ms &position )
inline {
    item pipe( itype_id( "pipe" ) );
    pipe.set_var( "ccb_magnet_test", 1 );
    here.add_item( position, std::move( pipe ) );
}

inline int count_magnet_test_items( map &here, const tripoint_bub_ms &origin )
inline {
    int count = 0;
    for( const tripoint_bub_ms &p : here.points_in_radius( origin, 12 ) ) {
        for( const item &entry : here.i_at( p ) ) {
            if( entry.has_var( "ccb_magnet_test" ) ) {
                count += entry.count();
            }
        }
    }
    return count;
}

inline item_location extraction_corpse( Character &who, int charges )
inline {
    item corpse = item::make_corpse( mtype_id( "mon_zombie" ), calendar::turn );
    corpse.set_var( "remaining_water", charges );
    ccb::domains::items::set_item_temperature( corpse,  units::from_celsius( 20 ) );
    return get_map().add_item_or_charges_ret_loc( who.pos_bub(), corpse );
}

inline std::string water_start_request( reload_fixture &fixture, Character &who, unsigned int uid,
inline                                  const item_source &corpse )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "bionic_activation" );
        out.member( "bionic_uid", uid );
        out.member( "bionic_type", bionic_id( "bio_water_extractor" ) );
        out.member( "water_corpse", corpse );
    } );
}

inline std::string water_choice_request( reload_fixture &fixture, Character &who,
inline                                   const unload_liquid_choice &choice )
inline {
    return fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "liquid", choice );
        out.member( "allow_consequences", true );
    } );
}

struct vehicle_control_fixture : reload_fixture {
    vehicle_control_fixture() {
        // clear_avatar() clears items/body but does not reset driving flags.
        get_avatar().body_state().controlling_vehicle = false;
        get_avatar().body_state().in_vehicle = false;
    }
    ~vehicle_control_fixture() {
        get_avatar().body_state().controlling_vehicle = false;
        get_avatar().body_state().in_vehicle = false;
    }
};

inline vehicle &owned_test_vehicle( Character &who, const tripoint_bub_ms &position,
inline                              const std::string &prototype = "car" )
inline {
    map &here = get_map();
    vehicle *target = here.add_vehicle( vproto_id( prototype ), position, 0_degrees, 100,
                                        veh_spawn_status::UNDAMAGED );
    REQUIRE( target );
    target->is_locked = false;
    target->engine_on = false;
    target->set_owner( who.get_faction()->id );
    for( const vpart_reference &part : target->get_avail_parts( "CONTROLS" ) ) {
        who.setpos( here, part.pos_bub( here ) );
        return *target;
    }
    FAIL( "fixture vehicle needs controls" );
    return *target;
}

inline vehicle_control_selection control_choice( const Character &who, const vehicle &target,
inline         const std::string &action )
inline {
    vehicle_control_selection choice;
    choice.vehicle_id = target.uid().get_value();
    choice.position = who.pos_abs();
    choice.action = action;
    return choice;
}

inline vehicle &owned_foldable_vehicle( Character &who, const tripoint_bub_ms &position )
inline {
    map &here = get_map();
    vehicle *target = here.add_vehicle( vproto_id( "none" ), position, 0_degrees, 0,
                                        veh_spawn_status::UNDAMAGED, false );
    REQUIRE( target );
    REQUIRE( ccb::domains::vehicles::topology::restore_folded_parts( *(target),  item( itype_id( "folded_bicycle" ) ) ) );
    target->name = "folding fixture";
    target->set_owner( who );
    ccb::domains::maps::add_vehicle_to_cache( here,  target );
    REQUIRE( ccb::domains::vehicles::topology::is_foldable( *(target) ) );
    return *target;
}

inline std::string control_request( reload_fixture &fixture, Character &who,
inline                              const vehicle_control_selection &choice )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "vehicle_control" );
        out.member( "vehicle_control", choice );
    } );
}

inline vehicle &owned_autopilot_vehicle( Character &who )
inline {
    map &here = get_map();
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    const auto at = here.veh_at( who.pos_bub() );
    REQUIRE( at );
    if( target.avail_part_with_feature( at->mount_pos(), "CTRL_ELECTRONIC" ) < 0 ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( target,  here, at->mount_pos(), vpart_id( "controls_electronic" ) ) >= 0 );
    }
    REQUIRE( ccb::domains::vehicles::topology::install_part( target,  here, at->mount_pos(), vpart_id( "programmable_autopilot" ) ) >= 0 );
    return target;
}

inline item_location remote_controller( Character &who )
inline {
    item controller( itype_id( "remotevehcontrol" ) );
    item battery( itype_id( "light_battery_cell" ) );
    battery.ammo_set( itype_id( "battery" ), 100 );
    REQUIRE( controller.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    who.set_wielded_item( controller );
    who.set_moves( 1000 );
    REQUIRE( ccb::domains::items::ammo_sufficient( *(who.get_wielded_item()),  &who, "REMOTEVEH" ) );
    return who.get_wielded_item();
}

inline vehicle &radio_vehicle( Character &who, bool advanced = true )
inline {
    map &here = get_map();
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    if( empty( target.get_avail_parts( advanced ? "REMOTE_CONTROLS" : "CTRL_ELECTRONIC" ) ) ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( target,  here, point_rel_ms::zero,
                                      vpart_id( advanced ? "drive_by_wire_controls" : "controls_electronic" ) ) >= 0 );
    }
    who.setpos( here, tripoint_bub_ms( 50, 50, 0 ) );
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    return target;
}

inline std::string radio_request( reload_fixture &fixture, Character &who, const std::string &action,
inline                            std::optional<int64_t> uid = std::nullopt )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( who, who.get_wielded_item() ) );
        out.member( "item_type", "remotevehcontrol" );
        out.member( "method", "REMOTEVEH" );
        out.member( "target", who.pos_abs() );
        out.member( "remote_vehicle_action", action );
        out.member( "remote_vehicle_uid", uid );
    } );
}

inline void arrange_security_prompt( Character &who, item &controller, vehicle &target )
inline {
    map &here = get_map();
    if( !ccb::domains::vehicles::interaction::has_security_working( target,  here ) ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( target,  here, point_rel_ms::zero, vpart_id( "vehicle_alarm" ) ) >= 0 );
    }
    REQUIRE( ccb::domains::vehicles::interaction::has_security_working( target,  here ) );
    target.is_locked = true;
    target.is_alarm_on = false;
    who.set_skill_level( skill_id( "computer" ), 10 );
    who.set_int_bonus( 4 );
    auto selected = rng_get_engine();
    bool found = false;
    for( int attempt = 0; attempt < 100 && !found; ++attempt ) {
        selected = rng_get_engine();
        REQUIRE( ccb::domains::items::activation_success( controller ) );
        const int roll = dice( 12, who.get_int() ) - 50;
        found = roll >= 0 && roll < 20;
    }
    REQUIRE( found );
    rng_get_engine() = selected;
}

inline std::string bionic_radio_request( reload_fixture &fixture, Character &who, unsigned int uid,
inline                                   const std::string &action, int64_t vehicle_id )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "bionic_activation" );
        out.member( "bionic_uid", uid );
        out.member( "bionic_type", "bio_remote" );
        out.member( "remote_vehicle_action", action );
        out.member( "remote_vehicle_uid", vehicle_id );
    } );
}

inline item_location toy_radio_controller( Character &who )
inline {
    item controller( itype_id( "radiocontrol" ), calendar::turn_zero );
    item battery( itype_id( "light_battery_cell" ), calendar::turn_zero );
    battery.ammo_set( itype_id( "battery" ), 100 );
    REQUIRE( controller.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    who.set_wielded_item( controller );
    who.set_moves( 1000 );
    return who.get_wielded_item();
}

inline item_location toy_car( map &here, const tripoint_bub_ms &position )
inline {
    item car( itype_id( "radio_car_on" ), calendar::turn_zero );
    car.active = true;
    item battery( itype_id( "medium_battery_cell" ), calendar::turn_zero );
    battery.ammo_set( itype_id( "battery" ), 100 );
    REQUIRE( car.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    item &placed = here.add_item_or_charges( position, car, false );
    REQUIRE_FALSE( placed.is_null() );
    return item_location( map_cursor( get_map(), position ), &placed );
}

inline std::string toy_radio_request( reload_fixture &fixture, Character &who, int choice )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( who, who.get_wielded_item() ) );
        out.member( "item_type", "radiocontrol" );
        out.member( "method", "RADIOCONTROL" );
        out.member( "target", who.pos_abs() );
        out.member( "radio", choice );
    } );
}

inline std::string toy_drive_request( reload_fixture &fixture, Character &who,
inline                                const radio_car_binding &binding, const point_rel_ms &direction )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "radio_car_drive" );
        out.member( "car", binding.car );
        out.member( "position", binding.position );
        out.member( "direction", direction );
    } );
}

inline vehicle &electronic_vehicle( Character &who )
inline {
    vehicle &target = radio_vehicle( who, false );
    who.setpos( get_map(), target.get_avail_parts( "CTRL_ELECTRONIC" ).begin()->pos_bub( get_map() ) );
    who.set_moves( 100 );
    return target;
}

inline point_rel_ms next_electronic_mount( const vehicle &target )
inline {
    point_rel_ms front = point_rel_ms::zero;
    for( const vpart_reference &part : target.get_all_parts() ) {
        if( !part.part().removed && part.mount_pos().x() > front.x() ) {
            front = part.mount_pos();
        }
    }
    return front + point_rel_ms( 1, 0 );
}

inline vehicle_control_selection electronic_choice( Character &who, vehicle &target,
inline         const std::string &system, bool enabled, int64_t part = 0 )
inline {
    auto choice = control_choice( who, target, "electronics" );
    choice.electronics = vehicle_electronics_selection{ system, part, enabled };
    return choice;
}

inline void require_lights( const vehicle &target, bool enabled )
inline {
    REQUIRE_FALSE( empty( target.get_avail_parts( "CONE_LIGHT" ) ) );
    for( const vpart_reference &part : target.get_avail_parts( "CONE_LIGHT" ) ) {
        CHECK( part.part().enabled == enabled );
    }
}

struct appliance_fixture : vehicle_control_fixture {
    restore_on_out_of_scope<time_point> saved_turn{ calendar::turn };
    appliance_fixture() {
        calendar::turn = calendar::turn_zero + 1_days;
    }
};

inline int install_test_appliance( Character &who, vehicle &target, const std::string &type )
inline {
    map &here = get_map();
    const point_rel_ms mount = next_electronic_mount( target );
    if( vpart_id( type )->location.str() != "structure" ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( target,  here, mount, vpart_id( "frame" ) ) >= 0 );
    }
    const auto allowed = ccb::domains::vehicles::topology::can_mount( target,  mount, vpart_id( type ).obj() );
    INFO( allowed.str() );
    REQUIRE( allowed.success() );
    const int index = ccb::domains::vehicles::topology::install_part( target,  here, mount, vpart_id( type ) );
    REQUIRE( index >= 0 );
    target.part( index ).enabled = false;
    ccb::domains::maps::add_vehicle_to_cache( here,  &target );
    who.setpos( here, here.get_bub( target.abs_part_pos( target.part( index ) ) ) + tripoint_rel_ms( 0,
            1, 0 ) );
    who.set_moves( 100 );
    return index;
}

inline void fill_appliance_water( vehicle &target, const itype_id &type = itype_id( "water" ) )
inline {
    for( const int index : target.fuel_containers ) {
        if( target.part( index ).is_tank() ) {
            target.part( index ).ammo_set( type, 100 );
            break;
        }
    }
    REQUIRE( target.fuel_left( get_map(), type ) == 100 );
}

inline vehicle_control_selection appliance_choice( Character &who, vehicle &target, int part,
inline         bool enabled, bool detergent = false, usage_from from = usage_from::player )
inline {
    auto choice = control_choice( who, target, "appliance" );
    choice.position = target.abs_part_pos( target.part( part ) );
    choice.appliance = vehicle_appliance_selection{};
    choice.appliance->part_id = target.part( part ).get_base().uid().get_value();
    choice.appliance->enabled = enabled;
    if( detergent ) {
        choice.appliance->detergent = comp_selection<item_comp> {from, item_comp( itype_id( "detergent" ), 5 )};
    }
    return choice;
}

inline void add_dirty_cargo( vehicle &target, int part, const itype_id &type = itype_id( "tshirt" ) )
inline {
    item cargo( type, calendar::turn );
    cargo.set_flag( flag_FILTHY );
    ccb::domains::items::set_age( cargo,  30_minutes, calendar::turn );
    REQUIRE( target.add_item( get_map(), target.part( part ), cargo ) );
}

inline int test_water_tank( vehicle &target, const itype_id &type = itype_id( "water_clean" ),
inline                      int amount = 4 )
inline {
    for( const vpart_reference &part : target.get_all_parts() ) {
        if( part.part().is_tank() ) {
            part.part().ammo_set( type, amount );
            REQUIRE( part.part().ammo_remaining() == amount );
            return part.part_index();
        }
    }
    FAIL( "water fixture needs a tank" );
    return -1;
}

inline vehicle_control_selection water_choice( Character &who, vehicle &target, int tool, int tank,
inline                                         const std::string &operation )
inline {
    auto selected = control_choice( who, target, "water" );
    selected.position = target.abs_part_pos( target.part( tool ) );
    selected.water.emplace();
    selected.water->operation = operation;
    selected.water->tool = target.part( tool ).get_base().uid().get_value();
    selected.water->tank = target.part( tank ).get_base().uid().get_value();
    selected.water->liquid = target.part( tank ).get_base().only_item().uid().get_value();
    return selected;
}

inline vehicle_control_selection fill_water_choice( Character &who, vehicle &target, int tool, int tank,
inline         const item_location &container )
inline {
    auto selected = water_choice( who, target, tool, tank, "fill" );
    selected.water->destination.emplace();
    selected.water->destination->kind = LD_ITEM;
    selected.water->destination->source = selected.water->liquid;
    selected.water->destination->container = capture_item_source( who, container );
    return selected;
}

inline vehicle_control_selection heating_choice( Character &who, vehicle &target,
inline         const item_location &food, const std::string &tool = "hotplate" )
inline {
    REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );
    const int part = install_test_appliance( who, target, "veh_tools_kitchen" );
    auto &tools = target.get_tools( target.part( part ) );
    tools.emplace_back( itype_id( tool ), calendar::turn, -1, &g->runtime() );
    ccb::domains::vehicles::power_grid::discharge_battery( target,  get_map(), INT_MAX );
    ccb::domains::vehicles::power_grid::charge_battery( target,  get_map(), 10000 );
    auto choice = control_choice( who, target, "heating" );
    choice.position = target.abs_part_pos( target.part( part ) );
    choice.heating = vehicle_heating_selection{};
    choice.heating->part = target.part( part ).get_base().uid().get_value();
    choice.heating->installed_tool = tools.back().uid().get_value();
    choice.heating->tool = tool;
    choice.heating->method = itype_id( tool )->get_use( "HEAT_SOLID_ITEMS" ) ?
                             "HEAT_SOLID_ITEMS" : "HOTPLATE";
    choice.heating->items.emplace_back( capture_item_source( who, food ), 1 );
    set_time_to_day();
    REQUIRE( who.fine_detail_vision_mod() <= 4 );
    who.set_moves( 100 );
    return choice;
}

inline std::pair<std::string, std::string> finish_vehicle_heating( reload_fixture &fixture,
inline         Character &who )
inline {
    REQUIRE( is_vehicle_heating( who.mind().activity ) );
    for( int turn = 0; who.mind().activity.moves_left > 100 && turn < 2000; ++turn ) {
        who.set_moves( 100 );
        calendar::turn += 1_seconds;
        who.mind().activity.do_turn( who );
        REQUIRE( who.mind().activity );
    }
    REQUIRE( who.mind().activity.moves_left <= 100 );
    who.set_moves( 100 );
    const std::string request = fixture.request( who, "step" );
    const std::string response = fixture.run( who, request );
    REQUIRE( ( !who.mind().activity || vehicle_heating_liquid( who.mind().activity ) ) );
    return {request, response};
}

inline item_location repair_fixture_target( Character &who )
inline {
    REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );
    set_time_to_day();
    REQUIRE( who.fine_detail_vision_mod() <= 1 );
    item_location target = who.i_add( item( itype_id( "pot" ) ) );
    REQUIRE( target );
    target->set_damage( 2 * itype::damage_scale );
    target->set_degradation( 0 );
    for( int i = 0; i < 10; ++i ) {
        who.i_add( item( itype_id( "steel_chunk" ) ) );
    }
    REQUIRE( who.charges_of( itype_id( "steel_chunk" ) ) == 10 );
    who.set_moves( 100 );
    return target;
}

inline item_location repair_fixture_tool( Character &who )
inline {
    item tool( itype_id( "test_owned_repair_tool" ) );
    tool.ammo_set( itype_id( "battery" ), 1000 );
    const item_location result = who.i_add( tool );
    REQUIRE( result );
    REQUIRE( result->ammo_remaining() == 1000 );
    who.set_moves( 100 );
    return result;
}

inline std::string repair_start_request( reload_fixture &fixture, Character &who,
inline                                   const item_location &tool )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( who, tool ) );
        out.member( "item_type", tool->typeId() );
        out.member( "method", "repair_metal" );
        out.member( "target", who.pos_abs() );
    } );
}

inline repair_activity_choice repair_choice( Character &who, const item_location &target )
inline {
    repair_activity_choice result;
    result.target = capture_item_source( who, target );
    result.repeat = static_cast<int>( repair_repeat::ONCE );
    result.material = { usage_from::player, item_comp( itype_id( "steel_chunk" ), 1 ) };
    return result;
}

inline std::string repair_choose_request( reload_fixture &fixture, Character &who,
inline                                    const repair_activity_choice &choice )
inline {
    return fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "repair_choice", choice );
    } );
}

inline repair_activity_actor &repair_actor( Character &who )
inline {
    auto *actor = dynamic_cast<repair_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( who.mind().activity );
    REQUIRE( actor );
    return *actor;
}

inline vehicle_control_selection mounted_repair_choice( Character &who, vehicle &target,
inline         const itype_id &type = itype_id( "test_owned_repair_tool" ) )
inline {
    const int part = install_test_appliance( who, target, "veh_tools_workshop" );
    auto &tools = target.get_tools( target.part( part ) );
    tools.emplace_back( type, calendar::turn, -1, &g->runtime() );
    ccb::domains::vehicles::power_grid::discharge_battery( target,  get_map(), INT_MAX );
    ccb::domains::vehicles::power_grid::charge_battery( target,  get_map(), 10000 );
    auto result = control_choice( who, target, "repair" );
    result.position = target.abs_part_pos( target.part( part ) );
    result.repair.emplace();
    result.repair->vehicle_id = result.vehicle_id;
    result.repair->position = result.position;
    result.repair->part = target.part( part ).get_base().uid().get_value();
    result.repair->installed_tool = tools.back().uid().get_value();
    result.repair->tool = tools.back().typeId().str();
    result.repair->method = "repair_metal";
    who.set_moves( 100 );
    return result;
}

inline item empty_station_tool()
inline {
    item tool( itype_id( "welder" ), calendar::turn, -1, &g->runtime() );
    ccb::domains::items::clear_items( tool );
    tool.set_damage( itype::damage_scale );
    tool.set_var( "station_test_owner", "remote" );
    REQUIRE( tool.empty() );
    REQUIRE( ccb::domains::items::toolmods( tool ).empty() );
    return tool;
}

inline vehicle_control_selection station_choice( Character &who, vehicle &target, int part )
inline {
    auto choice = control_choice( who, target, "toolstation" );
    choice.position = target.abs_part_pos( target.part( part ) );
    choice.toolstation.emplace();
    choice.toolstation->part_id = target.part( part ).get_base().uid().get_value();
    return choice;
}

inline vehicle_control_selection instant_tool_choice( Character &who, vehicle &target, int part )
inline {
    auto choice = control_choice( who, target, "tool_use" );
    choice.position = target.abs_part_pos( target.part( part ) );
    const auto options = vehicle_tool_use_options( target, choice.position );
    REQUIRE( options.size() == 1 );
    choice.tool_use = options.front();
    REQUIRE( valid_vehicle_tool_use( who, get_map(), target, choice.position, *choice.tool_use ) );
    return choice;
}

inline item_location portable_saw( Character &who )
inline {
    item saw( itype_id( "reciprocating_saw" ) );
    item battery( itype_id( "heavy_battery_cell" ) );
    battery.ammo_set( itype_id( "battery" ), 100 );
    REQUIRE( saw.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    who.set_wielded_item( std::move( saw ) );
    REQUIRE( who.get_wielded_item()->type->get_use( "HACKSAW" ) );
    return who.get_wielded_item();
}

inline std::string saw_request( reload_fixture &fixture, Character &who, const tripoint_abs_ms &target )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( who, who.get_wielded_item() ) );
        out.member( "item_type", who.get_wielded_item()->typeId() );
        out.member( "method", "HACKSAW" );
        out.member( "target", target );
    } );
}

inline vehicle_control_selection mounted_saw_choice( Character &who, vehicle &car,
inline         const std::string &type = "reciprocating_saw" )
inline {
    const int part = install_test_appliance( who, car, "veh_tools_workshop" );
    car.get_tools( car.part( part ) ).emplace_back(
        itype_id( type ), calendar::turn, -1, &g->runtime() );
    auto choice = control_choice( who, car, "tool_use" );
    choice.position = car.abs_part_pos( car.part( part ) );
    const auto source = capture_mounted_tool( car, choice.position, itype_id( type ), "HACKSAW" );
    REQUIRE( source );
    choice.tool_use = source->tool;
    choice.tool_use->target = who.pos_abs() + tripoint( 0, 1, 0 );
    get_map().furn_set( get_map().get_bub( *choice.tool_use->target ),
                        furn_str_id( "test_f_hacksaw2" ) );
    REQUIRE( valid_vehicle_tool_use( who, get_map(), car, choice.position, *choice.tool_use ) );
    return choice;
}

struct owned_turret_fixture : vehicle_control_fixture {
    vehicle &rig( Character &who, units::angle direction = 0_degrees ) {
        map &here = get_map();
        who.setpos( here, tripoint_bub_ms( 55, 55, 0 ) );
        vehicle *car = here.add_vehicle( vproto_id( "test_turret_rig" ),
                                         tripoint_bub_ms( 60, 60, 0 ), direction, 0,
                                         veh_spawn_status::PRISTINE, false, true );
        REQUIRE( car );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(car),  here, point_rel_ms::zero, vpart_id( "controls" ) ) >= 0 );
        car->set_owner( who.get_faction()->id );
        car->is_locked = false;
        ccb::domains::vehicles::power_grid::charge_battery( *(car),  here, 1000, false );
        who.setpos( here, car->bub_part_pos( here, 0 ) );
        who.set_moves( 100 );
        REQUIRE_FALSE( who.is_dead_state() );
        return *car;
    }
    int install( vehicle &car, const point_rel_ms &mount = point_rel_ms::zero ) {
        map &here = get_map();
        if( mount != point_rel_ms::zero ) {
            REQUIRE( ccb::domains::vehicles::topology::install_part( car,  here, mount, vpart_id( "turret_mount" ) ) >= 0 );
        }
        const int index = ccb::domains::vehicles::topology::install_part( car,  here, mount, vpart_id( "turret_test_multimag_turret_gun" ) );
        REQUIRE( index >= 0 );
        item gun( car.part( index ).get_base() );
        gun.faults.clear();
        gun.set_flag( flag_id( "NEVER_JAMS" ) );
        item magazine( itype_id( "glockmag" ) );
        magazine.ammo_set( itype_id( "9mm" ), 15 );
        REQUIRE( gun.put_in( magazine, pocket_type::MAGAZINE_WELL ).success() );
        car.part( index ).set_base( std::move( gun ) );
        car.part( index ).enabled = false;
        REQUIRE( ccb::domains::vehicles::interaction::turret_query( car,  car.part( index ) ).query() == turret_data::status::ready );
        return index;
    }
    vehicle_control_selection choice( Character &who, vehicle &car, int index,
                                      const std::string &operation ) {
        auto result = control_choice( who, car, operation == "fire_direct" ? "turret_direct" : "turret" );
        result.position = car.abs_part_pos( car.part( index ) );
        vehicle_turret_selection selected;
        selected.operation = operation;
        selected.operator_position = who.pos_abs();
        selected.turrets.push_back( capture_vehicle_turret( car, car.part( index ) ) );
        if( operation != "targeting" && operation != "mode" ) {
            selected.target = result.position + tripoint( 0, 5, 0 );
        }
        result.turret = selected;
        return result;
    }
};

struct owned_harness_fixture : vehicle_control_fixture {
    vehicle *car = nullptr;
    monster *animal = nullptr;
    int harness = -1;
    void prepare( Character &who ) {
        map &here = get_map();
        car = here.add_vehicle( vproto_id( "test_turret_rig" ), tripoint_bub_ms( 60, 60, 0 ),
                                0_degrees, 0, veh_spawn_status::PRISTINE, false, true );
        REQUIRE( car );
        car->set_owner( who.get_faction()->id );
        harness = ccb::domains::vehicles::topology::install_part( *(car),  here, point_rel_ms( -1, 0 ), vpart_id( "yoke_harness" ) );
        REQUIRE( harness >= 0 );
        ccb::domains::maps::add_vehicle_to_cache( here,  car );
        who.setpos( here, car->bub_part_pos( here, harness ) + tripoint_rel_ms( 0, 1, 0 ) );
        who.set_moves( 100 );
        animal = g->place_critter_at( mtype_id( "mon_horse" ),
                                      who.pos_bub() + tripoint_rel_ms( 1, 0, 0 ) );
        REQUIRE( animal );
        animal->friendly = -1;
        animal->add_effect( efftype_id( "tied" ), 1_turns, true );
        animal->tied_item = cata::make_value<item>( itype_id( "rope_6" ) );
    }
    vehicle_control_selection choice( Character &who ) {
        auto result = control_choice( who, *car, "harness" );
        result.position = car->abs_part_pos( car->part( harness ) );
        result.harness = vehicle_harness_selection{ car->part( harness ).get_base().uid().get_value(),
                                                    animal->uid().get_value(), animal->pos_abs() };
        return result;
    }
};

inline spell &prepare_owned_test_spell( Character &who, const spell_id &id )
inline {
    if( &who != &get_avatar() && who.pos_abs() == get_avatar().pos_abs() ) {
        get_avatar().setpos( get_map(), who.pos_bub() + tripoint( 5, 0, 0 ) );
    }
    who.progression().magic->learn_spell( id, who, true );
    spell &selected = who.progression().magic->get_spell( id );
    selected.set_level( who, 1 );
    if( selected.skill().is_valid() ) {
        who.set_skill_level( selected.skill(), MAX_SKILL );
    }
    who.progression().magic->set_mana( who.progression().magic->max_mana( who ) );
    who.set_moves( 100 );
    return selected;
}

inline void finish_owned_casting_time( reload_fixture &fixture, Character &who )
inline {
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_SPELLCASTING" ) );
    who.set_moves( std::max( 100, who.mind().activity.moves_left + 100 ) );
    fixture.run( who, fixture.request( who, "step" ) );
    const auto *casting = dynamic_cast<const spellcasting_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( casting );
    REQUIRE( casting->pending_choice() );
    CHECK( who.mind().activity.moves_left == 0 );
}

inline item_location equip_cutting_tool( Character &who, bool torch )
inline {
    if( torch ) {
        REQUIRE( who.wear_item( item( itype_id( "test_goggles_welding" ) ), false ) );
    }
    item tool( itype_id( torch ? "test_oxytorch" : "tin_snips" ) );
    if( torch ) {
        tool.ammo_set( itype_id( "oxyacetylene" ) );
    }
    who.set_wielded_item( std::move( tool ) );
    who.set_moves( 1000 );
    return who.get_wielded_item();
}

inline std::string cutting_request( reload_fixture &fixture, Character &who,
inline                              const item_location &tool, bool torch, const tripoint_abs_ms &target )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( who, tool ) );
        out.member( "item_type", tool->typeId() );
        out.member( "method", torch ? "OXYTORCH" : "BOLTCUTTERS" );
        out.member( "target", target );
    } );
}

// Count native framework scans without relying on timings or test-only engine hooks.
class counted_zone_scan : public multi_mop_activity_actor
inline {
    public:
        std::shared_ptr<int> scans = std::make_shared<int>( 0 );
        std::unordered_set<tripoint_abs_ms> multi_activity_locations( Character & ) override {
            ++*scans;
            return {};
        }
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<counted_zone_scan>( *this );
        }
};

inline std::string fire_request( reload_fixture &fixture, Character &who, const item_location &tool,
inline                           const tripoint_bub_ms &target, const item_location &tinder = item_location() )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( who, tool ) );
        out.member( "item_type", tool->typeId() );
        out.member( "method", "firestarter" );
        out.member( "target", get_map().get_abs( target ) );
        out.member( "fire_target", tool_activity_target::capture( get_map(),
                get_map().get_abs( target ) ) );
        if( tinder ) {
            out.member( "fire_tinder", capture_item_source( who, tinder ) );
        }
    } );
}

inline std::string salvage_request( reload_fixture &fixture, Character &who, const item_location &tool,
inline                              const salvage_selection &selection )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( who, tool ) );
        out.member( "item_type", tool->typeId() );
        out.member( "method", "salvage" );
        out.member( "target", who.pos_abs() );
        out.member( "salvage", selection );
    } );
}

inline int salvage_count( Character *who, map &here, const tripoint_bub_ms &position,
inline                    const itype_id &type )
inline {
    int count = 0;
    if( who ) {
        who->visit_items( [&]( item * it, item * ) {
            if( it->typeId() == type ) {
                count += it->count();
            }
            return VisitResponse::NEXT;
        } );
    }
    for( const item &it : here.i_at( position ) ) {
        if( it.typeId() == type ) {
            count += it.count();
        }
    }
    if( const auto cargo = here.veh_at( position ).cargo() ) {
        for( const item &it : cargo->items() ) {
            if( it.typeId() == type ) {
                count += it.count();
            }
        }
    }
    return count;
}

// Exercise the real tool charge path with a native salvage actor. No production
// item needs a power requirement merely to test long salvage's settlement.
struct powered_salvage_tool {
    itype &type = *const_cast<itype *>( item::find_type( itype_id( "lighter" ) ) );
    restore_on_out_of_scope<decltype( type.use_methods )> restore{ type.use_methods };
    powered_salvage_tool() {
        type.use_methods.emplace( "salvage", use_function( std::make_unique<salvage_actor>() ) );
    }
};

inline salvage_selection select_salvage( Character &who, const item_location &target )
inline {
    salvage_selection selection;
    selection.target = capture_item_source( who, target );
    selection.type = target->typeId();
    return selection;
}

inline std::string salvage_batch_request( reload_fixture &fixture, Character &who,
inline                                    const item_location &tool, const std::vector<salvage_selection> &targets )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( who, tool ) );
        out.member( "item_type", tool->typeId() );
        out.member( "method", "salvage" );
        out.member( "target", who.pos_abs() );
        out.member( "salvage_batch", targets );
    } );
}

inline butchery_selection select_butchery( Character &who, const item_location &corpse,
inline                                     butcher_type action = butcher_type::DISMEMBER )
inline {
    butchery_selection selection;
    selection.corpse = capture_item_source( who, corpse );
    selection.type = ccb::domains::items::get_mtype( *(corpse) )->id;
    selection.action = action;
    return selection;
}

inline std::string butchery_request( reload_fixture &fixture, Character &who,
inline                               const std::vector<butchery_selection> &corpses )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "butcher" );
        out.member( "corpses", corpses );
    } );
}

inline std::string disassembly_request( reload_fixture &fixture, Character &who,
inline                                  const std::vector<disassembly_selection> &selected, bool recursive = false )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "disassemble" );
        out.member( "disassembly", selected );
        out.member( "recursive", recursive );
    } );
}

inline item_location disassembly_original( Character &who )
inline {
    map &here = get_map();
    return item_location( map_cursor( get_map(), who.pos_abs() ),
                          &here.add_item( who.pos_bub(), item( itype_id( "test_rag_bundle" ) ) ) );
}

inline item_location prepare_disassembly_work( reload_fixture &fixture, Character &who,
inline                                         const item_location &original )
inline {
    fixture.run( who, disassembly_request( fixture, who, { capture_disassembly( who, original, 1 ) } ) );
    REQUIRE( who.mind().activity );
    disassembly_preparation choice;
    choice.source = original->uid().get_value();
    choice.placement = craft_placement::work_on_ground;
    REQUIRE( validate_disassembly_preparation( who, capture_disassembly( who, original, 1 ), choice ) );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "disassembly_choice", choice );
    } ) );
    auto *actor = dynamic_cast<disassemble_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->target );
    return actor->target;
}

inline item_location chopping_tool( Character &who )
inline {
    who.set_wielded_item( item( itype_id( "ax" ) ) );
    who.set_moves( 1000 );
    return who.get_wielded_item();
}

inline std::string chopping_request( reload_fixture &fixture, Character &who,
inline                               const item_location &tool, bool tree, const tripoint_bub_ms &position )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( who, tool ) );
        out.member( "item_type", tool->typeId() );
        out.member( "method", tree ? "CHOP_TREE" : "CHOP_LOGS" );
        out.member( "target", get_map().get_abs( position ) );
    } );
}

inline std::string plank_request( reload_fixture &fixture, Character &who, const item_location &tool,
inline                            const lumber_selection &selection )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( who, tool ) );
        out.member( "item_type", tool->typeId() );
        out.member( "method", "LUMBER" );
        out.member( "target", who.pos_abs() );
        out.member( "lumber", selection );
    } );
}

inline item_location plank_log( Character &who )
inline {
    item &log = get_map().add_item_or_charges( who.pos_bub(), item( itype_id( "log" ) ) );
    return item_location( map_cursor( get_map(), who.pos_abs() ), &log );
}

inline std::string smash_request( reload_fixture &fixture, Character &who,
inline                            const tripoint_abs_ms &origin, const tripoint_abs_ms &target )
inline {
    map &here = get_map();
    const tripoint_bub_ms position = here.get_bub( target );
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "smash" );
        out.member( "origin", origin );
        out.member( "target", target );
        out.member( "terrain", here.ter( position ).id() );
        out.member( "furniture", here.furn( position ).id() );
        out.member( "vehicle", 0 );
        out.member( "bash", 999999 );
    } );
}

inline std::string vehicle_work_request( reload_fixture &fixture, Character &who,
inline                                   const vehicle_work_selection &selection )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "vehicle_work" );
        out.member( "work", selection );
        out.member( "duration", 0 );
    } );
}

inline vehicle *make_unconnected_appliance( Character &who, map &here, const tripoint_bub_ms &pos,
inline                                      bool wiring = false )
inline {
    vehicle *veh = here.add_vehicle( vproto_id( "none" ), pos, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    veh->add_tag( "APPLIANCE" );
    if( wiring ) {
        veh->add_tag( "WIRING" );
    }
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_id( "ap_standing_lamp" ) ) == 0 );
    veh->set_owner( who );
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    return veh;
}

inline vehicle_cable_endpoint cable_part_endpoint( const vehicle &veh )
inline {
    return { veh.abs_part_pos( 0 ), veh.uid().get_value(),
             veh.part( 0 ).get_base().uid().get_value(), veh.get_owner() };
}

inline std::string cable_use_request( reload_fixture &fixture, Character &who, const itype_id &cord,
inline                                const item_source &source, const cable_link_selection &choice )
inline {
    return fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", source );
        out.member( "item_type", cord );
        out.member( "method", "link_up" );
        out.member( "target", who.pos_abs() );
        out.member( "cable_link", choice );
    } );
}

} // namespace mp_inventory_test
