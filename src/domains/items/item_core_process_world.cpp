
#include "domains/systems/cata_lazy.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/character/bionics.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enum_bitset.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/game_constants.h"
#include "domains/iexamine/iexamine.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/mill.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_transformation.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/text_snippets.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/weighted_list.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"


static const efftype_id effect_shakes( "shakes" );
static const efftype_id effect_sleep( "sleep" );
static const furn_str_id furn_f_metal_smoking_rack_active( "f_metal_smoking_rack_active" );
static const furn_str_id furn_f_smoking_rack_active( "f_smoking_rack_active" );
static const itype_id itype_cigar_lit( "cigar_lit" );
static const itype_id itype_joint_lit( "joint_lit" );
static const itype_id itype_water( "water" );
static const itype_id itype_water_clean( "water_clean" );
static const mtype_id mon_human( "mon_human" );
static const species_id species_ROBOT( "ROBOT" );
static const trait_id trait_JITTERY( "JITTERY" );
static const vitamin_id vitamin_cannabis( "cannabis" );
static const vitamin_id vitamin_nicotine( "nicotine" );

void ccb::domains::items::calc_temp( item &item_self,  const units::temperature &temp, const float insulation,
                      const time_duration &time_delta )
{
    const float env_temperature = units::to_kelvin( temp ); // K
    const float old_temperature = units::to_kelvin( item_self.temperature ); // K
    const float temperature_difference = env_temperature - old_temperature;

    // If no or only small temperature difference then no need to do math.
    if( std::abs( temperature_difference ) < 0.4 ) {
        return;
    }
    const float mass = static_cast<float>( to_gram( item_self.weight() ) ) /
                       ( ccb::domains::items::is_stackable( item_self ) ? item_self.charges : 1 ); // g

    // If item has negative energy set to environment temperature (it not been processed ever)
    if( units::to_joule_per_gram( item_self.specific_energy ) < 0 ) {
        ccb::domains::items::set_item_temperature( item_self,  temp );
        return;
    }

    // specific_energy = item thermal energy (J/g). Stored in the item
    // temperature = item temperature (K). Stored in the item
    const float conductivity_term = 0.0076 * std::pow( to_milliliter( item_self.volume() ) /
        ( ccb::domains::items::is_stackable( item_self ) ? item_self.charges : 1 ),
        2.0 / 3.0 ) / insulation;
    const float specific_heat_liquid = ccb::domains::items::get_specific_heat_liquid( item_self );
    const float specific_heat_solid = ccb::domains::items::get_specific_heat_solid( item_self );
    const float latent_heat = ccb::domains::items::get_latent_heat( item_self );
    const float freezing_temperature = units::to_kelvin( ccb::domains::items::get_freeze_point( item_self ) );
    // Energy that the item would have if it was completely solid at freezing temperature
    const units::specific_energy completely_frozen_specific_energy = units::from_joule_per_gram(
            specific_heat_solid * freezing_temperature );
    // Energy that the item would have if it was completely liquid at freezing temperature
    const units::specific_energy completely_liquid_specific_energy = completely_frozen_specific_energy +
        units::from_joule_per_gram( latent_heat );

    float new_specific_energy;
    float new_item_temperature;
    float freeze_percentage = 0.0f;
    int extra_time;

    // Temperature calculations based on Newton's law of cooling.
    // Calculations are done assuming that the item stays in its phase.
    // This assumption can cause over heating when transitioning from melting to liquid.
    // In other transitions the item may cool/heat too little but that won't be a problem.
    if( item_self.specific_energy < completely_frozen_specific_energy ) {
        // Was solid.
        new_item_temperature = ( - temperature_difference
                                 * std::exp( - to_turns<int>( time_delta ) * conductivity_term / ( mass * specific_heat_solid ) )
                                 + env_temperature );
        new_specific_energy = new_item_temperature * specific_heat_solid;
        if( new_item_temperature > freezing_temperature + 0.5 ) {
            // Started melting before temp was calculated.
            // 0.5 is here because we don't care if it heats up a bit too high
            // Calculate how long the item was solid
            // and apply rest of the time as melting
            extra_time = to_turns<int>( time_delta )
                         - std::log( - temperature_difference / ( freezing_temperature - env_temperature ) )
                         * ( mass * specific_heat_solid / conductivity_term );
            new_specific_energy = units::to_joule_per_gram( completely_frozen_specific_energy )
                                  + conductivity_term
                                  * ( env_temperature - freezing_temperature ) * extra_time / mass;
            new_item_temperature = freezing_temperature;
            if( units::from_joule_per_gram( new_specific_energy ) > completely_liquid_specific_energy ) {
                // The item then also finished melting.
                // This may happen rarely with very small items
                // Just set the item to environment temperature
                ccb::domains::items::set_item_temperature( item_self,  units::from_kelvin( env_temperature ) );
                return;
            }
        }
    } else if( item_self.specific_energy > completely_liquid_specific_energy ) {
        // Was liquid.
        new_item_temperature = ( - temperature_difference
                                 * std::exp( - to_turns<int>( time_delta ) * conductivity_term / ( mass *
                                     specific_heat_liquid ) )
                                 + env_temperature );
        new_specific_energy = ( new_item_temperature - freezing_temperature ) * specific_heat_liquid +
                              units::to_joule_per_gram( completely_liquid_specific_energy );
        if( new_item_temperature < freezing_temperature - 0.5 ) {
            // Started freezing before temp was calculated.
            // 0.5 is here because we don't care if it cools down a bit too low
            // Calculate how long the item was liquid
            // and apply rest of the time as freezing
            extra_time = to_turns<int>( time_delta )
                         - std::log( - temperature_difference / ( freezing_temperature - env_temperature ) )
                         * ( mass * specific_heat_liquid / conductivity_term );
            new_specific_energy = units::to_joule_per_gram( completely_liquid_specific_energy )
                                  + conductivity_term
                                  * ( env_temperature - freezing_temperature ) * extra_time / mass;
            new_item_temperature = freezing_temperature;
            if( units::from_joule_per_gram( new_specific_energy ) < completely_frozen_specific_energy ) {
                // The item then also finished freezing.
                // This may happen rarely with very small itemsconductivity_term
                // Just set the item to environment temperature
                ccb::domains::items::set_item_temperature( item_self,  units::from_kelvin( env_temperature ) );
                return;
            }
        }
    } else {
        // Was melting or freezing
        new_specific_energy = units::to_joule_per_gram( item_self.specific_energy ) + conductivity_term *
                              temperature_difference * to_turns<int>( time_delta ) / mass;
        new_item_temperature = freezing_temperature;
        if( units::from_joule_per_gram( new_specific_energy ) > completely_liquid_specific_energy ) {
            // Item melted before temp was calculated
            // Calculate how long the item was melting
            // and apply rest of the time as liquid
            extra_time = to_turns<int>( time_delta ) - ( mass / ( conductivity_term * temperature_difference ) )
                         *
                         units::to_joule_per_gram( completely_liquid_specific_energy - item_self.specific_energy );
            new_item_temperature = ( ( freezing_temperature - env_temperature )
                                     * std::exp( - extra_time * conductivity_term / ( mass *
                                         specific_heat_liquid ) )
                                     + env_temperature );
            new_specific_energy = ( new_item_temperature - freezing_temperature ) * specific_heat_liquid +
                                  units::to_joule_per_gram( completely_liquid_specific_energy );
        } else if( units::from_joule_per_gram( new_specific_energy ) < completely_frozen_specific_energy ) {
            // Item froze before temp was calculated
            // Calculate how long the item was freezing
            // and apply rest of the time as solid
            extra_time = to_turns<int>( time_delta ) - ( mass / ( conductivity_term * temperature_difference ) )
                         *
                         units::to_joule_per_gram( completely_frozen_specific_energy - item_self.specific_energy );
            new_item_temperature = ( ( freezing_temperature - env_temperature )
                                     * std::exp( - extra_time * conductivity_term / ( mass *
                                         specific_heat_solid ) )
                                     + env_temperature );
            new_specific_energy = new_item_temperature * specific_heat_solid;
        }
    }
    // Check freeze status now based on energies.
    if( units::from_joule_per_gram( new_specific_energy ) > completely_liquid_specific_energy ) {
        freeze_percentage = 0;
    } else if( units::from_joule_per_gram( new_specific_energy ) < completely_frozen_specific_energy ) {
        // Item is solid
        freeze_percentage = 1;
    } else {
        // Item is partially solid
        freeze_percentage = ( units::to_joule_per_gram( completely_liquid_specific_energy ) -
                              new_specific_energy ) /
                            units::to_joule_per_gram( completely_liquid_specific_energy - completely_frozen_specific_energy );
    }
    //Debug mode message for reporting insulation in objects
    add_msg_debug( debugmode::DF_FOOD, "Insulation for %s: %.2f  New temp: %.2f Old temp: %.2f",
                   item_self.tname(),
                   insulation, new_item_temperature, old_temperature );

    item_self.temperature = units::from_kelvin( new_item_temperature );
    item_self.specific_energy = units::from_joule_per_gram( new_specific_energy );
    ccb::domains::items::set_temp_flags( item_self,  item_self.temperature, freeze_percentage );
}

