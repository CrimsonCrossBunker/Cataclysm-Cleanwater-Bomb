#include "domains/crafting/requirements.h"

#include "domains/crafting/crafting.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <exception>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stack>
#include <unordered_map>
#include <unordered_set>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/requirements_split_internal.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_menu.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/inventory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/output_text.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

static const quality_id qual_BOIL( "BOIL" );

static bool a_satisfies_b( const quality_requirement &a, const quality_requirement &b );
static bool a_satisfies_b( const std::vector<quality_requirement> &a,
                           const std::vector<quality_requirement> &b );

int quality_for_crafter( const item &it, const quality_id &qual, const Character *who,
                         const bool strict_boiling )
{
    // Matches item::get_quality_nonrecursive: BOIL counts only while empty.
    if( strict_boiling && qual == qual_BOIL && !ccb::domains::items::empty_container( it ) ) {
        return INT_MIN;
    }

    int result = INT_MIN;
    const auto qit = it.type->qualities.find( qual );
    if( qit != it.type->qualities.end() ) {
        result = qit->second.level;
    }
    const auto cit = it.type->charged_qualities.find( qual );
    if( cit != it.type->charged_qualities.end() && cit->second.level > result &&
        ccb::domains::items::ammo_sufficient( it,  who ) ) {
        result = cit->second.level;
    }
    return result;
}

int provider_quality_level( const item &cand, const quality_id &id, const Character *who,
                            const bool strict_boiling )
{
    int best = quality_for_crafter( cand, id, who, strict_boiling );

    // Non-CONTAINER pockets only: a fitted magazine is part of the tool, a stored
    // screwdriver is not part of the backpack.
    for( int pk = 0; pk < static_cast<int>( pocket_type::LAST ); ++pk ) {
        const pocket_type pk_type = static_cast<pocket_type>( pk );
        if( pk_type == pocket_type::CONTAINER || !ccb::domains::items::has_pocket_type( cand,  pk_type ) ) {
            continue;
        }
        for( const item *nested : ccb::domains::items::all_items_ptr( cand,  pk_type ) ) {
            best = std::max( best, quality_for_crafter( *nested, id, who, strict_boiling ) );
        }
    }

    return best;
}

std::string quality_requirement::to_string( const int, const int ) const
{
    //~ %1$d: tool count, %2$s: quality requirement name, %3$d: quality level requirement
    return string_format( n_gettext( "%1$d tool with %2$s of %3$d or more.",
                                     "%1$d tools with %2$s of %3$d or more.", count ),
                          count, type.obj().name, level );
}

std::string quality_requirement::to_colored_string() const
{
    //~ %1$d: tool count, %2$s: quality requirement name, %3$d: quality level requirement
    return string_format( n_gettext( "%1$d tool with <info>%2$s of %3$d</info> or more",
                                     "%1$d tools with <info>%2$s of %3$d</info> or more", count ),
                          count, type.obj().name, level );
}

bool tool_comp::by_charges() const
{
    return count > 0;
}

std::string tool_comp::to_string( const int batch, const int ) const
{
    if( by_charges() ) {
        int charge_total = count * batch;
        //~ %1$s: tool name, %2$d: charge requirement
        return string_format( npgettext( "requirement", "%1$s (%2$d charge)", "%1$s (%2$d charges)",
                                         charge_total ),
                              item::tname( type, 1, tname::base_item_name ), charge_total );
    } else {
        return item::tname( type, std::abs( count ), tname::base_item_name );
    }
}

