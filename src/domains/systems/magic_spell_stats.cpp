#include "domains/systems/magic.h"
#include "domains/systems/systems_internal.h"


#include "domains/character/body_part_set.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_bitset.h"
#include "domains/systems/magic_type.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/systems/json.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_iterator.h"
#include "domains/systems/math_parser_jmath.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_attack.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/spell_impact.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"

static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const json_character_flag json_flag_SILENT_SPELL( "SILENT_SPELL" );
static const json_character_flag json_flag_SUBTLE_SPELL( "SUBTLE_SPELL" );
static const trait_id trait_NONE( "NONE" );

spell::spell( spell_id sp, int xp, int level_adjustment ) :
    type( sp ),
    experience( xp ),
    temp_level_adjustment( level_adjustment )
{}

void spell::set_message( const translation &msg )
{
    alt_message = msg;
}

spell_id spell::id() const
{
    return type;
}

trait_id spell::spell_class() const
{
    return type->spell_class;
}

skill_id spell::skill() const
{
    return type->skill;
}

int spell::field_intensity( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return std::min( static_cast<int>( type->max_field_intensity.evaluate( d ) ),
                     static_cast<int>( type->min_field_intensity.evaluate( d ) + std::round(
                                           get_effective_level( caster.world() ) *
                                           type->field_intensity_increment.evaluate( d ) ) ) );
}

double spell::bash_scaling( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    const double leveled_scaling = type->min_bash_scaling.evaluate( d ) +
                                   get_effective_level( caster.world() ) *
                                   type->bash_scaling_increment.evaluate( d );
    if( has_flag( spell_flag::RANDOM_DAMAGE ) ) {
        return ccb::sim::random::range( caster.world(),  std::min( leveled_scaling,
                              static_cast<double>( type->max_bash_scaling.evaluate( d ) ) ),
                    std::max( leveled_scaling,
                              static_cast<double>( type->max_bash_scaling.evaluate( d ) ) ) );
    } else {
        if( type->max_bash_scaling.evaluate( d ) >= type->min_bash_scaling.evaluate( d ) ) {
            return std::min( leveled_scaling, static_cast<double>( type->max_bash_scaling.evaluate( d ) ) );
        } else {
            return std::max( leveled_scaling, static_cast<double>( type->max_bash_scaling.evaluate( d ) ) );
        }
    }
}

float spell::get_eoc_damage_multiplier() const
{
    return temp_damage_multiplyer;
}

int spell::min_leveled_damage( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return type->min_damage.evaluate( d ) + std::round( get_effective_level( caster.world() ) *
            type->damage_increment.evaluate(
                d ) );
}

float spell::dps( const Character &caster, const Creature & ) const
{
    if( type->effect_name != "attack" ) {
        return 0.0f;
    }
    const float time_modifier = 100.0f / casting_time( caster );
    const float failure_modifier = 1.0f - spell_fail( caster );
    const float raw_dps = damage( caster ) + damage_dot( caster ) * duration_turns( caster ) / 1_turns;
    // TODO: calculate true dps with armor and resistances and any caster bonuses
    return raw_dps * time_modifier * failure_modifier;
}

int spell::damage( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    const int leveled_damage = min_leveled_damage( caster );

    if( has_flag( spell_flag::RANDOM_DAMAGE ) ) {
        return ccb::sim::random::range( caster.world(),  std::min( leveled_damage,
                                        static_cast<int>( type->max_damage.evaluate( d ) ) ),
                                        std::max( leveled_damage,
                                                static_cast<int>( type->max_damage.evaluate( d ) ) ) ) * temp_damage_multiplyer;
    } else {
        if( type->min_damage.evaluate( d ) >= 0 ||
            type->max_damage.evaluate( d ) >= type->min_damage.evaluate( d ) ) {
            return std::min( leveled_damage,
                             static_cast<int>( type->max_damage.evaluate( d ) ) ) * temp_damage_multiplyer;
        } else { // if it's negative, min and max work differently
            return std::max( leveled_damage,
                             static_cast<int>( type->max_damage.evaluate( d ) ) ) * temp_damage_multiplyer;
        }
    }
}

int spell::min_leveled_accuracy( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return type->min_accuracy.evaluate( d ) + std::round( get_effective_level( caster.world() ) *
            type->accuracy_increment.evaluate( d ) );
}

