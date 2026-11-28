#include <activity_tracker.h>
#include <body_part_set.h>
#include <bodypart.h>
#include <character_id.h>
#include <compatibility.h>
#include <craft_command.h>
#include <creature.h>
#include <damage.h>
#include <flat_set.h>
#include <global_vars.h>
#include <grab.h>
#include <item_source.h>
#include <kill_statistics.h>
#include <lua_platform_state.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <player_activity.h>
#include <pocket_type.h>
#include <point.h>
#include <ranged.h>
#include <safe_reference.h>
#include <sleep.h>
#include <subbodypart.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <visitable.h>
#include <weighted_list.h>

#include "character_action_guard.h"
#include "item_activation.h"
#include "item_consumption.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "addiction.h"
#include "anatomy.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bonuses.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "city.h"
#include "clone_ptr.h"
#include "color.h"
#include "combat_training.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature_tracker.h"
#include "debug.h"
#include "dialogue.h"
#include "display.h"
#include "effect.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_repair.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse_actor.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "memorial_logger.h"
#include "messages.h"
#include "monster.h"
#include "morale.h"
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overlay_ordering.h"
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "profession.h"
#include "proficiency.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "skill.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "submap.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "worldfactory.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"


static const bionic_id bio_voice( "bio_voice" );
static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_electric( "electric" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_corroding( "corroding" );
static const efftype_id effect_deaf( "deaf" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_onfire( "onfire" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const json_character_flag json_flag_DEAF( "DEAF" );
static const json_character_flag json_flag_HEATSINK( "HEATSINK" );
static const json_character_flag json_flag_IMMUNE_HEARING_DAMAGE( "IMMUNE_HEARING_DAMAGE" );
static const trait_id trait_DEBUG_NODMG( "DEBUG_NODMG" );
static const trait_id trait_LEG_TENT_BRACE( "LEG_TENT_BRACE" );
static const trait_id trait_SLIMY( "SLIMY" );
static const trait_id trait_VISCOUS( "VISCOUS" );

units::energy Character::get_power_level() const
{
    return body_state_.power_level;
}

units::energy Character::get_max_power_level() const
{
    units::energy val = enchantment_cache->modify_value( enchant_vals::mod::BIONIC_POWER,
        body_state_.max_power_level_cached + body_state_.max_power_level_modifier );
    return clamp( val, 0_kJ, units::energy::max() );
}

void Character::set_power_level( const units::energy &npower )
{
    body_state_.power_level = clamp( npower, 0_kJ, get_max_power_level() );
}

void ccb::domains::character::set_max_power_level_modifier( Character &char_self,  const units::energy &capacity )
{
    char_self.body_state().max_power_level_modifier = clamp( capacity, units::energy::min(), units::energy::max() );
}

void ccb::domains::character::set_max_power_level( Character &char_self,  const units::energy &capacity )
{
    char_self.body_state().max_power_level_modifier = clamp( capacity - char_self.body_state().max_power_level_cached, units::energy::min(),
                                      units::energy::max() );
}

void ccb::domains::character::mod_power_level( Character &char_self,  const units::energy &npower )
{
    char_self.set_power_level( char_self.body_state().power_level + npower );
    if( npower < 0_kJ && !ccb::domains::character::has_power( char_self ) ) {
        for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
            if( !bp->no_power_effect.is_null() ) {
                char_self.add_effect( bp->no_power_effect, 5_turns, bp );
            }
        }
    }
}

void ccb::domains::character::mod_max_power_level_modifier( Character &char_self,  const units::energy &npower )
{
    char_self.body_state().max_power_level_modifier = clamp( char_self.body_state().max_power_level_modifier + npower, units::energy::min(),
                                      units::energy::max() );
}

bool ccb::domains::character::is_max_power( const Character &char_self )
{
    return char_self.get_power_level() >= char_self.get_max_power_level();
}

bool ccb::domains::character::has_power( const Character &char_self )
{
    return char_self.get_power_level() > 0_kJ;
}

bool Character::has_max_power() const
{
    return get_max_power_level() > 0_kJ;
}

bool ccb::domains::character::enough_power_for( const Character &char_self,  const bionic_id &bid )
{
    return char_self.get_power_level() >= bid->power_activate;
}


bool Character::check_immunity_data( const field_immunity_data &ft ) const
{
    for( const json_character_flag &flag : ft.immunity_data_flags ) {
        if( has_flag( flag ) ) {
            return true;
        }
    }
    bool immune_by_body_part_resistance = !ft.immunity_data_body_part_env_resistance.empty();
    for( const std::pair<bp_type, int> &fide :
         ft.immunity_data_body_part_env_resistance ) {
        for( const bodypart_id &bp : get_all_body_parts_of_type( fide.first ) ) {
            if( get_env_resist( bp ) < fide.second ) {
                // If any one of a bodypart type is unprotected disregard this immunity type
                // TODO: mitigate effect strength based on protected:unprotected ratio?
                immune_by_body_part_resistance = false;
                break;
            }
        }
    }
    if( immune_by_body_part_resistance ) {
        return true;
    }

    bool immune_by_worn_flags = !ft.immunity_data_part_item_flags.empty();
    // Check if all worn flags are fulfilled
    for( const std::pair<bp_type, flag_id> &fide :
         ft.immunity_data_part_item_flags ) {
        for( const bodypart_id &bp : get_all_body_parts_of_type( fide.first ) ) {
            if( !worn_with_flag( fide.second, bp ) ) {
                // If any one of a bodypart type is unprotected disregard this immunity type
                // TODO: mitigate effect strength based on protected:unprotected ratio?
                immune_by_worn_flags = false;
                break;
            }
        }
    }

    if( immune_by_worn_flags ) {
        return true;
    }

    // Check if the optional worn flags are fulfilled
    for( const std::pair<bp_type, flag_id> &fide :
         ft.immunity_data_part_item_flags_any ) {
        for( const bodypart_id &bp : get_all_body_parts_of_type( fide.first ) ) {
            if( worn_with_flag( fide.second, bp ) ) {
                // For now a single flag will protect all limbs, TODO: handle optional flags for multiples of the same limb type
                return true;
            }
        }
    }

    return false;
}

bool Character::is_immune_field( const field_type_id &fid ) const
{
    // Obviously this makes us invincible
    if( has_trait( trait_DEBUG_NODMG ) || has_effect( effect_incorporeal ) ) {
        return true;
    }

    // Check to see if we are immune
    const field_type &ft = fid.obj();

    if( check_immunity_data( ft.immunity_data ) ) {
        return true;
    }

    if( ft.has_elec ) {
        return is_elec_immune();
    }
    if( ft.has_fire ) {
        return has_flag( json_flag_HEATSINK );
    }
    if( ft.has_acid ) {
        if( is_on_ground() ) {
            return false;
        }
        // Use the same contact parts as map::creature_in_field, including
        // hands for quadrupeds.  Standing humans do not immerse their legs.
        const std::vector<bodypart_id> contact_parts = get_ground_contact_bodyparts();
        return std::all_of( contact_parts.begin(), contact_parts.end(),
        [&]( const bodypart_id & bp ) {
            // Match burn_body_part's maximum direct damage and add_env_effect's
            // worst possible corrosion roll for the strongest field intensity.
            const int intensity = ft.get_max_intensity();
            const bool corrosion_safe = is_immune_effect( effect_corroding ) ||
                                        get_env_resist( bp ) >= 3 * ( 2 + intensity );
            return corrosion_safe && get_armor_type( damage_acid, bp ) >= ( 2 + intensity ) / 2;
        } );
    }
    // If we haven't found immunity yet fall up to the next level
    return Creature::is_immune_field( fid );
}

// FIXME: Relies on hardcoded damage type
bool Character::is_elec_immune() const
{
    return is_immune_damage( damage_electric );
}

bool Character::is_immune_effect( const efftype_id &eff ) const
{
    // FIXME: Hardcoded damage types
    if( eff == effect_downed ) {
        return ccb::domains::character::is_knockdown_immune( *this );
    } else if( eff == effect_onfire ) {
        return is_immune_damage( damage_heat );
    } else if( eff == effect_deaf ) {
        return worn_with_flag( flag_DEAF ) || has_flag( json_flag_DEAF ) ||
               worn_with_flag( flag_PARTIAL_DEAF ) ||
               has_flag( json_flag_IMMUNE_HEARING_DAMAGE ) ||
               is_deaf();
    } else if( eff->has_flag( flag_MUTE ) ) {
        return has_bionic( bio_voice );
    } else if( eff == effect_corroding ) {
        return is_immune_damage( damage_acid ) || has_trait( trait_SLIMY ) ||
               has_trait( trait_VISCOUS );
    }
    for( const json_character_flag &flag : eff->immune_flags ) {
        if( has_flag( flag ) ) {
            return true;
        }
    }
    return false;
}

bool Character::is_immune_damage( const damage_type_id &dt ) const
{
    if( dt.is_null() ) {
        return true;
    }
    for( const std::string &fl : dt->immune_flags ) {
        if( has_flag( json_character_flag( fl ) ) || worn_with_flag( flag_id( fl ) ) ) {
            return true;
        }
    }
    return false;
}

bool ccb::domains::character::is_rad_immune( const Character &char_self )
{
    bool has_helmet = false;
    return ( ccb::domains::character::is_wearing_power_armor( char_self,  &has_helmet ) && has_helmet ) || char_self.worn_with_flag( flag_RAD_PROOF );
}

bool ccb::domains::character::is_knockdown_immune( const Character &char_self )
{
    // hard code for old tentacle mutation
    bool knockdown_immune = char_self.has_trait( trait_LEG_TENT_BRACE ) && ccb::domains::character::is_barefoot( char_self );

    // if we have 1.0 or greater knockdown resist
    knockdown_immune |= char_self.calculate_by_enchantment( 0.0, enchant_vals::mod::KNOCKDOWN_RESIST ) >= 1;
    return knockdown_immune;
}

units::mass ccb::domains::character::bionics_weight( const Character &char_self )
{
    units::mass bio_weight = 0_gram;
    for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
        if( !bid->included ) {
            bio_weight += item::find_type( bid->itype() )->weight;
        }
    }
    return bio_weight;
}


int ccb::domains::character::get_arms_power_use( const Character &char_self )
{
    // millijoules
    return char_self.body_state().arms_power_use;
}

int ccb::domains::character::get_legs_power_use( const Character &char_self )
{
    // millijoules
    return char_self.body_state().legs_power_use;
}

float ccb::domains::character::get_arms_stam_mult( const Character &char_self )
{
    return char_self.body_state().arms_stam_mult;
}

float ccb::domains::character::get_legs_stam_mult( const Character &char_self )
{
    return char_self.body_state().legs_stam_mult;
}

void ccb::domains::character::recalc_limb_energy_usage( Character &char_self )
{
    // calculate energy usage of arms
    float total_limb_count = 0.0f;
    float bionic_limb_count = 0.0f;
    float bionic_powercost = 0;
    bp_type arm_type = bp_type::arm;
    for( const bodypart_id &bp : char_self.get_all_body_parts_of_type( arm_type ) ) {
        total_limb_count++;
        if( bp->has_flag( json_flag_BIONIC_LIMB ) ) {
            bionic_powercost += bp->power_efficiency;
            bionic_limb_count++;
        }
    }
    for( const bionic_id &bid : ccb::domains::character::get_bionic_fueled_with_muscle( char_self ) ) {
        if( ccb::domains::character::has_active_bionic( char_self,  bid ) ) {
            bionic_powercost = bionic_powercost * 20;
        } else {
            bionic_powercost = bionic_powercost * 2;
        }
    }
    char_self.body_state().arms_power_use = bionic_powercost;
    if( bionic_limb_count > 0 ) {
        char_self.body_state().arms_stam_mult = 1 - ( bionic_limb_count / total_limb_count );
    } else {
        char_self.body_state().arms_stam_mult = 1.0f;
    }
    //sanity check ourselves in debug
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "Total arms in use: %.1f, Bionic arms: %.1f",
                   total_limb_count,
                   bionic_limb_count );
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "bionic power per arms stamina: %d", char_self.body_state().arms_power_use );
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "arms stam usage mult by %.1f", char_self.body_state().arms_stam_mult );

    // calculate energy usage of legs
    total_limb_count = 0.0f;
    bionic_limb_count = 0.0f;
    bionic_powercost = 0;
    bp_type leg_type = bp_type::leg;
    for( const bodypart_id &bp : char_self.get_all_body_parts_of_type( leg_type ) ) {
        total_limb_count++;
        if( bp->has_flag( json_flag_BIONIC_LIMB ) ) {
            bionic_powercost += bp->power_efficiency;
            bionic_limb_count++;
        }
    }
    for( const bionic_id &bid : ccb::domains::character::get_bionic_fueled_with_muscle( char_self ) ) {
        if( ccb::domains::character::has_active_bionic( char_self,  bid ) ) {
            bionic_powercost = bionic_powercost * 20;
        } else {
            bionic_powercost = bionic_powercost * 2;
        }
    }
    char_self.body_state().legs_power_use = bionic_powercost;
    if( bionic_limb_count > 0 ) {
        char_self.body_state().legs_stam_mult = 1 - ( bionic_limb_count / total_limb_count );
    } else {
        char_self.body_state().legs_stam_mult = 1.0f;
    }
    //sanity check ourselves in debug
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "Total legs in use: %.1f, Bionic legs: %.1f",
                   total_limb_count,
                   bionic_limb_count );
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "bionic power per legs stamina: %d", char_self.body_state().legs_power_use );
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "legs stam usage mult by %.1f", char_self.body_state().legs_stam_mult );
}

