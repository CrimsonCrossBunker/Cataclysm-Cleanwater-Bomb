#include "legacy_frontends/menus/advanced_inv.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/char_inventory_ops.h"
#include "domains/items/advanced_inv_area.h"
#include "domains/items/advanced_inv_listitem.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/point.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "avatar.h"
#include "game.h"
#include "imgui/imgui.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"
#include "domains/vehicles/vehicle.h"
#include "sim/world/world_runtime.h"

namespace
{
const activity_id ACT_CONSUME( "ACT_CONSUME" );
std::unique_ptr<advanced_inventory> advinv;

void populate_sort_keys( advanced_inventory_pane &pane, const Character &player_character )
{
    for( advanced_inv_listitem &entry : pane.items ) {
        switch( pane.sortby ) {
            case SORTBY_DAMAGE:
                entry.sort_value = ccb::domains::items::average_dps( *( entry.items.front() ),
                                   player_character );
                break;
            case SORTBY_AMMO:
                entry.sort_ammo_name = ccb::domains::items::ammo_sort_name( *( entry.items.front() ) );
                break;
            case SORTBY_SPOILAGE:
                entry.sort_value = ccb::domains::items::spoilage_sort_order(
                                       *( entry.items.front() ),
                                       entry.items.front().spoil_multiplier() );
                break;
            case SORTBY_PRICE:
                entry.sort_value = ccb::domains::items::price( *( entry.items.front() ), true );
                break;
            case SORTBY_PRICEPERVOLUME:
                entry.sort_value = static_cast<double>( ccb::domains::items::price(
                        *( entry.items.front() ), true ) ) /
                                   std::max( 1, entry.items.front()->volume().value() );
                break;
            case SORTBY_PRICEPERWEIGHT:
                entry.sort_value = static_cast<double>( ccb::domains::items::price(
                        *( entry.items.front() ), true ) ) /
                                   std::max<std::int64_t>( 1, entry.items.front()->weight().value() );
                break;
            default:
                break;
        }
    }
}

bool compare_ammo_entries( const advanced_inv_listitem &d1, const advanced_inv_listitem &d2,
                           bool &out )
{
    const std::string &a1 = d1.sort_ammo_name;
    const std::string &a2 = d2.sort_ammo_name;
    // There are many items with "false" ammo types (e.g.
    // scrap metal has "components") that actually is not
    // used as ammo, so we consider them as non-ammo.
    // FIXME: Remove this insane fake ammo stuff.
    const bool ammoish1 = !a1.empty() && a1 != "components" && a1 != "none" && a1 != "NULL";
    const bool ammoish2 = !a2.empty() && a2 != "components" && a2 != "none" && a2 != "NULL";
    if( ammoish1 != ammoish2 ) {
        out = ammoish1;
        return true;
    }
    if( !ammoish1 || !ammoish2 ) {
        return false;
    }
    if( a1 == a2 ) {
        // For items with the same ammo type, we sort:
        // guns > tools > magazines > ammunition
        if( d1.items.front()->is_gun() != d2.items.front()->is_gun() ) {
            out = d1.items.front()->is_gun();
            return true;
        }
        if( d1.items.front()->is_tool() != d2.items.front()->is_tool() ) {
            out = d1.items.front()->is_tool();
            return true;
        }
        if( d1.items.front()->is_magazine() && d2.items.front()->is_ammo() ) {
            out = true;
            return true;
        }
        if( d2.items.front()->is_magazine() && d1.items.front()->is_ammo() ) {
            out = false;
            return true;
        }
    }
    out = localized_compare( a1, a2 );
    return true;
}

struct advanced_inv_sorter {
    advanced_inv_sortby sortby;
    explicit advanced_inv_sorter( advanced_inv_sortby sort ) : sortby( sort ) {}