int spell::accuracy( Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    const int leveled_accuracy = min_leveled_accuracy( caster );
    if( type->min_accuracy.evaluate( d ) >= 0 ||
        type->max_accuracy.evaluate( d ) >= type->min_accuracy.evaluate( d ) ) {
        return std::min( leveled_accuracy, static_cast<int>( type->max_accuracy.evaluate( d ) ) );
    } else { // if it's negative, min and max work differently
        return std::max( leveled_accuracy, static_cast<int>( type->max_accuracy.evaluate( d ) ) );
    }
}

double spell::min_leveled_dot( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return type->min_dot.evaluate( d ) + std::round( get_effective_level( caster.world() ) *
            type->dot_increment.evaluate( d ) );
}

double spell::damage_dot( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    const double leveled_dot = min_leveled_dot( caster );
    if( type->min_dot.evaluate( d ) >= 0.0 ||
        type->max_dot.evaluate( d ) >= type->min_dot.evaluate( d ) ) {
        return std::min( leveled_dot, type->max_dot.evaluate( d ) );
    } else { // if it's negative, min and max work differently
        return std::max( leveled_dot, type->max_dot.evaluate( d ) );
    }
}

damage_over_time_data spell::damage_over_time( const std::vector<bodypart_id> &bps,
        const Creature &caster ) const
{
    damage_over_time_data temp;
    temp.bps = bps;
    temp.duration = duration_turns( caster );
    temp.amount = damage_dot( caster );
    temp.type = dmg_type();
    return temp;
}

std::string spell::damage_string( const Character &caster ) const
{
    std::string damage_string;
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    if( has_flag( spell_flag::RANDOM_DAMAGE ) ) {
        damage_string = string_format( "%d-%d", min_leveled_damage( caster ),
                                       static_cast<int>( type->max_damage.evaluate( d ) ) );
    } else {
        const int dmg = damage( caster );
        if( dmg >= 0 ) {
            damage_string = string_format( "%d", dmg );
        } else {
            damage_string = string_format( "+%d", std::abs( dmg ) );
        }
    }
    if( has_flag( spell_flag::PERCENTAGE_DAMAGE ) ) {
        damage_string = string_format( "%s%% %s", damage_string, _( "of current HP" ) );
    }
    return damage_string;
}

int spell::min_leveled_aoe( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return type->min_aoe.evaluate( d ) + std::round( get_effective_level( caster.world() ) *
            type->aoe_increment.evaluate( d ) );
}

int spell::aoe( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    const int leveled_aoe = min_leveled_aoe( caster );
    int return_value;

    if( has_flag( spell_flag::RANDOM_AOE ) ) {
        return_value = ccb::sim::random::range( caster.world(),  std::min( leveled_aoe,
                                                static_cast<int>( type->max_aoe.evaluate( d ) ) ),
                                                std::max( leveled_aoe, static_cast<int>( type->max_aoe.evaluate( d ) ) ) );
    } else {
        if( type->max_aoe.evaluate( d ) >= type->min_aoe.evaluate( d ) ) {
            return_value = std::min( leveled_aoe, static_cast<int>( type->max_aoe.evaluate( d ) ) );
        } else {
            return_value = std::max( leveled_aoe, static_cast<int>( type->max_aoe.evaluate( d ) ) );
        }
    }
    return return_value * temp_aoe_multiplyer;
}

std::set<tripoint_bub_ms> spell::effect_area( const map *const here,
        const spell_effect::override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target ) const
{
    if( here != nullptr ) {
        if( type->spell_area == spell_shape::blast ) {
            return spell_effect::spell_effect_blast( *here, params, source, target );
        } else if( type->spell_area == spell_shape::line ) {
            return spell_effect::spell_effect_line( params.ignore_walls ? nullptr : here, params,
                    source, target );
        } else if( type->spell_area == spell_shape::cone ) {
            return spell_effect::spell_effect_cone( params.ignore_walls ? nullptr : here, params,
                    source, target );
        }
    }
    return type->spell_area_function( params, source, target );
}

std::set<tripoint_bub_ms> spell::effect_area( const tripoint_bub_ms &source,
        const tripoint_bub_ms &target, const Creature &caster ) const
{
    const map *const here =
        ( caster.world() != nullptr && caster.world()->active_map_context() != nullptr ) ?
        &caster.world()->current_map() : nullptr;
    return effect_area( here, spell_effect::override_parameters( *this, caster ), source, target );
}

