#include "legacy_frontends/menus/inventory_ui.h"

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/items/item_location.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include <chrono>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <unordered_set>

#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/items/contents_change_handler.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/items/game_inventory.h"
#include "legacy_frontends/input/input.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/systems/localized_comparator.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/items/pickup.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "legacy_frontends/menus/trade_ui.h"
#include "domains/systems/translation.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_pathfinding_ops.h"

#if defined(__ANDROID__)
    #include <SDL_keyboard.h>
#endif

#include <algorithm>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "legacy_frontends/menus/inventory_ui_internal.h"

using namespace ccb::legacy_frontends::menus::inv_ui_detail;
using pocket_with_constraint = inventory_selector::pocket_with_constraint;

inventory_selector::stat display_stat( const std::string &caption, int cur_value, int max_value,
                                       const std::function<std::string( int )> &disp_func )
{
    const nc_color color = cur_value > max_value ? c_red : c_light_gray;
    return {{
            caption,
            colorize( disp_func( cur_value ), color ), "/",
            colorize( disp_func( max_value ), c_light_gray )
        }};
}

bool inventory_selector::pockets_match( const pocket_with_constraint &a,
                                        const pocket_with_constraint &b )
{
    return a.first == b.first ||
           ( a.first != nullptr
             && a.second == b.second
             && a.first->min_containable_length() == b.first->min_containable_length()
             && a.first->is_restricted() == b.first->is_restricted() );
}

struct pocket_space_summary {
    pocket_with_constraint large_free{ nullptr, {} };
    int large_free_copies = 0;
    pocket_with_constraint large_max{ nullptr, {} };
    pocket_with_constraint long_free{ nullptr, {} };
    int long_free_copies = 0;
    pocket_with_constraint long_max{ nullptr, {} };
    std::vector<std::string> other_space_strings;
};

static std::vector<std::string> collect_other_space_strings(
    const std::vector<pocket_with_constraint> &pockets_with_space,
    const pocket_with_constraint &large_free, const pocket_with_constraint &long_free,
    int show_other_spaces_opt,
    const std::function<std::tuple<std::string, std::string>(
        units::volume, units::length, units::length, bool )> &build_space_fn )
{
    std::vector<std::string> result;
    if( show_other_spaces_opt <= 0 ) {
        return result;
    }
    std::vector<pocket_with_constraint> other_spaces;
    std::vector<int> other_spaces_copies;
    bool truncated = false;
    for( const auto &pwc : pockets_with_space ) {
        if( inventory_selector::pockets_match( pwc, large_free ) ||
            inventory_selector::pockets_match( pwc, long_free ) ) {
            continue;
        }
        if( other_spaces.empty() || !inventory_selector::pockets_match( pwc, other_spaces.back() ) ) {
            if( other_spaces.size() >= static_cast<size_t>( show_other_spaces_opt ) ) {
                truncated = true;
                break;
            }
            other_spaces.push_back( pwc );
            other_spaces_copies.push_back( 1 );
        } else {
            other_spaces_copies.back()++;
        }
    }
    for( size_t i = 0; i < other_spaces.size(); i++ ) {
        auto [str1, str2] = build_space_fn( other_spaces[i].second.remaining_volume,
                                            other_spaces[i].first->min_containable_length(),
                                            other_spaces[i].second.max_containable_length,
                                            other_spaces[i].first->is_restricted() );
        result.push_back( string_format( "%s %s%s", str1, str2,
                                         other_spaces_copies[i] > 1
                                         ? string_format( " (%d)", other_spaces_copies[i] ) : "" ) );
    }
    if( truncated ) {
        result.emplace_back( "…" );
    }
    return result;
}