    bool operator()( const advanced_inv_listitem &d1, const advanced_inv_listitem &d2 ) const {
        // Note: the item pointer can only be null on sort by category, otherwise it is always valid.
        switch( sortby ) {
            case SORTBY_NONE:
                if( d1.idx != d2.idx ) {
                    return d1.idx < d2.idx;
                }
                break;
            case SORTBY_NAME:
                break;
            case SORTBY_WEIGHT:
                if( d1.weight != d2.weight ) {
                    return d1.weight > d2.weight;
                }
                break;
            case SORTBY_VOLUME:
                if( d1.volume != d2.volume ) {
                    return d1.volume > d2.volume;
                }
                break;
            case SORTBY_DENSITY: {
                const double density1 = static_cast<double>( d1.weight.value() ) /
                                        static_cast<double>( std::max( 1, d1.volume.value() ) );
                const double density2 = static_cast<double>( d2.weight.value() ) /
                                        static_cast<double>( std::max( 1, d2.volume.value() ) );
                if( density1 != density2 ) {
                    return density1 > density2;
                }
                break;
            }
            case SORTBY_CHARGES:
                if( d1.items.front()->charges != d2.items.front()->charges ) {
                    return d1.items.front()->charges > d2.items.front()->charges;
                }
                break;
            case SORTBY_CATEGORY:
                if( d1.cat != d2.cat ) {
                    return d1.cat < d2.cat;
                }
                break;
            case SORTBY_DAMAGE:
                if( d1.sort_value != d2.sort_value ) {
                    return d1.sort_value > d2.sort_value;
                }
                break;
            case SORTBY_AMMO: {
                bool ammo_res = false;
                if( compare_ammo_entries( d1, d2, ammo_res ) ) {
                    return ammo_res;
                }
                break;
            }
            case SORTBY_SPOILAGE:
                if( d1.sort_value != d2.sort_value ) {
                    return d1.sort_value < d2.sort_value;
                }
                break;
            case SORTBY_PRICE:
            case SORTBY_PRICEPERVOLUME:
            case SORTBY_PRICEPERWEIGHT:
                if( d1.sort_value != d2.sort_value ) {
                    return d1.sort_value > d2.sort_value;
                }
                break;
            case SORTBY_STACKS:
                if( d1.amount != d2.amount ) {
                    return d1.amount > d2.amount;
                }
                break;
        }
        // secondary sort by name and link length
        auto const sort_key = []( advanced_inv_listitem const & d ) {
            return std::make_tuple( d.name_without_prefix, d.contents_count, d.name,
                                    ccb::domains::items::link_sort_key( *( d.items.front() ) ) );
        };
        return localized_compare( sort_key( d1 ), sort_key( d2 ) );
    }
};

class query_destination_callback : public uilist_callback
{
    private:
        advanced_inventory &_adv_inv;
        void draw_squares( const uilist *menu );
    public:
        explicit query_destination_callback( advanced_inventory &adv_inv ) : _adv_inv( adv_inv ) {}
        void refresh( uilist *menu ) override {
            draw_squares( menu );
        }
        float desired_extra_space_left() override {
            cataimgui::PushMonoFont();
            float rv = ImGui::CalcTextSize( "[1][2][3]" ).x + ( 3.0 * ImGui::GetStyle().ItemSpacing.x );
            ImGui::PopFont();
            return rv;
        }
};

void query_destination_callback::draw_squares( const uilist *menu )
{
    ImGui::TableSetColumnIndex( 0 );
    ImGui::NewLine();
    ImGui::NewLine();
    ImGui::NewLine();
    cata_assert( menu->entries.size() >= 9 );
    int sel = 0;
    if( menu->previewing >= 0 && static_cast<size_t>( menu->previewing ) < menu->entries.size() ) {
        sel = _adv_inv.screen_relative_location( static_cast<aim_location>( menu->previewing + 1 ) );
    }
    cataimgui::PushMonoFont();
    for( int i = 7; i >= 1; i -= 3 ) {
        for( int ii = 0; ii <= 2; ii++ ) {
            aim_location loc = _adv_inv.screen_relative_location( static_cast<aim_location>( i + ii ) );
            std::string key = _adv_inv.get_location_key( loc );
            advanced_inv_area &square = _adv_inv.get_one_square( loc );
            bool in_vehicle = square.can_store_in_vehicle();
            const char *bracket = in_vehicle ? "<>" : "[]";
            bool canputitems = menu->entries[i + ii - 1].enabled && square.canputitems();
            nc_color bcolor = canputitems ? ( sel == loc ? h_white : c_light_gray ) : c_red;
            nc_color kcolor = canputitems ? ( sel == loc ? h_white : c_dark_gray ) : c_red;
            ImGui::PushID( i + ii );
            ImGui::BeginGroup();
            ImGui::TextColored( bcolor, "%c", bracket[0] );
            ImGui::SameLine( 0.0, 0.0 );
            ImGui::TextColored( kcolor, "%s", key.c_str() );
            ImGui::SameLine( 0.0, 0.0 );
            ImGui::TextColored( bcolor, "%c", bracket[1] );
            ImGui::EndGroup();
            ImGui::PopID();
            ImGui::SameLine();
        }
        ImGui::NewLine();
    }
    ImGui::PopFont();
}
} // namespace

