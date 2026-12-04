#include "widget.h"

#include <climits>
#include <cstddef>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "color.h"
#include "condition.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "enum_conversions.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "generic_factory.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "talker.h"
#include "translation.h"
#include "type_id.h"

namespace
{
// Generic factory copy-from may defer a definition until the entire data load finishes.
std::vector<widget_clause::predicate> staged_widget_conditions;
} // namespace

namespace ccb::internal::widget_split
{
void clear_staged_widget_conditions();
void clear_staged_widget_conditions()
{
    staged_widget_conditions.clear();
}
} // namespace ccb::internal::widget_split

// Convert widget "var" enums to string equivalents
namespace
{
const char *widget_var_value_name( widget_var data )
{
    switch( data ) {
        case widget_var::focus:
            return "focus";
        case widget_var::move:
            return "move";
        case widget_var::move_remainder:
            return "move_remainder";
        case widget_var::move_cost:
            return "move_cost";
        case widget_var::mood:
            return "mood";
        case widget_var::oxygen:
            return "oxygen";
        case widget_var::pain:
            return "pain";
        case widget_var::sound:
            return "sound";
        case widget_var::speed:
            return "speed";
        case widget_var::stamina:
            return "stamina";
        case widget_var::sleepiness:
            return "sleepiness";
        case widget_var::health:
            return "health";
        case widget_var::daily_health:
            return "daily_health";
        case widget_var::weariness_level:
            return "weariness_level";
        case widget_var::mana:
            return "mana";
        case widget_var::max_mana:
            return "max_mana";
        case widget_var::power_percentage:
            return "power_percentage";
        case widget_var::log_power_balance:
            return "log_power_balance";
        case widget_var::morale_level:
            return "morale_level";
        case widget_var::custom:
            return "custom";
        // Compass
        case widget_var::compass_text:
            return "compass_text";
        case widget_var::compass_legend_text:
            return "compass_legend_text";
        // Base stats
        case widget_var::stat_str:
            return "stat_str";
        case widget_var::stat_dex:
            return "stat_dex";
        case widget_var::stat_int:
            return "stat_int";
        case widget_var::stat_per:
            return "stat_per";
        // Bodypart attributes
        case widget_var::bp_hp:
            return "bp_hp";
        case widget_var::bp_encumb:
            return "bp_encumb";
        case widget_var::bp_warmth:
            return "bp_warmth";
        case widget_var::bp_wetness:
            return "bp_wetness";
        case widget_var::cardio_fit:
            return "cardio_fit";
        case widget_var::cardio_acc:
            return "cardio_acc";
        case widget_var::carry_weight:
            return "carry_weight";
        default:
            return nullptr;
    }
}

const char *widget_var_text_name( widget_var data )
{
    switch( data ) {
        // Description functions
        case widget_var::activity_text:
            return "activity_text";
        case widget_var::body_graph:
            return "body_graph";
        case widget_var::body_graph_temp:
            return "body_graph_temp";
        case widget_var::body_graph_encumb:
            return "body_graph_encumb";
        case widget_var::body_graph_status:
            return "body_graph_status";
        case widget_var::body_graph_wet:
            return "body_graph_wet";
        case widget_var::bp_armor_outer_text:
            return "bp_armor_outer_text";
        case widget_var::carry_weight_text:
            return "carry_weight_text";
        case widget_var::carry_weight_value:
            return "carry_weight_value";
        case widget_var::date_text:
            return "date_text";
        case widget_var::faction_territory:
            return "faction_territory";
        case widget_var::env_temp_text:
            return "env_temp_text";
        case widget_var::mood_text:
            return "mood_text";
        case widget_var::move_count_mode_text:
            return "move_count_mode_text";
        case widget_var::pain_text:
            return "pain_text";
        case widget_var::overmap_loc_text:
            return "overmap_loc_text";
        case widget_var::overmap_text:
            return "overmap_text";
        case widget_var::place_text:
            return "place_text";
        case widget_var::power_text:
            return "power_text";
        case widget_var::power_balance_text:
            return "power_balance_text";
        case widget_var::safe_mode_text:
            return "safe_mode_text";
        case widget_var::safe_mode_classic_text:
            return "safe_mode_classic_text";
        case widget_var::style_text:
            return "style_text";
        case widget_var::technique_cooldowns_text:
            return "technique_cooldowns_text";
        case widget_var::sundial_text:
            return "sundial_text";
        case widget_var::sundial_time_text:
            return "sundial_time_text";
        case widget_var::time_text:
            return "time_text";
        case widget_var::veh_azimuth_text:
            return "veh_azimuth_text";
        case widget_var::veh_battery_text:
            return "veh_battery_text";
        case widget_var::veh_cruise_text:
            return "veh_cruise_text";
        case widget_var::veh_fuel_text:
            return "veh_fuel_text";
        case widget_var::weariness_text:
            return "weariness_text";
        case widget_var::weary_transition_level:
            return "weary_transition_level";
        case widget_var::weary_malus_text:
            return "weary_malus_text";
        case widget_var::snow_depth_text:
            return "snow_depth_text";
        case widget_var::weather_text:
            return "weather_text";
        case widget_var::wielding_text:
            return "wielding_text";
        case widget_var::wielding_simple_text:
            return "wielding_simple_text";
        case widget_var::wielding_mode_text:
            return "wielding_mode_text";
        case widget_var::wielding_ammo_text:
            return "wielding_ammo_text";
        case widget_var::wind_text:
            return "wind_text";
        default:
            return nullptr;
    }
}
} // namespace

