#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/items/flag.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_menu.h"
#include "domains/systems/enums.h"
#include "domains/systems/input_enums.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "imgui/imgui.h"
#include "item.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"
#include "sim/world/world_runtime.h"

namespace
{

using wishitem_option = std::tuple<std::string, const itype *, const itype_variant_data *>;

float lines_for_msg( std::string_view msg )
{
    if( msg.empty() ) {
        return 0.0f;
    }
    return 1.0f + static_cast<float>( std::count( msg.begin(), msg.end(), '\n' ) );
}

item wishitem_produce( const itype &type, std::string &flags, bool incontainer )
{
    item granted( &type, calendar::turn );

    ccb::domains::items::unset_flags( granted );
    for( const auto &tag : debug_menu::string_to_iterable<std::vector<std::string>>( flags, " " ) ) {
        const flag_id flag( tag );
        if( flag.is_valid() ) {
            granted.set_flag( flag_id( tag ) );
        }
    }

    if( incontainer ) {
        granted = ccb::domains::items::in_its_container( granted );
    }
    // If the item has an ammunition, this loads it to capacity, including magazines.
    if( ccb::domains::items::all_magazine_well_pockets( granted ).size() > 1 ) {
        ccb::domains::items::dress_magazine_wells( granted, true, true );
    } else if( !granted.ammo_default().is_null() ) {
        granted.ammo_set( granted.ammo_default(), -1 );
    }

    return granted;
}

class wish_item_callback: public uilist_callback
{
    public:
        cataimgui::scroll desc_scroll = cataimgui::scroll::none;
        bool incontainer;
        bool spawn_everything;
        bool renew_snippet = false;
        std::string msg;
        std::string flags;
        std::string itype_flags;
        std::pair<int, std::string> chosen_snippet_id;
        const std::vector<const itype *> &standard_itype_ids;
        const std::vector<const itype_variant_data *> &itype_variants;
        std::string &last_snippet_id;

        int entnum = -1;
        std::string header;
        std::vector<iteminfo> info;
        item tmp;

        explicit wish_item_callback( const std::vector<const itype *> &ids,
                                     const std::vector<const itype_variant_data *> &variants,
                                     std::string &snippet_ids )
            : incontainer( false ), spawn_everything( false ),
              standard_itype_ids( ids ), itype_variants( variants ),
              last_snippet_id( snippet_ids ) {
        }

        void select( uilist *menu ) override {
            if( menu->selected < 0 ) {
                return;
            }
            desc_scroll = cataimgui::scroll::begin;
            chosen_snippet_id = { -1, "" };
            renew_snippet = true;
            const itype &selected_itype = *standard_itype_ids[menu->selected];
            // Make liquids "contained" by default (toggled with CONTAINER action)
            incontainer = selected_itype.phase == phase_id::LIQUID;
            // Clear instance flags when switching items
            flags.clear();
            // Grab default flags for the itype (added with the FLAG action)
            itype_flags = debug_menu::iterable_to_string( selected_itype.get_flags(), " ",
            []( const flag_id & f ) {
                return f.str();
            } );
        }

        bool prompt_flags() {
            const std::string edit_flags = flags.empty() ? itype_flags : flags;
            string_input_popup_imgui popup( 34, edit_flags, _( "Flags:" ) );
            popup.set_description( _( "UPPERCASE, no quotes, separate with spaces" ) );
            popup.set_max_input_length( 100 );
            const std::string &rval = popup.query();
            // Save instance flags on this item (will be reset when selecting another item)
            if( !popup.cancelled() ) {
                flags = rval;
                return true;
            }
            return false;
        }

        void prompt_snippet( int selected_index ) {
            if( selected_index <= -1 ) {
                return;
            }
            const itype &selected_itype = *standard_itype_ids[selected_index];
            if( selected_itype.snippet_category.empty() ) {
                return;
            }
            const std::string cat = selected_itype.snippet_category;
            if( !SNIPPET.has_category( cat ) ) {
                return;
            }
            std::vector<std::pair<snippet_id, std::string>> snippets =
                        SNIPPET.get_snippets_by_category( cat, true );
            if( snippets.empty() ) {
                return;
            }
            uilist snipp_query;
            snipp_query.text = _( "Choose snippet type." );
            snipp_query.desc_enabled = true;
            int cnt = 0;
            for( const std::pair<snippet_id, std::string> &elem : snippets ) {
                snipp_query.addentry_desc( cnt, true, -1, elem.first.str(), elem.second );
                cnt++;
            }
            snipp_query.query();
            if( snipp_query.ret != UILIST_CANCEL ) {
                chosen_snippet_id = { selected_index, snippets[snipp_query.ret].first.str() };
            }
        }