void create_advanced_inv()
{
    if( !advinv ) {
        advinv = std::make_unique<advanced_inventory>();
    }
    advinv->display();
    if( uistate.transfer_save.exit_code == aim_exit::re_entry &&
        !get_avatar().mind().activity.is_null() ) {
        advinv->hide_for_activity();
    } else {
        advinv.reset();
        cancel_aim_processing();
        if( g != nullptr ) {
            g->runtime().activity_ui().aim_transfer_reset_pending = false;
        }
    }
}

void temp_hide_advanced_inv()
{
    if( advinv ) {
        advinv->temp_hide();
    }
}

// *INDENT-OFF*
advanced_inventory::advanced_inventory()
    : recalc( true )
    , src( left )
    , dest( right )
      // panes don't need initialization, they are recalculated immediately
    , squares( {
    {
        //               pos in window
        { AIM_INVENTORY, point( 25, 2 ), tripoint::zero,       _( "Inventory" ),          _( "IN" ),  "I", "ITEMS_INVENTORY", AIM_INVENTORY},
        { AIM_SOUTHWEST, point( 30, 3 ), tripoint::south_west, _( "South West" ),         _( "SW" ),  "1", "ITEMS_SW",        AIM_WEST},
        { AIM_SOUTH,     point( 33, 3 ), tripoint::south,      _( "South" ),              _( "S" ),   "2", "ITEMS_S",         AIM_SOUTHWEST},
        { AIM_SOUTHEAST, point( 36, 3 ), tripoint::south_east, _( "South East" ),         _( "SE" ),  "3", "ITEMS_SE",        AIM_SOUTH},
        { AIM_WEST,      point( 30, 2 ), tripoint::west,       _( "West" ),               _( "W" ),   "4", "ITEMS_W",         AIM_NORTHWEST},
        { AIM_CENTER,    point( 33, 2 ), tripoint::zero,       _( "Directly below you" ), _( "DN" ),  "5", "ITEMS_CE",        AIM_CENTER},
        { AIM_EAST,      point( 36, 2 ), tripoint::east,       _( "East" ),               _( "E" ),   "6", "ITEMS_E",         AIM_SOUTHEAST},
        { AIM_NORTHWEST, point( 30, 1 ), tripoint::north_west, _( "North West" ),         _( "NW" ),  "7", "ITEMS_NW",        AIM_NORTH},
        { AIM_NORTH,     point( 33, 1 ), tripoint::north,      _( "North" ),              _( "N" ),   "8", "ITEMS_N",         AIM_NORTHEAST},
        { AIM_NORTHEAST, point( 36, 1 ), tripoint::north_east, _( "North East" ),         _( "NE" ),  "9", "ITEMS_NE",        AIM_EAST},
        { AIM_DRAGGED,   point( 22, 3 ), tripoint::zero,       _( "Grabbed Vehicle" ),    _( "GR" ),  "D", "ITEMS_DRAGGED_CONTAINER", AIM_DRAGGED},
        { AIM_ALL,       point( 25, 3 ), tripoint::zero,       _( "Surrounding area" ),   _( "AL" ),  "A", "ITEMS_AROUND",    AIM_ALL},
        { AIM_CONTAINER, point( 25, 1 ), tripoint::zero,       _( "Container" ),          _( "CN" ),  "C", "ITEMS_CONTAINER", AIM_CONTAINER},
        { AIM_PARENT,    point( 22, 1 ), tripoint::zero,       "",                        "",         "X", "ITEMS_PARENT",    AIM_PARENT},
        { AIM_WORN,      point( 22, 2 ), tripoint::zero,       _( "Worn Items" ),         _( "WR" ),  "W", "ITEMS_WORN",      AIM_WORN}
    }
} )
{
    save_state = &uistate.transfer_save;
}
// *INDENT-ON*