static void find_max_pocket_spaces( std::vector<pocket_with_constraint> &pockets,
                                    bool show_unconstrained_max_space,
                                    pocket_space_summary &summary )
{
    const bool ignore_large_restrict =
        summary.large_free.first && summary.large_free.first->is_restricted();
    const bool ignore_long_restrict =
        summary.long_free.first && summary.long_free.first->is_restricted();
    if( show_unconstrained_max_space ) {
        std::sort( pockets.begin(), pockets.end(),
        [ignore_large_restrict]( const pocket_with_constraint & a, const pocket_with_constraint & b ) {
            return std::tuple( ignore_large_restrict || a.first->is_restricted(), b.first->volume_capacity() )
                   < std::tuple( ignore_large_restrict || b.first->is_restricted(), a.first->volume_capacity() );
        } );
        summary.large_max = pockets[0];
        std::sort( pockets.begin(), pockets.end(),
        [ignore_long_restrict]( const pocket_with_constraint & a, const pocket_with_constraint & b ) {
            return std::tuple( ignore_long_restrict || a.first->is_restricted(),
                               b.first->max_containable_length(), b.first->volume_capacity() )
                   < std::tuple( ignore_long_restrict || b.first->is_restricted(),
                                 a.first->max_containable_length(), a.first->volume_capacity() );
        } );
        summary.long_max = pockets[0];
        return;
    }
    std::sort( pockets.begin(), pockets.end(),
    [ignore_large_restrict]( const pocket_with_constraint & a, const pocket_with_constraint & b ) {
        return std::tuple( ignore_large_restrict || a.first->is_restricted(), b.second.volume_capacity )
               < std::tuple( ignore_large_restrict || b.first->is_restricted(), a.second.volume_capacity );
    } );
    summary.large_max = pockets[0];
    std::sort( pockets.begin(), pockets.end(),
    [ignore_long_restrict]( const pocket_with_constraint & a, const pocket_with_constraint & b ) {
        return std::tuple( ignore_long_restrict || a.first->is_restricted(),
                           b.second.max_containable_length, b.second.volume_capacity )
               < std::tuple( ignore_long_restrict || b.first->is_restricted(),
                             a.second.max_containable_length, a.second.volume_capacity );
    } );
    summary.long_max = pockets[0];
}

static void summarize_free_spaces( std::vector<pocket_with_constraint> &pockets,
                                   bool show_max_space_opt, bool show_unconstrained_max_space,
                                   int show_other_spaces_opt, pocket_space_summary &summary )
{
    std::vector<pocket_with_constraint> pockets_with_space;
    std::copy_if( pockets.begin(), pockets.end(), std::back_inserter( pockets_with_space ),
    []( const pocket_with_constraint & p ) {
        return p.second.remaining_volume > 0_ml && !p.first->holster_full();
    } );
    if( !pockets_with_space.empty() ) {
        std::sort( pockets_with_space.begin(), pockets_with_space.end(),
        []( const pocket_with_constraint & a, const pocket_with_constraint & b ) {
            return std::tuple( a.first->is_restricted(), b.second.remaining_volume,
                               b.second.max_containable_length )
                   < std::tuple( b.first->is_restricted(), a.second.remaining_volume,
                                 a.second.max_containable_length );
        } );
        summary.large_free = pockets_with_space[0];
        for( const auto &pwc : pockets_with_space ) {
            if( inventory_selector::pockets_match( pwc, summary.large_free ) ) {
                summary.large_free_copies++;
            }
            if( summary.long_free.first == nullptr ||
                std::tuple( pwc.first->is_restricted(), summary.long_free.second.max_containable_length,
                            summary.long_free.second.remaining_volume )
                < std::tuple( summary.long_free.first->is_restricted(), pwc.second.max_containable_length,
                              pwc.second.remaining_volume ) ) {
                summary.long_free = pwc;
                summary.long_free_copies = 1;
            } else if( inventory_selector::pockets_match( pwc, summary.long_free ) ) {
                summary.long_free_copies++;
            }
        }
        summary.other_space_strings = collect_other_space_strings(
                                          pockets_with_space, summary.large_free, summary.long_free,
                                          show_other_spaces_opt, inventory_selector::build_space_stats );
    }
    if( show_max_space_opt ) {
        find_max_pocket_spaces( pockets, show_unconstrained_max_space, summary );
    }
}