std::string item_comp::to_string( const int batch, const int avail ) const
{
    const int num_wanted = std::abs( count ) * batch;
    const item item_temp = item( type );
    if( item_temp.count_by_charges() ) {
        // Count-by-charge

        if( avail == item::INFINITE_CHARGES ) {
            //~ %1$s: item name, %2$s: charge requirement (number or weight or volume of item, depending on type)
            return string_format( npgettext( "requirement", "%2$s %1$s (have infinite)",
                                             "%2$s %1$s (have infinite)",
                                             num_wanted ),
                                  item_temp.tname( 1, tname::base_item_name ),
                                  type->item_measure_prefix( num_wanted ) );
        } else if( avail > 0 ) {
            //~ %1$s: item name, %2$s: charge requirement (number or weight or volume of item, depending on type), %3%s: available charges (number or weight or volume of item, depending on type)
            return string_format( npgettext( "requirement", "%2$s %1$s (have %3$s)",
                                             "%2$s %1$s (have %3$s)", num_wanted ),
                                  item_temp.tname( 1, tname::base_item_name ),
                                  type->item_measure_prefix( num_wanted ),
                                  type->item_measure_prefix( avail ) );
        } else {
            //~ %1$s: item name, %2$s: charge requirement (number or weight or volume of item, depending on type)
            return string_format( npgettext( "requirement", "%2$s %1$s", "%2$s %1$s", num_wanted ),
                                  item_temp.tname( 1, tname::base_item_name ), type->item_measure_prefix( num_wanted ) );
        }
    } else {
        if( avail == item::INFINITE_CHARGES ) {
            //~ %1$s: item name, %2$s: required count (number or weight or volume of item, depending on type)
            return string_format( npgettext( "requirement", "%2$s %1$s (have infinite)",
                                             "%2$s %1$s (have infinite)",
                                             num_wanted ),
                                  item_temp.tname( num_wanted, tname::base_item_name ),
                                  type->item_measure_prefix( num_wanted ) );
        } else if( avail > 0 ) {
            //~ %1$s: item name, %2$s: required count (number or weight or volume of item, depending on type), %3%d: available count (number or weight or volume of item, depending on type)
            return string_format( npgettext( "requirement", "%2$s %1$s (have %3$s)",
                                             "%2$s %1$s (have %3$s)", num_wanted ),
                                  item_temp.tname( num_wanted, tname::base_item_name ),
                                  type->item_measure_prefix( num_wanted ),
                                  type->item_measure_prefix( avail ) );
        } else {
            //~ %1$s: item name, %2$s: required count (number or weight or volume of item, depending on type)
            return string_format( npgettext( "requirement", "%2$s %1$s", "%2$s %1$s", num_wanted ),
                                  item_temp.tname( num_wanted, tname::base_item_name ),
                                  type->item_measure_prefix( num_wanted ) );
        }
    }
}

void quality_requirement::load( const JsonValue &value )
{
    const JsonObject quality_data = value.get_object();
    type = quality_id( quality_data.get_string( "id" ) );
    level = quality_data.get_int( "level", 1 );
    count = quality_data.get_int( "amount", 1 );
    if( count <= 0 ) {
        quality_data.throw_error_at( "amount", "quality amount must be a positive number" );
    }
    // Note: level is not checked, negative values and 0 are allow, see butchering quality.
}

void quality_requirement::dump( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "id", type );
    if( level != 1 ) {
        jsout.member( "level", level );
    }
    if( count != 1 ) {
        jsout.member( "amount", count );
    }
    jsout.end_object();
}

void tool_comp::load( const JsonValue &value )
{
    if( value.test_string() ) {
        // constructions uses this format: [ "tool", ... ]
        value.read( type, true );
        count = -1;
    } else {
        JsonArray comp = value.get_array();
        comp.read( 0, type, true );
        count = comp.get_int( 1 );
        requirement = comp.size() > 2 && comp.get_string( 2 ) == "LIST";
        if( comp.size() > 2 && comp.get_string( 2 ) != "LIST" ) {
            value.throw_error( R"(expected "LIST")" );
        }
    }
    if( count == 0 ) {
        value.throw_error( "tool count must not be 0" );
    }
    // Note: negative count means charges (of the tool) should be consumed
}

void tool_comp::dump( JsonOut &jsout ) const
{
    jsout.start_array();
    jsout.write( type );
    jsout.write( count );
    if( requirement ) {
        jsout.write( "LIST" );
    }
    jsout.end_array();
}

void item_comp::load( const JsonValue &value )
{
    JsonArray comp = value.get_array();
    comp.read( 0, type, true );
    count = comp.get_int( 1 );
    size_t handled = 2;
    while( comp.size() > handled ) {
        const std::string &flag = comp.get_string( handled++ );
        if( flag == "NO_RECOVER" ) {
            recoverable = false;
        } else if( flag == "LIST" ) {
            requirement = true;
        } else {
            value.throw_error( R"(expected "LIST" or "NO_RECOVER")" );
        }
    }
    if( count <= 0 ) {
        value.throw_error( "item count must be a positive number" );
    }
}

void item_comp::dump( JsonOut &jsout ) const
{
    jsout.start_array();
    jsout.write( type );
    jsout.write( count );
    if( !recoverable ) {
        jsout.write( "NO_RECOVER" );
    }
    if( requirement ) {
        jsout.write( "LIST" );
    }
    jsout.end_array();
}

requirement_data requirement_data::operator*( unsigned scalar ) const
{
    requirement_data res = *this;
    for( auto &group : res.components ) {
        for( item_comp &e : group ) {
            e.count = std::max( e.count * static_cast<int>( scalar ), -1 );
        }
    }
    // A presence tool carries a negative count, which the clamp leaves at -1: a scaled
    // requirement demands one provider whatever the entry asked for.  A group that needs
    // two of something has to ask through a quality with an amount.
    for( auto &group : res.tools ) {
        for( tool_comp &e : group ) {
            e.count = std::max( e.count * static_cast<int>( scalar ), -1 );
        }
    }

    return res;
}

