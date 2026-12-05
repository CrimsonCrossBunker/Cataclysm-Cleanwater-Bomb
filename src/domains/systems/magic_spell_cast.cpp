#include "magic.h"
#include "domains/systems/systems_internal.h"

#include <body_part_set.h>
#include <coordinates.h>
#include <dialogue_helpers.h>
#include <enum_bitset.h>
#include <magic_type.h>
#include <translation.h>
#include <type_id.h>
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

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_id.h"
#include "color.h"
#include "condition.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "enum_conversions.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "field.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "sim/world/world_runtime.h"
#include "generic_factory.h"
#include "input_enums.h"
#include "inventory.h"
#include "json.h"
#include "localized_comparator.h"
#include "sim/scripting/domain_script_port.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "math_parser_jmath.h"
#include "messages.h"
#include "output.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "npc_attack.h"
#include "pimpl.h"
#include "point.h"
#include "projectile.h"
#include "ranged.h"
#include "requirements.h"
#include "rng.h"
#include "sounds.h"
#include "spell_impact.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "text.h"
#include "text_snippets.h"
#include "translations.h"
#include "units.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"

static const ammo_effect_str_id ammo_effect_MAGIC( "MAGIC" );

static constexpr double a = 6200.0;
static constexpr double b = 0.146661;
static constexpr double c = -62.5;

namespace
{
std::string format_exp_progress( const int xp, const int this_level_xp, const int next_level_xp )
{
    const float progress = static_cast<float>( xp - this_level_xp ) /
                           std::max( 1.0f, static_cast<float>( next_level_xp - this_level_xp ) );
    return string_format( "%i%%", clamp( static_cast<int>( std::round( progress * 100 ) ), 0, 99 ) );
}

bool init_fake_spell_avatar( ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &target,
                             avatar &fake_avatar )
{
    if( world == nullptr || world->active_map_context() == nullptr ) {
        return false;
    }
    fake_avatar.bind_world( world );
    fake_avatar.setpos( world->current_map(), target );
    return true;
}
} // namespace

std::optional<int> spell_type::get_max_book_level() const
{
    if( max_book_level.has_value() ) {
        return max_book_level;
    }
    return magic_type.has_value() ? magic_type.value()->max_book_level : std::nullopt;
}

std::optional<int> spell::max_book_level() const
{
    return type->get_max_book_level();
}

magic_energy_type spell_type::get_energy_source() const
{
    if( energy_source.has_value() ) {
        return energy_source.value();
    }
    if( magic_type.has_value() && magic_type.value()->energy_source.has_value() ) {
        return magic_type.value()->energy_source.value();
    }
    return magic_energy_type::none;
}

vitamin_id spell_type::vitamin_energy_source() const
{
    if( vitamin_energy_source_.has_value() ) {
        return vitamin_energy_source_.value();
    }
    if( magic_type.has_value() && magic_type.value()->vitamin_energy_source_.has_value() ) {
        return magic_type.value()->vitamin_energy_source_.value();
    }
    // should happen only at check_consistency()
    return vitamin_id::NULL_ID();
}

nc_color spell_type::energy_color() const
{
    if( energy_color_.has_value() ) {
        return energy_color_.value();
    }
    if( magic_type.has_value() && magic_type.value()->energy_color_.has_value() ) {
        return magic_type.value()->energy_color_.value();
    }
    return c_cyan;
}

std::string spell_type::energy_string() const
{
    switch( get_energy_source() ) {
        case magic_energy_type::hp:
            return _( "health" );
        case magic_energy_type::mana:
            return _( "mana" );
        case magic_energy_type::stamina:
            return _( "stamina" );
        case magic_energy_type::bionic:
            return _( "kJ" );
        case magic_energy_type::vitamin:
            return to_lower_case( vitamin_energy_source()->name() );
        default:
            return "";
    }
}

std::optional<jmath_func_id> spell_type::overall_get_level_formula_id() const
{
    if( get_level_formula_id.has_value() ) {
        return get_level_formula_id;
    }
    return magic_type.has_value() ? magic_type.value()->get_level_formula_id : std::nullopt;
}

std::optional<jmath_func_id> spell_type::overall_exp_for_level_formula_id() const
{
    if( exp_for_level_formula_id.has_value() ) {
        return exp_for_level_formula_id;
    }
    return magic_type.has_value() ? magic_type.value()->exp_for_level_formula_id : std::nullopt;
}