inventory_selector::header_stats inventory_selector::get_pocket_summary_header_stats(
    const units::mass &weight_carried, const units::mass &weight_capacity,
    const units::volume &volume_in_pockets, const units::volume &volume_of_pockets,
    std::vector<pocket_with_constraint> pockets,
    bool show_unconstrained_max_space,
    const std::string *weight_label_override, const std::string *volume_label_override
)
{
    const bool show_max_space_opt = get_option<bool>( "SHOW_MAX_SPACE" );
    const int show_other_spaces_opt = get_option<int>( "SHOW_OTHER_SPACES" );

    pockets.erase( std::remove_if( pockets.begin(), pockets.end(),
    []( pocket_with_constraint & p ) {
        return p.second.is_dominated;
    } ), pockets.end() );

    pocket_space_summary summary;
    if( !pockets.empty() ) {
        summarize_free_spaces( pockets, show_max_space_opt, show_unconstrained_max_space,
                               show_other_spaces_opt, summary );
    }

    inventory_selector::header_stats ret = {
        build_weight_and_volume_stats_line( weight_carried, weight_capacity,
                                            weight_label_override ? *weight_label_override : _( "Total Weight:" ),
                                            volume_in_pockets, volume_of_pockets,
                                            volume_label_override ? *volume_label_override : _( "Total Volume:" ) )
    };
    const bool show_large_max = show_max_space_opt &&
                                summary.large_free.second.remaining_volume != summary.large_max.second.volume_capacity;
    const bool show_long_max = show_max_space_opt &&
                               summary.long_free.second.remaining_volume != summary.long_max.second.volume_capacity;
    const auto push_space = [&]( const std::string & title, const pocket_with_constraint & free_sp,
    int copies, const pocket_with_constraint & max_sp, bool with_max ) {
        if( !with_max ) {
            ret.push_back( build_pocket_stats_line( title, free_sp.first, free_sp.second.remaining_volume,
                                                    free_sp.second.max_containable_length,
                                                    show_other_spaces_opt > 0 ? copies : 1 ) );
        } else {
            ret.push_back( build_pocket_stats_line( title, free_sp.first, free_sp.second.remaining_volume,
                                                    free_sp.second.max_containable_length,
                                                    show_other_spaces_opt > 0 ? copies : 1, max_sp.first,
                                                    show_unconstrained_max_space ? max_sp.first->volume_capacity() : max_sp.second.volume_capacity,
                                                    show_unconstrained_max_space ? max_sp.first->max_containable_length() :
                                                    max_sp.second.max_containable_length ) );
        }
    };
    push_space( _( "Largest Space" ), summary.large_free, summary.large_free_copies, summary.large_max,
                show_large_max );
    if( summary.large_free.first != summary.long_free.first || show_long_max != show_large_max ) {
        push_space( _( "Longest Space" ), summary.long_free, summary.long_free_copies, summary.long_max,
                    show_long_max );
    }
    if( show_other_spaces_opt > 0 && !summary.other_space_strings.empty() ) {
        ret.push_back( { _( "Other: " ) + string_join( summary.other_space_strings, ", " ) } );
    }
    return ret;
}

inventory_selector::header_stats_line inventory_selector::build_weight_and_volume_stats_line(
    units::mass weight_carried, units::mass weight_capacity, const std::string &weight_label,
    const units::volume &volume_in_pockets, const units::volume &volume_of_pockets,
    const std::string &volume_label
)
{
    const nc_color &color_numeral = c_light_gray;
    const nc_color &color_unit = c_light_gray;
    const nc_color &color_label = c_dark_gray;
    const nc_color &color_weight = weight_carried > weight_capacity ? c_red : color_numeral;
    return { string_format( "%s %s/%s %s %s %s/%s %s",
                            colorize( volume_label, color_label ),
                            colorize( format_volume( volume_in_pockets ), color_numeral ),
                            colorize( format_volume( volume_of_pockets ), color_numeral ),
                            colorize( volume_units_abbr(), color_unit ),
                            colorize( weight_label, color_label ),
                            colorize( string_format( "%.1f", round_up( convert_weight( weight_carried ), 1 ) ), color_weight ),
                            colorize( string_format( "%.1f", round_up( convert_weight( weight_capacity ), 1 ) ), color_numeral ),
                            colorize( weight_units(), color_unit )
                          ) };
}

inventory_selector::header_stats_line inventory_selector::build_selection_stats_line(
    units::volume volume, units::mass weight
)
{
    const nc_color &color_numeral = ( volume > 0_ml || weight > 0_gram ) ? c_yellow : c_dark_gray;
    return { string_format( "%s %s %s %s %s",
                            colorize( _( "Selected" ), c_dark_gray ),
                            colorize( format_volume( volume ), color_numeral ),
                            volume_units_abbr(),
                            colorize( string_format( "%.1f", round_up( convert_weight( weight ), 1 ) ), color_numeral ),
                            weight_units()
                          ) };
}

std::tuple<std::string, std::string> inventory_selector::build_invalid_space_stats()
{
    return { "", _( "None" ) };
}

