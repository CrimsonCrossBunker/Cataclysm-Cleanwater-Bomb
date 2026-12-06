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
namespace {
double _test_add( diag_value const & v, const_dialogue const & d )
{
    double ret{};
    if( v.is_array() ) {
        for( diag_value const &w : v.array( d ) ) {
            ret += _test_add( w, d );
        }
    } else {
        ret += v.dbl( d );
    }
    return ret;
}
double _test_len( diag_value const & v, const_dialogue const & d )
{
    double ret{};
    for( diag_value const &w : v.array( d ) ) {
        ret += w.str( d ).length();
    }
    return ret;
}
double _test_func( const_dialogue const & d, std::vector<diag_value> const & params,
                   diag_kwargs const & kwargs,
                   double ( *f )( diag_value const & v, const_dialogue const & d ) )
{
    std::vector<diag_value> all_params( params );
    for( diag_kwargs::impl_t::value_type const &v : kwargs.kwargs ) {
        all_params.emplace_back( v.second );
    }
    double ret = 0;
    for( diag_value const &v : all_params ) {
        ret += f( v, d );
    }
    return ret;
}

} // namespace

double test_diag( const_dialogue const & d, char /* scope */,
                  std::vector<diag_value> const & params,
                  diag_kwargs const & kwargs )
{
    return _test_func( d, params, kwargs, _test_add );
}

double test_str_len( const_dialogue const & d, char /* scope */,
                     std::vector<diag_value> const & params, diag_kwargs const & kwargs )
{
    return _test_func( d, params, kwargs, _test_len );
}

double ugliness_eval( const_dialogue const & d, char scope,
                      std::vector<diag_value> const & /* params */,
                      diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_ugliness();
}

double value_or_eval( const_dialogue const & d, char /* scope */,
                      std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    diag_value const &has = params[0];
    if( !has.is_empty() ) {
        return has.dbl( d );
    }
    return params[1].dbl( d );
}

double vision_range_eval( const_dialogue const & d, char scope,
                          std::vector<diag_value> const & /* params */,
                          diag_kwargs const & /* kwargs */ )
{
    const_talker const *const actor = d.const_actor( is_beta( scope ) );
    if( Character const *const chr = actor->get_const_character(); chr != nullptr ) {
        return chr->unimpaired_range();
    } else if( monster const *const mon = actor->get_const_monster(); mon != nullptr ) {
        const ccb::sim::WorldRuntime *const wr =
            mon->world() != nullptr ? mon->world() : d.world();
        cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
        const map &here = wr->current_map();
        return mon->sight_range( here.ambient_light_at( mon->pos_bub() ) );
    }
    throw math::runtime_error( "Tried to access vision range of a non-Character talker" );
}

double npc_anger_eval( const_dialogue const & d, char scope,
                       std::vector<diag_value> const & /* params */,
                       diag_kwargs const & /* kwargs */ )
{
    if( d.const_actor( is_beta( scope ) ) ) {
        return d.const_actor( is_beta( scope ) )->get_npc_anger();
    } else {
        return 0;
    }
}

double npc_fear_eval( const_dialogue const & d, char scope,
                      std::vector<diag_value> const & /* params */,
                      diag_kwargs const & /* kwargs */ )
{
    if( d.const_actor( is_beta( scope ) ) ) {
        return d.const_actor( is_beta( scope ) )->get_npc_fear();
    } else {
        return 0;
    }
}

double npc_value_eval( const_dialogue const & d, char scope,
                       std::vector<diag_value> const & /* params */,
                       diag_kwargs const & /* kwargs */ )
{
    if( d.const_actor( is_beta( scope ) ) ) {
        return d.const_actor( is_beta( scope ) )->get_npc_value();
    } else {
        return 0;
    }
}

double npc_trust_eval( const_dialogue const & d, char scope,
                       std::vector<diag_value> const & /* params */,
                       diag_kwargs const & /* kwargs */ )
{
    if( d.const_actor( is_beta( scope ) ) ) {
        return d.const_actor( is_beta( scope ) )->get_npc_trust();
    } else {
        return 0;
    }
}

void npc_anger_ass( double val, dialogue & d, char scope,
                    std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_npc_anger( val );
}

void npc_fear_ass( double val, dialogue & d, char scope,
                   std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_npc_fear( val );
}

void npc_value_ass( double val, dialogue & d, char scope,
                    std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_npc_value( val );
}

void npc_trust_ass( double val, dialogue & d, char scope,
                    std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_npc_trust( val );
}

double gender_eval( const_dialogue const & d, char scope,
                    std::vector<diag_value> const & /* params */,
                    diag_kwargs const & /* kwargs */ )
{
    // This has no talker overload because it's only relevant to characters.
    const Character *maybe_guy = d.const_actor( is_beta( scope ) )->get_const_character();
    if( maybe_guy ) {
        return maybe_guy->identity().male;
    } else {
        return 0;
    }
}

