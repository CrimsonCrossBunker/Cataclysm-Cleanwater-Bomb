#include "domains/vehicles/vehicle_turret_control.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_sleep.h"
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
#include "domains/systems/coordinates.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/actor_defs_vehicle_leisure.h"
#include "domains/map/clzones.h"
#include "domains/npc/faction.h"
#include "domains/systems/color.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/world/world_runtime.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "activities/player_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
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
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_wood_gasifier.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_use_internal.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const ammotype ammo_battery( "battery" );
static const fault_id fault_engine_starter( "fault_engine_starter" );
static const itype_id fuel_type_battery( "battery" );
static const itype_id fuel_type_muscle( "muscle" );
static const itype_id fuel_type_none( "null" );
static const itype_id fuel_type_wind( "wind" );
static const itype_id itype_power_cord( "power_cord" );
static const vpart_id vpart_horn_bicycle( "horn_bicycle" );

const ammotype &ccb::internal::vehicle_use_split::ammo_battery_id()
{
    return ammo_battery;
}

const itype_id &ccb::internal::vehicle_use_split::fuel_type_battery_id()
{
    return fuel_type_battery;
}

const itype_id &ccb::internal::vehicle_use_split::fuel_type_muscle_id()
{
    return fuel_type_muscle;
}

void handbrake( map &here )
{
    if( here.world() != nullptr ) {
        brake_vehicle( here.world()->player(), here );
    }
}

namespace
{
void run_electronics_menu( map &here, vehicle &target, const std::string &submenu,
                           const item_location *remote_source = nullptr )
{
    ccb::sim::WorldRuntime *const wr = target.world() != nullptr ? target.world() : here.world();
    if( wr == nullptr ) {
        return;
    }
    Character &who = wr->player();
    const character_action_guard lifetime( who );
    const int64_t id = target.uid().get_value();
    while( lifetime ) {
        vehicle *current = vehicle::find_vehicle_by_uid( here, id );
        if( !current ) {
            return;
        }
        const auto position = vehicle_electronics_position( who, here, *current, remote_source );
        if( !position ) {
            return;
        }
        const auto selection = query_vehicle_electronics( who, here, *current, *position,
                               remote_source, submenu );
        if( !selection || ( wr->mp_hooks() != nullptr &&
                            wr->mp_hooks()->client_vehicle_control( *wr, *selection ) ) ||
            !execute_vehicle_control( who, here, *selection, remote_source ) ) {
            return;
        }
        // Native bulk door actions close their submenu; individual switches stay open.
        if( submenu == "doors" && selection->electronics->part_id == 0 ) {
            return;
        }
    }
}

void submit_electronic_switch( map &here, int64_t vehicle_id,
                               const vehicle_electronics_selection &choice,
                               const item_location *remote_source )
{
    vehicle *target = vehicle::find_vehicle_by_uid( here, vehicle_id );
    if( !target ) {
        return;
    }
    ccb::sim::WorldRuntime *const wr = target->world() != nullptr ? target->world() : here.world();
    if( wr == nullptr ) {
        return;
    }
    Character &who = wr->player();
    const bool allow_locked = vehicle_electronics_allowed_when_locked( choice );
    const auto position = vehicle_electronics_position( who, here, *target, remote_source,
                          allow_locked );
    if( !position ) {
        who.add_msg_if_player( _( "You cannot operate these vehicle controls right now." ) );
        return;
    }
    auto selection = query_vehicle_control( who, here, *target, *position, "electronics",
                                            remote_source, allow_locked );
    if( selection ) {
        selection->electronics = choice;
        if( wr->mp_hooks() == nullptr ||
            !wr->mp_hooks()->client_vehicle_control( *wr, *selection ) ) {
            execute_vehicle_control( who, here, *selection, remote_source );
        }
    }
}
} // namespace

void ccb::domains::vehicles::interaction::control_doors( vehicle &veh_self,  map &here )
{
    run_electronics_menu( here, veh_self, "doors" );
}