double spell::get_failure_cost_percent( Creature &caster ) const
{
    if( type->magic_type.has_value() ) {
        if( const std::optional<double> value =
                ccb::sim::scripting::domain_script_port( caster.world() ).invoke_magic_type_number_handler(
                    type->magic_type->str(), "failure_cost", id().str(), &caster ) ) {
            return *value;
        }
        const_dialogue d( get_const_talker_for( caster ), nullptr );
        d.bind_world( caster.world() );
        return type->magic_type.value()->failure_cost_percent.evaluate( d );
    } else {
        return 0.0f;
    }
}

double spell::get_failure_exp_percent( Creature &caster ) const
{
    if( type->magic_type.has_value() ) {
        if( const std::optional<double> value =
                ccb::sim::scripting::domain_script_port( caster.world() ).invoke_magic_type_number_handler(
                    type->magic_type->str(), "failure_experience", id().str(), &caster ) ) {
            return *value;
        }
        const_dialogue d( get_const_talker_for( caster ), nullptr );
        d.bind_world( caster.world() );
        return type->magic_type.value()->failure_exp_percent.evaluate( d );
    } else {
        return 0.2f;
    }
}

void spell::consume_spell_cost( Character &caster, bool cast_success ) const
{
    int cost = energy_cost( caster );
    if( !cast_success ) {
        cost *= get_failure_cost_percent( caster );
    }
    switch( energy_source() ) {
        case magic_energy_type::mana:
            caster.progression().magic->mod_mana( caster, -cost );
            break;
        case magic_energy_type::stamina:
            caster.mod_stamina( -cost );
            break;
        case magic_energy_type::vitamin:
            caster.vitamin_mod( vitamin_energy_source().value(), -cost );
            break;
        case magic_energy_type::bionic:
            ccb::domains::character::mod_power_level( caster,  -units::from_kilojoule( static_cast<std::int64_t>( cost ) ) );
            break;
        case magic_energy_type::hp:
            ccb::internal::magic_split::blood_magic( &caster, cost );
            break;
        case magic_energy_type::none:
        default:
            break;
    }
}

std::vector<effect_on_condition_id> spell::get_failure_eoc_ids() const
{
    if( type->magic_type.has_value() ) {
        return type->magic_type.value()->failure_eocs;
    } else {
        return std::vector<effect_on_condition_id> {};
    }
}

void spell::invoke_magic_type_failure( Character &caster ) const
{
    if( type->magic_type ) {
        ccb::sim::scripting::domain_script_port( caster.world() ).invoke_magic_type_failure_handler(
            type->magic_type->str(), id().str(), caster );
    }
}

int spell::get_level( const ccb::sim::WorldRuntime *const world ) const
{
    return type->get_level( experience, world );
}

int spell::get_level() const
{
    return type->get_level( experience );
}

int spell_type::get_level( int experience, const ccb::sim::WorldRuntime *const world ) const
{
    if( magic_type ) {
        if( const std::optional<double> value =
                ccb::sim::scripting::domain_script_port( world ).invoke_magic_type_number_handler(
                    magic_type->str(), "level_for_experience", id.str(), nullptr,
                    static_cast<double>( experience ) ) ) {
            return std::max( static_cast<int>( std::floor( *value ) ), 0 );
        }
    }
    std::optional<jmath_func_id> level_formula = overall_get_level_formula_id();

    // you aren't at the next level unless you have the requisite xp, so floor
    if( level_formula.has_value() ) {
        std::vector<double> params = { static_cast<double>( experience ) };
        return std::max( static_cast<int>( std::floor( level_formula.value()->eval( dialogue(
                    std::make_unique<talker>(), nullptr ), params ) ) ), 0 );
    }
    return std::max( static_cast<int>( std::floor( std::log( experience + a ) / b + c ) ), 0 );
}

int spell_type::get_level( int experience ) const
{
    // WAVE2-CROSS-SHARD: pending cross-shard spell::get_level() callers
    return get_level( experience, g != nullptr ? &g->runtime() : nullptr );
}

int spell::get_effective_level( const ccb::sim::WorldRuntime *const world ) const
{
    return get_level( world ) + temp_level_adjustment;
}

int spell::get_effective_level() const
{
    return get_level() + temp_level_adjustment;
}

int spell::get_max_level( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return type->max_level.evaluate( d );
}

int spell::get_temp_level_adjustment() const
{
    return temp_level_adjustment;
}