void ccb::domains::character::burn_energy_arms( Character &char_self,  int mod )
{
    char_self.mod_stamina( mod * ccb::domains::character::get_arms_stam_mult( char_self ) );
    if( ccb::domains::character::get_arms_power_use( char_self ) > 0 ) {
        ccb::domains::character::mod_power_level( char_self,  units::from_millijoule( mod * ccb::domains::character::get_arms_power_use( char_self ) ) );
    }
}

void ccb::domains::character::burn_energy_legs( Character &char_self,  int mod )
{
    char_self.mod_stamina( mod * ccb::domains::character::get_legs_stam_mult( char_self ) );
    if( ccb::domains::character::get_legs_power_use( char_self ) > 0 ) {
        ccb::domains::character::mod_power_level( char_self,  units::from_millijoule( mod * ccb::domains::character::get_legs_power_use( char_self ) ) );
    }
}

void ccb::domains::character::burn_energy_all( Character &char_self,  int mod )
{
    char_self.mod_stamina( mod * ( ccb::domains::character::get_arms_stam_mult( char_self ) + ccb::domains::character::get_legs_stam_mult( char_self ) ) * 0.5f );
    if( ( ccb::domains::character::get_arms_power_use( char_self ) + ccb::domains::character::get_legs_power_use( char_self ) ) > 0 ) {
        ccb::domains::character::mod_power_level( char_self,  units::from_millijoule( mod * ( ccb::domains::character::get_arms_power_use( char_self ) + ccb::domains::character::get_legs_power_use( char_self ) ) ) );
    }
}