bool spell::in_aoe( const tripoint_bub_ms &source, const tripoint_bub_ms &target,
                    const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    if( has_flag( spell_flag::RANDOM_AOE ) ) {
        return rl_dist( source, target ) <= type->max_aoe.evaluate( d );
    } else {
        return rl_dist( source, target ) <= aoe( caster );
    }
}

std::string spell::aoe_string( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    if( has_flag( spell_flag::RANDOM_AOE ) ) {
        return string_format( "%d-%d", min_leveled_aoe( caster ),
                              static_cast<int>( type->max_aoe.evaluate( d ) ) );
    } else {
        return string_format( "%d", aoe( caster ) );
    }
}

int spell::range( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    const int leveled_range = type->min_range.evaluate( d ) +
                              std::round( get_effective_level( caster.world() ) *
                                          type->range_increment.evaluate( d ) );
    float range;
    if( type->max_range.evaluate( d ) >= type->min_range.evaluate( d ) ) {
        range = std::min( leveled_range, static_cast<int>( type->max_range.evaluate( d ) ) );
    } else {
        range = std::max( leveled_range, static_cast<int>( type->max_range.evaluate( d ) ) );
    }
    return std::max( range * temp_range_multiplyer, 0.0f );
}

std::vector<tripoint_bub_ms> spell::targetable_locations( const Character &source ) const
{

    const tripoint_bub_ms char_pos = source.pos_bub();
    const bool select_ground = is_valid_target( spell_target::ground );
    const bool ignore_walls = has_flag( spell_flag::NO_PROJECTILE );
    if( source.world() == nullptr || source.world()->active_map_context() == nullptr ) {
        return {};
    }
    map &here = source.world()->current_map();

    // TODO: put this in a namespace for reuse
    const auto has_obstruction = [&]( const tripoint_bub_ms & at ) {
        for( const tripoint_bub_ms &line_point : line_to( char_pos, at ) ) {
            if( ccb::domains::maps::impassable( here, line_point ) ) {
                return true;
            }
        }
        return false;
    };

    std::vector<tripoint_bub_ms> selectable_targets;
    for( const tripoint_bub_ms &query : ccb::domains::maps::points_in_radius( here, char_pos, range( source ) ) ) {
        if( !ignore_walls && has_obstruction( query ) ) {
            // it's blocked somewhere!
            continue;
        }

        if( !select_ground ) {
            if( !source.sees( here, query ) ) {
                // can't target a critter you can't see
                continue;
            }
        }

        if( is_valid_target( source, query ) ) {
            selectable_targets.push_back( query );
        }
    }
    return selectable_targets;
}

int spell::min_leveled_duration( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return type->min_duration.evaluate( d ) + std::round( get_effective_level( caster.world() ) *
            type->duration_increment.evaluate( d ) );
}

int spell::duration( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    const int leveled_duration = min_leveled_duration( caster );
    int return_value;
    if( has_flag( spell_flag::RANDOM_DURATION ) ) {
        return_value = ccb::sim::random::range( caster.world(),  std::min( leveled_duration,
                                      static_cast<int>( type->max_duration.evaluate( d ) ) ),
                            std::max( leveled_duration,
                                      static_cast<int>( type->max_duration.evaluate( d ) ) ) );
    } else {
        if( type->max_duration.evaluate( d ) >= type->min_duration.evaluate( d ) ) {
            return_value = std::min( leveled_duration, static_cast<int>( type->max_duration.evaluate( d ) ) );
        } else {
            return_value = std::max( leveled_duration, static_cast<int>( type->max_duration.evaluate( d ) ) );
        }
    }
    return std::max( return_value * temp_duration_multiplyer, 0.0f );
}

std::string spell::duration_string( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    if( has_flag( spell_flag::RANDOM_DURATION ) ) {
        return string_format( "%s - %s",
                              ccb::internal::magic_split::moves_to_string( min_leveled_duration( caster ) ),
                              ccb::internal::magic_split::moves_to_string( type->max_duration.evaluate( d ) ) );
    } else if( ( has_flag( spell_flag::PERMANENT ) && ( is_max_level( caster ) ||
            effect() == "summon" ) ) ||
               has_flag( spell_flag::PERMANENT_ALL_LEVELS ) ) {
        return _( "Permanent" );
    } else {
        return ccb::internal::magic_split::moves_to_string( duration( caster ) );
    }
}

time_duration spell::duration_turns( const Creature &caster ) const
{
    return time_duration::from_moves( duration( caster ) );
}

void spell::gain_level( const Character &guy )
{
    gain_exp( guy, exp_to_next_level( guy.world() ) );
}