namespace io
{
template<>
std::string enum_to_string<widget_var>( widget_var data )
{
    if( const char *name = widget_var_value_name( data ) ) {
        return name;
    }
    if( const char *name = widget_var_text_name( data ) ) {
        return name;
    }
    cata_fatal( "Invalid widget_var" );
}

template<>
std::string enum_to_string<cardinal_direction>( cardinal_direction dir )
{
    switch( dir ) {
        case cardinal_direction::NORTH:
            return "N";
        case cardinal_direction::SOUTH:
            return "S";
        case cardinal_direction::EAST:
            return "E";
        case cardinal_direction::WEST:
            return "W";
        case cardinal_direction::NORTHEAST:
            return "NE";
        case cardinal_direction::NORTHWEST:
            return "NW";
        case cardinal_direction::SOUTHEAST:
            return "SE";
        case cardinal_direction::SOUTHWEST:
            return "SW";
        case cardinal_direction::LOCAL:
            return "L";
        case cardinal_direction::num_cardinal_directions:
        default:
            break;
    }
    cata_fatal( "Invalid cardinal_direction" );
}

template<>
std::string enum_to_string<bodypart_status>( bodypart_status stat )
{
    switch( stat ) {
        case bodypart_status::BITTEN:
            return "bitten";
        case bodypart_status::INFECTED:
            return "septic";
        case bodypart_status::BROKEN:
            return "broken";
        case bodypart_status::SPLINTED:
            return "splinted";
        case bodypart_status::BANDAGED:
            return "bandaged";
        case bodypart_status::DISINFECTED:
            return "disinfected";
        case bodypart_status::BLEEDING:
            return "bleeding";
        case bodypart_status::num_bodypart_status:
        default:
            break;
    }
    cata_fatal( "Invalid bodypart_status" );
}

template<>
std::string enum_to_string<widget_alignment>( widget_alignment align )
{
    switch( align ) {
        case widget_alignment::LEFT:
            return "left";
        case widget_alignment::CENTER:
            return "center";
        case widget_alignment::RIGHT:
            return "right";
        case widget_alignment::num_widget_alignments:
        default:
            break;
    }
    cata_fatal( "Invalid widget_alignment" );
}
} // namespace io

std::size_t widget_clause::stage_condition( predicate condition )
{
    staged_widget_conditions.push_back( std::move( condition ) );
    return staged_widget_conditions.size() - 1;
}