void spell::set_temp_level_adjustment( int adjustment )
{
    temp_level_adjustment = adjustment;
}

void spell::set_temp_adjustment( const std::string &target_property, float adjustment )
{
    if( target_property == "caster_level" ) {
        temp_level_adjustment += adjustment;
    } else if( target_property == "casting_time" ) {
        temp_cast_time_multiplyer += adjustment;
    } else if( target_property == "damage" ) {
        temp_damage_multiplyer += adjustment;
    } else if( target_property == "cost" ) {
        temp_spell_cost_multiplyer += adjustment;
    } else if( target_property == "aoe" ) {
        temp_aoe_multiplyer += adjustment;
    } else if( target_property == "range" ) {
        temp_range_multiplyer += adjustment;
    } else if( target_property == "duration" ) {
        temp_duration_multiplyer += adjustment;
    } else if( target_property == "difficulty" ) {
        temp_difficulty_adjustment += adjustment;
    } else if( target_property == "somatic_difficulty" ) {
        temp_somatic_difficulty_multiplyer += adjustment;
    } else if( target_property == "sound" ) {
        temp_sound_multiplyer += adjustment;
    } else if( target_property == "concentration" ) {
        temp_concentration_difficulty_multiplyer += adjustment;
    } else {
        debugmsg( "ERROR: invalid spellcasting adjustment name: %s", target_property );
    }
}
void spell::clear_temp_adjustments()
{
    temp_level_adjustment = 0;
    temp_damage_multiplyer = 1;
    temp_cast_time_multiplyer = 1;
    temp_spell_cost_multiplyer = 1;
    temp_aoe_multiplyer = 1;
    temp_range_multiplyer = 1;
    temp_duration_multiplyer = 1;
    temp_difficulty_adjustment = 0;
    temp_somatic_difficulty_multiplyer = 1;
    temp_sound_multiplyer = 1;
    temp_concentration_difficulty_multiplyer = 1;
}

// helper function to calculate xp needed to be at a certain level
// pulled out as a helper function to make it easier to either be used in the future
// or easier to tweak the formula
int spell::exp_for_level( int level, const ccb::sim::WorldRuntime *const world ) const
{
    return type->exp_for_level( level, world );
}

int spell::exp_for_level( int level ) const
{
    return type->exp_for_level( level );
}

int spell_type::exp_for_level( int level, const ccb::sim::WorldRuntime *const world ) const
{
    // level 0 never needs xp
    if( level == 0 ) {
        return 0;
    }
    if( magic_type ) {
        if( const std::optional<double> value =
                ccb::sim::scripting::domain_script_port( world ).invoke_magic_type_number_handler(
                    magic_type->str(), "experience_for_level", id.str(), nullptr,
                    static_cast<double>( level ) ) ) {
            // The handler validates that its result is finite and in the native int range.
            return static_cast<int>( std::ceil( *value ) );
        }
    }
    double xp;
    if( const std::optional<jmath_func_id> func_id = overall_exp_for_level_formula_id() ) {
        const std::vector<double> params = { static_cast<double>( level ) };
        xp = std::ceil( ( *func_id )->eval( dialogue( std::make_unique<talker>(), nullptr ), params ) );
        if( std::isnan( xp ) ) {
            debugmsg( "Spell %s experience formula returned NaN for level %d", id.str(), level );
            return 0;
        }
    } else {
        xp = std::ceil( std::exp( ( level - c ) * b ) ) - a;
    }
    return static_cast<int>( std::clamp( xp, static_cast<double>( std::numeric_limits<int>::min() ),
                                         static_cast<double>( std::numeric_limits<int>::max() ) ) );
}

int spell_type::exp_for_level( int level ) const
{
    // WAVE2-CROSS-SHARD: pending magic_learning.cpp:677 (+ p1_spells.cpp via spell::exp_for_level)
    return exp_for_level( level, g != nullptr ? &g->runtime() : nullptr );
}

int spell::exp_to_next_level( const ccb::sim::WorldRuntime *const world ) const
{
    return exp_for_level( get_level( world ) + 1, world ) - xp();
}

int spell::exp_to_next_level() const
{
    return exp_for_level( get_level() + 1 ) - xp();
}

std::string spell::exp_progress( const ccb::sim::WorldRuntime *const world ) const
{
    const int level = get_level( world );
    return format_exp_progress( xp(), exp_for_level( level, world ), exp_for_level( level + 1, world ) );
}