void spell::gain_levels( const Character &guy, int gains )
{
    if( gains < 1 ) {
        return;
    }
    for( int gained = 0; gained < gains && !is_max_level( guy ); gained++ ) {
        gain_level( guy );
    }
}

void spell::set_level( const Character &guy, int nlevel )
{
    experience = 0;
    gain_levels( guy, nlevel );
}

bool spell::is_max_level( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return get_level( caster.world() ) >= type->max_level.evaluate( d );
}

bool spell::can_learn( const Character &guy ) const
{
    if( type->spell_class == trait_NONE ) {
        return true;
    }
    return guy.has_trait( type->spell_class );
}

int spell::get_amount_of_projectiles( const Creature &guy ) const
{
    const_dialogue d( get_const_talker_for( guy ), nullptr );
    return type->multiple_projectiles.evaluate( d );
}

int spell::energy_cost( const Character &guy ) const
{
    int cost;
    const_dialogue d( get_const_talker_for( guy ), nullptr );
    if( type->base_energy_cost.evaluate( d ) < type->final_energy_cost.evaluate( d ) ) {
        cost = std::min( static_cast<int>( type->final_energy_cost.evaluate( d ) ),
                         static_cast<int>( std::round( type->base_energy_cost.evaluate( d ) +
                             type->energy_increment.evaluate( d ) *
                             get_effective_level( guy.world() ) ) ) );
    } else if( type->base_energy_cost.evaluate( d ) > type->final_energy_cost.evaluate( d ) ) {
        cost = std::max( static_cast<int>( type->final_energy_cost.evaluate( d ) ),
                         static_cast<int>( std::round( type->base_energy_cost.evaluate( d ) +
                             type->energy_increment.evaluate( d ) *
                             get_effective_level( guy.world() ) ) ) );
    } else {
        cost = type->base_energy_cost.evaluate( d );
    }
    // Spells with no cost are not increased by encumbrance
    if( cost == 0 ) {
        return 0;
    }
    if( !no_hands() && !guy.has_flag( json_flag_SUBTLE_SPELL ) ) {
        // the first 10 points of combined encumbrance is ignored, but quickly adds up
        const int hands_encumb = std::max( 0,
                                           ccb::domains::character::avg_encumb_of_limb_type( guy,  bp_type::hand ) - 5 );
        switch( type->get_energy_source() ) {
            default:
                cost += 10 * hands_encumb * temp_somatic_difficulty_multiplyer;
                break;
            case magic_energy_type::hp:
                cost += hands_encumb * temp_somatic_difficulty_multiplyer;
                break;
            case magic_energy_type::stamina:
                cost += 100 * hands_encumb * temp_somatic_difficulty_multiplyer;
                break;
        }
    }
    return std::max( cost * temp_spell_cost_multiplyer, 0.0f );
}

bool spell::has_flag( const spell_flag &flag ) const
{
    return type->spell_tags[flag];
}

bool spell::has_flag( const std::string &flag ) const
{
    return type->flags.count( flag ) > 0;
}
bool spell::no_hands() const
{
    return ( has_flag( spell_flag::NO_HANDS ) || temp_somatic_difficulty_multiplyer <= 0 );
}

bool spell::is_channeling_spell() const
{
    return type->channelling_turns > 0;
}

bool spell::is_spell_class( const trait_id &mid ) const
{
    return mid == type->spell_class;
}

bool spell::can_cast( const Character &guy ) const
{
    if( guy.has_flag( json_flag_CANNOT_ATTACK ) ) {
        return false;
    }
    if( has_flag( spell_flag::NON_MAGICAL ) ) {
        return true;
    };

    if( type->magic_type.has_value() ) {
        for( std::string cannot_cast_flag_string : type->magic_type.value()->cannot_cast_flags ) {
            json_character_flag cannot_cast_flag( cannot_cast_flag_string );
            if( guy.has_flag( cannot_cast_flag ) ) {
                return false;
            }
        }
    }

    if( !valid_caster_condition( guy ) ) {
        return false;
    }

    if( ccb::domains::character::is_mute( guy ) && !guy.has_flag( json_flag_SILENT_SPELL ) && has_flag( spell_flag::VERBAL ) ) {
        return false;
    }

    if( !has_required_components( guy ) ) {
        return false;
    }

    return guy.progression().magic->has_enough_energy( guy, *this );
}

