#include "domains/systems/math_parser_diag.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_compiler_support.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/character/character_id.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/game/sim_world.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/magic.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/math_parser_type.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/mongroup.h"
#include "domains/character/player_control.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/systems/stats_tracker.h"
#include "domains/character/stomach.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_price.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/worldfactory.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"

class event_statistic;
class vehicle;
#include "domains/systems/math_parser_diag_split_internal.h"

namespace diag_func_detail
{
double moon_phase_eval( const_dialogue const &d, char /* scope */,
                        std::vector<diag_value> const & /* params */,
                        diag_kwargs const & /* kwargs */ )
{
    const ccb::sim::WorldRuntime *const wr = d.world();
    return static_cast<int>( get_moon_phase( wr, calendar::now( wr ) ) );
}

double oxygen_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &/*params*/,
                    diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_oxygen();
}

void oxygen_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &/*params*/,
                 diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_oxygen( val );
}

double oxygen_max_eval( const_dialogue const &d, char scope,
                        std::vector<diag_value> const &/*params*/,
                        diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_oxygen_max();
}

double pain_eval( const_dialogue const &d, char scope,
                  std::vector<diag_value> const & /* params */,
                  diag_kwargs const &kwargs )
{
    diag_value format_value = kwargs.kwarg_or( "type", "raw" );

    std::string const &format = format_value.str( d );
    if( format == "perceived" ) {
        return d.const_actor( is_beta( scope ) )->perceived_pain_cur();
    } else if( format == "raw" ) {
        return d.const_actor( is_beta( scope ) )->pain_cur();
    } else {
        throw math::runtime_error( R"(Unknown type "%s" for pain())", format );
    }
}

double price_eval( const_dialogue const & d, char scope,
                   std::vector<diag_value> const & /* params */,
                   diag_kwargs const & /* kwargs */ )
{
    const_talker const *actor = d.const_actor( is_beta( scope ) );
    if( const vehicle *veh = actor->get_const_vehicle() ) {
        return vehicle_part_base_price( *veh, false );
    }
    return actor->get_price();
}

double price_postapoc_eval( const_dialogue const & d, char scope,
                            std::vector<diag_value> const & /* params */,
                            diag_kwargs const & /* kwargs */ )
{
    const_talker const *actor = d.const_actor( is_beta( scope ) );
    if( const vehicle *veh = actor->get_const_vehicle() ) {
        return vehicle_part_base_price( *veh, true );
    }
    return actor->get_price_postapoc();
}

double vehicle_prototype_price_eval( const_dialogue const & d, char /* scope */,
                                     std::vector<diag_value> const & params,
                                     diag_kwargs const & /* kwargs */ )
{
    const vproto_id proto_id( params[0].str( d ) );
    if( !proto_id.is_valid() ) {
        throw math::runtime_error( R"(Unknown vehicle prototype "%s")", proto_id.str() );
    }
    return proto_id->blueprint ? vehicle_part_base_price( *proto_id->blueprint, false ) : 0;
}

double vehicle_prototype_price_postapoc_eval( const_dialogue const & d, char /* scope */,
        std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    const vproto_id proto_id( params[0].str( d ) );
    if( !proto_id.is_valid() ) {
        throw math::runtime_error( R"(Unknown vehicle prototype "%s")", proto_id.str() );
    }
    return proto_id->blueprint ? vehicle_part_base_price( *proto_id->blueprint, true ) : 0;
}

double vehicle_tank_fuel_price_postapoc_eval( const_dialogue const & d, char scope,
        std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    const_talker const *actor = d.const_actor( is_beta( scope ) );
    if( const vehicle *veh = actor->get_const_vehicle() ) {
        return vehicle_tank_fuel_price_postapoc( *veh );
    }
    return 0;
}

