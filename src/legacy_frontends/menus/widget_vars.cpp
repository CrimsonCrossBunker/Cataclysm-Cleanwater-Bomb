#include "domains/systems/widget.h"

#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/widget_internal.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/effect.h"
#include "domains/character/pimpl.h"
#include "domains/character/player_session_state.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/dialogue_tags.h"
#include "domains/game/init.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "game.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/character/char_bionics_ops.h"

using ccb::internal::widget_split::json_flag_W_DYNAMIC_HEIGHT;
using ccb::internal::widget_split::set_height_for_widget;

namespace
{

bool set_body_or_stat_var_range( widget &w, const avatar &ava, const bodypart_id &only_bp )
{
    switch( w._var ) {
        case widget_var::stat_str:
            w._var_norm.first = ava.get_str_base();
            w._var_norm.second = ava.get_str_base();
            w._var_min = w._var_norm.first - 3;
            w._var_max = w._var_norm.first + 3;
            return true;
        case widget_var::stat_dex:
            w._var_norm.first = ava.get_dex_base();
            w._var_norm.second = ava.get_dex_base();
            w._var_min = w._var_norm.first - 3;
            w._var_max = w._var_norm.first + 3;
            return true;
        case widget_var::stat_int:
            w._var_norm.first = ava.get_int_base();
            w._var_norm.second = ava.get_int_base();
            w._var_min = w._var_norm.first - 3;
            w._var_max = w._var_norm.first + 3;
            return true;
        case widget_var::stat_per:
            w._var_norm.first = ava.get_per_base();
            w._var_norm.second = ava.get_per_base();
            w._var_min = w._var_norm.first - 3;
            w._var_max = w._var_norm.first + 3;
            return true;
        case widget_var::bp_hp:
            w._var_min = 0;
            w._var_max = ava.has_part( only_bp, body_part_filter::equivalent ) ?
                         ava.get_part_hp_max( only_bp ) : 0;
            return true;
        case widget_var::bp_encumb:
            w._var_min = 0;
            w._var_max = 100;
            return true;
        case widget_var::bp_warmth:
            w._var_min = 0;
            w._var_max = 10000;
            return true;
        case widget_var::bp_wetness:
            w._var_min = 0;
            w._var_max = 100;
            return true;
        default:
            return false;
    }
}

bool get_misc_var_value( const widget &w, const avatar &ava, const bodypart_id &only_bp,
                         int &value )
{
    switch( w._var ) {
        case widget_var::focus:
            value = ava.get_focus();
            return true;
        case widget_var::speed:
            value = ava.get_speed();
            return true;
        case widget_var::move:
            value = ccb::domains::character::movecounter( ava );
            return true;
        case widget_var::move_remainder:
            value = ava.get_moves();
            return true;
        case widget_var::move_cost:
            value = ccb::domains::character::run_cost( ava, 100 );
            return true;
        case widget_var::pain:
            value = ava.get_perceived_pain();
            return true;
        case widget_var::sleepiness:
            value = ava.get_sleepiness();
            return true;
        case widget_var::health:
            value = ava.get_lifestyle();
            return true;
        case widget_var::daily_health:
            value = ccb::domains::character::get_daily_health( ava );
            return true;
        case widget_var::weariness_level:
            value = ccb::domains::character::weariness_level( ava );
            return true;
        case widget_var::weary_transition_level:
            value = ccb::domains::character::weariness_transition_level( ava );
            return true;
        case widget_var::stat_str:
            value = ava.get_str();
            return true;
        case widget_var::stat_dex:
            value = ava.get_dex();
            return true;
        case widget_var::stat_int:
            value = ava.get_int();
            return true;
        case widget_var::stat_per:
            value = ava.get_per();
            return true;
        case widget_var::sound:
            value = ava.body_state().volume;
            return true;
        case widget_var::bp_encumb:
            value = ava.get_part_encumbrance( only_bp );
            return true;
        case widget_var::cardio_fit:
            value = ccb::domains::character::get_cardiofit( ava );
            return true;
        case widget_var::cardio_acc:
            value = ccb::domains::character::get_cardio_acc( ava );
            return true;
        case widget_var::carry_weight:
            value = ( 100 * ava.weight_carried() ) / ava.weight_capacity();
            return true;
        default:
            return false;
    }
}

} // namespace

