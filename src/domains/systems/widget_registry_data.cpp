#include "domains/systems/widget.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/player_session_state.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/map_query_ops.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/wound.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"

namespace ccb::internal::widget_split
{
void clear_staged_widget_conditions();
} // namespace ccb::internal::widget_split

namespace
{

const flag_id json_flag_W_LABEL_NONE( "W_LABEL_NONE" );
const std::string default_separator = ": ";

generic_factory<widget> widget_factory( "widgets" );
std::map<widget_id, std::vector<bodypart_str_id>> deferred_widget_bps;
static const trait_id trait_PER_SLIME( "PER_SLIME" );

namespace
{
const ccb::sim::WorldRuntime *widget_runtime( const const_dialogue *d )
{
    if( d == nullptr ) {
        return nullptr;
    }
    if( d->world() != nullptr ) {
        return d->world();
    }
    if( d->has_actor( false ) ) {
        const Creature *const c = d->const_actor( false )->get_const_creature();
        if( c != nullptr && c->world() != nullptr ) {
            return c->world();
        }
    }
    return nullptr;
}
} // namespace

} // namespace

generic_factory<widget> &ccb::domains::registries::widget_registry()
{
    return widget_factory;
}

template<>
const widget &string_id<widget>::obj() const
{
    return widget_factory.obj( *this );
}

template<>
bool string_id<widget>::is_valid() const
{
    return widget_factory.is_valid( *this );
}

void widget::load_widget( const JsonObject &jo, const std::string &src )
{
    widget_factory.load( jo, src );
}

void widget::reset()
{
    widget_factory.reset();
    ccb::internal::widget_split::clear_staged_widget_conditions();
    deferred_widget_bps.clear();
}

const std::vector<widget> &widget::get_all()
{
    return widget_factory.get_all();
}

const widget_id &widget::getId() const
{
    return id;
}

namespace
{

void load_widget_bodyparts( const JsonObject &jo, const widget_id &id, std::set<bodypart_id> &bps )
{
    if( jo.has_string( "copy-from" ) && !jo.has_string( "bodypart" ) &&
        !jo.has_array( "bodyparts" ) ) {
        const widget_id parent_id( jo.get_string( "copy-from" ) );
        if( parent_id != id ) {
            const auto parent_it = deferred_widget_bps.find( parent_id );
            if( parent_it != deferred_widget_bps.end() ) {
                deferred_widget_bps[id] = parent_it->second;
            } else {
                deferred_widget_bps.erase( id );
            }
        }
    } else if( !jo.has_string( "copy-from" ) && !jo.has_string( "bodypart" ) &&
               !jo.has_array( "bodyparts" ) ) {
        deferred_widget_bps.erase( id );
    }

    if( jo.has_string( "bodypart" ) ) {
        bps.clear();
        const bodypart_str_id bp_str( jo.get_string( "bodypart" ) );
        if( bp_str.is_valid() ) {
            deferred_widget_bps.erase( id );
            bps.emplace( bp_str.id() );
        } else {
            deferred_widget_bps[id] = { bp_str };
        }
    }

    if( jo.has_array( "bodyparts" ) ) {
        bps.clear();
        std::vector<bodypart_str_id> raw_bps;
        bool all_valid = true;
        for( const JsonValue val : jo.get_array( "bodyparts" ) ) {
            if( !val.test_string() ) {
                jo.throw_error_at( "bodyparts", "Invalid string value in bodyparts array" );
                continue;
            }
            const bodypart_str_id bp_str( val.get_string() );
            all_valid = all_valid && bp_str.is_valid();
            raw_bps.push_back( bp_str );
        }
        if( all_valid ) {
            deferred_widget_bps.erase( id );
            for( const bodypart_str_id &bp_str : raw_bps ) {
                bps.emplace( bp_str.id() );
            }
        } else {
            deferred_widget_bps[id] = std::move( raw_bps );
        }
    }
}

void load_widget_colors( const JsonObject &jo, std::vector<nc_color> &colors,
                         std::vector<int> &breaks )
{
    if( !jo.has_array( "colors" ) ) {
        return;
    }
    colors.clear();
    breaks.clear();
    for( const std::string color_name : jo.get_array( "colors" ) ) {
        colors.emplace_back( get_all_colors().name_to_color( color_name ) );
    }
    if( jo.has_array( "breaks" ) ) {
        for( const int value : jo.get_array( "breaks" ) ) {
            breaks.emplace_back( value );
        }
        if( breaks.size() != colors.size() - 1 ) {
            debugmsg( "Widget property 'breaks' must have one element less than 'colors'" );
        }
    }
}

} // namespace