void ccb::domains::items::set_temp_flags( item &item_self,  units::temperature new_temperature, float freeze_percentage )
{
    units::temperature freezing_temperature = ccb::domains::items::get_freeze_point( item_self );
    // Apply temperature tags tags
    // Hot = over temperatures::hot
    // Warm = over temperatures::warm
    // Cold = below temperatures::cold
    // Frozen = Over 50% frozen
    if( item_self.has_own_flag( flag_FROZEN ) ) {
        item_self.unset_flag( flag_FROZEN );
        if( freeze_percentage < 0.5 ) {
            // Item melts and becomes mushy
            item_self.runtime_state().current_phase = item_self.type->phase;
            ccb::domains::items::apply_freezerburn( item_self );
            item_self.unset_flag( flag_SHREDDED );
            if( item_self.made_of( phase_id::LIQUID ) ) {
                item_self.set_flag( flag_FROM_FROZEN_LIQUID );
            }
        }
    } else if( item_self.has_own_flag( flag_COLD ) ) {
        item_self.unset_flag( flag_COLD );
    } else if( item_self.has_own_flag( flag_HOT ) ) {
        item_self.unset_flag( flag_HOT );
    }
    if( new_temperature > temperatures::hot ) {
        item_self.set_flag( flag_HOT );
    } else if( freeze_percentage > 0.5 ) {
        item_self.set_flag( flag_FROZEN );
        item_self.runtime_state().current_phase = phase_id::SOLID;
        // If below freezing temp AND the food may have parasites AND food does not have "NO_PARASITES" tag then add the "NO_PARASITES" tag.
        if( item_self.is_food() && new_temperature < freezing_temperature && item_self.get_comestible()->parasites > 0 ) {
            item_self.set_flag( flag_NO_PARASITES );
        }
    } else if( new_temperature < temperatures::cold ) {
        item_self.set_flag( flag_COLD );
    }

    // Convert water into clean water if it starts boiling
    if( item_self.typeId() == itype_water && new_temperature > temperatures::boiling ) {
        item_self.convert( itype_water_clean ).poison = 0;
    }
}