void widget::set_default_var_range( const avatar &ava )
{
    _var_min = INT_MIN;
    _var_max = INT_MAX;
    _var_norm = std::make_pair( INT_MIN, INT_MAX );

    if( set_body_or_stat_var_range( *this, ava, only_bp() ) ) {
        return;
    }

    switch( _var ) {
        case widget_var::cardio_acc:
            break;
        case widget_var::cardio_fit:
            _var_min = 0;
            _var_max = 3 * ccb::domains::character::base_bmr( ava ) * ava.enchantment_cache->modify_value(
                           enchant_vals::mod::CARDIO_MULTIPLIER, 1 );
            break;
        case widget_var::carry_weight:
            _var_min = 0;
            _var_max = 120;
            break;
        case widget_var::sleepiness:
            _var_min = 0;
            _var_max = 1000;
            break;
        case widget_var::focus:
            _var_min = 0;
            _var_max = 200;
            _var_norm = std::make_pair( 90, 110 );
            break;
        case widget_var::health:
            _var_min = -200;
            _var_max = 200;
            _var_norm = std::make_pair( -10, 10 );
            break;
        case widget_var::daily_health:
            _var_min = -200;
            _var_max = 200;
            break;
        case widget_var::mana:
            _var_min = 0;
            _var_max = ava.progression().magic->max_mana( ava );
            break;
        case widget_var::max_mana:
            _var_min = 0;
            _var_max = 2 * ava.progression().magic->max_mana( ava );
            break;
        case widget_var::power_percentage:
            _var_min = 0;
            _var_max = 100;
            break;
        case widget_var::log_power_balance:
            _var_min = 0;
            _var_max = 1200;
            _var_norm = std::make_pair( 600, 600 );
            break;
        case widget_var::mood:
            break;
        case widget_var::morale_level:
            _var_min = -100;
            _var_max = 100;
            _var_norm = std::make_pair( -10, 10 );
            break;
        case widget_var::move:
            _var_min = 0;
            _var_max = 1000;
            break;
        case widget_var::move_remainder:
            _var_min = 0;
            _var_max = 9999;
            break;
        case widget_var::move_cost:
            _var_min = 0;
            _var_max = 300;
            _var_norm = std::make_pair( 100, 100 );
            break;
        case widget_var::oxygen:
            _var_min = 0;
            _var_max = ccb::domains::character::get_oxygen_max( ava );
            _var_norm = std::make_pair( ccb::domains::character::get_oxygen_max( ava ),
                                        ccb::domains::character::get_oxygen_max( ava ) );
            break;
        case widget_var::pain:
            _var_min = 0;
            _var_max = 80;
            _var_norm = std::make_pair( 0, 0 );
            break;
        case widget_var::sound:
            _var_min = 0;
            _var_max = 200;
            _var_norm = std::make_pair( 0, 5 );
            break;
        case widget_var::speed:
            _var_min = 0;
            _var_max = 200;
            _var_norm.first = ava.get_speed_base();
            _var_norm.second = ava.get_speed_base();
            break;
        case widget_var::stamina:
            _var_min = 0;
            _var_max = ava.get_stamina_max();
            break;
        case widget_var::weariness_level:
            _var_min = 0;
            _var_max = 10;
            break;
        case widget_var::weary_transition_level:
            _var_min = 0;
            _var_max = ccb::domains::character::weary_threshold( ava );
            break;
        case widget_var::custom:
            if( platform_custom_range ) {
                platform_custom_range( ava, *this );
            } else {
                _custom_var.set_widget_var_range( ava, *this );
            }
            break;
        default:
            break;
    }
}