        bool key( const input_context &ctxt, const input_event &event, int /*entnum*/,
                  uilist *menu ) override {
            const std::string &action = ctxt.input_to_action( event );
            const int cur_key = event.get_first_input();
            if( action == "CONTAINER" ) {
                incontainer = !incontainer;
                return true;
            }
            if( action == "FLAG" && prompt_flags() ) {
                return true;
            }
            if( action == "EVERYTHING" ) {
                spawn_everything = !spawn_everything;
                return true;
            }
            if( action == "SNIPPET" ) {
                prompt_snippet( menu->selected );
                return true;
            }
            if( action == "SCROLL_DESC_UP" ) {
                desc_scroll = cataimgui::scroll::page_up;
            }
            if( action == "SCROLL_DESC_DOWN" ) {
                desc_scroll = cataimgui::scroll::page_down;
            }
            if( cur_key == KEY_LEFT || cur_key == KEY_RIGHT ) {
                // For Renew snippet_id.
                renew_snippet = true;
                return true;
            }
            return false;
        }

        float desired_extra_space_right() override {
            return std::min( ImGui::GetMainViewport()->Size.x / 2.0f,
                             std::max( TERMX / 2, TERMX - 50 ) * ImGui::CalcTextSize( "X" ).x );
        }

        void refresh( uilist *menu ) override {
            const int preview_idx = menu->previewing;
            if( preview_idx >= 0 && static_cast<size_t>( preview_idx ) < standard_itype_ids.size() ) {
                tmp = wishitem_produce( *standard_itype_ids[preview_idx], flags, false );

                const itype_variant_data *variant = itype_variants[preview_idx];
                if( variant != nullptr && ccb::domains::items::has_itype_variant( tmp, false ) ) {
                    // Set the variant type as shown in the selected list item.
                    std::string variant_id = variant->id;
                    ccb::domains::items::set_itype_variant( tmp, variant_id );
                }

                if( !tmp.type->snippet_category.empty() ) {
                    if( renew_snippet ) {
                        last_snippet_id = tmp.snip_id.str();
                        renew_snippet = false;
                    } else if( chosen_snippet_id.first == preview_idx && !chosen_snippet_id.second.empty() ) {
                        std::string snip = chosen_snippet_id.second;
                        if( snippet_id( snip ).is_valid() || snippet_id( snip ) == snippet_id::NULL_ID() ) {
                            tmp.snip_id = snippet_id( snip );
                            last_snippet_id = snip;
                        }
                    } else {
                        tmp.snip_id = snippet_id( last_snippet_id );
                    }
                }

                header = string_format( "#%d: %s%s%s", preview_idx,
                                        standard_itype_ids[preview_idx]->get_id().c_str(),
                                        incontainer ? _( " (contained)" ) : "",
                                        flags.empty() ? "" : _( " (flagged)" ) );
                info = ccb::domains::items::get_info( tmp, true, g != nullptr ? &g->runtime() : nullptr );
            }

            ImGui::TableSetColumnIndex( 2 );
            ImVec2 info_size = ImGui::GetContentRegionAvail();
            // 1 line for ctxt + 0 to 1 line for msg
            info_size.y -= ( 1.0f + lines_for_msg( msg ) ) * ImGui::GetTextLineHeightWithSpacing();

            if( ImGui::BeginChild( "wish item", info_size ) ) {
                cataimgui::set_scroll( desc_scroll );
                ImGui::SetCursorPosX( ( info_size.x - ImGui::CalcTextSize( header.c_str() ).x ) * 0.5f );
                ImGui::TextColored( c_cyan, "%s", header.c_str() );
                // The item information is a separate block.  Without an explicit
                // newline it starts after the centered header, which leaves only
                // the remaining line width for wrapping on narrow Android screens.
                ImGui::NewLine();
                display_item_info( info, {} );
            }
            ImGui::EndChild();
            if( !msg.empty() ) {
                ImGui::TextColored( c_green, "%s", msg.c_str() );
            }
            input_context ctxt( menu->input_category, keyboard_mode::keycode );

            cataimgui::TextKeybinding( ctxt, "UILIST.FILTER", _( "Find" ),
                                       menu->filtering && ( !menu->filter.empty() ) );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "CONTAINER", _( "Container" ), incontainer );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "FLAG", _( "Flag" ), !flags.empty() );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "EVERYTHING", _( "Everything" ), spawn_everything );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "SNIPPET", _( "Snippet" ), chosen_snippet_id.first != -1 );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "UILIST.QUIT", _( "Quit" ), false );
        }
};