void widget::load( const JsonObject &jo, const std::string_view source )
{
    optional( jo, was_loaded, "width", _width, 0 );
    optional( jo, was_loaded, "height", _height_max, 1 );
    optional( jo, was_loaded, "symbols", _symbols, "-" );
    optional( jo, was_loaded, "fill", _fill, "bucket" );
    optional( jo, was_loaded, "label", _label, translation() );
    optional( jo, was_loaded, "description", _description, "" );
    optional( jo, was_loaded, "style", _style, "number" );
    optional( jo, was_loaded, "arrange", _arrange, "columns" );
    optional( jo, was_loaded, "body_graph", _body_graph, "full_body_widget" );
    optional( jo, was_loaded, "direction", _direction, cardinal_direction::num_cardinal_directions );
    optional( jo, was_loaded, "text_align", _text_align, widget_alignment::LEFT );
    optional( jo, was_loaded, "label_align", _label_align, widget_alignment::LEFT );
    optional( jo, was_loaded, "pad_labels", _pad_labels, _style != "layout" || _arrange == "rows" );
    optional( jo, was_loaded, "flags", _flags );

    if( _style == "sidebar" ) {
        mandatory( jo, was_loaded, "separator", _separator );
        mandatory( jo, was_loaded, "padding", _padding );
        explicit_separator = true;
        explicit_padding = true;
    } else {
        explicit_separator = jo.has_string( "separator" );
        explicit_padding = jo.has_number( "padding" );
        optional( jo, was_loaded, "separator", _separator, default_separator );
        optional( jo, was_loaded, "padding", _padding, 2 );
    }
    _height = _height_max;
    _label_width = _label.empty() ||
                   has_flag( json_flag_W_LABEL_NONE ) ? 0 : utf8_width( _label.translated() );

    if( jo.has_string( "var" ) ) {
        _var = io::string_to_enum<widget_var>( jo.get_string( "var" ) );
    }

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    if( const auto custom = jo.get_member_opt( "//ccb_lua_widget_custom" ) ) {
        if( custom->has_source_file() || _var != widget_var::custom ) {
            custom->throw_error( "widget custom callbacks require an ordered custom widget" );
        }
        set_platform_custom_handler( std::string( source ), custom->get_string() );
    }
#endif
    if( _var == widget_var::custom && ( !platform_custom_value || jo.has_member( "custom_var" ) ) ) {
        mandatory( jo, was_loaded, "custom_var", _custom_var );
        platform_custom_value = {};
        platform_custom_range = {};
    }

    load_widget_bodyparts( jo, id, _bps );
    load_widget_colors( jo, _colors, _breaks );

    if( jo.has_array( "clauses" ) ) {
        _clauses.clear();
        for( JsonObject jobj : jo.get_array( "clauses" ) ) {
            widget_clause phs;
            phs.load( jobj, source, id );
            _clauses.emplace_back( phs );
        }
    }

    if( jo.has_object( "default_clause" ) ) {
        _default_clause.load( jo.get_object( "default_clause" ), source, id );
    }
    if( _style == "text" && _clauses.empty() && _var == widget_var::last ) {
        mandatory( jo, was_loaded, "string", _string );
    } else {
        optional( jo, was_loaded, "string", _string );
    }
    const string_id_reader<::widget> read_children;
    child_list_edit edit;
    edit.source = source;
    edit.replace = jo.has_member( "widgets" );
    const bool inherits_own_list = was_loaded && jo.get_string( "copy-from", "" ) == id.str();
    if( !inherits_own_list ) {
        child_list_edits.clear();
    }
    if( inherits_own_list && !edit.replace ) {
        for( const auto &[member, output] : {
                 std::pair{ "extend", &edit.append },
                 std::pair{ "delete", &edit.remove }
             } ) {
            if( jo.has_object( member ) ) {
                JsonObject edits = jo.get_object( member );
                edits.allow_omitted_members();
                read_children.insert_values_from( edits, "widgets", *output );
            }
        }
    }
    optional( jo, was_loaded, "widgets", _widgets, read_children );
    if( edit.replace || !inherits_own_list ) {
        edit.replace = true;
        edit.append = _widgets;
    }
    if( edit.replace || !edit.append.empty() || !edit.remove.empty() ) {
        child_list_edits.push_back( std::move( edit ) );
    }
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
namespace
{

widget::reading make_no_arg_widget_reading( const std::string &name )
{
    using actor_getter = int ( const_talker::* )() const;
    static const std::map<std::string, actor_getter> attributes = {
        { "activity_level", &const_talker::get_activity_level },
        { "bmi_permil", &const_talker::get_bmi_permil },
        { "fine_detail_vision_mod", &const_talker::get_fine_detail_vision_mod },
        { "health", &const_talker::get_health },
        { "instant_thirst", &const_talker::get_instant_thirst },
        { "mana_max", &const_talker::mana_max },
        { "pain", &const_talker::pain_cur },
        { "sleepiness", &const_talker::get_sleepiness },
        { "thirst", &const_talker::get_thirst },
    };
    if( const auto it = attributes.find( name ); it != attributes.end() ) {
        return [get = it->second]( const const_dialogue & d ) {
            return ( d.const_actor( false )->*get )();
        };
    }
    if( name == "moon_phase" ) {
        return []( const const_dialogue & d ) {
            const ccb::sim::WorldRuntime *const wr = widget_runtime( &d );
            return static_cast<int>( get_moon_phase( wr, calendar::now( wr ) ) );
        };
    }
    if( name == "bodypart_health" ) {
        return []( const const_dialogue & d ) {
            return d.const_actor( false )->get_cur_hp( bodypart_id( d.reason ) );
        };
    }
    if( name == "oxygen_not_full" ) {
        return []( const const_dialogue & d ) {
            const const_talker *actor = d.const_actor( false );
            return actor->get_oxygen() != actor->get_oxygen_max();
        };
    }
    if( name == "has_bionics" ) {
        return []( const const_dialogue & d ) {
            const const_talker *actor = d.const_actor( false );
            return actor->num_bionics() > 0 || actor->has_max_power();
        };
    }
    if( name == "controlling_vehicle" ) {
        return []( const const_dialogue & d ) {
            const const_talker *actor = d.const_actor( false );
            const ccb::sim::WorldRuntime *const rt = widget_runtime( &d );
            if( rt == nullptr || rt->active_map_context() == nullptr ) {
                return false;
            }
            const map &here = rt->current_map();
            const optional_vpart_position vp = ccb::domains::maps::veh_at( here, actor->pos_bub( here ) );
            return vp && actor->is_in_control_of( vp->vehicle() );
        };
    }
    if( name == "body_temp" ) {
        return []( const const_dialogue & d ) {
            return units::to_legacy_bodypart_temp( d.const_actor( false )->get_body_temp() );
        };
    }
    if( name == "body_temp_delta" ) {
        return []( const const_dialogue & d ) {
            return units::to_legacy_bodypart_temp_delta(
                       d.const_actor( false )->get_body_temp_delta() );
        };
    }
    if( name == "power_max" ) {
        return []( const const_dialogue & d ) {
            return static_cast<double>( d.const_actor( false )->power_max().value() );
        };
    }
    if( name == "power_percentage" ) {
        return []( const const_dialogue & d ) {
            const const_talker *actor = d.const_actor( false );
            const units::energy::value_type max_power = actor->power_max().value();
            return max_power == 0 ? 0.0 :
                   static_cast<double>( actor->power_cur().value() * 100.0L / max_power );
        };
    }
    throw std::invalid_argument( "unknown widget reading or incorrect argument for '" + name + "'" );
}

widget::reading make_arg_widget_reading( const std::string &name, const std::string &argument )
{
    if( name == "global_variable" || name == "character_variable" ) {
        return [var = var_info( name == "global_variable" ? var_type::global : var_type::u, argument )](
        const const_dialogue & d ) {
            const diag_value *value = maybe_read_var_value( var, d );
            return value ? value->dbl( d ) : 0.0;
        };
    }
    if( name == "effect_intensity" || name == "bodypart_effect_intensity" ) {
        return [id = efftype_id( argument ), use_part = name == "bodypart_effect_intensity"](
        const const_dialogue & d ) {
            const bodypart_id bp = use_part && !d.reason.empty() ? bodypart_id( d.reason ) :
                                   bodypart_str_id::NULL_ID().id();
            const effect value = d.const_actor( false )->get_effect( id, bp );
            return value.is_null() ? -1 : value.get_intensity();
        };
    }
    if( name == "bodypart_wound_count" ) {
        return [id = wound_type_id( argument )]( const const_dialogue & d ) {
            const Character *const character = d.const_actor( false )->get_const_character();
            const diag_value *const bp_val = d.maybe_get_value( "widget_bodypart" );
            if( character == nullptr || bp_val == nullptr ) {
                return 0;
            }
            const auto &body = character->get_body();
            const auto found = body.find( bodypart_str_id( bp_val->str( d ) ) );
            if( found == body.end() ) {
                return 0;
            }
            const auto &wounds = found->second.get_wounds();
            return static_cast<int>( std::count_if( wounds.begin(), wounds.end(),
            [&id]( const wound & injury ) {
                return injury.type == id;
            } ) );
        };
    }
    if( name == "vitamin" ) {
        return [id = vitamin_id( argument )]( const const_dialogue & d ) {
            const ccb::sim::WorldRuntime *const rt = widget_runtime( &d );
            const Character *const u = ( rt != nullptr && rt->primary_avatar() != nullptr ) ?
                                       static_cast<const Character *>( rt->primary_avatar() ) :
                                       d.const_actor( false )->get_const_character();
            return u != nullptr ? u->vitamin_get( id ) : 0;
        };
    }
    if( name == "spell_level" ) {
        return [id = spell_id( argument )]( const const_dialogue & d ) {
            return d.const_actor( false )->get_spell_level( id );
        };
    }
    if( name == "item_radiation" ) {
        return [id = flag_id( argument )]( const const_dialogue & d ) {
            return d.const_actor( false )->item_rads( id, aggregate_type::MIN );
        };
    }
    if( name == "movement_mode" ) {
        return [id = move_mode_id( argument )]( const const_dialogue & d ) {
            return d.const_actor( false )->get_move_mode() == id;
        };
    }
    if( name == "safe_mode_trigger" || name == "visible_monsters" ) {
        const auto direction = static_cast<std::size_t>( io::string_to_enum<cardinal_direction>
                               ( argument ) );
        if( name == "safe_mode_trigger" &&
            direction >= static_cast<std::size_t>( cardinal_direction::LOCAL ) ) {
            throw std::invalid_argument( "safe mode triggers require a compass direction" );
        }
        return [direction, danger = name == "safe_mode_trigger"]( const const_dialogue & d ) {
            const ccb::sim::WorldRuntime *const rt = widget_runtime( &d );
            const Character *const u = rt != nullptr ? rt->primary_avatar() : nullptr;
            if( u == nullptr || !ccb::domains::character::has_player_session( *u ) ) {
                return false;
            }
            const auto &visible = ccb::domains::character::get_mon_visible( *u );
            return danger ? visible.dangerous[direction] : !visible.unique_mons[direction].empty();
        };
    }
    if( name == "wielded_flag" ) {
        return [id = flag_id( argument )]( const const_dialogue & d ) {
            return d.const_actor( false )->wielded_with_flag( id );
        };
    }
    if( name == "worn_flag" ) {
        return [id = flag_id( argument )]( const const_dialogue & d ) {
            const bodypart_str_id bp( d.reason );
            return d.const_actor( false )->worn_with_flag( id,
                    bp.is_valid() ? bp.id() : bodypart_str_id::NULL_ID().id() );
        };
    }
    if( name == "terrain_type" ) {
        return [terrain = argument]( const const_dialogue & d ) {
            const ccb::sim::WorldRuntime *const rt = widget_runtime( &d );
            overmapbuffer *omb = rt != nullptr ? rt->overmaps() : nullptr;
            if( omb == nullptr ) {
                return false;
            }
            return oter_no_dir_or_connections( omb->ter( d.const_actor( false )->pos_abs_omt() ) ) ==
                   terrain;
        };
    }
    throw std::invalid_argument( "unknown widget reading or incorrect argument for '" + name + "'" );
}

} // namespace

widget::reading widget::make_reading( const std::string &name,
                                      const std::optional<std::string> &argument )
{
    if( !argument ) {
        return make_no_arg_widget_reading( name );
    }
    return make_arg_widget_reading( name, *argument );
}

void widget::set_platform_custom_handler( const std::string &owner, const std::string &handler )
{
    const auto read = [owner, name = id.str(), handler]( const Character & subject ) {
        return ccb::sim::scripting::domain_script_port( subject.world() ).invoke_widget_custom_handler(
                   owner, name, handler, subject );
    };
    platform_custom_value = [read]( const Character & subject ) {
        const auto result = read( subject );
        return result ? result->value : 0;
    };
    platform_custom_range = [read]( const Character & subject, widget & target ) {
        if( const auto result = read( subject ) ) {
            target._var_min = result->minimum;
            target._var_norm = { result->normal_minimum, result->normal_maximum };
            target._var_max = result->maximum;
        }
    };
}
#endif

void widget::append_sidebar_children( const std::string &source,
                                      const std::vector<widget_id> &children )
{
    child_list_edits.push_back( { source, false, children, {} } );
    const DynamicDataLoader &loader = DynamicDataLoader::get_instance();
    std::stable_sort( child_list_edits.begin(), child_list_edits.end(), [&loader](
    const child_list_edit & a, const child_list_edit & b ) {
        return loader.source_load_order( a.source ) < loader.source_load_order( b.source );
    } );

    _widgets.clear();
    for( const child_list_edit &edit : child_list_edits ) {
        if( edit.replace ) {
            _widgets.clear();
        }
        _widgets.insert( _widgets.end(), edit.append.begin(), edit.append.end() );
        for( const widget_id &child : edit.remove ) {
            const auto found = std::find( _widgets.begin(), _widgets.end(), child );
            if( found != _widgets.end() ) {
                _widgets.erase( found );
            }
        }
    }
}

int widget::finalize_label_width_recursive( const widget_id &id )
{
    widget *w = nullptr;
    for( const widget &wgt : widget::get_all() ) {
        if( wgt.getId() == id ) {
            w = const_cast<widget *>( &wgt );
            break;
        }
    }
    if( w == nullptr ) {
        return 0;
    } else if( w->_widgets.empty() ) {
        return w->_label.empty() || w->has_flag( json_flag_W_LABEL_NONE ) ||
               !w->_pad_labels ? 0 : w->_label_width;
    }

    int width = 0;
    for( const widget_id &wid : w->_widgets ) {
        const int tmpw = widget::finalize_label_width_recursive( wid );
        if( tmpw > width ) {
            width = tmpw;
        }
    }

    if( w->_pad_labels ) {
        w->_label_width = width;
    } else {
        w->_label_width = 0;
    }
    return w->_label_width;
}

void widget::finalize_inherited_fields_recursive( const widget_id &id,
        const std::string &label_separator, const int col_padding )
{
    widget *w = nullptr;
    for( const widget &wgt : widget::get_all() ) {
        if( wgt.getId() == id ) {
            w = const_cast<widget *>( &wgt );
            break;
        }
    }
    if( w == nullptr ) {
        return;
    }
    if( !w->explicit_separator ) {
        w->_separator = label_separator;
    }
    if( !w->explicit_padding ) {
        w->_padding = col_padding;
    }

    for( const widget_id &wid : w->_widgets ) {
        widget::finalize_inherited_fields_recursive( wid,
                w->explicit_separator ? w->_separator : label_separator,
                w->explicit_padding ? w->_padding : col_padding );
    }

    for( const widget_clause &clause : w->_clauses ) {
        for( const widget_id &wid : clause.widgets ) {
            widget::finalize_inherited_fields_recursive( wid,
                    w->explicit_separator ? w->_separator : label_separator,
                    w->explicit_padding ? w->_padding : col_padding );
        }
    }
}

void widget::finalize_all()
{
    widget_factory.finalize();
    deferred_widget_bps.clear();
    ccb::internal::widget_split::clear_staged_widget_conditions();
}

// NOLINTNEXTLINE(readability-make-member-function-const)
void widget::finalize()
{
    const auto pending_it = deferred_widget_bps.find( id );
    if( pending_it != deferred_widget_bps.end() ) {
        _bps.clear();
        for( const bodypart_str_id &bp_str : pending_it->second ) {
            _bps.emplace( bp_str.id() );
        }
        deferred_widget_bps.erase( pending_it );
    }
    if( _style == "sidebar" ) {
        widget::finalize_inherited_fields_recursive( getId(), _separator, _padding );
        widget::finalize_label_width_recursive( getId() );
    }
}

const bodypart_id &widget::only_bp() const
{
    static const bodypart_id bp_null = bodypart_str_id::NULL_ID();
    return _bps.empty() ? bp_null : *_bps.begin();
}

bool widget::has_flag( const flag_id &flag ) const
{
    return _flags.count( flag ) != 0;
}

bool widget::has_flag( const std::string &flag ) const
{
    return has_flag( flag_id( flag ) );
}