void ccb::domains::vehicles::interaction::build_electronics_menu( const vehicle &veh_self,
        map &here,
        veh_menu &menu )
{
    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world();
    if( wr == nullptr ) {
        return;
    }
    const int64_t id = veh_self.uid().get_value();
    for( const vehicle_electronics_option &option :
         vehicle_electronics_options( wr->player(), here, veh_self ) ) {
        veh_menu_item &item = menu.add( option.label )
                              .enable( option.enabled )
                              .hotkey( option.hotkey )
                              .skip_theft_check()
                              .keep_menu_open( option.submenu.empty() )
        .on_submit( [&here, id, option, remote_source = menu.remote_controller] {
            if( option.submenu.empty() )
            {
                submit_electronic_switch( here, id, option.choice, remote_source );
            } else if( vehicle *current = vehicle::find_vehicle_by_uid( here, id ) )
            {
                run_electronics_menu( here, *current, option.submenu, remote_source );
            }
        } );
        if( option.submenu.empty() && vehicle_electronics_allowed_when_locked( option.choice ) ) {
            item.skip_locked_check();
        }
    }

    for( const vpart_reference &arc_vp : veh_self.get_any_parts( "ARCADE" ) ) {
        if( arc_vp.part().enabled ) {
            item *arc_itm = &arc_vp.part().base;

            menu.add( _( "Play arcade machine" ) )
            .hotkey( "ARCADE" )
            .enable( !!arc_itm )
            .on_submit( [&here, arc_itm] {
                if( here.world() != nullptr )
                {
                    iuse::portable_game( &here.world()->u(), arc_itm, tripoint_bub_ms::zero );
                }
            } );
            break;
        }
    }
}

void ccb::domains::vehicles::interaction::control_reactors( vehicle &veh_self,  map &here )
{
    run_electronics_menu( here, veh_self, "reactors" );
}

void ccb::domains::vehicles::interaction::control_engines( vehicle &veh_self,  map &here )
{
    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world();
    if( wr == nullptr ) {
        return;
    }
    Character &who = wr->player();
    const auto selection = query_vehicle_engines( who, here, veh_self, who.pos_abs() );
    if( selection && ( wr->mp_hooks() == nullptr ||
                       !wr->mp_hooks()->client_vehicle_control( *wr, *selection ) ) ) {
        execute_vehicle_control( who, here, *selection );
    }
}

void ccb::domains::vehicles::collision::smash_security_system( vehicle &veh_self,  map &here )
{
    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world();
    if( wr == nullptr ) {
        return;
    }
    Character &who = wr->player();
    const auto selection = query_vehicle_control( who, here, veh_self, who.pos_abs(), "smash_alarm" );
    if( selection && ( wr->mp_hooks() == nullptr ||
                       !wr->mp_hooks()->client_vehicle_control( *wr, *selection ) ) ) {
        execute_vehicle_control( who, here, *selection );
    }
}

void ccb::domains::vehicles::autopilot::toggle_autopilot( vehicle &veh_self,  map &here )
{
    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world();
    if( wr == nullptr ) {
        return;
    }
    Character &who = wr->player();
    const auto selection = query_vehicle_autopilot( who, here, veh_self, who.pos_abs() );
    if( selection && ( wr->mp_hooks() == nullptr ||
                       !wr->mp_hooks()->client_vehicle_control( *wr, *selection ) ) ) {
        execute_vehicle_control( who, here, *selection );
    }
}

void vehicle::toggle_tracking()
{
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *world()->overmaps();
    if( tracking_on ) {
        omb.remove_vehicle( this );
        tracking_on = false;
        ccb::sim::messages::push( omb.world(),  _( "You stop keeping track of the vehicle position." ) );
    } else {
        omb.add_vehicle( this );
        tracking_on = true;
        ccb::sim::messages::push( omb.world(),
                                  _( "You start keeping track of this vehicle's position." ) );
    }
}

void ccb::domains::vehicles::interaction::display_effects( vehicle &veh_self )
{
    std::string effect_message;
    for( auto &elem : veh_self.effects ) {
        if( elem.first->is_show_in_info() ) {
            effect_message += elem.second.disp_name() + ": " +
                              elem.second.disp_desc( false, calendar::now( veh_self.world() ), veh_self.world() );
            effect_message += '\n';
        }
    }
    ccb::sim::messages::push( veh_self.world(),  effect_message );
}

void ccb::domains::vehicles::topology::connect( vehicle &/*veh_self*/,  map *here,
        const tripoint_bub_ms &source_pos,
        const tripoint_bub_ms &target_pos )
{
    const optional_vpart_position sel_vp = here->veh_at( target_pos );
    const optional_vpart_position prev_vp = here->veh_at( source_pos );

    if( !sel_vp ) {
        return;
    }
    if( &sel_vp->vehicle() == &prev_vp->vehicle() ) {
        return;
    }

    item cord( itype_power_cord );
    if( !ccb::domains::items::link_to( cord,  prev_vp, sel_vp, link_state::vehicle_port ).success() ) {
        debugmsg( "Failed to connect the %s, it tried to make an invalid connection!", cord.tname() );
    }
}