std::string spell::exp_progress() const
{
    const int level = get_level();
    return format_exp_progress( xp(), exp_for_level( level ), exp_for_level( level + 1 ) );
}

float spell::exp_modifier( const Character &guy ) const
{
    const float int_modifier = ( guy.get_int() - 8.0f ) / 8.0f;
    const float difficulty_modifier = get_difficulty( guy ) / 20.0f;
    const float spellcraft_modifier = guy.get_skill_level( skill() ) / 10.0f;

    return ( int_modifier + difficulty_modifier + spellcraft_modifier ) / 5.0f + 1.0f;
}

int spell::casting_exp( const Character &guy ) const
{
    if( type->magic_type ) {
        if( const std::optional<double> value =
                ccb::sim::scripting::domain_script_port( guy.world() ).invoke_magic_type_number_handler(
                    type->magic_type->str(), "casting_experience", id().str(), &guy ) ) {
            return static_cast<int>( std::round( *value ) );
        }
    }
    if( type->magic_type.has_value() && type->magic_type.value()->casting_xp_formula_id.has_value() ) {
        const_dialogue d( get_const_talker_for( guy ), nullptr );
        d.bind_world( guy.world() );
        d.set_value( "spell_id", id().str() );
        return std::round( type->magic_type.value()->casting_xp_formula_id.value()->eval( d ) );
    } else {
        // the amount of xp you would get with no modifiers
        const int base_casting_xp = 75;
        return std::round( ccb::domains::character::adjust_for_focus( guy,  base_casting_xp * exp_modifier( guy ) ) );
    }
}

std::string spell::enumerate_targets() const
{
    std::vector<std::string> all_valid_targets;
    int last_target = static_cast<int>( spell_target::num_spell_targets );
    for( int i = 0; i < last_target; ++i ) {
        spell_target t = static_cast<spell_target>( i );
        if( is_valid_target( t ) && t != spell_target::none ) {
            all_valid_targets.emplace_back( ccb::internal::magic_split::target_to_string( t ) );
        }
    }
    if( all_valid_targets.size() == 1 ) {
        return all_valid_targets[0];
    }
    std::string ret;
    // TODO: if only we had a function to enumerate strings and concatenate them...
    for( auto iter = all_valid_targets.begin(); iter != all_valid_targets.end(); iter++ ) {
        if( iter + 1 == all_valid_targets.end() ) {
            ret = string_format( _( "%s and %s" ), ret, *iter );
        } else if( iter == all_valid_targets.begin() ) {
            ret = *iter;
        } else {
            ret = string_format( _( "%s, %s" ), ret, *iter );
        }
    }
    return ret;
}

std::string spell::list_targeted_monster_names() const
{
    if( type->targeted_monster_ids.empty() ) {
        return "";
    }
    std::vector<std::string> all_valid_monster_names;
    all_valid_monster_names.reserve( type->targeted_monster_ids.size() );
    for( const mtype_id &mon_id : type->targeted_monster_ids ) {
        all_valid_monster_names.emplace_back( mon_id->nname() );
    }
    //remove repeat names
    all_valid_monster_names.erase( std::unique( all_valid_monster_names.begin(),
            all_valid_monster_names.end() ), all_valid_monster_names.end() );
    std::string ret = enumerate_as_string( all_valid_monster_names );
    return ret;
}

std::string spell::list_targeted_species_names() const
{
    if( type->targeted_species_ids.empty() ) {
        return "";
    }
    std::vector<std::string> all_valid_species_names;
    all_valid_species_names.reserve( type->targeted_species_ids.size() );
    for( const species_id &specie_id : type->targeted_species_ids ) {
        all_valid_species_names.emplace_back( specie_id.str() );
    }
    //remove repeat names
    all_valid_species_names.erase( std::unique( all_valid_species_names.begin(),
            all_valid_species_names.end() ), all_valid_species_names.end() );
    std::string ret = enumerate_as_string( all_valid_species_names );
    return ret;
}

std::string spell::list_ignored_species_names() const
{
    if( type->ignored_species_ids.empty() ) {
        return "";
    }
    std::vector<std::string> all_valid_species_names;
    all_valid_species_names.reserve( type->ignored_species_ids.size() );
    for( const species_id &species_id : type->ignored_species_ids ) {
        all_valid_species_names.emplace_back( species_id.str() );
    }
    //remove repeat names
    all_valid_species_names.erase( std::unique( all_valid_species_names.begin(),
            all_valid_species_names.end() ), all_valid_species_names.end() );
    std::string ret = enumerate_as_string( all_valid_species_names );
    return ret;
}