float ccb::domains::items::get_item_thermal_energy( const item &item_self )
{
    const float mass = to_gram( item_self.weight() ); // g
    return units::to_joule_per_gram( item_self.specific_energy ) * mass;
}

void ccb::domains::items::heat_up( item &item_self )
{
    item_self.unset_flag( flag_COLD );
    item_self.unset_flag( flag_FROZEN );
    item_self.unset_flag( flag_SHREDDED );
    item_self.set_flag( flag_HOT );
    item_self.runtime_state().current_phase = item_self.type->phase;
    // Set item temperature to 60 C (333.15 K, 122 F)
    // Also set the energy to match
    item_self.temperature = units::from_celsius( 60 );
    item_self.specific_energy = ccb::domains::items::get_specific_energy_from_temperature( item_self,  units::from_celsius( 60 ) );

    ccb::domains::items::reset_temp_check( item_self );
}

void ccb::domains::items::cold_up( item &item_self )
{
    item_self.unset_flag( flag_HOT );
    item_self.unset_flag( flag_FROZEN );
    item_self.unset_flag( flag_SHREDDED );
    item_self.set_flag( flag_COLD );
    item_self.runtime_state().current_phase = item_self.type->phase;
    // Set item temperature to 3 C (276.15 K, 37.4 F)
    // Also set the energy to match
    item_self.temperature = units::from_celsius( 3 );
    item_self.specific_energy = ccb::domains::items::get_specific_energy_from_temperature( item_self,  units::from_celsius( 3 ) );

    ccb::domains::items::reset_temp_check( item_self );
}