std::vector<wishitem_option> build_wishitem_options()
{
    std::vector<wishitem_option> opts;
    for( const itype *i : item_controller->all() ) {
        item option( i, calendar::turn_zero );

        if( i->variant_kind == itype_variant_kind::gun ||
            i->variant_kind == itype_variant_kind::generic ) {
            for( const itype_variant_data &variant : i->variants ) {
                opts.emplace_back( variant.alt_name.translated(), i, &variant );
            }
        }
        ccb::domains::items::clear_itype_variant( option );
        opts.emplace_back( option.tname( 1, false ), i, nullptr );
    }
    std::sort( opts.begin(), opts.end(), localized_compare );
    return opts;
}

void populate_wishitem_menu( const std::vector<wishitem_option> &opts, uilist &wmenu )
{
    for( size_t i = 0; i < opts.size(); i++ ) {
        item ity( std::get<1>( opts[i] ), calendar::turn_zero );
        std::string i_name = std::get<0>( opts[i] );
        if( std::get<2>( opts[i] ) != nullptr ) {
            i_name += "<color_dark_gray>(V)</color>";
        }
        if( !std::get<1>( opts[i] )->snippet_category.empty() ) {
            i_name += "<color_yellow>(S)</color>";
        }

        wmenu.addentry( i, true, 0, i_name );
        mvwzstr &entry_extra_text = wmenu.entries[i].extratxt;
        entry_extra_text.txt = ity.symbol();
        entry_extra_text.color = ity.color();
        entry_extra_text.left = 1;
    }
}

void grant_wishitem_entry( Character *you, const tripoint_bub_ms &pos,
                           const wishitem_option &opt, const std::string &snipped_id_str,
                           wish_item_callback &cb, uilist &wmenu,
                           int &amount, bool &did_amount_prompt )
{
    item granted = wishitem_produce( *std::get<1>( opt ), cb.flags, cb.incontainer );
    const itype_variant_data *variant = std::get<2>( opt );
    if( variant != nullptr && ccb::domains::items::has_itype_variant( granted, false ) ) {
        std::string variant_id = variant->id;
        ccb::domains::items::set_itype_variant( granted, variant_id );
    }
    if( !granted.type->snippet_category.empty() && ( snippet_id( snipped_id_str ).is_valid() ||
            snippet_id( snipped_id_str ) == snippet_id::NULL_ID() ) ) {
        granted.snip_id = snippet_id( snipped_id_str );
    }

    const int prev_amount = amount;
    bool canceled = false;
    if( you != nullptr && !did_amount_prompt ) {
        string_input_popup popup;
        popup
        .title( _( "How many?" ) )
        .width( 20 )
        .description( cb.spawn_everything ? _( "Everything" ) : granted.tname() )
        .edit( amount );
        canceled = popup.canceled();
    }
    if( !canceled ) {
        if( granted.has_flag( flag_PRESERVE_SPAWN_LOC ) && you != nullptr ) {
            ccb::domains::items::preserve_location( granted, you->pos_abs() );
        }
        did_amount_prompt = true;
        if( you != nullptr ) {
            if( amount > 0 ) {
                int stashable_copy_num = amount;
                you->i_add( granted, stashable_copy_num, true, nullptr, nullptr, true, false );
            }
            you->invalidate_crafting_inventory();
        } else if( pos.x() >= 0 && pos.y() >= 0 ) {
            get_map().add_item_or_charges( pos, granted );
            wmenu.ret = -1;
        }
        if( amount > 0 ) {
            input_context ctxt( wmenu.input_category, keyboard_mode::keycode );
            cb.msg = string_format( _( "Wish granted.  Wish for more or hit [%s] to quit." ),
                                    ctxt.get_desc( "UILIST.QUIT" ) );
        }
    }
    uistate.wishitem_selected = wmenu.selected;
    if( canceled || amount <= 0 ) {
        amount = prev_amount;
    }
}