void pain_ass( double val, dialogue & d, char scope, std::vector<diag_value> const & /* params */,
               diag_kwargs const & kwargs )
{
    diag_value format_value = kwargs.kwarg_or( "type", "raw" );

    std::string const &format = format_value.str( d );
    if( format == "perceived" ) {
        d.actor( is_beta( scope ) )->mod_pain( val );
    } else if( format == "raw" ) {
        d.actor( is_beta( scope ) )->set_pain( val );
    } else {
        throw math::runtime_error( R"(Unknown type "%s" for pain())", format );
    }
}

double energy_eval( const_dialogue const & d, char /* scope */,
                    std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    return static_cast<double>( units::to_millijoule(
                                    _read_from_string<units::energy>( params[0].str( d ), units::energy_units ) ) );
}

double school_level_eval( const_dialogue const & d, char scope,
                          std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_spell_level( trait_id( params[0].str( d ) ) );
}

double school_level_adjustment_eval( const_dialogue const & d, char scope,
                                     std::vector<diag_value> const & params,
                                     diag_kwargs const & /* kwargs */ )
{
    const Character *ch = d.const_actor( is_beta( scope ) )->get_const_character();
    if( ch ) {
        const trait_id school( params[0].str( d ) );
        auto it = ch->progression().magic->caster_level_adjustment_by_school.find( school );
        if( it != ch->progression().magic->caster_level_adjustment_by_school.end() ) {
            return it->second;
        } else {
            return 0.0;
        }
    }
    return 0.0;
}

void school_level_adjustment_ass( double val, dialogue & d, char scope,
                                  std::vector<diag_value> const & params,
                                  diag_kwargs const & /* kwargs */ )
{
    const Character *ch = d.actor( is_beta( scope ) )->get_character();
    if( ch ) {
        const trait_id school( params[0].str( d ) );
        auto it = ch->progression().magic->caster_level_adjustment_by_school.find( school );
        if( it != ch->progression().magic->caster_level_adjustment_by_school.end() ) {
            it->second = val;
        } else {
            ch->progression().magic->caster_level_adjustment_by_school.insert( { school, val } );
        }
    }
}

double get_daily_calories( const_dialogue const & d, char scope,
                           std::vector<diag_value> const & /* params */, diag_kwargs const & kwargs )
{
    diag_value type_val = kwargs.kwarg_or( "type", "total" );
    diag_value day_val = kwargs.kwarg_or( "day" );

    std::string const &type = type_val.str( d );
    int const day = day_val.dbl( d );
    if( day < 0 ) {
        throw math::runtime_error(
            "get_daily_calories(): cannot access calorie diary from the future (day < 0)" );
    }

    return d.const_actor( is_beta( scope ) )->get_daily_calories( day, type );
}

double skill_eval( const_dialogue const & d, char scope, std::vector<diag_value> const & params,
                   diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_skill_level( skill_id( params[0].str( d ) ) );
}

void skill_ass( double val, dialogue & d, char scope, std::vector<diag_value> const & params,
                diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_skill_level( skill_id( params[0].str( d ) ), val );
}

namespace
{
bool parse_skill_exp_raw_format( const_dialogue const &d, diag_kwargs const &kwargs )
{
    diag_value format_value = kwargs.kwarg_or( "format", "percentage" );
    std::string const &format = format_value.str( d );
    if( format != "raw" && format != "percentage" ) {
        throw math::runtime_error( R"(Unknown format type "%s" for skill_exp)", format );
    }
    return format == "raw";
}
} // namespace

double skill_exp_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params,
                       diag_kwargs const &kwargs )
{
    skill_id skill( params[0].str( d ) );
    return d.const_actor( is_beta( scope ) )->get_skill_exp( skill,
            parse_skill_exp_raw_format( d, kwargs ) );
}

void skill_exp_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params,
                    diag_kwargs const &kwargs )
{
    skill_id skill( params[0].str( d ) );
    d.actor( is_beta( scope ) )->set_skill_exp( skill, val,
            parse_skill_exp_raw_format( d, kwargs ) );
}