advanced_inventory::~advanced_inventory()
{
    save_settings( false );
    if( save_state->exit_code != aim_exit::re_entry ) {
        save_state->exit_code = aim_exit::okay;
    }
    // Only refresh if we exited manually, otherwise we're going to be right back
    if( exit ) {
        ccb::domains::character::check_item_encumbrance_flag( get_player_character() );
    }
}

void advanced_inventory::save_settings( bool only_panes )
{
    if( !only_panes ) {
        save_state->active_left = ( src == left );
    }
    for( int i = 0; i < NUM_PANES; ++i ) {
        panes[i].save_settings();
    }
}

void advanced_inventory::load_settings()
{
    aim_exit aim_code = static_cast<aim_exit>( save_state->exit_code );
    panes[left].load_settings( save_state->saved_area, squares, aim_code == aim_exit::re_entry );
    panes[right].load_settings( save_state->saved_area_right, squares, aim_code == aim_exit::re_entry );
    // In-vehicle flags are set dynamically inside advanced_inventory_pane::load_settings,
    // which means the flags may end up the same even if the areas are also the same. To
    // avoid this, we use the saved in-vehicle flags instead.
    if( panes[left].get_area() == panes[right].get_area() ) {
        panes[left].set_area( squares[panes[left].get_area()], save_state->pane.in_vehicle );
        // Use the negated in-vehicle flag of the left pane to ensure different
        // in-vehicle flags.
        panes[right].set_area( squares[panes[right].get_area()], !save_state->pane.in_vehicle );
    }
    save_state->exit_code = aim_exit::none;
}

std::string advanced_inventory::get_sortname( advanced_inv_sortby sortby )
{
    switch( sortby ) {
        case SORTBY_NONE:
            return _( "none" );
        case SORTBY_NAME:
            return _( "name" );
        case SORTBY_WEIGHT:
            return _( "weight" );
        case SORTBY_VOLUME:
            return _( "volume" );
        case SORTBY_DENSITY:
            return _( "density" );
        case SORTBY_CHARGES:
            return _( "charges" );
        case SORTBY_CATEGORY:
            return _( "category" );
        case SORTBY_DAMAGE:
            return _( "offensive power" );
        case SORTBY_AMMO:
            return _( "ammo/charge type" );
        case SORTBY_SPOILAGE:
            return _( "spoilage" );
        case SORTBY_PRICE:
            return _( "barter value" );
        case SORTBY_PRICEPERVOLUME:
            return _( "barter value / volume" );
        case SORTBY_PRICEPERWEIGHT:
            return _( "barter value / weight" );
        case SORTBY_STACKS:
            return _( "amount" );
    }
    return "!BUG!";
}

bool advanced_inventory::get_square( const std::string &action, aim_location &ret )
{
    for( advanced_inv_area &s : squares ) {
        if( s.actionname == action ) {
            ret = screen_relative_location( s.id );
            return true;
        }
    }
    return false;
}