bool ccb::domains::character::has_bionic_with_flag( const Character &char_self,  const json_character_flag &flag )
{
    auto iter = char_self.body_state().bio_flag_cache.find( flag );
    if( iter != char_self.body_state().bio_flag_cache.end() ) {
        return iter->second;
    }
    for( const bionic &bio : *char_self.body_state().my_bionics ) {
        if( bio.info().has_flag( flag ) ) {
            char_self.body_state().bio_flag_cache[flag] = true;
            return true;
        }
        if( bio.info().activated ) {
            if( ( bio.info().has_active_flag( flag ) && ccb::domains::character::has_active_bionic( char_self,  bio.id ) ) ||
                ( bio.info().has_inactive_flag( flag ) && !ccb::domains::character::has_active_bionic( char_self,  bio.id ) ) ) {
                char_self.body_state().bio_flag_cache[flag] = true;
                return true;
            }
        }
    }
    char_self.body_state().bio_flag_cache[flag] = false;
    return false;
}

int ccb::domains::character::count_bionic_with_flag( const Character &char_self,  const json_character_flag &flag )
{
    int ret = 0;
    for( const bionic &bio : *char_self.body_state().my_bionics ) {
        if( bio.info().has_flag( flag ) ) {
            ret++;
        }
        if( bio.info().activated ) {
            if( ( bio.info().has_active_flag( flag ) && ccb::domains::character::has_active_bionic( char_self,  bio.id ) ) ||
                ( bio.info().has_inactive_flag( flag ) && !ccb::domains::character::has_active_bionic( char_self,  bio.id ) ) ) {
                ret++;
            }
        }
    }

    return ret;
}