double ccb::domains::vehicles::fuel::engine_cold_factor( const vehicle &veh_self,  map &here,
        const vehicle_part &vp )
{
    if( !vp.info().has_flag( "E_COLD_START" ) ) {
        return 0.0;
    }

    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            here.world();
    if( wr == nullptr || wr->weather() == nullptr ) {
        return 0.0;
    }
    const tripoint_bub_ms pos = veh_self.bub_part_pos( here, vp );
    double eff_temp = units::to_fahrenheit( wr->weather()->get_temperature( pos ) );
    if( !vp.has_fault_flag( "BAD_COLD_START" ) ) {
        eff_temp = std::min( eff_temp, 20.0 );
    }

    return 1.0 - ( std::max( 0.0, std::min( 30.0, eff_temp ) ) / 30.0 );
}

time_duration ccb::domains::vehicles::fuel::engine_start_time( const vehicle &veh_self,  map &here,
        const vehicle_part &vp )
{
    time_duration result = 0_seconds;
    if( !ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp ) ||
        vp.info().has_flag( "E_STARTS_INSTANTLY" ) ||
        !ccb::domains::vehicles::fuel::engine_fuel_left( veh_self,  here, vp ) ) {
        return result;
    }

    result += 1_seconds * vp.damage_percent();

    // non-linear range [100-1000]; f(0.0) = 100, f(0.6) = 250, f(0.8) = 500, f(0.9) = 1000
    // diesel engines with working glow plugs always start with f = 0.6 (or better)
    result += 1_seconds / tanh( 1.0 - std::min( ccb::domains::vehicles::fuel::engine_cold_factor(
                                    veh_self,  here,  vp ), 0.9 ) );

    // divided by magic 16 = watts / 6000
    const double watts_per_time = 6000;
    const double engine_watts = units::to_watt( ccb::domains::vehicles::fuel::part_vpower_w( veh_self,
                                here, vp, true ) );
    result += time_duration::from_moves( engine_watts / watts_per_time );
    return result;
}

// NOLINTNEXTLINE(readability-make-member-function-const)
bool ccb::domains::vehicles::fuel::auto_select_fuel( vehicle &veh_self,  map &here,
        vehicle_part &vp )
{
    const vpart_info &vp_engine_info = vp.info();
    if( !vp.is_available() || !vp.is_engine() ) {
        return false;
    }
    if( vp_engine_info.fuel_type == fuel_type_none ||
        ccb::domains::vehicles::fuel::engine_fuel_left( veh_self,  here, vp ) > 0 ) {
        return true;
    }
    for( const itype_id &fuel_id : vp_engine_info.engine_info->fuel_opts ) {
        if( veh_self.fuel_left( here, fuel_id ) > 0 ) {
            vp.fuel_set( fuel_id );
            return true;
        }
    }
    return false; // not a single fuel type left for this engine
}

bool vehicle::start_engine( map &here, vehicle_part &vp, bool turn_on )
{
    if( vp.enabled == turn_on ) {
        return false;
    }
    bool res = false;
    if( turn_on ) {
        vp.enabled = true;
        // prevent starting of the faulty engines
        if( !start_engine( here, vp ) ) {
            vp.enabled = false;
        } else {
            res = true;
        }
    } else {
        vp.enabled = false;
        res = true;
    }
    if( res ) {
        enchantment_cache_dirty = true;
        ccb::domains::vehicles::sleep::wake_vehicle( here, *this );
    }
    return res;
}

bool vehicle::start_engine( map &here, vehicle_part &vp )
{
    ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() : here.world();
    return wr != nullptr && start_engine( here, vp, wr->player() );
}