aim_location advanced_inventory::screen_relative_location( aim_location area )
{
    if( g->is_tileset_isometric() ) {
        return squares[area].relative_location;
    }
    return area;
}

std::string advanced_inventory::get_location_key( aim_location area )
{
    return squares[area].minimapname;
}

void advanced_inventory::init()
{
    Character &player_character = get_player_character();
    for( advanced_inv_area &square : squares ) {
        square.init( player_character );
    }

    panes[left].save_state = &save_state->pane;
    panes[right].save_state = &save_state->pane_right;

    load_settings();

    src = ( save_state->active_left ) ? left : right;
    dest = ( save_state->active_left ) ? right : left;

    //sanity check, badly initialized values may cause problem in move_all_items( see cata_assert() )
    if( panes[src].get_area() == AIM_ALL && panes[dest].get_area() == AIM_ALL ) {
        panes[dest].set_area( AIM_INVENTORY );
    }
}

void advanced_inventory::recalc_pane( side p )
{
    advanced_inventory_pane &pane = panes[p];
    pane.recalc = false;
    pane.items.clear();
    advanced_inventory_pane &there = panes[-p + 1];
    advanced_inv_area &other = squares[there.get_area()];
    avatar &player_character = get_avatar();
    if( pane.container &&
        pane.container_base_loc >= AIM_SOUTHWEST && pane.container_base_loc <= AIM_ALL ) {

        const tripoint_rel_ms offset = player_character.pos_abs() - pane.container.pos_abs();

        // If container is no longer adjacent or on the player's z-level, nullify it.
        if( std::abs( offset.x() ) > 1 || std::abs( offset.y() ) > 1 ||
            player_character.posz() != pane.container.pos_abs().z() ) {

            pane.container = item_location::nowhere;
            pane.container_base_loc = NUM_AIM_LOCATIONS;
        } else if( pane.container_base_loc <= AIM_NORTHEAST ) {
            pane.container_base_loc = static_cast<aim_location>( ( offset.y() + 1 ) * 3 - offset.x() + 2 );
        }
    }
    // Add items from the source location or in case of all 9 surrounding squares,
    // add items from several locations.
    if( pane.get_area() == AIM_ALL ) {
        advanced_inv_area &alls = squares[AIM_ALL];
        alls.volume = 0_ml;
        alls.weight = 0_gram;
        std::set<std::pair<const vehicle *, int>> seen_veh_parts;
        for( advanced_inv_area &s : squares ) {
            // All the surrounding squares, nothing else
            if( s.id < AIM_SOUTHWEST || s.id > AIM_NORTHEAST ) {
                continue;
            }

            // To allow the user to transfer all items from all surrounding squares to
            // a specific square, filter out items that are already on that square.
            // e.g. left pane AIM_ALL, right pane AIM_NORTH. The user holds the
            // enter key down in the left square and moves all items to the other side.
            const bool same = other.is_same( s );

            // Deal with squares with ground + vehicle storage
            // Also handle the case when the other tile covers vehicle
            // or the ground below the vehicle.
            if( s.can_store_in_vehicle() && !( same && there.in_vehicle() ) ) {
                bool do_vehicle = there.get_area() == s.id ? !there.in_vehicle() : true;
                pane.add_items_from_area( s, do_vehicle, &seen_veh_parts );
                alls.volume += s.volume_veh;
                alls.weight += s.weight_veh;
            }

            // Add map items
            if( !same || there.in_vehicle() ) {
                pane.add_items_from_area( s );
                alls.volume += s.volume;
                alls.weight += s.weight;
            }
        }
    } else {
        pane.add_items_from_area( squares[pane.get_area()] );
    }

    // Sorting can compare the same item many times; evaluate expensive keys once.
    if( pane.items.size() > 1 ) {
        populate_sort_keys( pane, player_character );
    }
    std::stable_sort( pane.items.begin(), pane.items.end(), advanced_inv_sorter( pane.sortby ) );

    // Attempt to move to the target item if there is one.
    const auto find_target_index = [&]( const item_location &target ) -> std::optional<int> {
        if( !target ) {
            return std::nullopt;
        }
        for( size_t i = 0; i < pane.items.size(); i++ ) {
            for( const item_location &loc : pane.items[i].items ) {
                if( loc == target ) {
                    return static_cast<int>( i );
                }
            }
        }
        return std::nullopt;
    };
    const bool has_pending_target =
        pane.target_item_after_recalc ||
        pane.fallback_target_item_after_recalc ||
        pane.expected_removed_item_after_recalc;
    if( player_character.mind().activity.is_null() && has_pending_target ) {
        if( const std::optional<int> still_present =
                find_target_index( pane.expected_removed_item_after_recalc ) ) {
            pane.index = *still_present;
        } else if( const std::optional<int> found =
                       find_target_index( pane.target_item_after_recalc ) ) {
            pane.index = *found;
        } else if( const std::optional<int> fallback =
                       find_target_index( pane.fallback_target_item_after_recalc ) ) {
            pane.index = *fallback;
        }
        pane.target_item_after_recalc = item_location::nowhere;
        pane.fallback_target_item_after_recalc = item_location::nowhere;
        pane.expected_removed_item_after_recalc = item_location::nowhere;
    }
}

