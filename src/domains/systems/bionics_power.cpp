#include "bionics.h"
#include "domains/systems/systems_internal.h"

#include "radio_car_control.h"
#include <flat_set.h>
#include <magic.h>
#include <translation.h>
#include <type_id.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <forward_list>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "ballistics.h"
#include "bionics.h"
#include "bionic_activation.h"
#include "item_disposition.h"
#include "bionic_water_activity.h"
#include "bionic_world_effects.h"
#include "character_action_guard.h"
#include "mp_inventory_activity.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "color.h"
#include "condition.h"
#include "coordinates.h"
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "dispersion.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "generic_factory.h"
#include "handle_liquid.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "json.h"
#include "lua_platform_content.h"
#include "lua_platform_hooks.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "teleport.h"
#include "translations.h"
#include "units.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_gen.h"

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

Character::bionic_fuels Character::bionic_fuel_check( bionic &bio,
        const bool start )
{
    bionic_fuels result;

    const bool is_remote_fueled = bio.info().is_remote_fueled;

    if( bio.id->fuel_opts.empty() && !is_remote_fueled ) {
        return result;
    }

    if( is_remote_fueled ) {
        result.connected_vehicles = get_cable_vehicle();
        result.connected_solar = get_cable_solar();
        result.connected_fuel = get_cable_ups();
    } else {
        result.connected_fuel = get_bionic_fuels( bio.id );
    }

    // There could be multiple fuels. But probably not. So we just check the first.
    bool is_perpetual = !bio.id->fuel_opts.empty() &&
                        bio.id->fuel_opts.front()->get_fuel_data().is_perpetual_fuel;
    bool metabolism_powered = !bio.id->fuel_opts.empty() &&
                              bio.id->fuel_opts.front() == fuel_type_metabolism;

    if( metabolism_powered ) {
        int metabolism_charges = get_stored_kcal() - static_cast<int>( 0.8f * get_healthy_kcal() );
        if( metabolism_charges <= 0 ) {
            if( start ) {
                add_msg_player_or_npc( m_info,
                                       _( "Your %s cannot be started because your calories are below safe levels." ),
                                       _( "<npcname>'s %s cannot be started because their calories are below safe levels." ),
                                       bio.info().name );

            } else if( bio.powered ) {
                add_msg_player_or_npc( m_info,
                                       _( "Stored calories are below the safe threshold, your %s shuts down to preserve your health." ),
                                       _( "Stored calories are below the safe threshold, <npcname>'s %s shuts down to preserve their health." ),
                                       bio.info().name );

                bio.powered = false;
                deactivate_bionic( bio, true );
            }
            result.can_be_on = false;
        }
    } else if( !is_perpetual && result.connected_vehicles.empty() &&
               result.connected_solar.empty() &&
               result.connected_fuel.empty() ) {
        if( bio.auto_shutdown ) {
            if( start ) {
                add_msg_player_or_npc( m_bad, _( "Your %s does not have enough fuel to start." ),
                                       _( "<npcname>'s %s does not have enough fuel to start." ),
                                       bio.info().name );
            } else if( bio.powered ) {
                add_msg_player_or_npc( m_info,
                                       _( "Your %s runs out of fuel and turns off." ),
                                       _( "<npcname>'s %s runs out of fuel and turns off." ),
                                       bio.info().name );
                bio.powered = false;
                deactivate_bionic( bio, true );
            }
            result.can_be_on = false;
        } else {
            if( start ) {
                add_msg_player_or_npc( m_info,
                                       _( "Your %s does not currently have enough fuel to produce energy." ),
                                       _( "<npcname>'s %s does not currently have enough fuel to produce energy." ),
                                       bio.info().name );
            }
        }
    }

    return result;
}

