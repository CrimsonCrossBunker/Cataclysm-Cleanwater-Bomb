#include "domains/character/bionics.h"
#include "domains/game/world_ops.h"
#include "domains/systems/systems_internal.h"

#include "domains/vehicles/radio_car_control.h"
#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <forward_list>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/items/item_disposition.h"
#include "domains/character/bionic_world_effects.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/combat/dispersion.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/items/flag.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pocket_type.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/character/character.h"

static const bionic_id afs_bio_dopamine_stimulators( "afs_bio_dopamine_stimulators" );
static const bionic_id bio_evap( "bio_evap" );
static const bionic_id bio_gills( "bio_gills" );
static const bionic_id bio_nanobots( "bio_nanobots" );
static const bionic_id bio_painkiller( "bio_painkiller" );
static const bionic_id bio_remote( "bio_remote" );
static const bionic_id fcl_bio_dopamine_stimulators( "fcl_bio_dopamine_stimulators" );
static const efftype_id effect_asthma( "asthma" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_heating_bionic( "heating_bionic" );
static const json_character_flag json_flag_BIONIC_ARMOR_INTERFACE( "BIONIC_ARMOR_INTERFACE" );
static const json_character_flag json_flag_BIONIC_POWER_SOURCE( "BIONIC_POWER_SOURCE" );
static const material_id fuel_type_metabolism( "metabolism" );
static const material_id fuel_type_sun_light( "sunlight" );
static const material_id fuel_type_wind( "wind" );
static const morale_type morale_feeling_good( "morale_feeling_good" );

ccb::internal::bionics_split::bionic_fuels ccb::internal::bionics_split::bionic_fuel_check(
    Character &char_self, bionic &bio, const bool start )
{
    bionic_fuels result;

    const bool is_remote_fueled = bio.info().is_remote_fueled;

    if( bio.id->fuel_opts.empty() && !is_remote_fueled ) {
        return result;
    }

    if( is_remote_fueled ) {
        result.connected_vehicles = ccb::domains::character::get_cable_vehicle( char_self );
        result.connected_solar = ccb::domains::character::get_cable_solar( char_self );
        result.connected_fuel = ccb::domains::character::get_cable_ups( char_self );
    } else {
        result.connected_fuel = ccb::domains::character::get_bionic_fuels( char_self,  bio.id );
    }

    // There could be multiple fuels. But probably not. So we just check the first.
    bool is_perpetual = !bio.id->fuel_opts.empty() &&
                        bio.id->fuel_opts.front()->get_fuel_data().is_perpetual_fuel;
    bool metabolism_powered = !bio.id->fuel_opts.empty() &&
                              bio.id->fuel_opts.front() == fuel_type_metabolism;

    if( metabolism_powered ) {
        int metabolism_charges = char_self.get_stored_kcal() - static_cast<int>( 0.8f *
                                 char_self.get_healthy_kcal() );
        if( metabolism_charges <= 0 ) {
            if( start ) {
                char_self.add_msg_player_or_npc( m_info,
                                                 _( "Your %s cannot be started because your calories are below safe levels." ),
                                                 _( "<npcname>'s %s cannot be started because their calories are below safe levels." ),
                                                 bio.info().name );

            } else if( bio.powered ) {
                char_self.add_msg_player_or_npc( m_info,
                                                 _( "Stored calories are below the safe threshold, your %s shuts down to preserve your health." ),
                                                 _( "Stored calories are below the safe threshold, <npcname>'s %s shuts down to preserve their health." ),
                                                 bio.info().name );

                bio.powered = false;
                char_self.deactivate_bionic( bio, true );
            }
            result.can_be_on = false;
        }
    } else if( !is_perpetual && result.connected_vehicles.empty() &&
               result.connected_solar.empty() &&
               result.connected_fuel.empty() ) {
        if( bio.auto_shutdown ) {
            if( start ) {
                char_self.add_msg_player_or_npc( m_bad, _( "Your %s does not have enough fuel to start." ),
                                                 _( "<npcname>'s %s does not have enough fuel to start." ),
                                                 bio.info().name );
            } else if( bio.powered ) {
                char_self.add_msg_player_or_npc( m_info,
                                                 _( "Your %s runs out of fuel and turns off." ),
                                                 _( "<npcname>'s %s runs out of fuel and turns off." ),
                                                 bio.info().name );
                bio.powered = false;
                char_self.deactivate_bionic( bio, true );
            }
            result.can_be_on = false;
        } else {
            if( start ) {
                char_self.add_msg_player_or_npc( m_info,
                                                 _( "Your %s does not currently have enough fuel to produce energy." ),
                                                 _( "<npcname>'s %s does not currently have enough fuel to produce energy." ),
                                                 bio.info().name );
            }
        }
    }

    return result;
}

namespace
{

bool burn_connected_fuel_items( Character &ch, const bionic &current_bio, const float efficiency,
                                const std::vector<item *> &connected_fuel,
                                units::energy &energy_gain )
{
    for( item *fuel_source : connected_fuel ) {
        item *fuel;
        // Fuel may be ammo or in container
        if( fuel_source->ammo_remaining() ) {
            fuel = &ccb::domains::items::first_ammo( *fuel_source );
        } else {
            fuel = ccb::domains::items::all_items_ptr( *fuel_source, pocket_type::CONTAINER ).front();
        }
        energy_gain = ccb::domains::items::fuel_energy( *fuel );

        if( current_bio.is_safe_fuel_on() &&
            ch.get_power_level() + energy_gain * efficiency >= ch.get_max_power_level() * std::min( 1.0f,
                    current_bio.get_safe_fuel_thresh() ) ) {
            // Do not waste fuel charging over limit.
            return false;
        }
        bool depleted = false;
        if( fuel->count_by_charges() ) {
            fuel->charges--;
            if( fuel->charges == 0 ) {
                ch.i_rem( fuel );
                depleted = true;
            }
        } else {
            ch.i_rem( fuel );
            depleted = true;
        }
        if( depleted && !current_bio.auto_shutdown ) {
            ch.add_msg_player_or_npc( m_info,
                                      _( "Your %s runs out of fuel." ),
                                      _( "<npcname>'s %s runs out of fuel." ),
                                      current_bio.info().name );
        }
    }
    return true;
}

bool burn_ambient_or_metabolic_fuel( Character &ch, map &here, const bionic &current_bio,
                                     const float efficiency,
                                     const std::vector<item *> &connected_solar,
                                     units::energy &energy_gain )
{
    ccb::sim::WorldRuntime *const world = ch.world();
    const bool solar_powered = ( !current_bio.id->fuel_opts.empty() &&
                                 current_bio.id->fuel_opts.front() == fuel_type_sun_light ) ||
                               !connected_solar.empty();
    if( energy_gain == 0_J && solar_powered && world != nullptr && world->weather() != nullptr &&
        !ccb::domains::game::is_sheltered( *world, &here, ch.pos_bub() ) ) {
        const weather_type_id &wtype = current_weather( *world->weather(), ch.pos_abs() );
        float intensity = incident_sun_irradiance( world, wtype, calendar::now( world ) ); // W/m2
        if( !connected_solar.empty() ) {
            intensity *= connected_solar.front()->type->solar_efficiency;
        }
        energy_gain = units::from_joule( intensity );
    }

    const bool metabolism_powered = !current_bio.id->fuel_opts.empty() &&
                                    current_bio.id->fuel_opts.front() == fuel_type_metabolism;
    if( energy_gain == 0_J && metabolism_powered ) {
        // 1kcal = 4184 J
        energy_gain = 4184_J;
        if( current_bio.is_safe_fuel_on() &&
            ch.get_power_level() + energy_gain * efficiency >= ch.get_max_power_level() * std::min( 1.0f,
                    current_bio.get_safe_fuel_thresh() ) ) {
            return false;
        }
        ch.mod_stored_kcal( -1, true );
    }

    const bool wind_powered = !current_bio.id->fuel_opts.empty() &&
                              current_bio.id->fuel_opts.front() == fuel_type_wind;
    if( energy_gain == 0_J && wind_powered && world != nullptr && world->weather() != nullptr &&
        world->overmaps() != nullptr ) {
        int vehwindspeed = 0;
        const optional_vpart_position vp = here.veh_at( ch.pos_bub() );
        if( vp ) {
            vehwindspeed = std::abs( vp->vehicle().velocity / 100 );
        }
        weather_manager &weather = *world->weather();
        overmapbuffer &omb = *world->overmaps();
        const int windpower = get_local_windpower( &here, weather.windspeed + vehwindspeed,
                              omb.ter( ch.pos_abs_omt() ), ch.pos_abs(), weather.winddirection,
                              ccb::domains::game::is_sheltered( *world, &here, ch.pos_bub() ) );
        energy_gain = 1_kJ * windpower;
    }
    return true;
}

} // namespace

void ccb::internal::bionics_split::burn_fuel( Character &char_self, bionic &bio )
{
    const safe_reference<Creature> character_reference = char_self.get_safe_reference();
    const bionic_uid bio_uid = bio.get_uid();
    float efficiency;
    if( !bio.powered ) {
        efficiency = ccb::domains::character::get_effective_efficiency( char_self, bio,
                     bio.info().passive_fuel_efficiency );
        if( efficiency == 0.f ) {
            return;
        }
        return;
    } else {
        efficiency = ccb::domains::character::get_effective_efficiency( char_self, bio,
                     bio.info().fuel_efficiency );
    }

    if( bio.is_safe_fuel_on()
        && char_self.get_power_level() + 1_kJ * efficiency >= char_self.get_max_power_level() * std::min(
            1.0f,
            bio.get_safe_fuel_thresh() ) ) {
        return;
    }

    bionic_fuels result = bionic_fuel_check( char_self, bio, false );

    if( !character_reference ) {
        return;
    }
    const std::optional<bionic *> current_bionic = char_self.find_bionic_by_uid( bio_uid );
    if( !current_bionic ) {
        return;
    }
    bionic &current_bio = **current_bionic;

    units::energy energy_gain = 0_kJ;
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        return;
    }
    map &here = char_self.world()->current_map();

    if( !result.connected_vehicles.empty() ) {
        for( vehicle *veh : result.connected_vehicles ) {
            int undrained = ccb::domains::vehicles::power_grid::discharge_battery( *veh, here, 1 );
            if( undrained == 0 ) {
                energy_gain = 1_kJ;
                break;
            }
        }
    }

    if( energy_gain == 0_J && !result.connected_fuel.empty() &&
        !burn_connected_fuel_items( char_self, current_bio, efficiency, result.connected_fuel,
                                    energy_gain ) ) {
        return;
    }
    if( energy_gain == 0_J &&
        !burn_ambient_or_metabolic_fuel( char_self, here, current_bio, efficiency,
                                         result.connected_solar, energy_gain ) ) {
        return;
    }

    const emit_id power_generation_emission = current_bio.info().power_gen_emission;
    ccb::domains::character::mod_power_level( char_self, energy_gain * efficiency );
    ccb::domains::character::heat_emission( char_self, current_bio, energy_gain );
    if( !character_reference ) {
        return;
    }
    if( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr ) {
        char_self.world()->current_map().emit_field( char_self.pos_bub(), power_generation_emission );
    }
}