void ccb::domains::items::reset_temp_check( item &item_self, const time_point &now )
{
    item_self.runtime_state().last_temp_check = now;
}

void ccb::domains::items::overwrite_relic( item &item_self,  const relic &nrelic )
{
    item_self.relic_data = cata::make_value<relic>( nrelic );
}

bool ccb::domains::items::use_relic( item &item_self,  Character &guy, const tripoint_bub_ms &pos )
{
    return item_self.relic_data->activate( guy, pos );
}

void ccb::domains::items::process_relic( item &item_self,  Character *carrier,
        const tripoint_bub_ms &pos )
{
    if( !item_self.is_relic() ) {
        return;
    }

    item_self.relic_data->try_recharge( item_self, carrier, pos,
                                        calendar::now( carrier != nullptr ? carrier->world() : nullptr ) );
}

bool ccb::domains::items::process_corpse( item &item_self,  map &here, Character *carrier,
        const tripoint_bub_ms &pos )
{
    // some corpses rez over time
    if( item_self.runtime_state().corpse_ptr() == nullptr ||
        item_self.damage() >= item_self.max_damage() ) {
        return false;
    }

    if( item_self.runtime_state().corpse_ptr()->has_flag( mon_flag_DORMANT ) ) {
        //if dormant, ensure trap still exists.
        const trap *trap_here = &here.tr_at( pos );
        if( trap_here->is_null() ) {
            // if there isn't a trap, we need to add one again.
            here.trap_set( pos, trap_id( "tr_dormant_corpse" ) );
        } else if( trap_here->loadid != trap_id( "tr_dormant_corpse" ) ) {
            // if there is a trap, but it isn't the right one, we need to revive the zombie manually.
            return here.world() != nullptr &&
                   ccb::domains::game::revive_corpse( *here.world(), pos, item_self, 3 );
        }
        return false;
    }

    // handle human corpses rising as zombies
    if( item_self.runtime_state().corpse_ptr()->id == mtype_id::NULL_ID() &&
        !item_self.has_var( "zombie_form" ) &&
        options_manager::get_option<bool>(
            carrier != nullptr && carrier->world() != nullptr ?
            carrier->world()->options() :
            ( here.world() != nullptr ? here.world()->options() : nullptr ),
            "ZOMBIFY_INTO_ENABLED" ) &&
        !mon_human->zombify_into.is_empty() ) {
        item_self.set_var( "zombie_form", mon_human->zombify_into.c_str() );
    }

    if( !ccb::domains::items::ready_to_revive( item_self,  here, pos ) ) {
        return false;
    }
    if( ccb::sim::random::range( here.world(),  0, item_self.volume() / 250_ml ) > item_self.burnt &&
        here.world() != nullptr &&
        ccb::domains::game::revive_corpse( *here.world(), pos, item_self ) ) {
        if( carrier == nullptr ) {
            if( item_self.runtime_state().corpse_ptr()->in_species( species_ROBOT ) ) {
                add_msg_if_player_sees( here.world(), pos, m_warning,
                                        _( "A nearby robot has repaired itself and stands up!" ) );
            } else {
                add_msg_if_player_sees( here.world(), pos, m_warning,
                                        _( "A nearby corpse rises and moves towards you!" ) );
            }
        } else {
            if( item_self.runtime_state().corpse_ptr()->in_species( species_ROBOT ) ) {
                carrier->add_msg_if_player( m_warning,
                                            _( "Oh dear god, a robot you're carrying has started moving!" ) );
            } else {
                carrier->add_msg_if_player( m_warning,
                                            _( "Oh dear god, a corpse you're carrying has started moving!" ) );
            }
        }
        // Destroy this corpse item
        return true;
    }

    return false;
}