void advanced_inventory::swap_panes()
{
    // Switch left and right pane.
    std::swap( panes[left], panes[right] );
    // Switch save states
    std::swap( panes[left].save_state, panes[right].save_state );
    // Switch currently selected item
    std::swap( panes[left].target_item_after_recalc, panes[right].target_item_after_recalc );
    std::swap( panes[left].fallback_target_item_after_recalc,
               panes[right].fallback_target_item_after_recalc );
    std::swap( panes[left].expected_removed_item_after_recalc,
               panes[right].expected_removed_item_after_recalc );
    // Window pointer must be unchanged!
    std::swap( panes[left].window, panes[right].window );
    // Recalculation required for weight & volume
    recalc = true;
}

void advanced_inventory::do_return_entry()
{
    // Reinitializing after an activity must retain the selected source pane.
    save_settings( false );
    uistate.open_menu = create_advanced_inv;
    save_state->exit_code = aim_exit::re_entry;
}

void advanced_inventory::temp_hide()
{
    ui = nullptr;
    shortcut_context.reset();
    do_return_entry();
    cancel_aim_processing();
    if( g != nullptr ) {
        g->runtime().activity_ui().aim_transfer_reset_pending = false;
    }
}

void advanced_inventory::hide_for_activity()
{
    // Transfers return to this UI, so keep its adaptor and move-all progress.
    // Consuming can reopen a different menu; hide AIM to avoid a stale overlay.
    if( get_avatar().mind().activity.id() == ACT_CONSUME ) {
        temp_hide();
    }
}

bool advanced_inventory::is_processing() const
{
    return save_state->re_enter_move_all != aim_entry::START;
}