void gender_ass( double val, dialogue & d, char scope,
                 std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    // This has no talker overload because it's only relevant to characters.
    Character *maybe_guy_maybe_girl_soon = d.actor( is_beta( scope ) )->get_character();
    if( maybe_guy_maybe_girl_soon ) {
        maybe_guy_maybe_girl_soon->identity().male = val;
    }
}

double calories_eval( const_dialogue const & d, char scope,
                      std::vector<diag_value> const & /* params */, diag_kwargs const & kwargs )
{
    diag_value format_value = kwargs.kwarg_or( "format", "raw" );

    std::string const &format = format_value.str( d );
    if( format != "raw" && format != "percent" ) {
        throw math::runtime_error( R"(Unknown format type "%s" for calories)", format );
    }

    if( format == "percent" ) {
        if( d.const_actor( is_beta( scope ) )->get_const_character() ) {
            double divisor = d.const_actor( is_beta( scope ) )->get_healthy_kcal() / 100.0;
            // if no data, default to default height of 175cm
            if( divisor == 0 ) {
                debugmsg( "Can't get healthy amount of calories, return raw calories instead" );
                return d.const_actor( is_beta( scope ) )->get_stored_kcal();
            }
            return d.const_actor( is_beta( scope ) )->get_stored_kcal() / divisor;
        } else {
            throw math::runtime_error( "Percent can be used only with character" );
        }
    } else if( format == "raw" ) {
        if( d.const_actor( is_beta( scope ) )->get_const_character() ) {
            return d.const_actor( is_beta( scope ) )->get_stored_kcal();
        }
        item_location const *it = d.const_actor( is_beta( scope ) )->get_const_item();
        if( it && *it ) {
            return default_character_compute_effective_nutrients( *it->get_item() ).kcal();
        }
    }
    throw math::runtime_error( "For calories(), talker is not character nor item" );
}

void calories_ass( double val, dialogue & d, char scope,
                   std::vector<diag_value> const & /* params */, diag_kwargs const & kwargs )
{
    diag_value ignore_weariness_val = kwargs.kwarg_or( "dont_affect_weariness" );

    const bool ignore_weariness = is_true( ignore_weariness_val.dbl( d ) );
    int current_kcal = d.actor( is_beta( scope ) )->get_stored_kcal();
    int difference = val - current_kcal;
    d.actor( is_beta( scope ) )->mod_stored_kcal( difference, ignore_weariness );
}

double gut_calories_eval( const_dialogue const & d, char scope,
                          std::vector<diag_value> const & /* params */,
                          diag_kwargs const & /* kwargs */ )
{
    if( const Character *const chr = d.const_actor( is_beta( scope ) )->get_const_character() ) {
        return chr->metabolism().guts.get_calories();
    }
    throw math::runtime_error( "For gut_calories(), talker is not character" );
}

void gut_calories_ass( double val, dialogue & d, char scope,
                       std::vector<diag_value> const & /* params */,
                       diag_kwargs const & /* kwargs */ )
{
    if( Character *const chr = d.actor( is_beta( scope ) )->get_character() ) {
        const int desired = static_cast<int>( std::clamp( val, 0.0,
            static_cast<double>( std::numeric_limits<int>::max() ) ) );
        const int difference = desired - chr->metabolism().guts.get_calories();
        chr->metabolism().guts.mod_calories( difference );
        return;
    }
    throw math::runtime_error( "For gut_calories(), talker is not character" );
}

double gut_vitamin_eval( const_dialogue const & d, char scope,
                         std::vector<diag_value> const & params,
                         diag_kwargs const & /* kwargs */ )
{
    const vitamin_id vit( params[0].str( d ) );
    if( !vit.is_valid() ) {
        throw math::runtime_error( "Invalid vitamin for gut_vitamin()" );
    }
    if( const Character *const chr = d.const_actor( is_beta( scope ) )->get_const_character() ) {
        return chr->metabolism().guts.get_vitamin( vit );
    }
    throw math::runtime_error( "For gut_vitamin(), talker is not character" );
}

void gut_vitamin_ass( double val, dialogue & d, char scope,
                      std::vector<diag_value> const & params,
                      diag_kwargs const & /* kwargs */ )
{
    const vitamin_id vit( params[0].str( d ) );
    if( !vit.is_valid() ) {
        throw math::runtime_error( "Invalid vitamin for gut_vitamin()" );
    }
    if( Character *const chr = d.actor( is_beta( scope ) )->get_character() ) {
        chr->metabolism().guts.set_vitamin( vit, val );
        return;
    }
    throw math::runtime_error( "For gut_vitamin(), talker is not character" );
}