void ccb::domains::character::heat_emission( Character &char_self,  const bionic &bio,
        units::energy fuel_energy )
{
    const safe_reference<Creature> character_reference = char_self.get_safe_reference();
    const bionic_data &bio_info = bio.info();
    if( !bio_info.exothermic_power_gen ) {
        return;
    }
    const float efficiency = bio_info.fuel_efficiency;
    std::vector<bodypart_id> occupied_body_parts;
    occupied_body_parts.reserve( bio_info.occupied_bodyparts.size() );
    for( const auto &part : bio_info.occupied_bodyparts ) {
        occupied_body_parts.push_back( part.first.id() );
    }

    const int heat_prod = units::to_kilojoule( fuel_energy * ( 1.0f - efficiency ) );
    const int heat_level = std::min( heat_prod / 10, 4 );
    const emit_id hotness = emit_id( "emit_hot_air" + std::to_string( heat_level ) + "_cbm" );
    if( !character_reference ) {
        return;
    }
    if( hotness.is_valid() && char_self.world() != nullptr &&
        char_self.world()->active_map_context() != nullptr ) {
        const int heat_spread = std::max( heat_prod / 10 - heat_level, 1 );
        char_self.world()->current_map().emit_field( char_self.pos_bub(), hotness, heat_spread );
    }
    for( const bodypart_id &part : occupied_body_parts ) {
        if( !character_reference ) {
            return;
        }
        char_self.add_effect( effect_heating_bionic, 2_seconds, part, false, heat_prod );
    }
}