static bool a_satisfies_b( const quality_requirement &a, const quality_requirement &b )
{
    return a.type == b.type && a.level >= b.level
           && a.requirement == b.requirement && a.count == b.count;
}

static bool a_satisfies_b( const std::vector<quality_requirement> &a,
                           const std::vector<quality_requirement> &b )
{
    // every b_x is satisfied by some a_x
    for( const quality_requirement &b_x : b ) {
        bool satisfied = false;
        for( const quality_requirement &a_x : a ) {
            if( a_satisfies_b( a_x, b_x ) ) {
                satisfied = true;
                break;
            }
        }
        if( !satisfied ) {
            return false;
        }
    }

    return true;
}

requirement_data &requirement_data::operator+=( const requirement_data &rhs )
{
    components.insert( components.end(), rhs.components.begin(), rhs.components.end() );
    tools.insert( tools.end(), rhs.tools.begin(), rhs.tools.end() );
    for( const std::vector<quality_requirement> &new_quality : rhs.qualities ) {
        bool add = true;
        for( std::vector<quality_requirement> &old_quality : qualities ) {
            if( a_satisfies_b( new_quality, old_quality ) ) {
                add = false;
                old_quality = new_quality;
                break;
            } else if( a_satisfies_b( old_quality, new_quality ) ) {
                add = false;
                break;
            }
        }
        if( add ) {
            qualities.emplace_back( new_quality );
        }
    }
    id_ = requirement_id::NULL_ID();
    blacklisted |= rhs.blacklisted;
    return *this;
}

requirement_data &requirement_data::operator+=( const std::pair<const requirement_id, int> &rhs )
{
    const requirement_data &src = *rhs.first;
    const int scalar = static_cast<int>( static_cast<unsigned>( rhs.second ) );
    if( scalar == 1 ) {
        return *this += src;
    }
    const auto old_comp_size = components.size();
    components.insert( components.end(), src.components.begin(), src.components.end() );
    for( auto it = components.begin() + old_comp_size; it != components.end(); ++it ) {
        for( item_comp &e : *it ) {
            e.count = std::max( e.count * scalar, -1 );
        }
    }
    const auto old_tool_size = tools.size();
    tools.insert( tools.end(), src.tools.begin(), src.tools.end() );
    for( auto it = tools.begin() + old_tool_size; it != tools.end(); ++it ) {
        for( tool_comp &e : *it ) {
            e.count = std::max( e.count * scalar, -1 );
        }
    }
    for( const std::vector<quality_requirement> &new_quality : src.qualities ) {
        bool add = true;
        for( std::vector<quality_requirement> &old_quality : qualities ) {
            if( a_satisfies_b( new_quality, old_quality ) ) {
                add = false;
                old_quality = new_quality;
                break;
            } else if( a_satisfies_b( old_quality, new_quality ) ) {
                add = false;
                break;
            }
        }
        if( add ) {
            qualities.emplace_back( new_quality );
        }
    }
    id_ = requirement_id::NULL_ID();
    blacklisted |= src.blacklisted;
    return *this;
}

requirement_data &requirement_data::operator+=( const std::pair<requirement_id, int> &rhs )
{
    return *this += std::pair<const requirement_id, int>( rhs.first, rhs.second );
}

requirement_data requirement_data::operator+( const requirement_data &rhs ) const
{
    requirement_data res = *this;

    res.components.insert( res.components.end(), rhs.components.begin(), rhs.components.end() );
    res.tools.insert( res.tools.end(), rhs.tools.begin(), rhs.tools.end() );
    /*
    TODO: what is / isn't implemented:
    I will represent type by letter and level by number, always true: count = 1 && requirement = false
    A1 then has type A with level 1, (count = 1, requirement = false)
    X) [implemented ? "x" else " "] What's required -> How should it be displayed
    1) [x] A1 && A1 -> A1
    2) [x] A1 && A2 -> A2
    3) [x] (A1 || B1) && A1 -> A1
    4) [ ] A1 || A2 -> A1
    5) [ ] (A1 || B1) && A2 -> A2
    6) [ ] (A1 || B1 || C1) || (A1 || B1) -> A1 || B1 || C1
    Note: (1) covers most cases, (2) probably the rest, (3..6) probably isn't anywhere?

    It all takes O(n^2), but that's acceptable since n is very small.
    @Brambor
    */
    for( const std::vector<quality_requirement> &new_quality : rhs.qualities ) {
        bool add = true;
        for( std::vector<quality_requirement> &old_quality : res.qualities ) {
            if( a_satisfies_b( new_quality, old_quality ) ) {
                add = false;
                old_quality = new_quality;
                break;
            } else if( a_satisfies_b( old_quality, new_quality ) ) {
                add = false;
                break;
            }
        }
        if( add ) {
            res.qualities.emplace_back( new_quality );
        }
    }

    // combined result is temporary which caller could store via @ref save_requirement
    res.id_ = requirement_id::NULL_ID();

    // TODO: combine other requirements

    // if either operand was blacklisted then their summation should also be
    res.blacklisted |= rhs.blacklisted;

    return res;
}