bool ccb::domains::items::process_fake_mill( item &item_self,  map &here, Character * /*carrier*/,
        const tripoint_bub_ms &pos )
{
    if( !mill::is_active( here, pos ) ) {
        item_self.item_counter = 0;
        return true;
    }
    if( ccb::domains::items::age( item_self, calendar::now( here.world() ) ) >= mill::duration ||
        item_self.item_counter == 0 ) {
        mill::finish( here, pos );
        return true;
    }
    return false;
}

bool ccb::domains::items::process_fake_smoke( item &item_self,  map &here, Character * /*carrier*/,
        const tripoint_bub_ms &pos )
{
    const furn_id &f = here.furn( pos );
    if( f != furn_f_smoking_rack_active &&
        f != furn_f_metal_smoking_rack_active ) {
        item_self.item_counter = 0;
        return true; //destroy fake smoke
    }

    if( ccb::domains::items::age( item_self, calendar::now( here.world() ) ) >= 6_hours ||
        item_self.item_counter == 0 ) {
        smoking_rack::finish( here, pos,
                              ccb::domains::items::birthday( item_self ) ); //activate effects when timers goes to zero
        return true; //destroy fake smoke when it 'burns out'
    }

    return false;
}

bool ccb::domains::items::process_litcig( item &item_self,  map &here, Character *carrier,
        const tripoint_bub_ms &pos )
{
    // cig dies out
    if( item_self.item_counter == 0 ) {
        if( carrier != nullptr ) {
            carrier->add_msg_if_player( m_neutral, _( "You finish your %s." ), item_self.type_name() );
        }
        if( item_self.type->transform_into ) {
            item_self.type->transform_into.value().transform( carrier, item_self, true );
        } else {
            item_self.type->invoke( carrier, item_self, &here, pos, "transform" );
        }
        if( item_self.typeId() == itype_joint_lit && carrier != nullptr ) {
            carrier->vitamin_mod( vitamin_cannabis, 2 ); // one last puff
            here.add_field( pos + point( ccb::sim::random::range( here.world(),  -1, 1 ),
                                         ccb::sim::random::range( here.world(),  -1, 1 ) ), field_type_id( "fd_weedsmoke" ), 2 );
            weed_msg( *carrier );
        }
        item_self.active = false;
        return false;
    }

    if( carrier != nullptr ) {
        // No lit cigs in inventory, only in hands or in mouth
        // So if we're taking cig off or unwielding it, extinguish it first
        if( !carrier->is_worn( item_self ) && !carrier->is_wielding( item_self ) ) {
            if( item_self.type->transform_into ) {
                carrier->add_msg_if_player( m_neutral, _( "You extinguish your %s and put it away." ),
                                            item_self.type_name() );
                item_self.type->transform_into.value().transform( carrier, item_self, true );
            } else {
                item_self.type->invoke( carrier, item_self, &here, pos, "transform" );
            }
            item_self.active = false;
            return false;
        }
    }

    if( !ccb::sim::random::chance( here.world(),  10 ) ) {
        return false;
    }
    ccb::domains::items::process_extinguish( item_self,  here, carrier, pos );
    // process_extinguish might have extinguished the item already
    if( !item_self.active ) {
        return false;
    }
    // if carried by someone:
    if( carrier != nullptr ) {
        int puff_chance = 24;
        if( item_self.has_flag( flag_TOBACCO ) ) {
            // Try not to go over 5mg nicotine if we started at 0.
            if( item_self.typeId() == itype_cigar_lit ) {
                puff_chance = 36;
            }
            // Smokers reflexively puff more often if they need more nicotine.
            if( carrier->vitamin_get( vitamin_nicotine ) < 5 ) {
                puff_chance /= 6;
            }
            if( ccb::sim::random::chance( here.world(),  puff_chance ) ) {
                carrier->vitamin_mod( vitamin_nicotine, 1 );
                carrier->add_msg_if_player( m_neutral, _( "You take a puff of your %s." ), item_self.type_name() );
            }
        } else {
            // Tamp down message spam.
            if( ccb::sim::random::chance( here.world(),  3 ) ) {
                carrier->add_msg_if_player( m_neutral, _( "You take a puff of your %s." ), item_self.type_name() );
            }
            // Deliver a total of less than 10mg per joint on average.
            if( ccb::sim::random::chance( here.world(),  3 ) ) {
                carrier->vitamin_mod( vitamin_cannabis, 1 );
            }
        }
        carrier->mod_moves( -to_moves<int>( 1_seconds ) * 0.15 );

        if( ( carrier->has_effect( effect_shakes ) && ccb::sim::random::chance( here.world(),  10 ) ) ||
            ( carrier->has_trait( trait_JITTERY ) && ccb::sim::random::chance( here.world(),  200 ) ) ) {
            carrier->add_msg_if_player( m_bad, _( "Your shaking hand causes you to drop your %s." ),
                                        item_self.type_name() );
            here.add_item_or_charges( pos + point( ccb::sim::random::range( here.world(),  -1, 1 ),
                                                   ccb::sim::random::range( here.world(),  -1, 1 ) ), item_self );
            return true; // removes the item that has just been added to the map
        }

        if( carrier->has_effect( effect_sleep ) ) {
            carrier->add_msg_if_player( m_bad, _( "You fall asleep and drop your %s." ),
                                        item_self.type_name() );
            here.add_item_or_charges( pos + point( ccb::sim::random::range( here.world(),  -1, 1 ),
                                                   ccb::sim::random::range( here.world(),  -1, 1 ) ), item_self );
            return true; // removes the item that has just been added to the map
        }
    } else {
        // If not carried by someone, but laying on the ground:
        if( item_self.item_counter % 5 == 0 ) {
            // lit cigarette can start fires
            for( const item &i : here.i_at( pos ) ) {
                if( i.typeId() == item_self.typeId() ) {
                    if( here.has_flag( ter_furn_flag::TFLAG_FLAMMABLE, pos ) ||
                        here.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH, pos ) ) {
                        here.add_field( pos, fd_fire, 1 );
                        break;
                    }
                } else if( ccb::domains::items::flammable( i,  0 ) ) {
                    here.add_field( pos, fd_fire, 1 );
                    break;
                }
            }
        }
    }

    // Item remains
    return false;
}