void widget_clause::load( const JsonObject &jo, const std::string_view source,
                          const widget_id &widget_name )
{
    optional( jo, false, "id", id );
    optional( jo, false, "text", text );
    optional( jo, false, "sym", sym );
    optional( jo, false, "value", value, INT_MIN );

    std::string clr;
    optional( jo, false, "color", clr, "" );
    color = color_from_string( clr );

    if( jo.has_member( "condition" ) ) {
        read_condition( jo, "condition", condition, false );
        has_condition = true;
    }
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    if( const auto when = jo.get_member_opt( "//ccb_lua_widget_when" ) ) {
        if( when->has_source_file() ) {
            when->throw_error( "widget predicates are reserved for ordered Lua definitions" );
        }
        if( when->test_string() ) {
            condition = [owner = std::string( source ), widget_name = widget_name.str(), clause = id,
                         handler = when->get_string()]( const const_dialogue & d ) {
                return ccb::sim::scripting::domain_script_port( d.world() ).invoke_widget_condition_handler(
                           owner, widget_name, clause, handler, d.reason ).value_or( false );
            };
        } else {
            condition = staged_widget_conditions.at( when->get_uint64() );
        }
        has_condition = true;
    }
#else
    static_cast<void>( source );
    static_cast<void>( widget_name );
#endif
    if( jo.has_bool( "parse_tags" ) ) {
        should_parse_tags = jo.get_bool( "parse_tags" );
    }

    optional( jo, false, "widgets", widgets, string_id_reader<::widget> {} );
}

bool widget_clause::meets_condition( ccb::sim::WorldRuntime *const rt,
                                     const std::string &opt_var ) const
{
    if( !has_condition ) {
        return true;
    }
    if( rt == nullptr ) {
        return false;
    }
    dialogue d( talker::create( rt->u() ), nullptr );
    d.bind_world( rt );
    d.reason = opt_var;
    write_var_value( var_type::context, "widget", &d, opt_var );
    return condition( d );
}

bool widget_clause::meets_condition( const std::string &opt_var ) const
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/menus/widget.cpp meets_condition lacks WorldRuntime*
    return meets_condition( g != nullptr ? &g->runtime() : nullptr, opt_var );
}

bool widget_clause::meets_condition( ccb::sim::WorldRuntime *const rt,
                                     const std::set<bodypart_id> &bps ) const
{
    if( bps.empty() ) {
        return meets_condition( rt );
    }
    for( const bodypart_id &bid : bps ) {
        if( meets_condition( rt, bid.id().str() ) ) {
            return true;
        }
    }
    return false;
}

bool widget_clause::meets_condition( const std::set<bodypart_id> &bps ) const
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/menus/widget.cpp meets_condition lacks WorldRuntime*
    return meets_condition( g != nullptr ? &g->runtime() : nullptr, bps );
}

const widget_clause *widget_clause::get_clause_for_id( ccb::sim::WorldRuntime *const rt,
        const std::string &clause_id, const widget_id &wgt, int thresh_val, bool skip_condition )
{
    std::map<int, const widget_clause *> vals;
    for( const widget_clause &wp : wgt->_clauses ) {
        if( clause_id != wp.id || ( !skip_condition && !wp.meets_condition( rt, wgt->_bps ) ) ) {
            continue;
        }
        if( thresh_val == INT_MIN || !skip_condition ) {
            return &wp;
        }
        vals.emplace( wp.value, &wp );
    }
    if( vals.empty() ) {
        return nullptr;
    }

    int key = INT_MIN;
    for( const auto &v : vals ) {
        if( v.first == thresh_val ) {
            return v.second;
        } else if( v.first > thresh_val ) {
            break;
        }
        key = v.first;
    }
    return key == INT_MIN ? nullptr : vals[key];
}

const widget_clause *widget_clause::get_clause_for_id( const std::string &clause_id,
        const widget_id &wgt, int thresh_val, bool skip_condition )
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): widget_clause::get_clause_for_id lacks WorldRuntime*
    return get_clause_for_id( g != nullptr ? &g->runtime() : nullptr, clause_id, wgt, thresh_val,
                              skip_condition );
}

int widget_clause::get_val_for_id( ccb::sim::WorldRuntime *const rt, const std::string &clause_id,
                                   const widget_id &wgt, bool skip_condition )
{
    const widget_clause *wp = widget_clause::get_clause_for_id( rt, clause_id, wgt, INT_MIN,
                              skip_condition );
    return wp == nullptr ? INT_MIN : wp->value;
}