namespace
{
void play_engine_start_sound( const vehicle &veh_self, const ccb::sim::WorldRuntime *wr,
                              const tripoint_bub_ms &pos, const vehicle_part &vp )
{
    const vpart_info &vpi = vp.info();
    sounds::sound( wr, pos, vpi.engine_info->noise_factor, sounds::sound_t::movement,
                   string_format( _( "the %s starting." ), vp.name() ) );
    std::string variant = vpi.id.str();
    if( sfx::has_exact_variant_sound( wr, "vehicle_engine_external", variant + "/start" ) ) {
        sfx::play_variant_sound( wr, "vehicle_engine_external", variant + "/start",
                                 vpi.engine_info->noise_factor );
        return;
    }
    if( sfx::has_variant_sound( wr, "engine_start", variant ) ) {
        // has special sound variant for this vpart id
    } else if( vpi.fuel_type == fuel_type_muscle ) {
        variant = "muscle";
    } else if( ccb::domains::vehicles::fuel::is_engine_type( veh_self, vp, fuel_type_wind ) ) {
        variant = "wind";
    } else if( ccb::domains::vehicles::fuel::is_engine_type( veh_self, vp, fuel_type_battery ) ) {
        variant = "electric";
    } else {
        variant = "combustion";
    }
    sfx::play_variant_sound( wr, "engine_start", variant, vpi.engine_info->noise_factor );
}
} // namespace

bool vehicle::start_engine( map &here, vehicle_part &vp, Character &player_character )
{
    const vpart_info &vpi = vp.info();
    if( !ccb::domains::vehicles::fuel::is_engine_on( *this,  vp ) ) {
        return false;
    }

    const bool out_of_fuel = !ccb::domains::vehicles::fuel::auto_select_fuel( *this,  here, vp );
    if( out_of_fuel ) {
        if( vpi.fuel_type == fuel_type_muscle ) {
            // Muscle engines cannot start with broken limbs
            if( vpi.has_flag( "MUSCLE_ARMS" ) &&
                !ccb::domains::character::has_two_arms_lifting( player_character ) ) {
                player_character.add_msg_if_player( _( "You cannot use %s with a broken arm." ), vp.name() );
                return false;
            } else if( vpi.has_flag( "MUSCLE_LEGS" ) &&
                       ( ccb::domains::character::get_working_leg_count( player_character ) < 2 ) ) {
                player_character.add_msg_if_player( _( "You cannot use %s without at least two legs." ),
                                                    vp.name() );
                return false;
            }
        } else {
            const std::string wg_reason =
                ccb::domains::vehicles::gasifier::wood_gas_start_failure_reason( *this, here, vp );
            if( !wg_reason.empty() ) {
                player_character.add_msg_if_player( m_info, "%s", wg_reason );
            }
            player_character.add_msg_if_player( _( "Looks like the %1$s is out of %2$s." ), vp.name(),
                                                item::nname( vpi.fuel_type ) );
            return false;
        }
    }

    if( has_part( player_character.pos_abs(), "NEED_LEG" ) &&
        ccb::domains::character::get_working_leg_count( player_character ) < 1 &&
        !has_part( player_character.pos_abs(), "IGNORE_LEG_REQUIREMENT" ) ) {
        player_character.add_msg_if_player( _( "You need at least one leg to control the %s." ),
                                            vp.name() );
        return false;
    }
    if( has_part( player_character.pos_abs(), "INOPERABLE_SMALL" ) &&
        ( player_character.get_size() == creature_size::small ||
          player_character.get_size() == creature_size::tiny ) &&
        !has_part( player_character.pos_abs(), "IGNORE_HEIGHT_REQUIREMENT" ) ) {
        player_character.add_msg_if_player( _( "You are too short to reach the pedals!" ) );
        return false;
    }

    const double dmg = vp.damage_percent();
    const time_duration start_time = ccb::domains::vehicles::fuel::engine_start_time( *this,  here,
                                     vp );
    const tripoint_bub_ms pos = bub_part_pos( here, vp );
    ccb::sim::WorldRuntime *const wr = here.world() != nullptr ? here.world() :
                                       ( world() != nullptr ? world() : player_character.world() );

    if( !ccb::domains::vehicles::fuel::is_engine_type( *this,  vp, fuel_type_battery ) &&
        ( 1 - dmg ) < vpi.engine_info->backfire_threshold &&
        ccb::sim::random::chance( player_character.world(),  vpi.engine_info->backfire_freq ) ) {
        ccb::domains::vehicles::fuel::backfire( *this,  &here, vp );
    } else {
        sounds::sound( wr, pos, to_seconds<int>( start_time ) * 10, sounds::sound_t::movement,
                       string_format( _( "the %s bang as it starts!" ), vp.name() ), true, "vehicle",
                       "engine_bangs_start" );
    }

    // Immobilizers need removing before the vehicle can be started
    if( vp.has_fault_flag( "IMMOBILIZER" ) ) {
        sounds::sound( wr, pos, 5, sounds::sound_t::alarm,
                       string_format( _( "the %s making a long beep." ), vp.name() ), true, "vehicle",
                       "fault_immobiliser_beep" );
        return false;
    }

    // Engine with starter motors can fail on both battery and starter motor
    if( vp.faults_potential().count( fault_engine_starter ) ) {
        if( vp.has_fault_flag( "BAD_STARTER" ) ) {
            sounds::sound( wr, pos, vpi.engine_info->noise_factor, sounds::sound_t::alarm,
                           string_format( _( "the %s clicking once." ), vp.name() ), true, "vehicle",
                           "engine_single_click_fail" );
            return false;
        }

        const double cold_factor = ccb::domains::vehicles::fuel::engine_cold_factor( *this,  here, vp );
        const units::power start_power = -ccb::domains::vehicles::power_grid::part_epower( *this,
                                         vp ) * ( dmg * 5 + cold_factor * 2 + 10 );
        const int start_bat = ccb::domains::vehicles::power_grid::power_to_energy_bat( *this,  start_power,
                              start_time );
        if( ccb::domains::vehicles::power_grid::discharge_battery( *this,  here, start_bat ) != 0 ) {
            sounds::sound( wr, pos, vpi.engine_info->noise_factor, sounds::sound_t::alarm,
                           string_format( _( "the %s rapidly clicking." ), vp.name() ), true, "vehicle",
                           "engine_multi_click_fail" );
            return false;
        }
    }

    // Engines always fail to start with faulty fuel pumps
    if( vp.has_fault_flag( "BAD_FUEL_PUMP" ) ) {
        sounds::sound( wr, pos, vpi.engine_info->noise_factor, sounds::sound_t::movement,
                       string_format( _( "the %s quickly stuttering out." ), vp.name() ), true, "vehicle",
                       "engine_stutter_fail" );
        return false;
    }

    // Damaged non-electric engines have a chance of failing to start
    if( !ccb::domains::vehicles::fuel::is_engine_type( *this,  vp, fuel_type_battery ) &&
        vpi.fuel_type != fuel_type_muscle &&
        ccb::sim::random::ratio( player_character.world(),  dmg * 100, 120 ) ) {
        sounds::sound( wr, pos, vpi.engine_info->noise_factor, sounds::sound_t::movement,
                       string_format( _( "the %s clanking and grinding." ), vp.name() ), true, "vehicle",
                       "engine_clanking_fail" );
        return false;
    }
    play_engine_start_sound( *this, wr, pos, vp );
    return true;
}