void Character::burn_fuel( bionic &bio )
{
    const safe_reference<Creature> character_reference = get_safe_reference();
    const bionic_uid bio_uid = bio.get_uid();
    float efficiency;
    if( !bio.powered ) {
        // Modifiers for passive bionic
        efficiency = get_effective_efficiency( bio, bio.info().passive_fuel_efficiency );
        if( efficiency == 0.f ) {
            return;
        }
        return;
    } else {
        efficiency = get_effective_efficiency( bio, bio.info().fuel_efficiency );
    }

    if( bio.is_safe_fuel_on()
        && get_power_level() + 1_kJ * efficiency >= get_max_power_level() * std::min( 1.0f,
                bio.get_safe_fuel_thresh() ) ) {
        // Do not waste fuel charging over limit.
        // 1 kJ treshold to avoid draining full fuel on trickle charge
        // Individual power sources need their own check for this because power per charge can be large.
        return;
    }

    bionic_fuels result = bionic_fuel_check( bio, false );

    Creature *live_creature = character_reference.get();
    Character *live_character = live_creature == nullptr ? nullptr :
                                live_creature->as_character();
    if( live_character == nullptr ) {
        return;
    }
    const std::optional<bionic *> current_bionic = live_character->find_bionic_by_uid( bio_uid );
    if( !current_bionic ) {
        return;
    }
    bionic &current_bio = **current_bionic;

    units::energy energy_gain = 0_kJ;
    map &here = get_map();

    // Each bionic *should* have only one power source.
    // Avoid draining multiple sources. So check for energy_gain = 0_kJ

    // Vehicle may not have power.
    // Return out if power was drained. Otherwise continue with other sources.
    if( !result.connected_vehicles.empty() ) {
        // Cable bionic charging from connected vehicle(s)
        for( vehicle *veh : result.connected_vehicles ) {
            int undrained = veh->discharge_battery( here, 1 );
            if( undrained == 0 ) {
                energy_gain = 1_kJ;
                break;
            }
        }
    }

    // Rest of the fuel sources are known to exist so we can exit after any of them is used
    if( energy_gain == 0_J && !result.connected_fuel.empty() ) {
        // Bionic that uses fuel items from some external connected source.

        for( item *fuel_source : result.connected_fuel ) {
            item *fuel;
            // Fuel may be ammo or in container
            if( fuel_source->ammo_remaining( ) ) {
                fuel = &fuel_source->first_ammo();
            } else {
                fuel = fuel_source->all_items_ptr( pocket_type::CONTAINER ).front();
            }
            energy_gain = fuel->fuel_energy();

            if( current_bio.is_safe_fuel_on() &&
                get_power_level() + energy_gain * efficiency >= get_max_power_level() * std::min( 1.0f,
                        current_bio.get_safe_fuel_thresh() ) ) {
                // Do not waste fuel charging over limit.
                return;
            }
            bool depleted = false;
            if( fuel->count_by_charges() ) {
                fuel->charges--;
                if( fuel->charges == 0 ) {
                    i_rem( fuel );
                    depleted = true;
                }
            } else {
                i_rem( fuel );
                depleted = true;
            }
            if( depleted && !current_bio.auto_shutdown ) {
                add_msg_player_or_npc( m_info,
                                       _( "Your %s runs out of fuel." ),
                                       _( "<npcname>'s %s runs out of fuel." ),
                                       current_bio.info().name );
            }

        }
    }

    // There *could* be multiple fuel sources. But we just check first for solar.
    bool solar_powered = ( !current_bio.id->fuel_opts.empty() &&
                           current_bio.id->fuel_opts.front() == fuel_type_sun_light ) ||
                         !result.connected_solar.empty();
    if( energy_gain == 0_J && solar_powered && !g->is_sheltered( pos_bub() ) ) {
        // Some sort of solar source

        const weather_type_id &wtype = current_weather( pos_abs() );
        float intensity = incident_sun_irradiance( wtype, calendar::turn ); // W/m2

        if( !result.connected_solar.empty() ) {
            // Cable charger connected to solar panel item.
            // There *could* be multiple items. But we only take first.
            intensity *= result.connected_solar.front()->type->solar_efficiency;
        }
        energy_gain = units::from_joule( intensity );
    }

    // There *could* be multiple fuel sources. But we just check first for solar.
    bool metabolism_powered = !current_bio.id->fuel_opts.empty() &&
                              current_bio.id->fuel_opts.front() == fuel_type_metabolism;
    if( energy_gain == 0_J && metabolism_powered ) {
        // Bionic powered by metabolism
        // 1kcal = 4184 J
        energy_gain = 4184_J;

        if( current_bio.is_safe_fuel_on() &&
            get_power_level() + energy_gain * efficiency >= get_max_power_level() * std::min( 1.0f,
                    current_bio.get_safe_fuel_thresh() ) ) {
            // Do not waste fuel charging over limit.
            // Individual power sources need their own check for this because power per charge can be large.
            return;
        }

        mod_stored_kcal( -1, true );
    }

    // There *could* be multiple fuel sources. But we just check first for solar.
    bool wind_powered = !current_bio.id->fuel_opts.empty() &&
                        current_bio.id->fuel_opts.front() == fuel_type_wind;
    if( energy_gain == 0_J && wind_powered ) {
        // Wind power
        int vehwindspeed = 0;

        const optional_vpart_position vp = here.veh_at( pos_bub() );
        if( vp ) {
            vehwindspeed = std::abs( vp->vehicle().velocity / 100 );
        }
        weather_manager &weather = get_weather();
        const int windpower = get_local_windpower( weather.windspeed + vehwindspeed,
            overmap_buffer.ter( pos_abs_omt() ), pos_abs(), weather.winddirection,
            g->is_sheltered( pos_bub() ) );
        energy_gain = 1_kJ * windpower;
    }

    const emit_id power_generation_emission = current_bio.info().power_gen_emission;
    live_character->mod_power_level( energy_gain * efficiency );
    live_character->heat_emission( current_bio, energy_gain );
    live_creature = character_reference.get();
    live_character = live_creature == nullptr ? nullptr :
                     live_creature->as_character();
    if( live_character == nullptr ) {
        return;
    }
    get_map().emit_field( live_character->pos_bub(), power_generation_emission );
}