int widget::get_var_value( const avatar &ava ) const
{
    int value = 0;
    if( get_misc_var_value( *this, ava, only_bp(), value ) ) {
        return value;
    }

    switch( _var ) {
        case widget_var::stamina:
            value = ava.get_stamina();
            break;
        case widget_var::mana:
            value = ava.progression().magic->available_mana();
            break;
        case widget_var::max_mana:
            value = ava.progression().magic->max_mana( ava );
            break;
        case widget_var::oxygen:
            value = ava.metabolism().oxygen;
            break;
        case widget_var::power_percentage:
            value = ccb::domains::character::has_max_power( ava ) ? ( 100 * ava.get_power_level().value() ) /
                    ava.get_max_power_level().value() : 0;
            break;
        case widget_var::log_power_balance: {
            const int power_bal = ccb::domains::character::power_balance( ava ).value();
            const int value_abs = std::abs( power_bal );
            if( value_abs < 500 ) {
                value = 0;
            } else {
                const int sign = power_bal > 0 ? 1 : -1;
                value = ( sign * 100.0 * std::log10( value_abs / 500.0 ) );
            }
            value += 600;
            break;
        }
        case widget_var::morale_level:
            value = ava.get_morale_level();
            break;
        case widget_var::bp_hp:
            value = ava.has_part( only_bp(), body_part_filter::equivalent ) ?
                    ava.get_part_hp_cur( only_bp() ) : 0;
            break;
        case widget_var::bp_warmth:
            value = ava.has_part( only_bp(), body_part_filter::equivalent ) ?
                    units::to_legacy_bodypart_temp( ava.get_part_temp_cur( only_bp() ) ) : 0;
            break;
        case widget_var::bp_wetness:
            value = ava.has_part( only_bp(), body_part_filter::equivalent ) ?
                    ava.get_part_wetness( only_bp() ) : 0;
            break;
        case widget_var::custom:
            value = platform_custom_value ?
                    platform_custom_value( ava ) : _custom_var.get_var_value( ava );
            break;
        case widget_var::mood:
        default:
            value = 0;
            break;
    }
    return value;
}

std::string widget::color_value_string( int value, int width_max )
{
    std::string val_string = value_string( value, width_max );
    const nc_color cur_color = value_color( value );
    if( cur_color == c_unset ) {
        return val_string;
    } else {
        return colorize( val_string, cur_color );
    }
}

std::string widget::value_string( int value, int width_max )
{
    std::string ret;
    const int w = _width > 0 ? _width : width_max;
    if( _style == "graph" ) {
        ret += graph( value );
    } else if( _style == "text" ) {
        ret += text( !_clauses.empty(), w );
    } else if( _style == "symbol" ) {
        ret += sym( !_clauses.empty() );
    } else if( _style == "legend" ) {
        ret += sym_text( !_clauses.empty(), w );
    } else if( _style == "number" ) {
        ret += number( value, !_clauses.empty() );
    } else {
        ret += "???";
    }
    return ret;
}

nc_color widget::value_color( int value )
{
    if( _colors.empty() ) {
        return c_unset;
    }
    const int color_max = _colors.size() - 1;
    const bool min_max_defined = INT_MIN < _var_min && _var_max < INT_MAX;
    const bool normal_defined = INT_MIN < _var_norm.first && _var_norm.second < INT_MAX;
    const int var_range = _var_max - _var_min;

    if( var_range > 0 && !_breaks.empty() ) {
        const int value_offset = ( 100 * ( value - _var_min ) ) / var_range;
        for( int i = 0; i < color_max; i++ ) {
            if( value_offset < _breaks[i] ) {
                return _colors[i];
            }
        }
        return _colors[color_max];
    }

    const int value_offset = std::max( value - _var_min, 0 );

    if( min_max_defined && var_range > 0 ) {
        if( normal_defined && _var_norm.first <= value && value <= _var_norm.second ) {
            return c_white;
        } else if( value <= _var_min ) {
            return _colors.front();
        } else if( value >= _var_max ) {
            return _colors.back();
        } else {
            const double scale = static_cast<double>( value_offset ) / var_range;
            const int color_index = std::floor( scale * color_max + 0.5 );
            return _colors[color_index];
        }
    }
    if( value < 0 ) {
        return _colors[0];
    } else if( value <= color_max ) {
        return _colors[value];
    } else {
        return _colors.back();
    }
}

std::string widget::number( int value, bool from_condition ) const
{
    return from_condition ? number_cond() : string_format( "%d", value );
}