int widget_clause::get_val_for_id( const std::string &clause_id, const widget_id &wgt,
                                   bool skip_condition )
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): widget_clause::get_val_for_id lacks WorldRuntime*
    return get_val_for_id( g != nullptr ? &g->runtime() : nullptr, clause_id, wgt, skip_condition );
}

const translation &widget_clause::get_text_for_id( ccb::sim::WorldRuntime *const rt,
        const std::string &clause_id, const widget_id &wgt, bool skip_condition )
{
    static const translation none;
    const widget_clause *wp = widget_clause::get_clause_for_id( rt, clause_id, wgt, INT_MIN,
                              skip_condition );
    return wp == nullptr ? none : wp->text;
}

const translation &widget_clause::get_text_for_id( const std::string &clause_id,
        const widget_id &wgt, bool skip_condition )
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): widget_clause::get_text_for_id lacks WorldRuntime*
    return get_text_for_id( g != nullptr ? &g->runtime() : nullptr, clause_id, wgt, skip_condition );
}

const std::string &widget_clause::get_sym_for_id( ccb::sim::WorldRuntime *const rt,
        const std::string &clause_id, const widget_id &wgt, bool skip_condition )
{
    static const std::string none;
    const widget_clause *wp = widget_clause::get_clause_for_id( rt, clause_id, wgt, INT_MIN,
                              skip_condition );
    return wp == nullptr ? none : wp->sym;
}

const std::string &widget_clause::get_sym_for_id( const std::string &clause_id,
        const widget_id &wgt, bool skip_condition )
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): widget_clause::get_sym_for_id lacks WorldRuntime*
    return get_sym_for_id( g != nullptr ? &g->runtime() : nullptr, clause_id, wgt, skip_condition );
}

nc_color widget_clause::get_color_for_id( ccb::sim::WorldRuntime *const rt,
        const std::string &clause_id, const widget_id &wgt, bool skip_condition )
{
    const widget_clause *wp = widget_clause::get_clause_for_id( rt, clause_id, wgt, INT_MIN,
                              skip_condition );
    return wp == nullptr ? c_white : wp->color;
}

nc_color widget_clause::get_color_for_id( const std::string &clause_id, const widget_id &wgt,
        bool skip_condition )
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): widget_clause::get_color_for_id lacks WorldRuntime*
    return get_color_for_id( g != nullptr ? &g->runtime() : nullptr, clause_id, wgt, skip_condition );
}

void widget_custom_var::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "value", value );

    if( jo.has_array( "range" ) ) {
        JsonArray range = jo.get_array( "range" );
        switch( range.size() ) {
            case 2:
                min.deserialize( range.next_value() );
                norm = std::make_pair( dbl_or_var::part_t( INT_MIN ), dbl_or_var::part_t( INT_MAX ) );
                max.deserialize( range.next_value() );
                break;
            case 3:
                min.deserialize( range.next_value() );
                norm.first.deserialize( range.next_value() );
                norm.second = norm.first;
                max.deserialize( range.next_value() );
                break;
            case 4:
                min.deserialize( range.next_value() );
                norm.first.deserialize( range.next_value() );
                norm.second.deserialize( range.next_value() );
                max.deserialize( range.next_value() );
                break;
            default:
                jo.throw_error( "invalid number of elements in \"range\", must have 2~4" );
                break;
        }
    } else {
        jo.throw_error( "missing mandatory member \"range\"" );
    }
}

void widget_custom_var::set_widget_var_range( const avatar &ava, widget &wgt ) const
{
    const_dialogue d( get_const_talker_for( ava ), nullptr );
    wgt._var_min = static_cast<int>( min.evaluate( d ) );
    wgt._var_max = static_cast<int>( max.evaluate( d ) );
    wgt._var_norm.first = static_cast<int>( norm.first.evaluate( d ) );
    wgt._var_norm.second = static_cast<int>( norm.second.evaluate( d ) );
}

int widget_custom_var::get_var_value( const avatar &ava ) const
{
    const_dialogue d( get_const_talker_for( ava ), nullptr );
    return static_cast<int>( value.evaluate( d ) );
}