bool advanced_inventory::query_destination( aim_location &def )
{
    if( def != AIM_ALL ) {
        if( squares[def].canputitems( panes[dest].container ) ) {
            return true;
        }
        popup_getkey( _( "You can't put items there." ) );
        return false;
    }

    uilist menu;
    menu.text = _( "Select destination" );
    query_destination_callback cb( *this );
    menu.callback = &cb;

    std::vector<aim_location> ordered_locs;
    static_assert( AIM_NORTHEAST - AIM_SOUTHWEST == 8,
                   "Expected 9 contiguous directions in the aim_location enum" );
    for( int i = AIM_SOUTHWEST; i <= AIM_NORTHEAST; i++ ) {
        ordered_locs.push_back( screen_relative_location( static_cast<aim_location>( i ) ) );
    }
    Character &player_character = get_player_character();
    for( aim_location &ordered_loc : ordered_locs ) {
        advanced_inv_area &s = squares[ordered_loc];
        const int size = s.get_item_count( player_character );
        std::string prefix = string_format( "%2d/%d", size, max_item_in_square );
        if( size >= max_item_in_square ) {
            prefix += _( " (FULL)" );
        }
        const bool enabled = s.canputitems() && s.id != panes[src].get_area();
        if( s.veh != nullptr ) {
            menu.addentry_col( ordered_loc, enabled, get_location_key( ordered_loc )[0],
                               prefix + " " + s.name, s.veh->name );
        } else {
            menu.addentry( ordered_loc, enabled, get_location_key( ordered_loc )[0],
                           prefix + " " + s.name );
        }
    }
    menu.selected = save_state->last_popup_dest - AIM_SOUTHWEST;
    menu.query();
    if( menu.ret >= AIM_SOUTHWEST && menu.ret <= AIM_NORTHEAST ) {
        cata_assert( squares[menu.ret].canputitems() );
        def = static_cast<aim_location>( menu.ret );
        panes[dest].set_area( squares[def], true );
        save_state->last_popup_dest = menu.ret;
        return true;
    }
    return false;
}

void advanced_inventory::refresh_minimap()
{
    if( is_processing() ) {
        return;
    }
    draw_border( mm_border );
    if( panes[src].get_area() == AIM_ALL || panes[dest].get_area() == AIM_ALL ) {
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( mm_border, point( 1, 0 ), c_light_gray, utf8_truncate( _( "All" ), minimap_width ) );
    }
    wnoutrefresh( mm_border );
    wnoutrefresh( minimap );
}

void advanced_inventory::draw_minimap()
{
    static const std::array<aim_location, 3> player_locations = {
        { AIM_CENTER, AIM_INVENTORY, AIM_WORN }
    };
    static const std::array<side, NUM_PANES> sides = { { left, right } };
    tripoint pc = { getmaxx( minimap ) / 2, getmaxy( minimap ) / 2, 0 };
    Character &player_character = get_player_character();
    map_draw_ui::draw( get_map(), minimap, player_character.pos_bub() );
    for( const side s : sides ) {
        char sym = get_minimap_sym( s );
        if( sym == '\0' ) {
            continue;
        }
        advanced_inv_area sq = squares[panes[s].get_area()];
        tripoint pt = pc + sq.off.raw();
        nc_color cl = sq.id == AIM_INVENTORY || sq.id == AIM_WORN ?
                      invert_color( c_light_cyan ) : c_light_cyan.blink();
        mvwputch( minimap, pt.xy(), cl, sym );
    }

    bool invert_left = false;
    bool invert_right = false;
    const auto is_selected = [this]( const aim_location & where, size_t side ) {
        return where == this->panes[side].get_area();
    };
    for( const aim_location &loc : player_locations ) {
        invert_left |= is_selected( loc, 0 );
        invert_right |= is_selected( loc, 1 );
    }
    if( !invert_left || !invert_right ) {
        creature_ui::draw( player_character, minimap, player_character.pos_bub(),
                           invert_left || invert_right );
    }
}

char advanced_inventory::get_minimap_sym( side p ) const
{
    static const std::array<char, NUM_PANES> c_side = { { 'L', 'R' } };
    static const std::array<char, NUM_PANES> d_side = { { '^', 'v' } };
    static const std::array<char, NUM_AIM_LOCATIONS> g_nome = { {
            '@', '#', '#', '#', '#', '@', '#',
            '#', '#', '#', 'D', '^', 'C', '@'
        }
    };
    char ch = g_nome[panes[p].get_area()];
    switch( ch ) {
        case '@':
            ch = d_side[panes[-p + 1].get_area() == AIM_CENTER];
            break;
        case '#':
            ch = panes[p].in_vehicle() ? 'V' : c_side[p];
            break;
        case '^':
            ch ^= ch;
            break;
    }
    return ch;
}