double spell_count_eval( const_dialogue const & d, char scope,
                         std::vector<diag_value> const & /* params */, diag_kwargs const & kwargs )
{
    diag_value school_value = kwargs.kwarg_or( "school" );

    std::string const &school_str = school_value.str( d );
    const trait_id scid = school_str.empty() ? trait_id::NULL_ID() : trait_id( school_str );
    return d.const_actor( is_beta( scope ) )->get_spell_count( scid );
}

double spell_sum_eval( const_dialogue const & d, char scope,
                       std::vector<diag_value> const & /* params */, diag_kwargs const & kwargs )
{
    diag_value school_value = kwargs.kwarg_or( "school" );
    diag_value min_level = kwargs.kwarg_or( "level" );

    std::string const &school_str = school_value.str( d );
    int const min_spell_level = min_level.dbl( d );
    const trait_id scid = school_str.empty() ? trait_id::NULL_ID() : trait_id( school_str );
    return d.const_actor( is_beta( scope ) )->get_spell_sum( scid, min_spell_level );
}

double spell_difficulty_eval( const_dialogue const & d, char scope,
                              std::vector<diag_value> const & params,
                              diag_kwargs const & kwargs )
{
    bool ignore_modifiers = is_true( kwargs.kwarg_or( "baseline" ).dbl( d ) );
    std::string const &sid_str = params[0].str( d );
    spell_id spell( sid_str );
    if( spell.is_valid() ) {
        return d.const_actor( is_beta( scope ) )->get_spell_difficulty( spell, ignore_modifiers );
    }
    throw math::runtime_error( R"(Unknown spell id "%s" for spell_difficulty_eval)", sid_str );
}

double spell_exp_eval( const_dialogue const & d, char scope, std::vector<diag_value> const & params,
                       diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_spell_exp( spell_id( params[0].str( d ) ) );
}

double spell_exp_for_level_eval( const_dialogue const & d, char /* scope */,
                                 std::vector<diag_value> const & params,
                                 diag_kwargs const & /* kwargs */ )
{
    std::string const &sid_str = params[0].str( d );
    spell_id spell( sid_str );
    if( spell.is_valid() ) {
        return spell->exp_for_level( params[1].dbl( d ), d.world() );
    }

    throw math::runtime_error( R"(Unknown spell id "%s" for spell_exp_for_level)", sid_str );
}

void spell_exp_ass( double val, dialogue & d, char scope, std::vector<diag_value> const & params,
                    diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_spell_exp( spell_id( params[0].str( d ) ), val );
}

double spell_level_eval( const_dialogue const & d, char scope,
                         std::vector<diag_value> const & params,
                         diag_kwargs const & /* kwargs */ )
{
    const spell_id spell( params[0].str( d ) );
    if( spell == spell_id::NULL_ID() ) {
        return d.const_actor( is_beta( scope ) )->get_highest_spell_level();
    } else {
        return d.const_actor( is_beta( scope ) )->get_spell_level( spell );
    }
}

void spell_level_ass( double val, dialogue & d, char scope, std::vector<diag_value> const & params,
                      diag_kwargs const & /* kwargs */ )
{
    std::string const &spell_str = params[0].str( d );
    const spell_id spell( spell_str );
    if( spell == spell_id::NULL_ID() ) {
        throw math::runtime_error( R"("%s" is not a valid spell)", spell_str );
    } else {
        d.actor( is_beta( scope ) )->set_spell_level( spell, val );
    }
}

double spell_level_adjustment_eval( const_dialogue const & d, char scope,
                                    std::vector<diag_value> const & params,
                                    diag_kwargs const & /* kwargs */ )
{
    const Character *ch = d.const_actor( is_beta( scope ) )->get_const_character();
    if( ch ) {
        const spell_id spell( params[0].str( d ) );
        if( spell == spell_id::NULL_ID() ) {
            return ch->progression().magic->caster_level_adjustment;
        } else {
            std::map<spell_id, double>::iterator it =
                ch->progression().magic->caster_level_adjustment_by_spell.find( spell );
            if( it != ch->progression().magic->caster_level_adjustment_by_spell.end() ) {
                return it->second;
            }
        }
    }
    return 0.0;
}