requirement_data requirement_data::operator+(
    const std::pair<const requirement_id, int> &rhs ) const
{
    return *this + *rhs.first * rhs.second;
}

requirement_data requirement_data::operator+( const std::pair<requirement_id, int> &rhs ) const
{
    return *this + *rhs.first * rhs.second;
}

template<typename T>
bool requirement_data::any_marked_available( const std::vector<T> &comps )
{
    for( const auto &comp : comps ) {
        if( comp.available == available_status::a_true ) {
            return true;
        }
    }
    return false;
}

template<typename T>
std::string requirement_data::print_all_objs( const std::string &header,
        const std::vector< std::vector<T> > &objs )
{
    std::string buffer;
    for( const auto &list : objs ) {
        if( !buffer.empty() ) {
            buffer += std::string( "\n" ) + _( "and " );
        }
        std::vector<std::string> alternatives;
        std::transform( list.begin(), list.end(), std::back_inserter( alternatives ),
        []( const T & t ) {
            return t.to_string();
        } );
        std::sort( alternatives.begin(), alternatives.end(), localized_compare );
        buffer += string_join( alternatives, _( " or " ) );
    }
    if( buffer.empty() ) {
        return std::string();
    }
    return header + "\n" + buffer + "\n";
}

std::string requirement_data::list_all() const
{
    std::string buffer;
    buffer += print_all_objs( _( "These tools are required:" ), tools );
    buffer += print_all_objs( _( "These tools are required:" ), qualities );
    buffer += print_all_objs( _( "These components are required:" ), components );
    return buffer;
}

template<typename T>
std::string requirement_data::print_missing_objs( const std::string &header,
        const std::vector< std::vector<T> > &objs )
{
    std::string separator_and = _( "and " );
    std::string separator_or = _( " or " );
    std::string buffer;
    for( const auto &list : objs ) {
        if( any_marked_available( list ) ) {
            continue;
        }
        if( !buffer.empty() ) {
            buffer += std::string( "\n" ) + separator_and;
        }
        for( auto it = list.begin(); it != list.end(); ++it ) {
            if( it != list.begin() ) {
                buffer += separator_or;
            }
            buffer += it->to_string();
        }
    }
    if( buffer.empty() ) {
        return std::string();
    }
    return header + "\n" + buffer + "\n";
}

std::string requirement_data::list_missing() const
{
    std::string buffer;
    buffer += print_missing_objs( _( "These tools are missing:" ), tools );
    buffer += print_missing_objs( _( "These tools are missing:" ), qualities );
    buffer += print_missing_objs( _( "These components are missing:" ), components );
    return buffer;
}

void quality_requirement::check_consistency( const std::string &display_name ) const
{
    if( !type.is_valid() ) {
        debugmsg( "Unknown quality %s in %s", type.c_str(), display_name );
    }
}

void component::check_consistency( const std::string &display_name ) const
{
    if( !item::type_is_defined( type ) ) {
        debugmsg( "%s in %s is not a valid item template", type.c_str(), display_name );
    }
}

template<typename T>
void requirement_data::check_consistency( const std::vector< std::vector<T> > &vec,
        const std::string &display_name )
{

    for( const auto &list : vec ) {
        bool requirement_was_empty = true;
        for( const auto &comp : list ) {
            requirement_was_empty = false;
            if( comp.requirement ) {
                debugmsg( "Finalization failed to inline %s in %s", comp.type.c_str(), display_name );
            }

            comp.check_consistency( display_name );
        }
        if( requirement_was_empty ) {
            debugmsg( "Requirement %s is empty, recipes using it have no valid results.  Some input must be invalid.",
                      display_name );
        }
    }
}

void requirement_data::check_consistency()
{
    for( const auto &r : all() ) {
        check_consistency( r.second.tools, r.first.str() );
        check_consistency( r.second.components, r.first.str() );
        check_consistency( r.second.qualities, r.first.str() );
    }
}

