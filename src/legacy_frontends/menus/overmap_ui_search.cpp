#include "legacy_frontends/menus/overmap_ui_helpers.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/items/explored_item_memory.h"
#include "domains/map/coordinate_conversions.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_types.h"
#include "imgui/imgui.h"
#include "item.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/overmap_sidebar_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"

namespace
{
struct overmap_search_hit {
    tripoint_abs_omt pos;
    std::string explored_items_summary;
};

std::string format_explored_items_summary(
    const std::vector<ccb::domains::items::remembered_item_count> &items )
{
    static constexpr std::size_t kMaxDisplayedTypes = 5;
    std::vector<std::string> parts;
    const std::size_t shown = std::min( items.size(), kMaxDisplayedTypes );
    parts.reserve( shown + 1 );
    for( std::size_t idx = 0; idx < shown; ++idx ) {
        const auto &entry = items[idx];
        parts.push_back( string_format( "%s (%d)",
                                        item::nname( entry.type, entry.count ),
                                        entry.count ) );
    }
    if( items.size() > kMaxDisplayedTypes ) {
        parts.push_back( "..." );
    }
    return enumerate_as_string( parts, enumeration_conjunction::none );
}

std::vector<overmap_search_hit> collect_overmap_search_hits(
    const Character &you, const tripoint_abs_omt &curs,
    const std::string &term, const int radius )
{
    std::map<tripoint_abs_omt, std::string> hits_by_omt;
    std::vector<point_abs_om> overmap_checked;
    for( const tripoint_abs_omt &p : points_in_radius( curs, radius ) ) {
        overmap_with_local_coords om_loc = overmap_buffer.get_existing_om_global( p );
        if( !om_loc ) {
            continue;
        }
        const tripoint_om_omt om_relative = om_loc.local;
        const point_abs_om om_cache = project_to<coords::om>( p.xy() );
        if( std::find( overmap_checked.begin(), overmap_checked.end(),
                       om_cache ) == overmap_checked.end() ) {
            overmap_checked.push_back( om_cache );
            for( const point_abs_omt &note_pt : om_loc.om->find_notes( curs.z(), term ) ) {
                hits_by_omt.try_emplace( tripoint_abs_omt( note_pt, curs.z() ) );
            }
        }
        const om_vision_level vision = om_loc.om->seen( om_relative );
        if( vision != om_vision_level::unseen &&
            match_include_exclude( om_loc.om->ter( om_relative )->get_name( vision ), term ) ) {
            const point_abs_omt ter_pt = project_combine( om_loc.om->pos(), om_relative.xy() );
            hits_by_omt.try_emplace( tripoint_abs_omt( ter_pt, curs.z() ) );
        }
    }

    for( const ccb::domains::items::overmap_item_search_hit &item_hit :
         ccb::domains::items::search_explored_items_overmap( you, curs, term, radius ) ) {
        hits_by_omt[item_hit.omt] = format_explored_items_summary( item_hit.matched_items );
    }

    std::vector<overmap_search_hit> locations;
    locations.reserve( hits_by_omt.size() );
    for( auto &[pos, summary] : hits_by_omt ) {
        locations.push_back( { pos, std::move( summary ) } );
    }
    std::sort( locations.begin(), locations.end(),
    [&curs]( const overmap_search_hit & lhs, const overmap_search_hit & rhs ) {
        const float dl = trig_dist( curs, lhs.pos );
        const float dr = trig_dist( curs, rhs.pos );
        if( dl != dr ) {
            return dl < dr;
        }
        return std::make_tuple( lhs.pos.z(), lhs.pos.y(), lhs.pos.x() ) <
               std::make_tuple( rhs.pos.z(), rhs.pos.y(), rhs.pos.x() );
    } );
    return locations;
}
} // namespace