void spell_level_adjustment_ass( double val, dialogue & d, char scope,
                                 std::vector<diag_value> const & params,
                                 diag_kwargs const & /* kwargs */ )
{
    const Character *ch = d.actor( is_beta( scope ) )->get_character();
    if( ch ) {
        const spell_id spell( params[0].str( d ) );
        if( spell == spell_id::NULL_ID() ) {
            ch->progression().magic->caster_level_adjustment = val;
        } else {
            std::map<spell_id, double>::iterator it =
                ch->progression().magic->caster_level_adjustment_by_spell.find( spell );
            if( it != ch->progression().magic->caster_level_adjustment_by_spell.end() ) {
                it->second = val;
            } else {
                ch->progression().magic->caster_level_adjustment_by_spell.insert( { spell, val } );
            }
        }
    }
}

static double _time_in_unit( double time, std::string_view unit )
{
    if( !unit.empty() ) {
        decltype( time_duration::units )::const_iterator iter = std::find_if( time_duration::units.cbegin(),
            time_duration::units.cend(),
        [&unit]( std::pair<std::string_view, time_duration> const & u ) {
            return u.first == unit;
        } );

        if( iter == time_duration::units.end() ) {
            throw math::runtime_error( R"(Unknown time unit "%s")", unit );
        } else {
            return time / to_turns<double>( iter->second );
        }
    }

    return time;
}

double time_eval( const_dialogue const & d, char /* scope */,
                  std::vector<diag_value> const & params,
                  diag_kwargs const & kwargs )
{
    diag_value unit_val = kwargs.kwarg_or( "unit" );

    std::string const &val_str = params[0].str( d );
    const time_point now = calendar::now( d.world() );
    double ret{};
    if( val_str == "now" ) {
        ret = to_turns<double>( now - calendar::turn_zero );
    } else if( val_str == "cataclysm" ) {
        ret = to_turns<double>( calendar::start_of_cataclysm_for( d.world() ) - calendar::turn_zero );
    } else {
        ret = to_turns<double>( _read_from_string<time_duration>( val_str, time_duration::units ) );
    }

    return _time_in_unit( ret, unit_val.str( d ) );
}

void time_ass( double val, dialogue &d, char /* scope */,
               std::vector<diag_value> const &params, diag_kwargs const & /* kwargs */ )
{
    // intentionally duplicate check for str to avoid the `Expected str, got ...` error and get the
    // nicer one below
    if( params[0].is_str() && params[0].str() == "now" ) {
        if( ccb::sim::WorldRuntime *rt = d.world() ) {
            calendar::set_now( *rt, calendar::turn_zero + time_duration::from_turns<double>( val ) );
        }
    } else {
        throw math::syntax_error( "Only time('now') is a valid time() assignment target" );
    }
}

double time_since_eval( const_dialogue const & d, char /* scope */,
                        std::vector<diag_value> const & params, diag_kwargs const & kwargs )
{
    diag_value unit_val = kwargs.kwarg_or( "unit" );

    const time_point now = calendar::now( d.world() );
    double ret{};
    diag_value const &val = params[0];
    if( val.is_empty() ) {
        return -1.0;
    }

    if( val.is_str() ) {
        std::string const &val_str = val.str( d );
        if( val_str == "cataclysm" ) {
            ret = to_turns<double>( now - calendar::start_of_cataclysm_for( d.world() ) );
        } else if( val_str == "midnight" ) {
            ret = to_turns<double>( time_past_midnight( now ) );
        } else if( val_str == "noon" ) {
            ret = to_turns<double>( now - noon( now ) );
        } else {
            throw math::runtime_error( R"(Unknown time point "%s")", val_str );
        }
    } else {
        ret = to_turn<double>( now ) - val.dbl( d );
    }
    return _time_in_unit( ret, unit_val.str( d ) );
}