float ccb::domains::character::get_effective_efficiency( const Character &char_self,
        const bionic &bio, float fuel_efficiency )
{
    const std::optional<float> &coverage_penalty = bio.info().coverage_power_gen_penalty;
    float effective_efficiency = fuel_efficiency;
    if( coverage_penalty ) {
        int coverage = 0;
        const std::map< bodypart_str_id, size_t > &occupied_bodyparts = bio.info().occupied_bodyparts;
        for( const std::pair< const bodypart_str_id, size_t > &elem : occupied_bodyparts ) {
            coverage += char_self.inventory_state().worn.coverage_with_flags_exclude( elem.first.id(),
            { flag_ALLOWS_NATURAL_ATTACKS, flag_SEMITANGIBLE, flag_PERSONAL, flag_AURA } );
        }
        effective_efficiency = fuel_efficiency * ( 1.0 - ( coverage / ( 100.0 *
                               occupied_bodyparts.size() ) )
                               * coverage_penalty.value() );
    }
    return effective_efficiency;
}

/**
 * @param p the player
 * @param bio the bionic that is meant to be recharged.
 * @param amount the amount of power that is to be spent recharging the bionic.
 * @return indicates whether we successfully charged the bionic.
 */
static bool attempt_recharge( Character &p, bionic &bio, units::energy &amount )
{
    const bionic_data &info = bio.info();
    units::energy power_cost = info.power_over_time;
    bool recharged = false;

    if( power_cost > 0_kJ ) {
        if( info.has_flag( json_flag_BIONIC_ARMOR_INTERFACE ) ) {
            // Don't spend any power on armor interfacing unless we're wearing active powered armor.
            if( !p.inventory_state().worn.is_wearing_active_power_armor() ) {
                const units::energy armor_power_cost = 1_kJ;
                power_cost -= armor_power_cost;
            }
        }
        if( p.get_power_level() >= power_cost ) {
            // Set the recharging cost and charge the bionic.
            amount = power_cost;
            bio.charge_timer = info.charge_time;
            recharged = true;
        }
    }

    return recharged;
}