std::vector<std::string> requirement_data::get_folded_components_list( const Character *actor,
        int width, nc_color col,
        const temp_crafting_inventory &crafting_inv, const std::function<bool( const item & )> &filter,
        int batch,
        std::string_view hilite, requirement_display_flags flags ) const
{
    std::vector<std::string> out_buffer;
    if( components.empty() ) {
        return out_buffer;
    }
    out_buffer.push_back( colorize( _( "Components required:" ), col ) );

    std::vector<std::string> folded_buffer =
        get_folded_list( actor, width, crafting_inv, filter, components, batch, hilite, flags );
    out_buffer.insert( out_buffer.end(), folded_buffer.begin(), folded_buffer.end() );

    return out_buffer;
}

template<typename T>
std::vector<std::string> requirement_data::get_folded_list( const Character *actor, int width,
        const temp_crafting_inventory &crafting_inv, const std::function<bool( const item & )> &filter,
        const std::vector< std::vector<T> > &objs, int batch, std::string_view hilite,
        requirement_display_flags flags ) const
{
    // Refresh the cached availability.
    can_make_with_inventory( actor, crafting_inv, filter );

    const bool no_unavailable =
        static_cast<bool>( flags & requirement_display_flags::no_unavailable );

    std::vector<std::string> out_buffer;
    for( const auto &comp_list : objs ) {
        const bool has_one = any_marked_available( comp_list );
        std::vector<std::string> list_as_string;
        std::vector<std::string> list_as_string_unavailable;
        std::vector<std::string> buffer_has;
        for( const T &component : comp_list ) {
            nc_color color = component.get_color( actor, has_one, crafting_inv, filter, batch );
            const std::string color_tag = get_tag_from_color( color );
            int qty = 0;
            if( component.get_component_type() == component_type::ITEM ) {
                const itype_id item_id = itype_id( component.type.str() );
                if( item::count_by_charges( item_id ) ) {
                    qty = crafting_inv.charges_of( item_id, INT_MAX, filter );
                } else {
                    qty = crafting_inv.amount_of( item_id, false, INT_MAX, filter );
                }
            }
            const std::string text = component.to_string( batch, qty );

            if( std::find( buffer_has.begin(), buffer_has.end(), text + color_tag ) != buffer_has.end() ) {
                continue;
            }

            if( !hilite.empty() && lcmatch( text, hilite ) ) {
                color = yellow_background( color );
            }

            if( component.has( actor, crafting_inv, filter, batch ) ) {
                list_as_string.push_back( colorize( text, color ) );
            } else if( !no_unavailable ) {
                list_as_string_unavailable.push_back( colorize( text, color ) );
            }
            buffer_has.push_back( text + color_tag );
        }

        std::sort( list_as_string.begin(), list_as_string.end(), localized_compare );
        std::sort( list_as_string_unavailable.begin(), list_as_string_unavailable.end(),
                   localized_compare );
        list_as_string.insert( list_as_string.end(), list_as_string_unavailable.begin(),
                               list_as_string_unavailable.end() );

        const std::string separator = colorize( _( " OR " ), c_white );
        const std::string unfolded = string_join( list_as_string, separator );
        std::vector<std::string> folded = foldstring( unfolded, width - 2 );

        for( size_t i = 0; i < folded.size(); i++ ) {
            if( i == 0 ) {
                out_buffer.push_back( std::string( "> " ).append( folded[i] ) );
            } else {
                out_buffer.push_back( std::string( "  " ).append( folded[i] ) );
            }
        }
    }
    return out_buffer;
}

std::vector<std::string> requirement_data::get_folded_tools_list( const Character *actor, int width,
        nc_color col,
        const temp_crafting_inventory &crafting_inv, int batch ) const
{
    std::vector<std::string> output_buffer;
    output_buffer.reserve( 2 );
    output_buffer.push_back( colorize( _( "Tools required:" ), col ) );
    if( tools.empty() && qualities.empty() ) {
        output_buffer.push_back( colorize( "> ", col ) + colorize( _( "NONE" ), c_green ) );
        return output_buffer;
    }

    std::vector<std::string> folded_qualities = get_folded_list( actor, width, crafting_inv,
            return_true<item>, qualities );
    output_buffer.insert( output_buffer.end(), folded_qualities.begin(), folded_qualities.end() );

    std::vector<std::string> folded_tools = get_folded_list( actor, width, crafting_inv,
                                            return_true<item>, tools, batch );
    output_buffer.insert( output_buffer.end(), folded_tools.begin(), folded_tools.end() );
    return output_buffer;
}
