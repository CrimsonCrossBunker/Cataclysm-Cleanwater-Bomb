#include "domains/vehicles/vehicle_turret_control.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_harness.h"
#include "domains/vehicles/vehicle_electronics.h"
#include "domains/vehicles/vehicle_appliance.h"
#include "domains/vehicles/vehicle_water.h"
#include "domains/vehicles/vehicle_toolstation.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/map_selector.h"
#include "sim/world/world_session_hooks.h"

#include "domains/systems/calendar.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/coordinates.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/map/clzones.h"
#include "domains/npc/faction.h"
#include "domains/systems/color.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/event_bus.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "activities/player_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_use_internal.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle_wood_gasifier.h"

static const quality_id qual_SCREW( "SCREW" );
static const skill_id skill_mechanics( "mechanics" );

namespace
{

template<typename ControlActionFn>
void add_vehicle_security_and_activation_menu( vehicle &veh_self, veh_menu &menu, map *here,
        const vpart_position &vp, const tripoint_bub_ms &vppos,
        const std::vector<vehicle_part *> &vp_parts,
        Character &player_character, bool controls_here, bool player_inside,
        const ControlActionFn &control_action )
{
    if( !veh_self.is_appliance() ) {
        menu.add( _( "Examine vehicle" ) )
        .skip_theft_check()
        .skip_locked_check()
        .hotkey( "EXAMINE_VEHICLE" )
        .on_submit( [&veh_self, here, vp] {
            ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            ( here != nullptr ? here->world() : nullptr );
            if( wr == nullptr )
            {
                return;
            }
            const vpart_position non_fake( veh_self, veh_self.get_non_fake_part( vp.part_index() ) );
            const point_rel_ms start_pos = non_fake.mount_pos().rotate( 2 );
            ccb::domains::game::exam_vehicle( *wr, veh_self, start_pos, non_fake.mount_pos3().z() );
        } );

        menu.add( veh_self.tracking_on ? _( "Forget vehicle position" ) : _( "Remember vehicle position" ) )
        .skip_theft_check()
        .skip_locked_check()
        .keep_menu_open()
        .hotkey( "TOGGLE_TRACKING" )
        .on_submit( [&veh_self] { veh_self.toggle_tracking(); } );

        ccb::internal::vehicle_use_split::add_vehicle_board_seat_menu(
            veh_self, menu, here, vp, vppos, player_character, player_inside );
    }

    if( veh_self.has_visible_effect() ) {
        menu.add( _( "Examine vehicle effects" ) )
        .skip_theft_check()
        .skip_locked_check()
        .on_submit( [&veh_self] { ccb::domains::vehicles::interaction::display_effects( veh_self ); } );
    }

    ccb::internal::vehicle_use_split::add_vehicle_hood_menu(
        veh_self, menu, here, player_character );

    const bool has_immobilizer =
        ccb::domains::vehicles::interaction::has_active_immobilizer( veh_self );

    if( ( veh_self.is_locked || has_immobilizer ) && controls_here ) {
        if( veh_self.character_has_matching_key( player_character ) ) {
            menu.add( _( "Unlock with key fob" ) )
            .skip_theft_check()
            .skip_locked_check()
            .hotkey( "UNLOCK_DOOR" )
            .on_submit( [&veh_self, &player_character, vppos] {
                veh_self.try_unlock_with_key( player_character, &vppos );
            } );
        }
        if( player_inside ) {
            ///\EFFECT_MECHANICS speeds up vehicle hotwiring
            const float skill = std::max( 1.0f, player_character.get_skill_level( skill_mechanics ) );
            const time_duration required_time = 6000_seconds / skill;
            const std::string time_string = colorize( to_string( player_character.world(), required_time,
                                            true ),
                                            c_light_gray );
            std::string description = _( "Attempt to hotwire the car using a screwdriver." );
            description += "\n";
            description += _( "Time to complete: " );
            description += time_string;

            menu.add( _( "Hotwire" ) )
            .skip_theft_check()
            .enable( player_character.crafting_inventory().has_quality( qual_SCREW ) )
            .desc( description )
            .skip_locked_check()
            .hotkey( "HOTWIRE" )
            .on_submit( [control_action] { control_action( "hotwire" ); } );
        }

        if( !veh_self.is_alarm_on &&
            ccb::domains::vehicles::interaction::has_security_working( veh_self,  *here ) ) {
            menu.add( _( "Trigger the alarm" ) )
            .skip_theft_check()
            .desc( _( "Trigger the alarm to make noise." ) )
            .skip_locked_check()
            .hotkey( "TOGGLE_ALARM" )
            .on_submit( [control_action] { control_action( "alarm" ); } );
        }
    }

    if( veh_self.is_alarm_on && controls_here && !veh_self.is_moving() && player_inside ) {
        menu.add( _( "Try to smash alarm" ) )
        .skip_theft_check()
        .skip_locked_check()
        .hotkey( "TOGGLE_ALARM" )
        .on_submit( [control_action] { control_action( "smash_alarm" ); } );
    }
    for( const vpart_reference &act_vp : veh_self.get_all_parts() ) {
        vehicle_part &part = act_vp.part();
        if( !act_vp.info().has_activation_handler || part.is_broken() ||
            !part.is_available() ) {
            continue;
        }
        menu.add( string_format( _( "Activate  %s" ), part.name() ) )
        .on_submit( [&veh_self, &part, &player_character] {
            ccb::sim::scripting::active_domain_script_port(
                player_character.world() != nullptr ? player_character.world() : veh_self.world() )
            .invoke_vehicle_part_activation_handler(
                part.info().id.str(), veh_self, part, player_character );
        } );
    }
}

template<typename ControlActionFn>
void add_wood_gasifier_menu( vehicle &veh_self, map *here, Character &player_character,
                             veh_menu &menu, const vpart_position &vp,
                             bool remote, bool controls_here,
                             const ControlActionFn &/*control_action*/ )
{
    if( remote || here == nullptr || !veh_self.has_part( "WOOD_GASIFIER" ) ||
        ( !controls_here && !vp.avail_part_with_feature( "WOOD_GASIFIER" ).has_value() ) ) {
        return;
    }
    const tripoint_bub_ms pos = vp.pos_bub( *here );
    menu.add( _( "Operate wood gasifier" ) )
    .skip_theft_check()
    .on_submit( [&veh_self, here, &player_character, pos] {
        ccb::domains::vehicles::gasifier::open_wood_gasifier_menu(
            veh_self, *here, player_character, pos );
    } );
}

void add_smart_controller_menu( vehicle &veh_self, veh_menu &menu, bool has_electronic_controls )
{
    if( !has_electronic_controls || !veh_self.has_part( "SMART_ENGINE_CONTROLLER" ) ) {
        return;
    }
    menu.add( _( "Smart controller settings" ) )
    .hotkey( "CONTROL_SMART_ENGINE" )
    .on_submit( [&veh_self] {
        if( !veh_self.smart_controller_cfg )
        {
            veh_self.smart_controller_cfg = smart_controller_config();
        }

        ccb::sim::prompts::run_smart_controller_ui(
            veh_self.has_enabled_smart_controller,
            veh_self.smart_controller_cfg->battery_lo,
            veh_self.smart_controller_cfg->battery_hi );
        for( const vpart_reference &ctrl_vp : veh_self.get_avail_parts( "SMART_ENGINE_CONTROLLER" ) )
        {
            ctrl_vp.part().enabled = veh_self.has_enabled_smart_controller;
        }
    } );
}

template<typename ControlActionFn>
void add_vehicle_driving_and_electronics_menu( vehicle &veh_self, veh_menu &menu, map *here,
        const vpart_position &vp, Character &player_character, bool remote, bool controls_here,
        bool player_is_driving, bool has_electronic_controls,
        const ControlActionFn &control_action )
{
    if( remote ) {
        menu.add( _( "Stop controlling" ) )
        .hotkey( "RELEASE_CONTROLS" )
        .skip_theft_check()
        .on_submit( [control_action] {
            control_action( "release" );
        } );
    } else {
        if( veh_self.has_part( "ENGINE" ) ) {
            if( ( controls_here && player_is_driving ) || ( remote && veh_self.engine_on ) ) {
                menu.add( _( "Stop driving" ) )
                .hotkey( "TOGGLE_ENGINE" )
                .skip_theft_check()
                .on_submit( [control_action] {
                    control_action( "stop_driving" );
                } );
            } else if( controls_here &&
                       ccb::domains::vehicles::fuel::has_engine_type_not( veh_self,
                               ccb::internal::vehicle_use_split::fuel_type_muscle_id(), true ) ) {
                menu.add( veh_self.engine_on ? colorize( _( "Turn off the engine" ),
                          c_pink ) : _( "Turn on the engine" ) )
                .hotkey( "TOGGLE_ENGINE" )
                .skip_theft_check()
                .on_submit( [&veh_self, control_action] {
                    control_action( veh_self.engine_on ? "stop" : "start" );
                } );
            }
        }

        if( player_is_driving ) {
            menu.add( _( "Let go of controls" ) )
            .hotkey( "RELEASE_CONTROLS" )
            .skip_locked_check() // in case player somehow controls locked vehicle
            .skip_theft_check()
            .on_submit( [control_action] {
                control_action( "release" );
            } );

            menu.add( _( "Pull handbrake" ) )
            .hotkey( "PULL_HANDBRAKE" )
            .on_submit( [here] { handbrake( *here ); } );

            ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                               ( here != nullptr ? here->world() : nullptr );
            menu.add( veh_self.turning_arc ? _( "Cancel turning assistance" ) :
                      _( "Choose turning control point" ) )
            .skip_theft_check()
            .on_submit( [wr] {
                if( wr != nullptr )
                {
                    ccb::domains::game::vehicle_turning_assist( *wr );
                }
            } );

            menu.add( ( wr != nullptr && ccb::domains::game::is_vehicle_guidance( *wr ) )
                      ? _( "Hide driving guidance" ) :
                      _( "Show driving guidance" ) )
            .skip_theft_check()
            .on_submit( [wr] {
                if( wr != nullptr )
                {
                    ccb::domains::game::toggle_vehicle_guidance( *wr );
                }
            } );
        }

        const bool has_engine_or_fuel_controls = ( veh_self.engines.size() > 1 ) ||
        std::any_of( veh_self.engines.begin(), veh_self.engines.end(), [&]( int engine_idx ) {
            return veh_self.parts[engine_idx].info().engine_info->fuel_opts.size() > 1;
        } );

        if( controls_here && has_engine_or_fuel_controls ) {
            menu.add( _( "Control individual engines" ) )
            .skip_theft_check()
            .hotkey( "CONTROL_ENGINES" )
            .on_submit( [control_action] { control_action( "engines" ); } );
        }
    }

    if( veh_self.transmission().type == "AMT" && ( controls_here || remote ) ) {
        menu.add( _( "AMT shift mode" ) )
        .enable( veh_self.has_gear_selector() )
        .skip_theft_check()
        .on_submit( [control_action] { control_action( "transmission_mode" ); } );
    }

    add_wood_gasifier_menu( veh_self, here, player_character, menu, vp, remote, controls_here,
                            control_action );

    if( controls_here && veh_self.has_part( "AUTOPILOT" ) && has_electronic_controls ) {
        menu.add( _( "Control autopilot" ) )
        .skip_theft_check()
        .hotkey( "CONTROL_AUTOPILOT" )
        .on_submit( [control_action] { control_action( "autopilot" ); } );
    }

    if( veh_self.is_appliance() || vp.avail_part_with_feature( "CTRL_ELECTRONIC" ) ) {
        ccb::domains::vehicles::interaction::build_electronics_menu( veh_self,  *here, menu );
    }

    add_smart_controller_menu( veh_self, menu, has_electronic_controls );
}

template<typename ControlActionFn>
void add_vehicle_turret_and_cable_menu( vehicle &veh_self, veh_menu &menu, map *here,
                                        const vpart_position &vp, const tripoint_bub_ms &vppos,
                                        Character &player_character, bool controls_here,
                                        bool power_linked, bool item_linked, bool tow_linked,
                                        const ControlActionFn &control_action )
{
    const turret_data turret = ccb::domains::vehicles::interaction::turret_query( veh_self,
                               vp.pos_abs( ) );

    if( turret.can_unload() ) {
        menu.add( string_format( _( "Unload %s" ), turret.name() ) )
        .hotkey( "UNLOAD_TURRET" )
        .skip_locked_check()
        .on_submit( [&veh_self, vppos, here, &player_character] {
            item_location loc = ccb::domains::vehicles::interaction::turret_query( veh_self,  here, vppos ).base();
            ccb::domains::character::unload( player_character,  loc );
        } );
    }

    if( turret.can_reload() ) {
        menu.add( string_format( _( "Reload %s" ), turret.name() ) )
        .hotkey( "RELOAD_TURRET" )
        .skip_locked_check()
        .on_submit( [&veh_self, vppos, here, &player_character] {
            item_location loc = ccb::domains::vehicles::interaction::turret_query( veh_self,  here, vppos ).base();
            item::reload_option opt = player_character.select_ammo( loc, true );
            if( opt )
            {
                reload_activity_actor reload_act( std::move( opt ) );
                player_character.assign_activity( reload_act );
            }
        } );
    }

    if( controls_here && veh_self.has_part( "TURRET" ) ) {
        menu.add( _( "Set turret targeting modes" ) )
        .hotkey( "TURRET_TARGET_MODE" )
        .skip_theft_check()
        .on_submit( [&veh_self, here, vppos, &player_character] {
            use_vehicle_turrets( player_character, *here, veh_self, here->get_abs( vppos ), "targeting" );
        } );

        menu.add( _( "Set turret firing modes" ) )
        .hotkey( "TURRET_FIRE_MODE" )
        .skip_theft_check()
        .on_submit( [&veh_self, here, vppos, &player_character] {
            use_vehicle_turrets( player_character, *here, veh_self, here->get_abs( vppos ), "mode" );
        } );

        // We can also fire manual turrets with ACTION_FIRE while standing at the controls.
        menu.add( _( "Aim turrets manually" ) )
        .hotkey( "TURRET_MANUAL_AIM" )
        .skip_theft_check()
        .on_submit( [&veh_self, here, vppos, &player_character] {
            use_vehicle_turrets( player_character, *here, veh_self, here->get_abs( vppos ), "aim_manual" );
        } );

        // This lets us manually override and set the target for the automatic turrets instead.
        menu.add( _( "Aim automatic turrets" ) )
        .hotkey( "TURRET_MANUAL_OVERRIDE" )
        .skip_theft_check()
        .on_submit( [&veh_self, here, vppos, &player_character] {
            use_vehicle_turrets( player_character, *here, veh_self, here->get_abs( vppos ), "aim_auto" );
        } );

        menu.add( _( "Aim individual turret" ) )
        .hotkey( "TURRET_SINGLE_FIRE" )
        .skip_theft_check()
        .on_submit( [&veh_self, here, vppos, &player_character] {
            use_vehicle_turrets( player_character, *here, veh_self, here->get_abs( vppos ), "aim_single" );
        } );
    }

    if( controls_here ) {
        if( veh_self.has_part( "HORN" ) ) {
            menu.add( _( "Honk horn" ) )
            .skip_theft_check()
            .skip_locked_check()
            .hotkey( "SOUND_HORN" )
            .on_submit( [control_action] { control_action( "horn" ); } );
        }
    }

    if( power_linked ) {
        menu.add( _( "Disconnect power connections" ) )
        .enable( !item_linked && !tow_linked )
        .desc( string_format( !item_linked && !tow_linked ? "" : _( "Remove other cables first" ) ) )
        .skip_locked_check()
        .hotkey( "DISCONNECT_CABLES" )
        .on_submit( [here, &veh_self, vp, &player_character] {
            ccb::domains::vehicles::topology::unlink_cables( veh_self,  *here, vp.mount_pos3(), player_character, true, true, true );
            ccb::domains::character::pause( player_character );
        } );
    }
    if( item_linked || tow_linked ) {
        std::string menu_text = item_linked && tow_linked ? _( "Disconnect items and tow cables" ) :
                                item_linked ? _( "Disconnect items" ) : _( "Disconnect tow cables" );
        menu.add( menu_text )
        .skip_locked_check()
        .hotkey( "DISCONNECT_CABLES" )
        .on_submit( [here, &veh_self, vp, &player_character] {
            ccb::domains::vehicles::topology::unlink_cables( veh_self,  *here, vp.mount_pos3(), player_character, true, true, false );
            ccb::domains::character::pause( player_character );
        } );
    }
}

void add_vehicle_tools_and_cargo_menu( vehicle &veh_self, veh_menu &menu, map *here,
                                       const vpart_position &vp, const tripoint_bub_ms &vppos,
                                       Character &player_character, bool with_pickup )
{
    for( const auto &[tool_item, hk] : vp.get_tools( *here ) ) {
        const itype_id &tool_type = tool_item.typeId();
        if( !tool_type->has_use() ) {
            continue; // passive tool
        }
        if( hk == -1 ) {
            continue; // skip old passive tools
        }
        if( tool_type->use_methods.size() == 1 &&
            immediate_vehicle_tool_method( tool_type->use_methods.begin()->first ) ) {
            continue; // Stable owner-aware entries are added below.
        }
        const auto &[tool_ammo, ammo_amount] = ccb::domains::vehicles::interaction::tool_ammo_available(
                veh_self,  *here, tool_type );
        bool enabled;
        if( !tool_type->firing_requirements.empty() ) {
            item tmp( tool_type, calendar::now( veh_self.world() ) );
            ccb::domains::vehicles::interaction::prepare_tool( veh_self,  *here, tmp );
            enabled = ccb::domains::items::feasible_tool_uses( tmp,  /*external_pool=*/0 ) >= 1;
        } else {
            enabled = ammo_amount >= tool_item.typeId()->charges_to_use();
        }
        menu.add( string_format( _( "Use %s" ), tool_type->nname( 1 ) ) )
        .enable( enabled )
        .hotkey( hk )
        .skip_locked_check( tool_ammo.is_null() ||
                            tool_ammo->ammo->type != ccb::internal::vehicle_use_split::ammo_battery_id() )
        .on_submit( [&veh_self, vppos, tool_type, here] { vehicle::use_vehicle_tool( veh_self, here, vppos, tool_type ); } );
    }

    add_vehicle_tool_use_menu( menu, *here, veh_self, here->get_abs( vppos ) );
    add_vehicle_appliance_menu( menu, *here, veh_self, here->get_abs( vppos ) );

    const std::vector<vpart_reference> vp_cargo = vp.cargo_parts( true, true );
    const bool cargo_locked = veh_self.is_tile_cargo_locked_from( *here, vp.pos_bub( *here ),
                              &player_character );
    // Whether vehicle part (cargo) contains items, and whether map tile (ground) has items
    if( with_pickup && (
            here->has_items( vp.pos_bub( *here ) ) ||
            ( !cargo_locked &&
    std::any_of( vp_cargo.begin(), vp_cargo.end(), []( const vpart_reference & vpr ) {
    return !vpr.items().empty();
    } ) ) ) ) {
        menu.add( _( "Get items" ) )
        .hotkey( "GET_ITEMS" )
        .skip_locked_check()
        .skip_theft_check()
        .on_submit( [&veh_self, here, vppos] {
            if( ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                ( here != nullptr ? here->world() : nullptr ) )
            {
                ccb::domains::game::pickup( *wr, vppos );
            }
        } );
    }

    const std::optional<vpart_reference> vp_curtain = vp.avail_part_with_feature( "CURTAIN" );
    if( vp_curtain && !vp_curtain->part().open ) {
        menu.add( _( "Peek through the closed curtains" ) )
        .hotkey( "CURTAIN_PEEK" )
        .skip_locked_check()
        .on_submit( [&veh_self, here, vppos] {
            ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            ( here != nullptr ? here->world() : nullptr );
            ccb::sim::messages::push( wr, _( "You carefully peek through the curtains." ) );
            if( wr != nullptr )
            {
                ccb::domains::game::peek( *wr, vppos );
            }
        } );
    }

    add_vehicle_water_menu( menu, *here, veh_self, here->get_abs( vppos ) );
}

template<typename ControlActionFn>
void add_vehicle_parts_and_doors_menu( vehicle &veh_self, veh_menu &menu, map *here,
                                       const vpart_position &vp, const tripoint_bub_ms &vppos,
                                       const tripoint_bub_ms &p, Character &player_character,
                                       bool remote, const ControlActionFn &control_action )
{
    const std::optional<vpart_reference> vp_monster_capture =
        vp.avail_part_with_feature( "CAPTURE_MONSTER_VEH" );
    if( vp_monster_capture ) {
        const size_t mc_idx = vp_monster_capture->part_index();
        menu.add( _( "Capture or release a creature" ) )
        .hotkey( "USE_CAPTURE_MONSTER_VEH" )
        .on_submit( [&veh_self, mc_idx, vppos, here] { ccb::domains::vehicles::interaction::use_monster_capture( veh_self,  mc_idx, here, vppos ); } );
    }

    const std::optional<vpart_reference> vp_furniture_tiedown =
        vp.avail_part_with_feature( "FURNITURE_TIEDOWN" );
    if( vp_furniture_tiedown ) {
        const size_t mc_idx = vp_furniture_tiedown->part_index();
        menu.add( _( "Tie down or remove a furniture" ) )
        .hotkey( "USE_TIEDOWN_FURNITURE_VEH" )
        .on_submit( [&veh_self, mc_idx, vppos, here] { ccb::domains::vehicles::interaction::use_tiedown_furniture( veh_self,  mc_idx, here, vppos ); } );
    }

    const std::optional<vpart_reference> vp_bike_rack = vp.avail_part_with_feature( "BIKE_RACK_VEH" );
    if( vp_bike_rack ) {
        ccb::domains::vehicles::interaction::build_bike_rack_menu( veh_self,  *here, menu,
                vp_bike_rack->part_index() );
    }

    const std::optional<vpart_reference> vp_harness = vp.avail_part_with_feature( "ANIMAL_CTRL" );
    if( vp_harness ) {
        const size_t hn_idx = vp_harness->part_index();
        menu.add( _( "Harness an animal" ) )
        .hotkey( "USE_ANIMAL_CTRL" )
        .on_submit( [&veh_self, hn_idx, here, vppos] { ccb::domains::vehicles::interaction::use_harness( veh_self,  hn_idx, here, vppos ); } )
        .skip_theft_check();
    }

    if( vp.avail_part_with_feature( "PLANTER" ) ) {
        menu.add( _( "Reload seed drill with seeds" ) )
        .hotkey( "USE_PLANTER" )
        .on_submit( [&veh_self, vppos, here] { ccb::domains::vehicles::interaction::reload_seeds( veh_self,  here, vppos ); } );
    }

    const std::optional<vpart_reference> vp_workbench = vp.avail_part_with_feature( "WORKBENCH" );
    if( vp_workbench ) {
        const size_t wb_idx = vp_workbench->part_index();
        menu.add( string_format( _( "Craft at the %s" ), vp_workbench->part().name() ) )
        .hotkey( "USE_WORKBENCH" )
        .skip_locked_check()
        .on_submit( [&veh_self, wb_idx, vppos, &player_character] {
            const vpart_reference wb_ref( veh_self, wb_idx );
            iexamine::workbench_internal( player_character, vppos, wb_ref );
        } );
    }

    // Browsing is not a transfer: incompatible legacy tools remain detachable
    // instead of being silently moved into the menu viewer's inventory.
    add_vehicle_toolstation_menu( menu, *here, veh_self, here->get_abs( vppos ) );

    if( ccb::domains::vehicles::topology::is_foldable( veh_self ) && !remote ) {
        menu.add( string_format( _( "Fold %s" ), veh_self.name ) )
        .hotkey( "FOLD_VEHICLE" )
        .skip_theft_check()
        .skip_locked_check()
        .on_submit( [control_action] { control_action( "fold" ); } );
    }

    ccb::internal::vehicle_use_split::add_vehicle_door_locks_menu(
        veh_self, menu, here, p, player_character );
}

} // namespace