namespace
{

void process_bionic_nanobots( Character &ch, const safe_reference<Creature> &character_reference,
                              const units::energy &cost )
{
    std::forward_list<bodypart_id> bleeding_bp_parts;
    for( const bodypart_id &bp : ch.get_all_body_parts() ) {
        if( ch.has_effect( effect_bleed, bp.id() ) ) {
            bleeding_bp_parts.push_front( bp );
        }
    }
    std::vector<bodypart_id> damaged_hp_parts;
    for( const std::pair<const bodypart_str_id, bodypart> &part : ch.get_body() ) {
        const int hp_cur = part.second.get_hp_cur();
        if( hp_cur > 0 && hp_cur < part.second.get_hp_max() ) {
            damaged_hp_parts.push_back( part.first.id() );
        }
    }
    if( damaged_hp_parts.empty() && bleeding_bp_parts.empty() ) {
        ccb::domains::character::mod_power_level( ch, cost );
        return;
    }
    for( const bodypart_id &i : bleeding_bp_parts ) {
        if( ch.get_stored_kcal() >= 15 ) {
            ch.get_effect( effect_bleed, i ).mod_duration( -ch.get_effect( effect_bleed,
                    i ).get_int_dur_factor() );
            ch.mod_stored_kcal( -15 );
        } else {
            bleeding_bp_parts.clear();
            break;
        }
    }
    if( calendar::once_every( ch.world(), 60_turns ) ) {
        if( ch.get_stored_kcal() >= 5 && !damaged_hp_parts.empty() ) {
            const bodypart_id part_to_heal = damaged_hp_parts[ ccb::sim::random::range( ch.world(),  0,
                                                                      damaged_hp_parts.size() - 1 ) ];
            ch.heal( part_to_heal, 1 );
            if( !character_reference ) {
                return;
            }
            ch.mod_stored_kcal( -5 );
        }
    }
}

void process_bionic_evaporator( Character &ch, const safe_reference<Creature> &character_reference,
                                const bionic_uid processed_uid,
                                const std::string &processed_bionic_name )
{
    const auto deactivate_processed_bionic = [&]() {
        if( !character_reference ) {
            return false;
        }
        const std::optional<bionic *> current_bionic = ch.find_bionic_by_uid( processed_uid );
        if( !current_bionic ) {
            return false;
        }
        ch.deactivate_bionic( **current_bionic );
        return character_reference && ch.find_bionic_by_uid( processed_uid ).has_value();
    };

    if( ch.is_underwater() ) {
        ch.add_msg_if_player( m_info,
                              _( "Your %s deactivates after it finds itself completely submerged in water." ),
                              processed_bionic_name );
        if( !deactivate_processed_bionic() ) {
            return;
        }
    }

    if( calendar::once_every( ch.world(), 5_minutes ) && ch.world() != nullptr &&
        ch.world()->weather() != nullptr ) {
        const weather_manager &weather = *ch.world()->weather();
        const w_point weatherPoint = *weather.weather_precise;
        const int humidity = get_local_humidity( weatherPoint.humidity, weather.weather_id,
                             ccb::domains::game::is_sheltered( *ch.world(), ch.pos_bub() ) );
        const int water_available = std::lround( humidity * 3.0 / 100.0 );
        if( water_available == 0 ) {
            ch.add_msg_if_player( m_bad,
                                  _( "There is not enough humidity in the air for your %s to function." ),
                                  processed_bionic_name );
            if( !deactivate_processed_bionic() ) {
                return;
            }
        } else if( water_available == 1 ) {
            ch.add_msg_if_player( m_mixed,
                                  _( "Your %s issues a low humidity warning.  Efficiency is reduced." ),
                                  processed_bionic_name );
        }
        ch.mod_thirst( -water_available );
    }

    if( ch.get_thirst() < -40 ) {
        ch.add_msg_if_player( m_good,
                              _( "You are properly hydrated.  Your %s chirps happily." ),
                              processed_bionic_name );
        deactivate_processed_bionic();
    }
}

void process_active_bionic_effects( Character &ch, bionic &bio,
                                    const safe_reference<Creature> &character_reference,
                                    const bionic_uid processed_uid, const units::energy &cost )
{
    if( bio.id == bio_remote ) {
        if( ch.world() != nullptr && ch.world()->active_map_context() != nullptr ) {
            map &here = ch.world()->current_map();
            if( get_remote_vehicle( ch, here ) == nullptr &&
                !has_radio_car_control( ch, here ) ) {
                bio.powered = false;
                ch.add_msg_if_player( m_warning, _( "Your %s has lost connection and is turning off." ),
                                      bio.info().name );
            }
        }
    } else if( bio.id == bio_nanobots ) {
        process_bionic_nanobots( ch, character_reference, cost );
    } else if( bio.id == bio_painkiller ) {
        const int pkill = ch.get_painkiller();
        const int pain = ch.get_pain();
        const units::energy trigger_cost = bio.info().power_trigger;
        const int max_pkill = std::min( 150, pain );
        if( pkill < max_pkill ) {
            ch.mod_painkiller( 1 );
            ccb::domains::character::mod_power_level( ch, -trigger_cost );
        }
        if( pkill >= 150 && pain > pkill && ch.get_stim() > -150 ) {
            ch.mod_pain( -1 );
            ch.mod_stim( -1 );
            ccb::domains::character::mod_power_level( ch, -trigger_cost );
        }
    } else if( bio.id == bio_gills ) {
        const units::energy trigger_cost = bio.info().power_trigger / 8;
        if( ch.has_effect( effect_asthma ) && ch.get_power_level() >= trigger_cost ) {
            ch.add_msg_if_player( m_good,
                                  _( "Your %s activates and you feel your throat open up and air filling your lungs!" ),
                                  bio.info().name );
            ch.remove_effect( effect_asthma );
            if( !character_reference ) {
                return;
            }
            ccb::domains::character::mod_power_level( ch, -trigger_cost );
        }
    } else if( bio.id == bio_evap ) {
        const std::string processed_bionic_name = bio.info().name.translated();
        process_bionic_evaporator( ch, character_reference, processed_uid, processed_bionic_name );
    } else if( bio.id == afs_bio_dopamine_stimulators ||
               bio.id == fcl_bio_dopamine_stimulators ) {
        ch.add_morale( morale_feeling_good, 20, 20, 30_minutes, 20_minutes, true );
    }
}

} // namespace