bool ccb::domains::items::process_extinguish( item &item_self,  map &here, Character *carrier, const tripoint_bub_ms &pos )
{
    // checks for water
    bool extinguish = false;
    bool in_inv = carrier != nullptr && carrier->has_item( item_self );
    bool submerged = false;
    bool precipitation = false;
    bool windtoostrong = false;
    bool in_veh = carrier != nullptr && carrier->body_state().in_vehicle;
    if( here.world() == nullptr || here.world()->weather() == nullptr ) {
        return false;
    }
    const weather_manager &weather = *here.world()->weather();
    w_point weatherPoint = *weather.weather_precise;
    int windpower = weather.windspeed;
    switch( weather.weather_id->precip ) {
        case precip_class::very_light:
            precipitation = ccb::sim::random::chance( here.world(),  100 );
            break;
        case precip_class::light:
            precipitation = ccb::sim::random::chance( here.world(),  50 );
            break;
        case precip_class::heavy:
            precipitation = ccb::sim::random::chance( here.world(),  10 );
            break;
        default:
            break;
    }
    if( in_inv && !in_veh && here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, pos ) ) {
        extinguish = true;
        submerged = true;
    }
    if( ( !in_inv && here.has_flag( ter_furn_flag::TFLAG_LIQUID, pos ) && !here.veh_at( pos ) ) ||
        ( precipitation && !ccb::domains::game::is_sheltered( *here.world(), pos ) ) ) {
        extinguish = true;
    }
    if( in_inv && windpower > 5 && !ccb::domains::game::is_sheltered( *here.world(), pos ) &&
        item_self.has_flag( flag_WIND_EXTINGUISH ) ) {
        windtoostrong = true;
        extinguish = true;
    }
    if( !extinguish ||
        ( in_inv && precipitation && carrier->get_wielded_item() &&
          carrier->get_wielded_item()->has_flag( flag_RAIN_PROTECT ) ) ) {
        return false; //nothing happens
    }
    if( carrier != nullptr ) {
        if( submerged ) {
            carrier->add_msg_if_player( m_neutral, _( "Your %s is quenched by water." ), item_self.tname() );
        } else if( precipitation ) {
            carrier->add_msg_if_player( m_neutral, _( "Your %s is quenched by precipitation." ),
                                        item_self.tname() );
        } else if( windtoostrong ) {
            carrier->add_msg_if_player( m_neutral, _( "Your %s is blown out by the wind." ),
                                        item_self.tname() );
        }
    }

    if( item_self.type->transform_into ) {
        item_self.type->transform_into.value().transform( carrier, item_self, true );
    } else {
        item_self.type->invoke( carrier, item_self, &here, pos, "transform" );
    }
    item_self.active = false;
    // Item remains
    return false;
}