double time_until_eval( const_dialogue const & d, char /* scope */,
                        std::vector<diag_value> const & params, diag_kwargs const & kwargs )
{
    diag_value unit_val = kwargs.kwarg_or( "unit" );

    const time_point now = calendar::now( d.world() );
    double ret{};
    diag_value const &val = params[0];
    if( val.is_empty() ) {
        return -1.0;
    }
    if( val.is_str() ) {
        std::string const &val_str = val.str( d );
        if( val_str == "night_time" ) {
            ret = to_turns<double>( night_time( d.world(), now ) - now );
        } else if( val_str == "daylight_time" ) {
            ret = to_turns<double>( daylight_time( d.world(), now ) - now );
        } else if( val_str == "sunset" ) {
            ret = to_turns<double>( sunset( d.world(), now ) - now );
        } else if( val_str == "sunrise" ) {
            ret = to_turns<double>( sunrise( d.world(), now ) - now );
        } else if( val_str == "noon" ) {
            ret = to_turns<double>( now - noon( now ) );
        } else {
            throw math::runtime_error( R"(Unknown time point "%s")", val_str );
        }

        if( ret < 0 ) {
            ret += to_turns<double>( 1_days );
        }
    } else {
        ret = val.dbl( d ) - to_turn<double>( now );
    }

    return _time_in_unit( ret, unit_val.str( d ) );
}

double time_until_eoc_eval( const_dialogue const & d, char /* scope */,
                            std::vector<diag_value> const & params, diag_kwargs const & kwargs )
{
    static_cast<void>( d );
    static_cast<void>( params );
    static_cast<void>( kwargs );
    return -1;
}

double item_rot_eval( const_dialogue const & d, char scope,
                      std::vector<diag_value> const &/*params*/,
                      diag_kwargs const & kwargs )
{
    item_location const *it = d.const_actor( is_beta( scope ) )->get_const_item();
    if( it == nullptr ) {
        throw math::runtime_error( "subject of item_rot() must be an item" );
    }
    diag_value format_value = kwargs.kwarg_or( "format", "relative" );
    std::string const &format = format_value.str( d );
    if( format != "raw" && format != "relative" ) {
        throw math::runtime_error( R"(Unknown format type "%s" for item_rot)", format );
    }
    const item &obj = **it;
    if( ccb::domains::items::goes_bad( obj ) ) {
        if( format == "raw" ) {
            diag_value unit_val = kwargs.kwarg_or( "unit" );
            time_duration rotting = ccb::domains::items::get_rot( obj );
            if( rotting < 0_turns ) {
                rotting = 0_turns;
            }
            double turns = to_turns<double>( rotting );
            return _time_in_unit( turns, unit_val.str( d ) );
        } else {
            return ccb::domains::items::get_relative_rot( obj );
        }
    } else {
        return -1;
    }
}

void item_rot_ass( double val, dialogue & d, char scope, std::vector<diag_value> const &/*params*/,
                   diag_kwargs const & kwargs )
{
    item_location *it = d.actor( is_beta( scope ) )->get_item();
    if( it == nullptr ) {
        throw math::runtime_error( "subject of item_rot() assignment must be an item" );
    }
    item &obj = **it;
    if( !ccb::domains::items::goes_bad( obj ) ) {
        throw math::runtime_error( "Try setting rot val for item that don't have a rot mechanism" );
    } else {
        diag_value format_value = kwargs.kwarg_or( "format", "relative" );
        std::string const &format = format_value.str( d );
        if( format != "raw" && format != "relative" ) {
            throw math::runtime_error( R"(Unknown format type "%s" for item_rot)", format );
        }
        if( format == "raw" ) {
            diag_value unit_val = kwargs.kwarg_or( "unit" );
            double turns = val;
            if( !unit_val.is_empty() ) {
                std::string_view unit = unit_val.str( d );
                auto iter = std::find_if( time_duration::units.cbegin(), time_duration::units.cend(),
                [&unit]( std::pair<std::string_view, time_duration> const & u ) {
                    return u.first == unit;
                } );
                if( iter == time_duration::units.end() ) {
                    throw math::runtime_error( R"(Unknown time unit "%s")", unit );
                }
                turns = val * to_turns<double>( iter->second );
            }
            ccb::domains::items::set_rot( obj,  time_duration::from_turns<double>( turns ) );
        } else if( format == "relative" ) {
            ccb::domains::items::set_relative_rot( obj,  val, calendar::now( d.world() ) );
        }
    }
}