bool ccb::domains::character::has_bodypart_with_flag( const Character &char_self,  const json_character_flag &flag )
{
    for( const std::pair < const bodypart_str_id, bodypart > &elem : char_self.get_body() ) {
        if( elem.first->has_flag( flag ) ) {
            return true;
        }
        if( elem.second.has_conditional_flag( char_self, flag ) ) {
            // Checking for disabling effects is a bit convoluted
            bool disabled = false;
            if( char_self.has_effect_with_flag( flag_EFFECT_LIMB_DISABLE_CONDITIONAL_FLAGS ) ) {
                for( const effect &eff : char_self.get_effects_from_bp( elem.first ) ) {
                    if( eff.has_flag( flag_EFFECT_LIMB_DISABLE_CONDITIONAL_FLAGS ) ) {
                        disabled = true;
                        break;

                    }
                }
            }
            if( !disabled ) {
                return true;

            }
        }
    }
    return false;
}

int ccb::domains::character::count_bodypart_with_flag( const Character &char_self,  const json_character_flag &flag )
{
    int ret = 0;
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        if( bp->has_flag( flag ) ) {
            ret++;
        }
        if( char_self.get_part( bp )->has_conditional_flag( char_self, flag ) ) {
            bool disabled = false;
            if( char_self.has_effect_with_flag( flag_EFFECT_LIMB_DISABLE_CONDITIONAL_FLAGS ) ) {
                for( const effect &eff : char_self.get_effects_from_bp( bp ) ) {
                    if( eff.has_flag( flag_EFFECT_LIMB_DISABLE_CONDITIONAL_FLAGS ) ) {
                        disabled = true;
                        break;
                    }
                }
            }
            if( !disabled ) {
                ret++;
            }
        }
    }
    return ret;
}