std::string widget::text( bool from_condition, int width )
{
    if( from_condition ) {
        return text_cond( false, width );
    }
    return _string.translated();
}

std::string widget::sym( bool from_condition )
{
    return from_condition ? sym_cond() : text( from_condition, 0 );
}

std::string widget::sym_text( bool from_condition, int width )
{
    if( from_condition ) {
        return sym_text_cond( true, width );
    }
    return _string.translated();
}

std::vector<string_id<widget>> widget::widgets( bool from_condition )
{
    if( from_condition ) {
        return widgets_cond();
    }
    return _widgets;
}

std::vector<widget_id> widget::all_layout_children() const
{
    std::vector<widget_id> result = _widgets;
    std::unordered_map<std::string, int> result_counts;
    std::unordered_map<std::string, int> maximum_counts;
    std::vector<widget_id> conditional_order;
    std::set<widget_id> known_conditional;
    for( const widget_id &child : result ) {
        const int count = ++result_counts[child.str()];
        maximum_counts[child.str()] = std::max( maximum_counts[child.str()], count );
    }
    const auto include_branch = [&]( const std::vector<widget_id> &branch ) {
        std::unordered_map<std::string, int> branch_counts;
        for( const widget_id &child : branch ) {
            const int count = ++branch_counts[child.str()];
            maximum_counts[child.str()] = std::max( maximum_counts[child.str()], count );
            if( known_conditional.insert( child ).second ) {
                conditional_order.push_back( child );
            }
        }
    };
    for( const widget_clause &clause : _clauses ) {
        include_branch( clause.widgets );
    }
    include_branch( _default_clause.widgets );
    for( const widget_id &child : conditional_order ) {
        while( result_counts[child.str()] < maximum_counts[child.str()] ) {
            result.push_back( child );
            ++result_counts[child.str()];
        }
    }
    return result;
}

std::string widget::number_cond( enumeration_conjunction join_type ) const
{
    std::vector<const widget_clause *> wplist = get_clauses();
    if( wplist.empty() ) {
        std::string txt = string_format( "%d", _default_clause.value );
        return _default_clause.value == INT_MIN ? "" :
               _default_clause.color == c_unset ? txt : colorize( txt, _default_clause.color );
    }
    return enumerate_as_string( wplist.begin(), wplist.end(), []( const widget_clause * wp ) {
        std::string txt = string_format( "%d", wp->value );
        return wp->color == c_unset ? txt : colorize( txt, wp->color );
    }, join_type );
}

std::string widget::text_cond( bool no_join, int width )
{
    std::vector<const widget_clause *> wplist = get_clauses();
    if( wplist.empty() ) {
        std::string txt = _default_clause.text.translated();
        return txt.empty() ? "" : _default_clause.color == c_unset ? txt : colorize( txt,
                _default_clause.color );
    }
    std::vector<std::string> strings;
    strings.reserve( wplist.size() );
    for( const widget_clause *wp : wplist ) {
        std::string txt = wp->text.translated();
        if( wp->should_parse_tags ) {
            parse_tags( txt, get_player_character(), get_player_character() );
        }
        txt = wp->color == c_unset ? txt : colorize( txt, wp->color );
        strings.emplace_back( txt );
    }
    int h = 0;
    std::string ret = format_widget_multiline( strings, _height_max, width, h, !no_join );
    if( has_flag( json_flag_W_DYNAMIC_HEIGHT ) ) {
        _height = h;
        set_height_for_widget( id, h );
    }
    return ret;
}

std::string widget::sym_cond( bool no_join, enumeration_conjunction join_type ) const
{
    std::vector<const widget_clause *> wplist = get_clauses();
    if( wplist.empty() ) {
        std::string txt = _default_clause.sym;
        return txt.empty() ? "" : _default_clause.color == c_unset ? txt : colorize( txt,
                _default_clause.color );
    }
    if( no_join ) {
        std::string ret;
        for( const widget_clause *wp : wplist ) {
            ret += wp->color == c_unset ? wp->sym : colorize( wp->sym, wp->color );
        }
        return ret;
    }
    return enumerate_as_string( wplist.begin(), wplist.end(), []( const widget_clause * wp ) {
        return wp->color == c_unset ? wp->sym : colorize( wp->sym, wp->color );
    }, join_type );
}