double effect_duration_eval( const_dialogue const & d, char scope,
                             std::vector<diag_value> const & params, diag_kwargs const & kwargs )
{
    diag_value bp_val = kwargs.kwarg_or( "bodypart" );
    diag_value unit_val = kwargs.kwarg_or( "unit" );

    std::string const &bp_str = bp_val.str( d );
    bodypart_id const bp = bp_str.empty() ? bodypart_str_id::NULL_ID() : bodypart_id( bp_str );
    effect target =
        d.const_actor( is_beta( scope ) )->get_effect( efftype_id( params[0].str( d ) ), bp );
    return target.is_null()
           ? -1
           : _time_in_unit( to_seconds<double>( target.get_duration() ), unit_val.str( d ) );
}

double proficiency_eval( const_dialogue const & d, char scope,
                         std::vector<diag_value> const & params,
                         diag_kwargs const & kwargs )
{
    diag_value fmt_val = kwargs.kwarg_or( "format", "time_spent" );

    proficiency_id prof( params[0].str( d ) );
    time_duration raw = d.const_actor( is_beta( scope ) )->proficiency_practiced_time( prof );
    std::string const &format = fmt_val.str( d );
    if( format == "percent" ) {
        return raw * 100.0 / prof->time_to_learn();
    } else if( format == "permille" ) {
        return static_cast<double>( raw * 1000 / prof->time_to_learn() );
    } else if( format == "total_time_required" ) {
        return to_turns<double>( prof->time_to_learn() );
    } else if( format == "time_left" ) {
        return to_turns<double>( prof->time_to_learn() - raw );
    } else {
        if( format != "time_spent" ) {
            throw math::runtime_error( R"(Unknown format type "%s" for proficiency)", format );
        }
        return to_turns<double>( raw );
    }
}

void proficiency_ass( double val, dialogue & d, char scope, std::vector<diag_value> const & params,
                      diag_kwargs const & kwargs )
{
    diag_value fmt_val = kwargs.kwarg_or( "format", "time_spent" );
    diag_value direct_val = kwargs.kwarg_or( "direct" );

    proficiency_id prof( params[0].str( d ) );
    std::string const &format = fmt_val.str( d );
    bool const direct = is_true( direct_val.dbl( d ) );
    int to_write = 0;
    if( format == "percent" ) {
        to_write = to_turns<int>( prof->time_to_learn() * val ) / 100;
    } else if( format == "permille" ) {
        to_write = to_turns<int>( prof->time_to_learn() * val ) / 1000;
    } else if( format == "time_left" ) {
        to_write = to_turns<int>( prof->time_to_learn() ) - val;
    } else {
        if( format != "time_spent" ) {
            throw math::runtime_error( R"(Unknown format type "%s" for proficiency)", format );
        }
        to_write = val;
    }
    int before = to_turns<int>( d.actor( is_beta( scope ) )->proficiency_practiced_time( prof ) );
    int learned = to_write - before;
    // Due to rounding errors, -1 can occur in normal situations. When that happens, ignore it
    if( !direct && learned < 1 ) {
        if( learned < -1 ) {
            throw math::runtime_error(
                "For proficiency %s in dialogue, trying to learn negative without direct",
                prof.str() );
        }
        return;
    }
    if( !direct ) {
        d.actor( is_beta( scope ) )->train_proficiency_for( prof, learned );
    } else {
        d.actor( is_beta( scope ) )->set_proficiency_practiced_time( prof, to_write );
    }
}
} // namespace diag_func_detail