double weight_eval( const_dialogue const & d, char scope,
                    std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    if( d.const_actor( is_beta( scope ) )->get_const_character() ||
        d.const_actor( is_beta( scope ) )->get_const_monster() ) {
        return d.const_actor( is_beta( scope ) )->get_weight();
    }
    item_location const *it = d.const_actor( is_beta( scope ) )->get_const_item();
    if( it && *it ) {
        return static_cast<int>( to_milligram( it->get_item()->weight() ) );
    }
    throw math::runtime_error( "For weight(), talker is not character nor item" );
}

double quality_eval( const_dialogue const & d, char scope,
                     std::vector<diag_value> const & params /* params */,
                     diag_kwargs const & kwargs /* kwargs */ )
{
    diag_value strict_val = kwargs.kwarg_or( "strict" );

    std::string const &quality = params[0].str( d );
    bool strict = is_true( strict_val.dbl( d ) );

    return d.const_actor( is_beta( scope ) )->get_quality( quality, strict );
}

double volume_eval( const_dialogue const & d, char scope,
                    std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    if( d.const_actor( is_beta( scope ) )->get_const_character() ||
        d.const_actor( is_beta( scope ) )->get_const_monster() ) {
        return d.const_actor( is_beta( scope ) )->get_volume();
    }
    item_location const *it = d.const_actor( is_beta( scope ) )->get_const_item();
    if( it && *it ) {
        return to_milliliter( it->get_item()->volume() );
    }
    throw math::runtime_error( "For volume(), talker is not character nor item" );
}

double vitamin_eval( const_dialogue const & d, char scope, std::vector<diag_value> const & params,
                     diag_kwargs const & /* kwargs */ )
{
    std::string const &id_str = params[0].str( d );
    const_talker const *const actor = d.const_actor( is_beta( scope ) );
    if( Character const *const chr = actor->get_const_character(); chr != nullptr ) {
        return chr->vitamin_get( vitamin_id( id_str ) );
    }
    if( item_location const *const itm = actor->get_const_item(); itm != nullptr ) {
        const std::map<vitamin_id, int> &vitamin_data =
            default_character_compute_effective_nutrients( *itm->get_item() ).vitamins();
        const auto &v = vitamin_data.find( vitamin_id( id_str ) );
        return v != vitamin_data.end() ? v->second : 0;
    }
    throw math::runtime_error( "Tried to access vitamins of a non-Character/non-item talker" );
}

void vitamin_ass( double val, dialogue & d, char scope, std::vector<diag_value> const & params,
                  diag_kwargs const & /* kwargs */ )
{
    if( d.actor( is_beta( scope ) )->get_character() ) {
        d.actor( is_beta( scope ) )
         ->get_character()
         ->vitamin_set( vitamin_id( params[0].str( d ) ), val );
    }
}

double warmth_eval( const_dialogue const & d, char scope, std::vector<diag_value> const & params,
                    diag_kwargs const & /* kwargs */ )
{
    bodypart_id bp( params[0].str( d ) );
    return units::to_legacy_bodypart_temp(
               d.const_actor( is_beta( scope ) )->get_cur_part_temp( bp ) );
}

double weather_eval( const_dialogue const & d, char /* scope */,
                     std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    std::string const &aspect = params[0].str( d );
    const ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->weather() != nullptr );
    const weather_manager &wm = *wr->weather();
    if( aspect == "temperature" ) {
        return units::to_kelvin( wm.weather_precise->temperature );
    }
    if( aspect == "windpower" ) {
        return wm.weather_precise->windpower;
    }
    if( aspect == "humidity" ) {
        return wm.weather_precise->humidity;
    }
    if( aspect == "pressure" ) {
        return wm.weather_precise->pressure;
    }
    if( aspect == "precipitation" ) {
        return precip_mm_per_hour( wm.weather_id->precip );
    }
    throw math::syntax_error( "Unknown weather aspect %s", aspect );
}

void weather_ass( double val, dialogue & d, char /* scope */,
                  std::vector<diag_value> const & params,
                  diag_kwargs const & /* kwargs */ )
{
    std::string const &aspect = params[0].str( d );
    ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->weather() != nullptr );
    weather_manager &wm = *wr->weather();
    if( aspect == "temperature" ) {
        wm.weather_precise->temperature = units::from_kelvin( val );
        wm.temperature = units::from_kelvin( val );
    } else if( aspect == "windpower" ) {
        wm.weather_precise->windpower = val;
    } else if( aspect == "humidity" ) {
        wm.weather_precise->humidity = val;
    } else if( aspect == "pressure" ) {
        wm.weather_precise->pressure = val;
    } else {
        throw math::syntax_error( "Unknown weather aspect %s", params[0].str( d ) );
    }

    wm.clear_temp_cache();
}

double climate_control_str_heat_eval( const_dialogue const & d, char scope,
                                      std::vector<diag_value> const & /* params */,
                                      diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->climate_control_str_heat();
}

double climate_control_str_chill_eval( const_dialogue const & d, char scope,
                                       std::vector<diag_value> const & /* params */,
                                       diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->climate_control_str_chill();
}
} // namespace diag_func_detail