bool ccb::domains::items::process_wet( item &item_self,  Character *carrier, const tripoint_bub_ms & /*pos*/ )
{
    if( item_self.item_counter == 0 ) {
        if( item_self.type->transform_into ) {
            item_self.type->transform_into.value().transform( carrier, item_self, true );
        }
        item_self.unset_flag( flag_WET );
        item_self.active = false;
    }
    // Always return true so our caller will bail out instead of processing us as a tool.
    return true;
}

std::vector<desired_wakeup> ccb::domains::items::enumerate_scheduled_wakeups( const item &item_self,  const item_location &loc )
{
    return enumerate_scheduled_dispatch( item_self, loc );
}

void ccb::domains::items::actualize_scheduled( item &item_self,  item_wakeup_kind kind, time_point now,
                                const item_location &loc )
{
    actualize_scheduled_dispatch( item_self, kind, now, loc );
}

bool ccb::domains::items::process( item &item_self,  map &here, Character *carrier, const tripoint_bub_ms &pos, float insulation,
                    temperature_flag flag, float spoil_multiplier_parent, bool watertight_container, bool recursive )
{
    ccb::domains::items::process_relic( item_self,  carrier, pos );
    if( recursive ) {
        item_self.get_contents().process( here, carrier, pos, insulation, flag,
                          spoil_multiplier_parent, watertight_container );
    }
    return ccb::domains::items::process_internal( item_self,  here, carrier, pos, insulation, flag, spoil_multiplier_parent,
                             watertight_container );
}

void ccb::domains::items::set_last_temp_check( item &item_self,  const time_point &pt )
{
    item_self.runtime_state().last_temp_check = pt;
}