const damage_type_id &spell::dmg_type() const
{
    return type->dmg_type;
}

damage_instance spell::get_damage_instance( Creature &caster ) const
{
    damage_instance dmg;
    dmg.add_damage( dmg_type(), damage( caster ) );
    return dmg;
}

dealt_damage_instance spell::get_dealt_damage_instance( Creature &caster ) const
{
    dealt_damage_instance dmg;
    dmg.set_damage( dmg_type(), damage( caster ) );
    return dmg;
}

dealt_projectile_attack spell::get_projectile_attack( const tripoint_bub_ms &target,
        Creature &hit_critter, Creature &caster ) const
{
    projectile bolt;
    bolt.speed = 10000;
    bolt.impact = get_damage_instance( caster );
    bolt.proj_effects.emplace( ammo_effect_MAGIC );

    dealt_projectile_attack atk;
    atk.end_point = target;
    atk.last_hit_critter = &hit_critter;
    atk.proj = bolt;
    atk.missed_by = 0.0;

    return atk;
}

std::string spell::effect_data() const
{
    return type->effect_str;
}

explosion_light_str_id spell::explosion_light_id() const
{
    return type->explosion_light;
}

vproto_id spell::summon_vehicle_id() const
{
    return vproto_id( type->effect_str );
}

int spell::heal( const tripoint_bub_ms &target, Creature &caster ) const
{
    if( caster.world() == nullptr || caster.world()->creatures() == nullptr ) {
        return -1;
    }
    creature_tracker &creatures = *caster.world()->creatures();
    monster *const mon = creatures.creature_at<monster>( target );
    if( mon ) {
        return mon->heal( -damage( caster ) );
    }
    Character *const p = creatures.creature_at<Character>( target );
    if( p ) {
        p->healall( -damage( caster ) );
        return -damage( caster );
    }
    return -1;
}

void spell::cast_spell_effect( ccb::sim::WorldRuntime *const world,
                              const tripoint_bub_ms &target ) const
{
    avatar fake_avatar;
    if( !init_fake_spell_avatar( world, target, fake_avatar ) ) {
        return;
    }

    if( world->events() != nullptr ) {
        world->events()->send<event_type::character_casts_spell>( character_id( -1 ),
                this->id(), this->spell_class(),
                0, 0, 0, this->damage( fake_avatar ) );
    }

    type->effect( *this, fake_avatar, target );
}

void Character::emit_spell_cast_event( const spell &sp ) const
{
    if( world() != nullptr && world()->events() != nullptr ) {
        world()->events()->send<event_type::character_casts_spell>( getID(), sp.id(),
                sp.spell_class(),
                sp.get_difficulty( *this ), sp.energy_cost( *this ), sp.casting_time( *this ),
                sp.damage( *this ) );
    }
}

void spell::cast_spell_effect( Creature &source, const tripoint_bub_ms &target ) const
{
    source.emit_spell_cast_event( *this );

    type->effect( *this, source, target );
}

void spell::cast_all_effects( ccb::sim::WorldRuntime *const world,
                              const tripoint_bub_ms &target ) const
{
    avatar fake_avatar;
    if( !init_fake_spell_avatar( world, target, fake_avatar ) ) {
        return;
    }

    if( has_flag( spell_flag::WONDER ) ) {
        const auto iter = type->additional_spells.begin();
        for( int num_spells = std::abs( damage( fake_avatar ) ); num_spells > 0; num_spells-- ) {
            if( type->additional_spells.empty() ) {
                debugmsg( "ERROR: %s has WONDER flag but no spells to choose from!", type->id.c_str() );
                return;
            }
            const int rand_spell = ccb::sim::random::range( world, 0,
                                   type->additional_spells.size() - 1 );
            spell sp = ( iter + rand_spell )->get_spell( fake_avatar, get_effective_level( world ) );

            // This spell flag makes it so the message of the spell that's cast using this spell will be sent.
            // if a message is added to the casting spell, it will be sent as well.
            ccb::sim::messages::push( world, sp.message() );

            sp.cast_all_effects( world, target );
        }
    } else {
        if( has_flag( spell_flag::EXTRA_EFFECTS_FIRST ) ) {
            cast_extra_spell_effects( world, target );
            cast_spell_effect( world, target );
        } else {
            cast_spell_effect( world, target );
            cast_extra_spell_effects( world, target );
        }
    }
}