bool spell::can_cast( const Character &guy, std::map<magic_type_id, bool> &success_tracker )
{
    if( type->magic_type.has_value() &&
        type->magic_type.value()->cannot_cast_message.has_value() ) {
        // Insert first occurrence of magic_type_id as false since only successful casts will be tracked.
        if( success_tracker.count( type->magic_type.value() ) == 0 ) {
            success_tracker[type->magic_type.value()] = false;
        }
        if( can_cast( guy ) ) {
            success_tracker[type->magic_type.value()] = true;
            return true;
        } else {
            return false;
        }
    } else {
        return can_cast( guy );
    }
}

void spell::use_components( Character &guy ) const
{
    if( type->spell_components.is_empty() ) {
        return;
    }
    const requirement_data &spell_components = type->spell_components.obj();
    // if we're here, we're assuming the Character has the correct components (using can_cast())
    temp_crafting_inventory map_inv;
    map_inv.form_from_map( guy.pos_bub(), 0, &guy, false );
    for( const std::vector<item_comp> &comp_vec : spell_components.get_components() ) {
        guy.consume_items( ccb::domains::character::select_item_component( guy,  comp_vec, 1, map_inv ), 1 );
    }
    for( const std::vector<tool_comp> &tool_vec : spell_components.get_tools() ) {
        ccb::domains::character::consume_tools( guy,  ccb::domains::character::select_tool_component( guy,  tool_vec, 1, map_inv ), 1 );
    }
}

bool spell::check_if_component_in_hand( Character &guy ) const
{
    if( type->spell_components.is_empty() ) {
        return false;
    }

    const requirement_data &spell_components = type->spell_components.obj();

    if( guy.has_weapon() ) {
        temp_crafting_inventory crafting_inv;
        crafting_inv.add_item_loc( guy.get_wielded_item() );
        if( spell_components.can_make_with_inventory( &guy, crafting_inv, return_true<item> ) ) {
            return true;
        }
    }

    // if it isn't in hand, return false
    return false;
}

int spell_type::get_difficulty( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return difficulty.evaluate( d );
}

int spell::get_difficulty( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return type->difficulty.evaluate( d ) + temp_difficulty_adjustment;
}

mod_id spell::get_src() const
{
    return type->src_mod;
}

int spell::casting_time( const Character &guy, bool ignore_encumb ) const
{
    // casting time in moves
    int casting_time = 0;
    const_dialogue d( get_const_talker_for( guy ), nullptr );
    if( type->base_casting_time.evaluate( d ) < type->final_casting_time.evaluate( d ) ) {
        casting_time = std::min( static_cast<int>( type->final_casting_time.evaluate( d ) ),
                                 static_cast<int>( std::round( type->base_casting_time.evaluate( d ) +
                                     type->casting_time_increment.evaluate( d ) *
                                     get_effective_level( guy.world() ) ) ) );
    } else if( type->base_casting_time.evaluate( d ) > type->final_casting_time.evaluate( d ) ) {
        casting_time = std::max( static_cast<int>( type->final_casting_time.evaluate( d ) ),
                                 static_cast<int>( std::round( type->base_casting_time.evaluate( d ) +
                                     type->casting_time_increment.evaluate( d ) *
                                     get_effective_level( guy.world() ) ) ) );
    } else {
        casting_time = type->base_casting_time.evaluate( d );
    }

    casting_time = guy.enchantment_cache->modify_value( enchant_vals::mod::CASTING_TIME_MULTIPLIER,
        casting_time );

    if( !ignore_encumb && temp_somatic_difficulty_multiplyer > 0 ) {
        if( !has_flag( spell_flag::NO_LEGS ) ) {
            // the first 20 points of encumbrance combined is ignored
            const int legs_encumb = std::max( 0,
                                              ccb::domains::character::avg_encumb_of_limb_type( guy,  bp_type::leg ) - 10 );
            casting_time += legs_encumb * 3 * temp_somatic_difficulty_multiplyer;
        }
        if( has_flag( spell_flag::SOMATIC ) && !guy.has_flag( json_flag_SUBTLE_SPELL ) ) {
            // the first 20 points of encumbrance combined is ignored
            const int arms_encumb = std::max( 0,
                                              ccb::domains::character::avg_encumb_of_limb_type( guy,  bp_type::arm ) - 10 );
            casting_time += arms_encumb * 2 * temp_somatic_difficulty_multiplyer;
        }
    }
    return std::max( casting_time * temp_cast_time_multiplyer, 0.0f );
}