std::tuple<std::string, std::string> inventory_selector::build_space_stats( units::volume size,
        units::length min_length, units::length max_length, bool is_restricted )
{
    const nc_color &color_unit = c_light_gray;
    const nc_color &color_numeral = c_light_gray;
    std::string vol_str = string_format( "%s %s%s",
                                         colorize( format_volume( size ), color_numeral ),
                                         colorize( volume_units_abbr(), color_unit ),
                                         is_restricted ? "*" : "" // possibly try to give more info on the restriction(s)?
                                       );
    if( min_length > max_length ) { //you need a weird object for this, but it's not illegal
        max_length = 0_mm;
        min_length = 0_mm;
    }
    std::string length_str = colorize( std::to_string( convert_length( max_length ) ),
                                       color_numeral ) + " " + colorize( length_units( max_length ), color_unit );
    if( min_length > 0_mm ) {
        length_str = colorize( std::to_string( convert_length( min_length ) ),
                               color_numeral ) + " " + colorize( length_units( min_length ), color_unit ) + "-" + length_str;
    }
    return { vol_str, length_str };
}

inventory_selector::header_stats_line inventory_selector::build_pocket_stats_line(
    const std::string &prefix,
    const item_pocket *free_pocket,
    units::volume free_pocket_volume,
    units::length free_pocket_length,
    int free_pocket_copies
)
{
    const nc_color &color_label = c_dark_gray;
    auto [free_pocket_str1, free_pocket_str2] = free_pocket ? build_space_stats( free_pocket_volume,
            free_pocket->min_containable_length(), free_pocket_length,
            free_pocket->is_restricted() ) : build_invalid_space_stats();
    return {
        prefix.empty() ? "" : ( prefix + " " ) + colorize( _( "Free: " ), color_label ),
        header_stats_tab_stop,
        free_pocket_str1 + " ",
        header_stats_tab_stop,
        free_pocket_str2,
        header_stats_tab_stop,
        ( free_pocket_copies > 1 ? string_format( " (%d)", free_pocket_copies ) : "" ),
        header_stats_tab_stop, // extra stops to align with the max-space printing version
        header_stats_tab_stop,
        header_stats_tab_stop
    };
}

inventory_selector::header_stats_line inventory_selector::build_pocket_stats_line(
    const std::string &prefix,
    const item_pocket *free_pocket,
    units::volume free_pocket_volume,
    units::length free_pocket_length,
    int free_pocket_copies,
    const item_pocket *max_pocket,
    units::volume max_pocket_volume,
    units::length max_pocket_length
)
{
    const nc_color &color_label = c_dark_gray;
    auto [free_pocket_str1, free_pocket_str2] = free_pocket ? build_space_stats( free_pocket_volume,
            free_pocket->min_containable_length(), free_pocket_length,
            free_pocket->is_restricted() ) : build_invalid_space_stats();
    auto [max_pocket_str1, max_pocket_str2] = max_pocket ? build_space_stats( max_pocket_volume,
            max_pocket->min_containable_length(), max_pocket_length,
            max_pocket->is_restricted() ) : build_invalid_space_stats();
    return {
        prefix.empty() ? "" : ( prefix + " " ) + colorize( _( "Free: " ), color_label ),
        header_stats_tab_stop,
        free_pocket_str1 + " ",
        header_stats_tab_stop,
        free_pocket_str2,
        header_stats_tab_stop,
        ( free_pocket_copies > 1 ? string_format( " (%d)", free_pocket_copies ) : "" ),
        header_stats_tab_stop,
        " | ",
        colorize( _( "Max: " ), color_label ),
        header_stats_tab_stop,
        max_pocket_str1 + " ",
        header_stats_tab_stop,
        max_pocket_str2
    };
}