void vehicle::stop_engines( map &here )
{
    vehicle_noise = 0;
    engine_on = false;
    ccb::sim::WorldRuntime *const wr = here.world() != nullptr ? here.world() : world();
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( !ccb::domains::vehicles::fuel::is_engine_on( *this,  vp ) ) {
            continue;
        }

        sounds::sound( wr, bub_part_pos( here, vp ), 2, sounds::sound_t::movement,
                       _( "the engine go silent" ) );

        std::string variant = vp.info().id.str();

        if( sfx::has_exact_variant_sound( wr, "vehicle_engine_external", variant + "/stop" ) ) {
            sfx::play_variant_sound( wr, "vehicle_engine_external", variant + "/stop",
                                     vp.info().engine_info->noise_factor );
            continue;
        }

        if( sfx::has_variant_sound( wr, "engine_stop", variant ) ) {
            // has special sound variant for this vpart id
        } else if( ccb::domains::vehicles::fuel::is_engine_type( *this,  vp, fuel_type_battery ) ) {
            variant = "electric";
        } else if( ccb::domains::vehicles::fuel::is_engine_type( *this,  vp, fuel_type_muscle ) ) {
            variant = "muscle";
        } else if( ccb::domains::vehicles::fuel::is_engine_type( *this,  vp, fuel_type_wind ) ) {
            variant = "wind";
        } else {
            variant = "combustion";
        }

        sfx::play_variant_sound( wr, "engine_stop", variant, vp.info().engine_info->noise_factor );
    }
    sfx::do_vehicle_engine_sfx( wr );
    refresh( );
}