void show_wishitemgroup_test( const item_group_id &group_id, size_t amount )
{
    std::map<std::string, int> itemnames;
    for( size_t a = 0; a < amount; a++ ) {
        for( const item &it : item_group::items_from( group_id, calendar::turn ) ) {
            itemnames[it.display_name()]++;
        }
    }
    // Flip the map keys/values and use reverse sorting so common items are first
    std::multimap<int, std::string, std::greater<>> itemnames_by_popularity;
    for( const auto &e : itemnames ) {
        itemnames_by_popularity.insert( std::pair<int, std::string>( e.second, e.first ) );
    }
    uilist results_menu;
    results_menu.text = string_format( _( "Potential result of spawning %s %d %s:" ),
                                       group_id.c_str(), amount, amount == 1 ? _( "time" ) : _( "times" ) );
    for( const auto &e : itemnames_by_popularity ) {
        results_menu.entries.emplace_back( static_cast<int>( results_menu.entries.size() ), true, -2,
                                           string_format( _( "%d x %s" ), e.first, e.second ) );
    }
    results_menu.query();
}

} // namespace

void debug_menu::wishitem( Character *you )
{
    wishitem( you, tripoint_bub_ms( -1, -1, -1 ) );
}

void debug_menu::wishitem( Character *you, const tripoint_bub_ms &pos )
{
    if( you == nullptr && pos.x() <= 0 ) {
        debugmsg( "game::wishitem(): invalid parameters" );
        return;
    }
    const std::vector<wishitem_option> opts = build_wishitem_options();
    std::vector<const itype *> itypes;
    std::vector<const itype_variant_data *> ivariants;
    std::transform( opts.begin(), opts.end(), std::back_inserter( itypes ),
    []( const auto & pair ) {
        return std::get<1>( pair );
    } );
    std::transform( opts.begin(), opts.end(), std::back_inserter( ivariants ),
    []( const auto & pair ) {
        return std::get<2>( pair );
    } );

    int amount = 1;
    std::string snipped_id_str;
    uilist wmenu;
    wmenu.input_category = "WISH_ITEM";
    wmenu.additional_actions = {
        { "CONTAINER", translation() },
        { "FLAG", translation() },
        { "EVERYTHING", translation() },
        { "SNIPPET", translation() },
        { "SCROLL_DESC_UP", translation() },
        { "SCROLL_DESC_DOWN", translation() },
    };
    wmenu.desired_bounds = { -1.0, -1.0, 1.0, 1.0 };
    wmenu.selected = uistate.wishitem_selected;
    wish_item_callback cb( itypes, ivariants, snipped_id_str );
    wmenu.callback = &cb;
    populate_wishitem_menu( opts, wmenu );

    do {
        wmenu.query();
        if( cb.spawn_everything ) {
            wmenu.ret = static_cast<int>( opts.size() ) - 1;
        }
        bool did_amount_prompt = false;
        while( wmenu.ret >= 0 ) {
            grant_wishitem_entry( you, pos, opts[wmenu.ret], snipped_id_str, cb, wmenu,
                                  amount, did_amount_prompt );
            if( cb.spawn_everything ) {
                wmenu.ret--;
            } else {
                break;
            }
        }
    } while( wmenu.ret >= 0 );
}

void debug_menu::wishitemgroup( bool test )
{
    std::vector<item_group_id> groups = item_controller->get_all_group_names();
    uilist menu;
    for( size_t i = 0; i < groups.size(); i++ ) {
        menu.entries.emplace_back( static_cast<int>( i ), true, -2, groups[i].str() );
    }
    while( true ) {
        menu.query();
        const int index = menu.ret;
        if( index >= static_cast<int>( groups.size() ) || index < 0 ) {
            break;
        }
        number_input_popup<int> popup( 0, test ? 100 : 1, _( "Spawn group how many times?" ) );
        const int &ret = popup.query();
        if( popup.cancelled() || ret < 1 ) {
            return;
        }
        const size_t amount = static_cast<size_t>( ret );
        if( test ) {
            show_wishitemgroup_test( groups[index], amount );
            continue;
        }
        const std::optional<tripoint_bub_ms> p = g->look_around();
        if( !p ) {
            return;
        }
        for( size_t a = 0; a < amount; a++ ) {
            for( const item &it : item_group::items_from( groups[index], calendar::turn ) ) {
                get_map().add_item_or_charges( *p, it );
            }
        }
    }
}