void ccb::domains::vehicles::interaction::build_interact_menu( vehicle &veh_self,  veh_menu &menu,
        map *here, const tripoint_bub_ms &p,
        bool with_pickup )
{
    const optional_vpart_position ovp = here->veh_at( p );
    if( !ovp ) {
        debugmsg( "vehicle::build_interact_menu couldn't find vehicle at %s", p.to_string() );
        return;
    }
    const vpart_position vp = *ovp;
    const tripoint_bub_ms vppos = vp.pos_bub( *here );

    std::vector<vehicle_part *> vp_parts = veh_self.get_parts_at( here, vppos, "",
                                           part_status_flag::working );

    // @returns true if pos contains available part with a flag
    const auto has_part_here = [vp_parts]( const std::string & flag ) {
        return std::any_of( vp_parts.begin(), vp_parts.end(), [flag]( const vehicle_part * vp_part ) {
            return vp_part->info().has_flag( flag );
        } );
    };

    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                       ( here != nullptr ? here->world() : nullptr );
    const bool remote = wr != nullptr && ccb::domains::game::remoteveh( *wr ) == &veh_self;
    const bool has_electronic_controls = remote
                                         ? veh_self.has_parts( {"CTRL_ELECTRONIC", "REMOTE_CONTROL"} ).any()
                                         : has_part_here( "CTRL_ELECTRONIC" );
    const bool controls_here = has_part_here( "CONTROLS" );
    if( wr == nullptr ) {
        return;
    }
    Character &player_character = wr->player();
    const bool player_is_driving = veh_self.player_in_control( *here, player_character );
    const bool player_inside = here->veh_at( player_character.pos_abs() ) ?
                               &here->veh_at( player_character.pos_abs() )->vehicle() == ( &veh_self ) :
                               false;
    const auto control_action = [&veh_self, here, wr, vppos, &player_character,
               remote_source = menu.remote_controller]( const std::string & action ) {
        Character &who = player_character;
        const auto selection = action == "autopilot" ?
                               query_vehicle_autopilot( who, *here, veh_self, here->get_abs( vppos ), remote_source ) :
                               action == "engines" ? query_vehicle_engines( who, *here, veh_self, here->get_abs( vppos ),
                                       remote_source ) :
                               query_vehicle_control( who, *here, veh_self, here->get_abs( vppos ), action, remote_source );
        if( selection && ( wr->mp_hooks() == nullptr ||
                           !wr->mp_hooks()->client_vehicle_control( *wr, *selection ) ) ) {
            execute_vehicle_control( who, *here, *selection, remote_source );
        }
    };
    bool power_linked = false;
    bool item_linked = false;
    bool tow_linked = false;
    for( vehicle_part *vp_part : vp_parts ) {
        power_linked = power_linked || vp_part->info().has_flag( VPFLAG_POWER_TRANSFER );
        item_linked = item_linked || vp_part->has_flag( vp_flag::linked_flag );
        tow_linked = tow_linked || vp_part->info().has_flag( "TOW_CABLE" );
    }

    add_vehicle_security_and_activation_menu( veh_self, menu, here, vp, vppos, vp_parts,
            player_character, controls_here, player_inside, control_action );
    add_vehicle_driving_and_electronics_menu( veh_self, menu, here, vp, player_character, remote,
            controls_here, player_is_driving, has_electronic_controls, control_action );
    add_vehicle_turret_and_cable_menu( veh_self, menu, here, vp, vppos, player_character,
                                       controls_here, power_linked, item_linked, tow_linked, control_action );
    add_vehicle_tools_and_cargo_menu( veh_self, menu, here, vp, vppos, player_character,
                                      with_pickup );
    add_vehicle_parts_and_doors_menu( veh_self, menu, here, vp, vppos, p, player_character,
                                      remote, control_action );
}

void ccb::domains::vehicles::interaction::interact_with( vehicle &veh_self,  map *here,
        const tripoint_bub_ms &p, bool with_pickup )
{
    const optional_vpart_position ovp = here->veh_at( p );
    if( !ovp ) {
        debugmsg( "interact_with called at %s and no vehicle is found", p.to_string() );
        return;
    }

    veh_menu menu( veh_self, _( "Select an action" ) );
    do {
        menu.reset();
        ccb::domains::vehicles::interaction::build_interact_menu( veh_self,  menu, here, p, with_pickup );
    } while( menu.query() );
}