bool Character::has_flag( const json_character_flag &flag ) const
{
    // If this is a performance problem create a map of flags stored for a character and updated on trait, mutation, bionic add/remove, activate/deactivate, effect gain/loss
    return ccb::domains::character::has_trait_flag( *this,  flag ) ||
           ccb::domains::character::has_bionic_with_flag( *this,  flag ) ||
           has_effect_with_flag( flag ) ||
           ccb::domains::character::has_bodypart_with_flag( *this,  flag ) ||
           has_mabuff_flag( flag );
}

bionic *ccb::domains::character::bionic_by_invlet( Character &char_self,  const int ch )
{
    // space is a special case for unassigned
    if( ch == ' ' ) {
        return nullptr;
    }

    for( bionic &elem : *char_self.body_state().my_bionics ) {
        if( elem.invlet == ch ) {
            return &elem;
        }
    }
    return nullptr;
}

int ccb::domains::character::count_flag( const Character &char_self,  const json_character_flag &flag )
{
    // If this is a performance problem create a map of flags stored for a character and updated on trait, mutation, bionic add/remove, activate/deactivate, effect gain/loss
    return ccb::domains::character::count_trait_flag( char_self,  flag ) +
           ccb::domains::character::count_bionic_with_flag( char_self,  flag ) +
           char_self.has_effect_with_flag( flag ) +
           ccb::domains::character::count_bodypart_with_flag( char_self,  flag ) +
           char_self.count_mabuff_flag( flag );
}