inventory_selector::header_stats inventory_selector::get_raw_stats() const
{
    // pockets it's okay to insert items into
    std::function<bool( const item_pocket & )> check_pocket_tree = [this]( const item_pocket & pocket ) {
        return pocket.is_type( pocket_type::CONTAINER )
               && !pocket.is_forbidden()
               && !pocket.settings.is_disabled( u.world() );
    };

    // general-purpose bulk pocket criteria
    std::function<bool( const item_pocket & )> include_pocket_capacity = [](
    const item_pocket & pocket ) {
        return !pocket.is_restricted()
               && !pocket.is_holster()
               && !pocket.is_ablative()
               && pocket.min_containable_length() == 0_mm
               && pocket.get_pocket_data()->min_item_volume == 0_ml
               && !pocket.get_pocket_data()->max_item_volume
               && pocket.settings.get_category_whitelist().empty()
               && pocket.settings.get_item_whitelist().empty();
    };

    // space check has extra criteria to make pockets report as 'full' when they can't be used for storing most items.
    std::function<bool( const item_pocket & )> include_pocket_space = [&](
    const item_pocket & pocket ) {
        return include_pocket_capacity( pocket )
               && item_pocket::ok_for_solids( pocket )
               && !pocket.sealed();
    };
    units::volume free_space = ccb::domains::character::free_space( u,  include_pocket_space, check_pocket_tree );
    units::volume capacity = ccb::domains::character::volume_capacity_recursive( u,  include_pocket_capacity, check_pocket_tree );

    // pockets we want to list as 'spaces'
    std::vector<pocket_with_constraint> pockets = ccb::domains::character::get_all_pockets_with_constraints( u, 
    []( const item_pocket & pocket ) {
        return pocket.is_type( pocket_type::CONTAINER )
               && !pocket.sealed()
               && pocket.settings.get_category_whitelist().empty()
               && pocket.settings.get_item_whitelist().empty()
               && item_pocket::ok_for_solids( pocket );
    },
    check_pocket_tree
            );

    std::string volume_label_override = _( "Bulk Volume:" );
    return get_pocket_summary_header_stats(
               u.weight_carried(), u.weight_capacity(),
               capacity - free_space, capacity,
               pockets, false,
               nullptr, &volume_label_override
           );
}

std::vector<std::string> inventory_selector::get_stats() const
{
    header_stats stats = get_raw_stats();
    std::vector<std::string> lines( stats.size() );
    if( lines.empty() ) {
        return lines;
    }
    std::vector<size_t> line_rindex( stats.size() );
    size_t blockEnd = 0;
    for( size_t blockStart = 0; blockStart < stats.size(); blockStart = blockEnd ) {
        ptrdiff_t num_stops = std::count_if( stats[blockStart].begin(),
        stats[blockStart].end(), []( const auto & x ) {
            return x == header_stats_tab_stop;
        } );
        blockEnd = stats.size();
        for( size_t i = blockStart + 1; i < stats.size(); i++ ) {
            if( std::count_if( stats[i].begin(), stats[i].end(), []( const auto & x ) {
            return x == header_stats_tab_stop;
        } ) != num_stops ) {
                blockEnd = i;
                break;
            }
        }

        for( int tab_stop = 0; tab_stop < num_stops; tab_stop++ ) {
            // each line in the block writes out its parts until its next tab stop
            for( size_t i = blockStart; i < blockEnd; i++ ) {
                for( ; line_rindex[i] < stats[i].size(); line_rindex[i]++ ) {
                    int line_index = stats[i].size() - 1 - line_rindex[i];
                    if( stats[i][line_index] != header_stats_tab_stop ) {
                        lines[i] = stats[i][line_index] + lines[i];
                    } else {
                        line_rindex[i]++; // eat the tab-stop
                        break;
                    }
                }
            }
            // Determine current max width of the block
            std::vector<size_t> widths( blockEnd - blockStart );
            std::transform( lines.begin() + blockStart, lines.begin() + blockEnd, widths.begin(),
            []( const std::string_view part ) {
                return utf8_width( part, true );
            } );
            size_t max_width = *std::max_element( widths.begin(), widths.end() );
            // leftpad all lines in block to the same length
            for( size_t i = blockStart; i < blockEnd; i++ ) {
                if( max_width > widths[i - blockStart] ) {
                    lines[i] = std::string( max_width - widths[i - blockStart], ' ' ) + lines[i];
                }
            }
        }
    }

    // add remaining elements
    for( size_t i = 0; i < lines.size(); i++ ) {
        for( int line_index = stats[i].size() - 1 - line_rindex[i]; line_index >= 0; line_index-- ) {
            lines[i] = stats[i][line_index] + lines[i];
        }
    }
    // Determine max width of the whole header
    std::vector<size_t> widths( lines.size() );
    std::transform( lines.begin(), lines.end(), widths.begin(),
    []( const std::string_view part ) {
        return utf8_width( part, true );
    } );
    size_t max_width = *std::max_element( widths.begin(), widths.end() );
    // leftpad all lines to the same length, right-justifying the block
    for( size_t i = 0; i < lines.size(); i++ ) {
        if( max_width > widths[i] ) {
            lines[i] = std::string( max_width - widths[i], ' ' ) + lines[i];
        }
    }

    return lines;
}

