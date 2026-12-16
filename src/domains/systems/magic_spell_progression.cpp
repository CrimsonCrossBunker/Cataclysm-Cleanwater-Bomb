#include "domains/systems/magic.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

#include "domains/character/bodypart.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/systems/string_formatter.h"
#include "sim/scripting/domain_script_port.h"

namespace
{
constexpr double a = 6200.0;
constexpr double b = 0.146661;
constexpr double c = -62.5;

const json_character_flag json_flag_SUBTLE_SPELL( "SUBTLE_SPELL" );

std::string format_exp_progress( const int xp, const int this_level_xp, const int next_level_xp )
{
    const float progress = static_cast<float>( xp - this_level_xp ) /
                           std::max( 1.0f, static_cast<float>( next_level_xp - this_level_xp ) );
    return string_format( "%i%%", clamp( static_cast<int>( std::round( progress * 100 ) ), 0, 99 ) );
}

std::optional<double> resolve_magic_number(
    const spell_type &type, const std::string_view phase,
    const std::string_view spell_handler, const std::string magic_type::*const mt_member,
    const ccb::sim::WorldRuntime *const world, const Creature *const caster, const double input )
{
    ccb::sim::scripting::IDomainScriptPort &port = ccb::sim::scripting::domain_script_port( world );
    const std::string mt_id = type.magic_type ? type.magic_type->str() : std::string();
    if( !spell_handler.empty() ) {
        return port.invoke_magic_formula_handler(
                   type.formula_mod, spell_handler, mt_id, phase, type.id.str(), caster, input );
    }
    if( type.magic_type ) {
        if( const std::optional<double> value = port.invoke_magic_type_number_handler(
                mt_id, phase, type.id.str(), caster, input ) ) {
            return value;
        }
        const magic_type &mt = type.magic_type.value().obj();
        const std::string &handler = mt.*mt_member;
        if( !handler.empty() ) {
            return port.invoke_magic_formula_handler(
                       mt.lua_formula_mod, handler, mt_id, phase, type.id.str(), caster, input );
        }
    }
    return std::nullopt;
}
} // namespace

double spell::get_failure_cost_percent( Creature &caster ) const
{
    if( !type->magic_type.has_value() ) {
        return 0.0f;
    }
    if( const std::optional<double> value = resolve_magic_number(
            *type, "failure_cost", {}, &magic_type::lua_failure_cost_handler,
            caster.world(), &caster, 0.0 ) ) {
        return *value;
    }
    return type->magic_type.value()->failure_cost_percent;
}

double spell::get_failure_exp_percent( Creature &caster ) const
{
    if( !type->magic_type.has_value() ) {
        return 0.2f;
    }
    if( const std::optional<double> value = resolve_magic_number(
            *type, "failure_experience", {}, &magic_type::lua_failure_experience_handler,
            caster.world(), &caster, 0.0 ) ) {
        return *value;
    }
    return type->magic_type.value()->failure_exp_percent;
}

int spell_type::get_level( int experience, const ccb::sim::WorldRuntime *const world ) const
{
    if( const std::optional<double> value = resolve_magic_number(
            *this, "level_for_experience", level_for_experience_handler,
            &magic_type::lua_level_for_experience_handler, world, nullptr,
            static_cast<double>( experience ) ) ) {
        return std::max( static_cast<int>( std::floor( *value ) ), 0 );
    }
    return std::max( static_cast<int>( std::floor( std::log( experience + a ) / b + c ) ), 0 );
}

int spell_type::exp_for_level( int level, const ccb::sim::WorldRuntime *const world ) const
{
    if( level == 0 ) {
        return 0;
    }
    if( const std::optional<double> value = resolve_magic_number(
            *this, "experience_for_level", experience_for_level_handler,
            &magic_type::lua_experience_for_level_handler, world, nullptr,
            static_cast<double>( level ) ) ) {
        return static_cast<int>( std::ceil( *value ) );
    }
    const double xp = std::ceil( std::exp( ( level - c ) * b ) ) - a;
    return static_cast<int>( std::clamp(
                                 xp, static_cast<double>( std::numeric_limits<int>::min() ),
                                 static_cast<double>( std::numeric_limits<int>::max() ) ) );
}

int spell::exp_to_next_level( const ccb::sim::WorldRuntime *const world ) const
{
    return exp_for_level( get_level( world ) + 1, world ) - xp();
}

std::string spell::exp_progress( const ccb::sim::WorldRuntime *const world ) const
{
    const int level = get_level( world );
    return format_exp_progress( xp(), exp_for_level( level, world ), exp_for_level( level + 1, world ) );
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
    if( const std::optional<double> value = resolve_magic_number(
            *type, "casting_experience", {}, &magic_type::lua_casting_experience_handler,
            guy.world(), &guy, 0.0 ) ) {
        return static_cast<int>( std::round( *value ) );
    }
    const int base_casting_xp = 75;
    return std::round( ccb::domains::character::adjust_for_focus(
                           guy, base_casting_xp * exp_modifier( guy ) ) );
}

int spell::casting_time( const Character &guy, bool ignore_encumb ) const
{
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
            const int legs_encumb = std::max(
                                        0, ccb::domains::character::avg_encumb_of_limb_type( guy, bp_type::leg ) - 10 );
            casting_time += legs_encumb * 3 * temp_somatic_difficulty_multiplyer;
        }
        if( has_flag( spell_flag::SOMATIC ) && !guy.has_flag( json_flag_SUBTLE_SPELL ) ) {
            const int arms_encumb = std::max(
                                        0, ccb::domains::character::avg_encumb_of_limb_type( guy, bp_type::arm ) - 10 );
            casting_time += arms_encumb * 2 * temp_somatic_difficulty_multiplyer;
        }
    }
    return std::max( casting_time * temp_cast_time_multiplyer, 0.0f );
}