std::string widget::sym_text_cond( bool no_join, int width )
{
    std::vector<const widget_clause *> wplist = get_clauses();
    if( wplist.empty() ) {
        std::string txt = _default_clause.sym;
        txt += ( txt.empty() ? "" : " " ) + _default_clause.text.translated();
        return txt.empty() ? "" : _default_clause.color == c_unset ? txt : colorize( txt,
                _default_clause.color );
    }
    std::vector<std::string> strings;
    strings.reserve( wplist.size() );
    for( const widget_clause *wp : wplist ) {
        std::string s = wp->color == c_unset ? wp->sym : colorize( wp->sym, wp->color );
        std::string txt_str = wp->text.translated();
        if( wp->should_parse_tags ) {
            parse_tags( txt_str, get_player_character(), get_player_character() );
        }
        strings.emplace_back( string_format( "%s %s", s, txt_str ) );
    }
    int h = 0;
    std::string ret = format_widget_multiline( strings, _height_max, width, h, !no_join );
    if( has_flag( json_flag_W_DYNAMIC_HEIGHT ) ) {
        _height = h;
        set_height_for_widget( id, h );
    }
    return ret;
}

std::vector<string_id<widget>> widget::widgets_cond()
{
    std::vector<const widget_clause *> wplist = get_clauses();
    if( wplist.empty() ) {
        return _default_clause.widgets;
    }
    std::vector<string_id<widget>> widgets;
    for( const widget_clause *wp : wplist ) {
        widgets.insert( widgets.end(), wp->widgets.begin(), wp->widgets.end() );
    }
    return widgets;
}

const widget_clause *widget::get_clause( const std::string &clause_id ) const
{
    for( const widget_clause &wp : _clauses ) {
        if( !clause_id.empty() && clause_id != wp.id ) {
            continue;
        }
        if( wp.meets_condition( g != nullptr ? &g->runtime() : nullptr, only_bp() ) ) {
            return &wp;
        }
    }
    return nullptr;
}

std::vector<const widget_clause *> widget::get_clauses() const
{
    std::vector<const widget_clause *> ret;
    for( const widget_clause &wp : _clauses ) {
        if( wp.meets_condition( g != nullptr ? &g->runtime() : nullptr, _bps ) ) {
            ret.emplace_back( &wp );
        }
    }
    return ret;
}

std::string widget::graph( int value ) const
{
    int depth = utf8_width( _symbols ) - 1;
    const int w = _arrange == "rows" ? _height : _width;
    int max_graph_val = w * depth;
    if( _var_max > 0 && _var_max != max_graph_val ) {
        value = max_graph_val * value / _var_max;
    }

    if( value < 0 ) {
        value = 0;
    }
    if( value > max_graph_val ) {
        value = max_graph_val;
    }

    int quot;
    int rem;

    const std::u32string syms = utf8_to_utf32( _symbols );
    std::u32string ret;
    if( _fill == "bucket" ) {
        quot = value / depth;
        rem = value % depth;
        ret += std::u32string( quot, syms.back() );
        if( w > quot ) {
            ret += syms[rem];
            if( w > quot + 1 ) {
                ret += std::u32string( w - quot - 1, syms[0] );
            }
        }
    } else if( _fill == "pool" ) {
        quot = value / w;
        rem = value % w;
        if( rem > 0 ) {
            ret += std::u32string( rem, syms[quot + 1] );
            if( w > rem ) {
                ret += std::u32string( w - rem, syms[quot] );
            }
        } else {
            ret += std::u32string( w, syms[quot] );
        }
    } else {
        debugmsg( "Unknown widget fill type %s", _fill );
        return "";
    }

    if( _arrange == "rows" ) {
        std::u32string temp = ret;
        ret.clear();
        for( int i = temp.size() - 1; i >= 0; i-- ) {
            ret += temp[i];
            if( i > 0 ) {
                ret += '\n';
            }
        }
    }

    return utf32_to_utf8( ret );
}