void Character::heat_emission( const bionic &bio, units::energy fuel_energy )
{
    const safe_reference<Creature> character_reference = get_safe_reference();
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
    Creature *live_creature = character_reference.get();
    Character *live_character = live_creature == nullptr ? nullptr :
                                live_creature->as_character();
    if( live_character == nullptr ) {
        return;
    }
    map &here = get_map();
    if( hotness.is_valid() ) {
        const int heat_spread = std::max( heat_prod / 10 - heat_level, 1 );
        here.emit_field( live_character->pos_bub(), hotness, heat_spread );
    }
    for( const bodypart_id &part : occupied_body_parts ) {
        live_creature = character_reference.get();
        live_character = live_creature == nullptr ? nullptr :
                         live_creature->as_character();
        if( live_character == nullptr ) {
            return;
        }
        live_character->add_effect( effect_heating_bionic, 2_seconds, part, false, heat_prod );
    }
}

float Character::get_effective_efficiency( const bionic &bio, float fuel_efficiency ) const
{
    const std::optional<float> &coverage_penalty = bio.info().coverage_power_gen_penalty;
    float effective_efficiency = fuel_efficiency;
    if( coverage_penalty ) {
        int coverage = 0;
        const std::map< bodypart_str_id, size_t > &occupied_bodyparts = bio.info().occupied_bodyparts;
        for( const std::pair< const bodypart_str_id, size_t > &elem : occupied_bodyparts ) {
            coverage += worn.coverage_with_flags_exclude( elem.first.id(),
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
            if( !p.worn.is_wearing_active_power_armor() ) {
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

void Character::process_bionic( bionic &initial_bio )
{
    const safe_reference<Creature> character_reference = get_safe_reference();
    const bionic_uid processed_uid = initial_bio.get_uid();

    // Only powered bionics should be processed
    if( !initial_bio.powered ) {
        burn_fuel( initial_bio );
        return;
    }

    if( initial_bio.get_uid() == get_weapon_bionic_uid() ) {
        const bool wrong_weapon_wielded = weapon.typeId() != initial_bio.get_weapon().typeId() ||
                                          !weapon.has_flag( flag_NO_UNWIELD );

        if( wrong_weapon_wielded ) {
            // Wielded weapon replaced in an unexpected way
            debugmsg( "Wielded weapon doesn't match the expected weapon equipped from %s",
                      initial_bio.id->name );
            weapon_bionic_uid = 0;
        }

        if( weapon.is_null() || wrong_weapon_wielded ) {
            // Force deactivation because the weapon is gone
            force_bionic_deactivation( initial_bio );
            return;
        }
    }

    // These might be affected by environmental conditions, status effects, faulty bionics, etc.
    time_duration discharge_rate = 1_turns;

    units::energy cost = 0_mJ;

    initial_bio.charge_timer = std::max( 0_turns, initial_bio.charge_timer - discharge_rate );
    if( initial_bio.charge_timer <= 0_turns ) {
        if( initial_bio.info().charge_time > 0_turns ) {
            if( initial_bio.info().has_flag( json_flag_BIONIC_POWER_SOURCE ) ) {
                // Convert fuel to bionic power
                burn_fuel( initial_bio );
                Creature *live_creature = character_reference.get();
                Character *live_character = live_creature == nullptr ? nullptr :
                                            live_creature->as_character();
                if( live_character == nullptr ) {
                    return;
                }
                const std::optional<bionic *> current_bio =
                    live_character->find_bionic_by_uid( processed_uid );
                if( !current_bio ) {
                    return;
                }
                // Reset timer
                ( **current_bio ).charge_timer = ( **current_bio ).info().charge_time;
            } else {
                // Try to recharge our bionic if it is made for it
                bool recharged = attempt_recharge( *this, initial_bio, cost );
                if( !recharged ) {
                    // No power to recharge, so deactivate
                    initial_bio.powered = false;
                    add_msg_if_player( m_neutral, _( "Your %s powers down." ), initial_bio.info().name );
                    // This purposely bypasses the deactivation cost
                    deactivate_bionic( initial_bio, true );
                    return;
                }
                if( cost > 0_mJ ) {
                    mod_power_level( -cost );
                }
            }
        }
    }

    Creature *live_creature = character_reference.get();
    Character *live_character = live_creature == nullptr ? nullptr :
                                live_creature->as_character();
    if( live_character == nullptr ) {
        return;
    }
    const std::optional<bionic *> before_callbacks =
        live_character->find_bionic_by_uid( processed_uid );
    if( !before_callbacks ) {
        return;
    }
    const bionic_id processed_bionic_id = ( **before_callbacks ).id;
    const units::energy overtime_cost = ( **before_callbacks ).info().power_over_time;
    const std::vector<effect_on_condition_id> processed_eocs =
        processed_bionic_id->processed_eocs;
    for( const effect_on_condition_id &eoc : processed_eocs ) {
        dialogue d( get_talker_for( *this ), nullptr );
        eoc->activate_activation_only( d, "a bionic process", "bionic being activated", "bionic" );
        live_creature = character_reference.get();
        live_character = live_creature == nullptr ? nullptr :
                         live_creature->as_character();
        if( live_character == nullptr ||
            !live_character->find_bionic_by_uid( processed_uid ) ) {
            return;
        }
    }
    cata::lua_platform::dispatch_native_hook( "on_bionic_processed", {
        { "character", this },
        { "bionic", cata::lua_platform::native_callback_id{ "bionic", processed_bionic_id.str() } },
        { "bionic_uid", static_cast<std::int64_t>( processed_uid ) },
        {
            "over_time_energy_millijoules",
            units::to_millijoule( overtime_cost )
        }
    } );
    live_creature = character_reference.get();
    live_character = live_creature == nullptr ? nullptr :
                     live_creature->as_character();
    if( live_character == nullptr ) {
        return;
    }
    const std::optional<bionic *> processed_bionic =
        live_character->find_bionic_by_uid( processed_uid );
    if( !processed_bionic ) {
        return;
    }
    bionic &bio = **processed_bionic;
    const std::string processed_bionic_name = bio.info().name.translated();
    const auto deactivate_processed_bionic = [&]() {
        Creature *current_creature = character_reference.get();
        Character *current_character = current_creature == nullptr ? nullptr :
                                       current_creature->as_character();
        if( current_character == nullptr ) {
            return false;
        }
        const std::optional<bionic *> current_bionic =
            current_character->find_bionic_by_uid( processed_uid );
        if( !current_bionic ) {
            return false;
        }
        current_character->deactivate_bionic( **current_bionic );
        current_creature = character_reference.get();
        current_character = current_creature == nullptr ? nullptr :
                            current_creature->as_character();
        return current_character != nullptr &&
               current_character->find_bionic_by_uid( processed_uid ).has_value();
    };

    // Bionic effects on every turn they are active go here.
    if( bio.id == bio_remote ) {
        if( get_remote_vehicle( *this, get_map() ) == nullptr &&
            !has_radio_car_control( *this, get_map() ) ) {
            bio.powered = false;
            add_msg_if_player( m_warning, _( "Your %s has lost connection and is turning off." ),
                               bio.info().name );
        }
    } else if( bio.id == bio_nanobots ) {
        std::forward_list<bodypart_id> bleeding_bp_parts;
        for( const bodypart_id &bp : get_all_body_parts() ) {
            if( has_effect( effect_bleed, bp.id() ) ) {
                bleeding_bp_parts.push_front( bp );
            }
        }
        std::vector<bodypart_id> damaged_hp_parts;
        for( const std::pair<const bodypart_str_id, bodypart> &part : get_body() ) {
            const int hp_cur = part.second.get_hp_cur();
            if( hp_cur > 0 && hp_cur < part.second.get_hp_max() ) {
                damaged_hp_parts.push_back( part.first.id() );
            }
        }
        if( damaged_hp_parts.empty() && bleeding_bp_parts.empty() ) {
            // Nothing to heal. Return the consumed power and exit early
            mod_power_level( cost );
            return;
        }
        for( const bodypart_id &i : bleeding_bp_parts ) {
            // effectively reduces by 1 intensity level
            if( get_stored_kcal() >= 15 ) {
                get_effect( effect_bleed, i ).mod_duration( -get_effect( effect_bleed, i ).get_int_dur_factor() );
                mod_stored_kcal( -15 );
            } else {
                bleeding_bp_parts.clear();
                break;
            }
        }
        if( calendar::once_every( 60_turns ) ) {
            if( get_stored_kcal() >= 5 && !damaged_hp_parts.empty() ) {
                const bodypart_id part_to_heal = damaged_hp_parts[ rng( 0, damaged_hp_parts.size() - 1 ) ];
                heal( part_to_heal, 1 );
                if( !character_reference ) {
                    return;
                }
                mod_stored_kcal( -5 );
            }
        }
    } else if( bio.id == bio_painkiller ) {
        const int pkill = get_painkiller();
        const int pain = get_pain();
        const units::energy trigger_cost = bio.info().power_trigger;
        int max_pkill = std::min( 150, pain );
        if( pkill < max_pkill ) {
            mod_painkiller( 1 );
            mod_power_level( -trigger_cost );
        }

        // Only dull pain so extreme that we can't pkill it safely
        if( pkill >= 150 && pain > pkill && get_stim() > -150 ) {
            mod_pain( -1 );
            // Negative side effect: negative stim
            mod_stim( -1 );
            mod_power_level( -trigger_cost );
        }
    } else if( bio.id == bio_gills ) {
        const units::energy trigger_cost = bio.info().power_trigger / 8;
        if( has_effect( effect_asthma ) && get_power_level() >= trigger_cost ) {
            add_msg_if_player( m_good,
                               _( "Your %s activates and you feel your throat open up and air filling your lungs!" ),
                               bio.info().name );
            remove_effect( effect_asthma );
            if( !character_reference ) {
                return;
            }
            mod_power_level( -trigger_cost );
        }
    } else if( bio.id == bio_evap ) {
        if( is_underwater() ) {
            add_msg_if_player( m_info,
                               _( "Your %s deactivates after it finds itself completely submerged in water." ),
                               processed_bionic_name );
            if( !deactivate_processed_bionic() ) {
                return;
            }
        }

        // Aero-Evaporator provides water at 60 watts with 2 L / kWh efficiency
        // which is 10 mL per 5 minutes.  Humidity can modify the amount gained.
        if( calendar::once_every( 5_minutes ) ) {
            const w_point weatherPoint = *get_weather().weather_precise;
            int humidity = get_local_humidity( weatherPoint.humidity, get_weather().weather_id,
                                               g->is_sheltered( pos_bub() ) );
            // in thirst units = 5 mL water
            int water_available = std::lround( humidity * 3.0 / 100.0 );
            // At 50% relative humidity or more, the player will draw 10 mL
            // At 16% relative humidity or less, the bionic will give up
            if( water_available == 0 ) {
                add_msg_if_player( m_bad,
                                   _( "There is not enough humidity in the air for your %s to function." ),
                                   processed_bionic_name );
                if( !deactivate_processed_bionic() ) {
                    return;
                }
            } else if( water_available == 1 ) {
                add_msg_if_player( m_mixed,
                                   _( "Your %s issues a low humidity warning.  Efficiency is reduced." ),
                                   processed_bionic_name );
            }

            mod_thirst( -water_available );
        }

        if( get_thirst() < -40 ) {
            add_msg_if_player( m_good,
                               _( "You are properly hydrated.  Your %s chirps happily." ),
                               processed_bionic_name );
            deactivate_processed_bionic();
            return;
        }
    } else if( bio.id == afs_bio_dopamine_stimulators ||
               bio.id == fcl_bio_dopamine_stimulators ) {
        // Aftershock / Futurism Cataclysm Legacy
        add_morale( morale_feeling_good, 20, 20, 30_minutes, 20_minutes, true );
    }
}