namespace overmap_ui
{
bool search( const ui_adaptor &om_ui, overmap_sidebar &sidebar, tripoint_abs_omt &curs,
             const tripoint_abs_omt &orig )
{
    avatar &player_character = get_avatar();
    ccb::domains::items::refresh_visible_explored_items( player_character, get_map() );

    input_context ctxt( "STRING_INPUT" );
    std::vector<std::string> act_descs;
    const auto add_action_desc = [&]( const std::string & act, const std::string & txt ) {
        act_descs.emplace_back( ctxt.get_desc( act, txt, input_context::allow_all_keys ) );
    };
    add_action_desc( "HISTORY_UP", pgettext( "string input", "History" ) );
    add_action_desc( "TEXT.CLEAR", pgettext( "string input", "Clear text" ) );
    add_action_desc( "TEXT.QUIT", pgettext( "string input", "Abort" ) );
    add_action_desc( "TEXT.CONFIRM", pgettext( "string input", "Save" ) );
    const std::string term =
        string_input_popup()
        .title( _( "Search term:" ) )
        .description( string_format(
                          "%s\n%s",
                          _( "Multiple entries separated with comma (,). Excludes starting with hyphen (-)." ),
                          colorize( enumerate_as_string( act_descs, enumeration_conjunction::none ),
                                    c_green ) ) )
        .desc_color( c_white )
        .identifier( "overmap_search" )
        .query_string();
    if( term.empty() ) {
        return false;
    }

    const int radius = OMAPX * 5;
    const std::vector<overmap_search_hit> locations =
        collect_overmap_search_hits( player_character, curs, term, radius );
    if( locations.empty() ) {
        sfx::play_variant_sound( "menu_error", "default", 100 );
        popup( _( "No results found within %d tiles." ), radius );
        return false;
    }

    int i = 0;
    const tripoint_abs_omt prev_curs = curs;
    ctxt.register_action( "NEXT_TAB", to_translation( "Next result" ) );
    ctxt.register_action( "PREV_TAB", to_translation( "Previous result" ) );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "ANY_INPUT" );

    restore_on_out_of_scope restore_sidebar( sidebar.draw_search_controls );
    std::string button_action;
    sidebar.draw_search_controls = [&]() {
        cataimgui::TextColoredParagraph(
            c_light_blue, string_format( "%s %s", _( "Search:" ), term ) );
        cataimgui::TextColoredParagraph(
            c_light_red,
            string_format( "%s %d/%d",
                           locations.size() == 1 ? _( "Result:" ) : _( "Results:" ),
                           i + 1, locations.size() ) );
        const tripoint_abs_omt &result = locations[i].pos;
        cataimgui::TextColoredParagraph(
            c_white,
            string_format( "%s %d %s", _( "Direction:" ),
                           static_cast<int>( trig_dist( orig, result ) ),
                           direction_name_short( direction_from( orig, result ) ) ) );
        if( !locations[i].explored_items_summary.empty() ) {
            cataimgui::TextColoredParagraph(
                c_cyan,
                string_format( "%s %s", _( "Seen items:" ),
                               locations[i].explored_items_summary ) );
        }
        ImGui::Separator();
        const auto action_button = [&]( const std::string & action, const std::string & label ) {
            const std::string text = string_format( "%s [%s]", label, ctxt.get_desc( action ) );
            if( ImGui::Button( text.c_str() ) ) {
                button_action = action;
            }
        };
        if( locations.size() > 1 ) {
            action_button( "NEXT_TAB", _( "Next result" ) );
            action_button( "PREV_TAB", _( "Previous result" ) );
        }
        action_button( "CONFIRM", _( "Confirm" ) );
        action_button( "QUIT", _( "Quit" ) );
    };

    std::string action;
    do {
        curs = locations[i].pos;
        om_ui.invalidate_ui();
        ui_manager::redraw();
        action = ctxt.handle_input( get_option<int>( "BLINK_SPEED" ) );
        if( !button_action.empty() ) {
            action = std::exchange( button_action, {} );
        }
        if( uistate.overmap_blinking ) {
            uistate.overmap_show_overlays = !uistate.overmap_show_overlays;
        }
        if( action == "NEXT_TAB" ) {
            i = ( i + 1 ) % locations.size();
        } else if( action == "PREV_TAB" ) {
            i = ( i + locations.size() - 1 ) % locations.size();
        } else if( action == "QUIT" ) {
            curs = prev_curs;
            om_ui.invalidate_ui();
        }
    } while( action != "CONFIRM" && action != "QUIT" );
    return true;
}
} // namespace overmap_ui