void spell::cast_all_effects( const tripoint_bub_ms &target ) const
{
    // WAVE2-CROSS-SHARD: pending peer caller iuse_actor_equipment.cpp:545
    cast_all_effects( g != nullptr ? &g->runtime() : nullptr, target );
}

void spell::cast_all_effects( Creature &source, const tripoint_bub_ms &target ) const
{
    if( has_flag( spell_flag::WONDER ) ) {
        const auto iter = type->additional_spells.begin();
        for( int num_spells = std::abs( damage( source ) ); num_spells > 0; num_spells-- ) {
            if( type->additional_spells.empty() ) {
                debugmsg( "ERROR: %s has WONDER flag but no spells to choose from!", type->id.c_str() );
                return;
            }
            const int rand_spell = ccb::sim::random::range( source.world(),  0,
                                   type->additional_spells.size() - 1 );
            spell sp = ( iter + rand_spell )->get_spell( source, get_effective_level( source.world() ) );
            const bool _self = ( iter + rand_spell )->self;

            // This spell flag makes it so the message of the spell that's cast using this spell will be sent.
            // if a message is added to the casting spell, it will be sent as well.
            source.add_msg_if_player( sp.message() );

            if( sp.has_flag( spell_flag::RANDOM_TARGET ) ) {
                if( const std::optional<tripoint_bub_ms> new_target = sp.random_valid_target( source,
                    _self ? source.pos_bub() : target ) ) {
                    sp.cast_all_effects( source, *new_target );
                }
            } else {
                if( _self ) {
                    sp.cast_all_effects( source, source.pos_bub() );
                } else {
                    sp.cast_all_effects( source, target );
                }
            }
        }
    } else {
        if( has_flag( spell_flag::EXTRA_EFFECTS_FIRST ) ) {
            cast_extra_spell_effects( source, target );
            cast_spell_effect( source, target );
        } else {
            cast_spell_effect( source, target );
            cast_extra_spell_effects( source, target );
        }
    }
}

void spell::cast_extra_spell_effects( ccb::sim::WorldRuntime *const world,
                                      const tripoint_bub_ms &target ) const
{
    avatar fake_avatar;
    if( !init_fake_spell_avatar( world, target, fake_avatar ) ) {
        return;
    }
    for( const fake_spell &extra_spell : type->additional_spells ) {
        spell sp = extra_spell.get_spell( fake_avatar, get_effective_level( world ) );
        sp.cast_all_effects( world, target );
    }
}

void spell::cast_extra_spell_effects( Creature &source, const tripoint_bub_ms &target ) const
{
    for( const fake_spell &extra_spell : type->additional_spells ) {
        spell sp = extra_spell.get_spell( source, get_effective_level( source.world() ) );
        if( sp.has_flag( spell_flag::RANDOM_TARGET ) ) {
            if( const std::optional<tripoint_bub_ms> new_target = sp.random_valid_target( source,
                extra_spell.self ? source.pos_bub() : target ) ) {
                sp.cast_all_effects( source, *new_target );
            }
        } else {
            sp.cast_all_effects( source, extra_spell.self ? source.pos_bub() : target );
        }
    }
}

std::optional<tripoint_bub_ms> spell::random_valid_target( const Creature &caster,
        const tripoint_bub_ms &caster_pos ) const
{
    const bool ignore_ground = has_flag( spell_flag::RANDOM_CRITTER );
    std::set<tripoint_bub_ms> valid_area;
    spell_effect::override_parameters blast_params( *this, caster );
    // we want to pick a random target within range, not aoe
    blast_params.aoe_radius = range( caster );
    if( caster.world() == nullptr || caster.world()->creatures() == nullptr ||
        caster.world()->active_map_context() == nullptr ) {
        return std::nullopt;
    }
    creature_tracker &creatures = *caster.world()->creatures();
    for( const tripoint_bub_ms &target : spell_effect::spell_effect_blast(
             caster.world()->current_map(), blast_params, caster_pos, caster_pos ) ) {
        if( target != caster_pos && is_valid_target( caster, target ) &&
            ( !ignore_ground || creatures.creature_at<Creature>( target ) ) ) {
            valid_area.emplace( target );
        }
    }
    if( valid_area.empty() ) {
        return std::nullopt;
    }
    return random_entry( caster.world(),  valid_area );
}