inventory_selector::header_stats inventory_selector::convert_stats_to_header_stats(
    const stats &old_stats )
{
    header_stats new_stats;
    // Stats consist of arrays of cells.
    constexpr size_t num_stats = 3;
    // Streams for every stat.
    std::array<std::string, num_stats> lines;
    // Add first cells and spaces after them.
    for( const inventory_selector::stat &old_stat : old_stats ) {
        header_stats_line line;
        line.push_back( old_stat[0] + " " ); //First cell gets a space inserted after it
        for( size_t i = 1; i < old_stat.size(); i++ ) {
            line.emplace_back( header_stats_tab_stop ); //The rest get put in columns
            line.push_back( old_stat[i] );
        }
        new_stats.push_back( line );
    }
    return new_stats;
}

void inventory_selector::resize_window( int width, int height )
{
    point origin = _fixed_origin;
    if( origin.x < 0 || origin.y < 0 ) {
        origin = { ( TERMX - width ) / 2, ( TERMY - height ) / 2 };
    }
    w_inv = catacurses::newwin( height, width, origin );
    if( spopup ) {
        spopup->window( w_inv, point( 4, getmaxy( w_inv ) - 1 ), ( getmaxx( w_inv ) / 2 ) - 4 );
    }
    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if( current_ui ) {
        current_ui->position_from_window( w_inv );
    }
}

void inventory_selector::refresh_window()
{
    cata_assert( w_inv );

    if( get_option<std::string>( "INVENTORY_HIGHLIGHT" ) != "disable" ) {
        highlight();
    }

    werase( w_inv );

    draw_frame( w_inv );
    draw_header( w_inv );
    draw_columns( w_inv );
    draw_footer( w_inv );

    wnoutrefresh( w_inv );
}

std::pair< bool, std::string > inventory_selector::query_string( const std::string &val,
        bool end_with_toggle, bool live_filter )
{
    spopup = std::make_unique<string_input_popup>();
    spopup->max_length( 256 )
    .text( val );
    spopup->identifier( "item_filter" ).hist_use_uilist( false );
    if( end_with_toggle ) {
        for( input_event const &iev : inp_mngr.get_input_for_action( "TOGGLE_ENTRY", "INVENTORY" ) ) {
            spopup->add_callback( iev.get_first_input(), [this]() {
                spopup->confirm();
                return true;
            } );
        }
    };

    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if( current_ui ) {
        current_ui->mark_resize();
    }

    do {
        ui_manager::redraw();
        spopup->query_string( /*loop=*/false );
        if( live_filter && !spopup->canceled() && spopup->text() != filter ) {
            set_filter( spopup->text() );
            if( ui.lock() ) {
                ui.lock()->mark_resize();
            }
        }
    } while( !spopup->confirmed() && !spopup->canceled() );

    std::string rval;
    bool confirmed = spopup->confirmed();
    if( confirmed ) {
        rval = spopup->text();
    }

    spopup.reset();
    return std::make_pair( confirmed, rval );
}

void inventory_selector::query_set_filter()
{
    std::pair< bool, std::string > query = query_string(
            filter, /*end_with_toggle=*/false, /*live_filter=*/true );
    if( query.first ) {
        set_filter( query.second );
    }
}

int inventory_selector::query_count( char init, bool end_with_toggle )
{
    std::string sinit = init != 0 ? std::string( 1, init ) : std::string();
    std::pair< bool, std::string > query = query_string( sinit, end_with_toggle );
    int ret = -1;
    if( query.first ) {
        try {
            ret = std::stoi( query.second );
        } catch( const std::invalid_argument &e ) {
            // Tell User they did a bad
            popup( _( "That is not an integer." ) );
            ret = -1;
        } catch( const std::out_of_range &e ) {
            ret = INT_MAX;
        }
    }

    return ret;
}

void inventory_selector::set_filter( const std::string &str )
{
    filter = str;
    for( inventory_column *const elem : columns ) {
        elem->set_filter( filter );
    }
}

std::string inventory_selector::get_filter() const
{
    return filter;
}