void ccb::domains::vehicles::fuel::start_engines( vehicle &veh_self,  map &here, Character *driver,
        const bool take_control,
        const bool autodrive )
{
    bool has_engine = std::any_of( veh_self.engines.begin(), veh_self.engines.end(), [&]( int idx ) {
        return veh_self.parts[ idx ].enabled && !veh_self.parts[ idx ].is_broken();
    } );

    // if no engines enabled then enable all before trying to start the vehicle
    if( !has_engine ) {
        for( const int p : veh_self.engines ) {
            vehicle_part &vp = veh_self.parts[p];
            vp.enabled = !vp.is_broken();
        }
    }

    time_duration start_time = 0_seconds;
    // record the first usable engine as the referenced position checked at the end of the engine starting activity
    bool has_starting_engine_position = false;
    tripoint_bub_ms starting_engine_position;
    for( const int p : veh_self.engines ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( !has_starting_engine_position && !vp.is_broken() && vp.enabled ) {
            starting_engine_position = veh_self.bub_part_pos( here, vp );
            has_starting_engine_position = true;
        }
        has_engine = has_engine || ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp );
        start_time = std::max( start_time, ccb::domains::vehicles::fuel::engine_start_time( veh_self,  here,
                               vp ) );
    }

    if( !has_starting_engine_position ) {
        starting_engine_position = {};
    }

    if( !has_engine ) {
        if( driver ) {
            driver->add_msg_if_player( m_info, _( "The %s doesn't have an engine!" ), veh_self.name );
        } else {
            ccb::sim::messages::push( ( driver != nullptr ? driver->world() : nullptr ),  m_info,
                                      _( "The %s doesn't have an engine!" ), veh_self.name );
        }
        veh_self.refresh( );
        return;
    }

    if( take_control && driver && !driver->body_state().controlling_vehicle ) {
        driver->body_state().controlling_vehicle = true;
        driver->add_msg_if_player( _( "You take control of the %s." ), veh_self.name );
    }
    // Assignment invokes gameplay callbacks. Finish touching this vehicle first.
    veh_self.refresh();
    if( !autodrive && driver ) {
        driver->assign_activity( start_engines_activity_actor( start_time,
                                 starting_engine_position - driver->pos_bub(), take_control, veh_self.uid().get_value(),
                                 resolve_remote_vehicle( *driver, here ) == ( &veh_self ) ) );
    }
}

void ccb::domains::vehicles::autopilot::enable_patrol( vehicle &veh_self,  map &here,
        Character &who )
{
    veh_self.is_following = false;
    veh_self.following_character.reset();
    veh_self.patrol_faction = who.get_faction()->id;
    veh_self.is_patrolling = true;
    veh_self.autopilot_on = true;
    veh_self.autodrive_local_target = tripoint_abs_ms::zero;
    if( !veh_self.engine_on ) {
        ccb::domains::vehicles::fuel::start_engines( veh_self,  here, &who );
    }
}

void ccb::domains::vehicles::interaction::honk_horn( const vehicle &veh_self,  map &here,
        const Character &who )
{
    const bool no_power = !veh_self.fuel_left( here, fuel_type_battery );
    bool honked = false;
    const ccb::sim::WorldRuntime *const wr = here.world() != nullptr ? here.world() :
            ( veh_self.world() != nullptr ? veh_self.world() : who.world() );

    for( const vpart_reference &vp : veh_self.get_avail_parts( "HORN" ) ) {
        //Only bicycle horn doesn't need electricity to work
        const vpart_info &horn_type = vp.info();
        if( ( horn_type.id != vpart_horn_bicycle ) && no_power ) {
            continue;
        }
        if( !honked ) {
            who.add_msg_if_player( _( "You honk the horn!" ) );
            honked = true;
        }
        //Get global position of horn
        const tripoint_bub_ms horn_pos = vp.pos_bub( here );
        //Determine sound
        if( horn_type.bonus >= 110 ) {
            //~ Loud horn sound
            sounds::sound( wr, horn_pos, horn_type.bonus, sounds::sound_t::alarm,
                           _( "HOOOOORNK!" ), false, "vehicle", "horn_loud" );
        } else if( horn_type.bonus >= 80 ) {
            //~ Moderate horn sound
            sounds::sound( wr, horn_pos, horn_type.bonus, sounds::sound_t::alarm,
                           _( "BEEEP!" ), false, "vehicle", "horn_medium" );
        } else {
            //~ Weak horn sound
            sounds::sound( wr, horn_pos, horn_type.bonus, sounds::sound_t::alarm,
                           _( "honk." ), false, "vehicle", "horn_low" );
        }
    }

    if( !honked ) {
        who.add_msg_if_player( _( "You honk the horn, but nothing happens." ) );
    }
}