void ccb::domains::character::process_bionic( Character &char_self,  bionic &initial_bio )
{
    const safe_reference<Creature> character_reference = char_self.get_safe_reference();
    const bionic_uid processed_uid = initial_bio.get_uid();

    if( !initial_bio.powered ) {
        ccb::internal::bionics_split::burn_fuel( char_self,  initial_bio );
        return;
    }

    if( initial_bio.get_uid() == ccb::domains::character::get_weapon_bionic_uid( char_self ) ) {
        const bool wrong_weapon_wielded = char_self.inventory_state().weapon.typeId() != initial_bio.get_weapon().typeId() ||
                                          !char_self.inventory_state().weapon.has_flag( flag_NO_UNWIELD );
        if( wrong_weapon_wielded ) {
            debugmsg( "Wielded weapon doesn't match the expected weapon equipped from %s",
                      initial_bio.id->name );
            char_self.body_state().weapon_bionic_uid = 0;
        }
        if( char_self.inventory_state().weapon.is_null() || wrong_weapon_wielded ) {
            ccb::domains::character::force_bionic_deactivation( char_self, initial_bio );
            return;
        }
    }

    const time_duration discharge_rate = 1_turns;
    units::energy cost = 0_mJ;

    initial_bio.charge_timer = std::max( 0_turns, initial_bio.charge_timer - discharge_rate );
    if( initial_bio.charge_timer <= 0_turns && initial_bio.info().charge_time > 0_turns ) {
        if( initial_bio.info().has_flag( json_flag_BIONIC_POWER_SOURCE ) ) {
            ccb::internal::bionics_split::burn_fuel( char_self,  initial_bio );
            if( !character_reference ) {
                return;
            }
            const std::optional<bionic *> current_bio = char_self.find_bionic_by_uid( processed_uid );
            if( !current_bio ) {
                return;
            }
            ( **current_bio ).charge_timer = ( **current_bio ).info().charge_time;
        } else {
            const bool recharged = attempt_recharge( char_self, initial_bio, cost );
            if( !recharged ) {
                std::optional<ccb::domains::character::pain_reaction_scope> pain_reaction;
                if( initial_bio.info().has_active_flag(
                        json_character_flag( "POWERED_THERMAL_PAIN_RELIEF" ) ) ) {
                    pain_reaction.emplace( char_self );
                }
                initial_bio.powered = false;
                char_self.add_msg_if_player( m_neutral, _( "Your %s powers down." ), initial_bio.info().name );
                char_self.deactivate_bionic( initial_bio, true );
                return;
            }
            if( cost > 0_mJ ) {
                ccb::domains::character::mod_power_level( char_self, -cost );
            }
        }
    }

    if( !character_reference ) {
        return;
    }
    const std::optional<bionic *> before_callbacks = char_self.find_bionic_by_uid( processed_uid );
    if( !before_callbacks ) {
        return;
    }
    const bionic_id processed_bionic_id = ( **before_callbacks ).id;
    const units::energy overtime_cost = ( **before_callbacks ).info().power_over_time;
    ccb::sim::scripting::domain_script_port( char_self.world() ).dispatch_native_hook( "on_bionic_processed", {
        { "character", &char_self },
        { "bionic", ccb::sim::scripting::DomainCallbackId{ "bionic", processed_bionic_id.str() } },
        { "bionic_uid", static_cast<std::int64_t>( processed_uid ) },
        {
            "over_time_energy_millijoules",
            units::to_millijoule( overtime_cost )
        }
    } );
    if( !character_reference ) {
        return;
    }
    const std::optional<bionic *> processed_bionic = char_self.find_bionic_by_uid( processed_uid );
    if( !processed_bionic ) {
        return;
    }
    process_active_bionic_effects( char_self, **processed_bionic, character_reference, processed_uid,
                                   cost );
}

