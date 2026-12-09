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

void inventory_pick_selector::refresh_after_use( const item_location &it )
{
    // Reload the list so the just-used item moves to its new slot, and keep
    // the selection on the next item after the one that was used.
    const item_location next_item = get_item_to_highlight_after_use( get_active_column(), it );
    clear_items();
    add_character_items( u );
    if( next_item ) {
        highlight_one_of( { next_item } );
    }
}

bool inventory_pick_selector::wield_highlighted()
{
    inventory_entry &selected = get_active_column().get_highlighted();
    if( !selected.is_item() ) {
        return false;
    }

    item_location it = selected.any_item();
    // Snapshot the name first: wear/wield may replace the item object on
    // failure (rollback creates a copy), invalidating the location.
    const std::string item_name = it->display_name();
    // Pre-check first: the common "can't wield" case is caught without ever
    // touching the item, so the list stays valid and the reason is specific.
    const ret_val<void> check = u.can_wield( *it );
    if( !check.success() ) {
        popup_getkey( check.c_str() );
        return false;
    }
    // Wield immediately (like the game's w key) so the item state changes
    // while the menu stays open; an activity would only run after closing it.
    // The contents change handler matches the item action menu path: sealed
    // pockets holding the item are unsealed and spill/on-contents handling
    // runs after the item is taken.
    contents_change_handler handler;
    handler.unseal_pocket_containing( it );
    const bool wielded = u.wield( it );
    handler.handle_by( u );
    if( wielded ) {
        refresh_after_use( it );
        return true;
    }
    // Failed wield after a successful pre-check (e.g. state changed): rebuild
    // the list so the menu never dereferences dangling locations.
    refresh_after_use( item_location() );
    popup_getkey( _( "You can't wield the %s." ), item_name );

    return false;
}

bool inventory_pick_selector::wear_highlighted()
{
    inventory_entry &selected = get_active_column().get_highlighted();
    if( !selected.is_item() ) {
        return false;
    }

    item_location it = selected.any_item();
    // Snapshot the name first: wear/wield may replace the item object on
    // failure (rollback creates a copy), invalidating the location.
    const std::string item_name = it->display_name();
    // Pre-check first: the common "can't wear" case is caught without ever
    // touching the item, so the list stays valid and the reason is specific.
    const ret_val<void> check = u.can_wear( *it );
    if( !check.success() ) {
        popup_getkey( check.c_str() );
        return false;
    }
    // Wear immediately (like the game's W key), keeping the menu open.
    // The contents change handler matches the item action menu path: sealed
    // pockets holding the item are unsealed and spill/on-contents handling
    // runs after the item is taken.
    contents_change_handler handler;
    handler.unseal_pocket_containing( it );
    const auto wear_result = u.wear( it );
    handler.handle_by( u );
    if( wear_result ) {
        refresh_after_use( it );
        return true;
    }
    // Failed wear after a successful pre-check (e.g. the interactive prompt
    // was cancelled): the rollback replaced the item with a copy, which
    // invalidates every entry location — rebuild the list before the next
    // redraw so the menu never dereferences dangling locations.
    refresh_after_use( item_location() );
    popup_getkey( _( "You can't wear the %s." ), item_name );

    return false;
}

inventory_selector::header_stats container_inventory_selector::get_raw_stats() const
{
    pocket_constraint container_constraints = loc.get_pocket_constraints_recursive();
    std::vector<pocket_with_constraint> pockets;
    units::volume rigid_capacity = 0_ml;
    units::volume flex_capacity = 0_ml;
    units::volume flex_contents = 0_ml;
    for( const item_pocket *p : ccb::domains::items::get_container_pockets( *(loc) ) ) {
        pocket_constraint pc( p );
        pc.constrain_by( container_constraints );
        pockets.emplace_back( p, pc );

        if( p->rigid() ) {
            rigid_capacity += p->volume_capacity();
        } else {
            flex_capacity += p->volume_capacity();
            flex_contents += p->contents_volume();
        }
    }

    std::string weight_label_override = _( "Contents Weight:" );
    return get_pocket_summary_header_stats(
               ccb::domains::items::get_total_contained_weight( *(loc) ),
               std::min( ccb::domains::items::get_total_weight_capacity( *(loc) ), container_constraints.weight_capacity ),
               ccb::domains::items::get_contents_volume( *(loc) ),
               rigid_capacity + std::min( container_constraints.remaining_volume + flex_contents, flex_capacity ),
               pockets, true,
               &weight_label_override, nullptr
           );
}

ammo_inventory_selector::ammo_inventory_selector( Character &you,
        const item_location &reload_loc, const inventory_selector_preset &preset ) :
    inventory_selector( you, preset ), reload_loc( reload_loc )
{
    ctxt.register_action( "INCREASE_COUNT" );
    ctxt.register_action( "DECREASE_COUNT" );

    force_single_column = true;
}

std::vector<reload_target> get_possible_reload_targets( const item_location &target )
{
    std::vector<reload_target> opts;

    // Keep this outside append_owner: older MSVC versions cannot copy the
    // inline filter lambda through the outer lambda's generated closure.
    static const auto pocket_filter = []( const item_pocket & ) {
        return true;
    };
    auto append_owner = [&opts]( const item_location & owner ) {
        // pocket_index is the position in contents (stable across empty
        // wells), not the position in magazines_current().
        const bool multimag = ccb::domains::items::uses_firing_requirements( *(owner) );
        int idx = 0;
        for( const item_pocket *p : ccb::domains::items::get_pockets( *(owner),  pocket_filter ) ) {
            if( p->is_type( pocket_type::MAGAZINE_WELL ) ) {
                reload_target well;
                well.target = owner;
                well.owner = owner;
                well.pocket_index = idx;
                well.ui_well_index = idx;
                well.kind = reload_target::kind::well;
                opts.push_back( well );

                if( const item *mag = p->magazine_current() ) {
                    reload_target mag_target;
                    mag_target.target = item_location( owner, const_cast<item *>( mag ) );
                    mag_target.owner = owner;
                    mag_target.pocket_index = -1;
                    mag_target.ui_well_index = idx;
                    mag_target.kind = reload_target::kind::loaded_mag;
                    opts.push_back( mag_target );
                }
            } else if( multimag && p->is_type( pocket_type::MAGAZINE ) &&
                       p->get_pocket_data() != nullptr &&
                       !p->get_pocket_data()->ammo_restriction.empty() ) {
                // Integral MAGAZINE on a multimag host: surface as its own
                // target so loose ammo reaches it past sibling wells.
                reload_target mag_pocket;
                mag_pocket.target = owner;
                mag_pocket.owner = owner;
                mag_pocket.pocket_index = idx;
                mag_pocket.ui_well_index = idx;
                mag_pocket.kind = reload_target::kind::integral_magazine;
                opts.push_back( mag_pocket );
            }
            ++idx;
        }
        // Owner-level fallback for hosts without a pocket-level target
        // (integral mag, watertight container) so loose ammo discovery
        // still has a destination.
        bool has_dest = false;
        for( const reload_target &rt : opts ) {
            if( rt.owner == owner ) {
                has_dest = true;
                break;
            }
        }
        if( !has_dest ) {
            reload_target self;
            self.target = owner;
            self.owner = owner;
            self.pocket_index = -1;
            self.ui_well_index = -1;
            self.kind = reload_target::kind::loaded_mag;
            opts.push_back( self );
        }
    };

    append_owner( target );
    for( const item *mod : ccb::domains::items::gunmods( *(target) ) ) {
        append_owner( item_location( target, const_cast<item *>( mod ) ) );
    }

    return opts;
}

// Well and integral-magazine entries gate on owner-level (gun ammo type) AND
// pocket-level (item id, fullness) compatibility. Loaded-mag delegates.
static bool reload_target_accepts( const reload_target &rt, const item_location &ammo )
{
    if( rt.kind == reload_target::kind::well ||
        rt.kind == reload_target::kind::integral_magazine ) {
        if( !rt.owner.can_reload_with( ammo, true ) ) {
            return false;
        }
        int idx = 0;
        for( const item_pocket *p : ccb::domains::items::get_pockets( *(rt.owner),  []( const item_pocket & ) {
        return true;
    } ) ) {
            if( idx == rt.pocket_index ) {
                if( rt.kind == reload_target::kind::well ) {
                    return p->is_type( pocket_type::MAGAZINE_WELL ) &&
                           p->can_reload_with( *ammo, true );
                }
                return p->is_type( pocket_type::MAGAZINE ) &&
                       p->can_reload_with( *ammo, true );
            }
            ++idx;
        }
        return false;
    }
    return rt.target.can_reload_with( ammo, true );
}

const reload_target *find_matching_reload_target(
    const std::vector<reload_target> &targets, const item_location &ammo )
{
    for( const reload_target &rt : targets ) {
        if( reload_target_accepts( rt, ammo ) ) {
            return &rt;
        }
    }
    return nullptr;
}

std::vector<const reload_target *> find_all_matching_reload_targets(
    const std::vector<reload_target> &targets, const item_location &ammo )
{
    std::vector<const reload_target *> out;
    for( const reload_target &rt : targets ) {
        if( reload_target_accepts( rt, ammo ) ) {
            out.push_back( &rt );
        }
    }
    return out;
}

// todo: this should happen when the entries are created, but that's a different refactoring
void ammo_inventory_selector::set_all_entries_chosen_count()
{
    const std::vector<reload_target> targets = get_possible_reload_targets( reload_loc );

    // One synthetic category per (owner, ui_well_index) renders as a header
    // between groups. Build once per selector lifetime; clearing would dangle
    // pointers held by inventory_entry::custom_category.
    std::map<std::pair<const item *, int>, const item_category *> cat_map;
    const bool wants_separators = targets.size() > 1;
    if( wants_separators && reload_well_categories.empty() ) {
        int sort_rank = 0;
        for( const reload_target &rt : targets ) {
            const std::pair<const item *, int> key{ rt.owner.get_item(), rt.ui_well_index };
            if( cat_map.count( key ) ) {
                continue;
            }
            std::string label;
            if( rt.kind == reload_target::kind::well ) {
                const item_pocket *well = nullptr;
                int idx = 0;
                for( const item_pocket *p : ccb::domains::items::get_pockets( *(rt.owner),  []( const item_pocket & ) {
                return true;
            } ) ) {
                    if( idx == rt.pocket_index ) {
                        well = p;
                        break;
                    }
                    ++idx;
                }
                const pocket_data *pd = well ? well->get_pocket_data() : nullptr;
                const std::string display = pd ? pd->pocket_name.translated() : std::string();
                if( !display.empty() ) {
                    label = display;
                } else if( well != nullptr && !well->magazine_default().is_null() ) {
                    label = string_format( _( "%s well" ), item::nname( well->magazine_default() ) );
                } else {
                    label = _( "magazine well" );
                }
            } else if( rt.target ) {
                label = string_format( _( "top up %s" ), rt.target->tname() );
            }
            if( rt.owner != reload_loc ) {
                label = string_format( _( "%s: %s" ), rt.owner->tname(), label );
            }
            translation header = no_translation( label );
            reload_well_categories.emplace_back(
                item_category_id( "RELOAD_WELL_" + std::to_string( reload_well_categories.size() ) ),
                header, header, sort_rank++ );
            cat_map[key] = &reload_well_categories.back();
        }
    } else if( wants_separators ) {
        // Subsequent calls: rebuild the map using existing category pointers.
        std::set<std::pair<const item *, int>> seen;
        auto cat_it = reload_well_categories.begin();
        for( const reload_target &rt : targets ) {
            const std::pair<const item *, int> key{ rt.owner.get_item(), rt.ui_well_index };
            if( !seen.insert( key ).second ) {
                continue;
            }
            if( cat_it == reload_well_categories.end() ) {
                break;
            }
            cat_map[key] = &*cat_it;
            ++cat_it;
        }
    }

    for( inventory_column *col : columns ) {
        for( inventory_entry *entry : col->get_entries( return_item, true ) ) {
            item_location it = entry->any_item();
            const reload_target *match = find_matching_reload_target( targets, it );
            if( match == nullptr ) {
                continue;
            }
            item::reload_option tmp_opt( &u, match->target, it, match->pocket_index );
            int count = entry->get_available_count();
            if( it->has_flag( flag_SPEEDLOADER ) || it->has_flag( flag_SPEEDLOADER_CLIP ) ) {
                count = it->ammo_remaining( );
            }
            tmp_opt.qty( count );
            entry->chosen_count = tmp_opt.qty();
            const std::pair<const item *, int> key{ match->owner.get_item(), match->ui_well_index };
            const auto cit = cat_map.find( key );
            if( cit != cat_map.end() ) {
                entry->set_custom_category( cit->second );
            }
        }
    }
}

void ammo_inventory_selector::mod_chosen_count( inventory_entry &entry, int value )
{
    if( !entry.any_item()->is_ammo() ) {
        return;
    }
    const std::vector<reload_target> targets = get_possible_reload_targets( reload_loc );
    const reload_target *match = find_matching_reload_target( targets, entry.any_item() );
    if( match != nullptr ) {
        item::reload_option tmp_opt( &u, match->target, entry.any_item(), match->pocket_index );
        tmp_opt.qty( entry.chosen_count + value );
        entry.chosen_count = tmp_opt.qty();
    }
    const item_location loc = entry.any_item();
    if( std::find( player_adjusted_ammo_locs.begin(), player_adjusted_ammo_locs.end(), loc ) ==
        player_adjusted_ammo_locs.end() ) {
        player_adjusted_ammo_locs.push_back( loc );
    }

    entry.make_entry_cell_cache( preset );
    on_change( entry );
}

drop_location ammo_inventory_selector::execute()
{
    shared_ptr_fast<ui_adaptor> ui = create_or_get_ui_adaptor();
    debug_print_timer( tp_start() );
    while( true ) {
        ui_manager::redraw();
        const inventory_input input = get_input();

        if( input.entry != nullptr ) {
            if( input.action == "MOUSE_MOVE" ) {
                if( highlight( input.entry->any_item() ) ) {
                    ui_manager::redraw();
                }
            } else if( input.action == "ANY_INPUT" || input.action == "SELECT" ) {
                const item_location chosen_loc = input.entry->any_item();
                last_player_adjusted = std::find( player_adjusted_ammo_locs.begin(),
                                                  player_adjusted_ammo_locs.end(),
                                                  chosen_loc ) != player_adjusted_ammo_locs.end();
                return { chosen_loc, static_cast<int>( input.entry->chosen_count ) };
            } else {
                if( highlight( input.entry->any_item() ) ) {
                    ui_manager::redraw();
                }
                on_input( input );
            }
        } else if( input.action == "QUIT" ) {
            last_player_adjusted = false;
            return drop_location();
        } else if( input.action == "CONFIRM" ) {
            const inventory_entry &highlighted = get_active_column().get_highlighted();
            if( highlighted && highlighted.is_selectable() ) {
                const item_location chosen_loc = highlighted.any_item();
                last_player_adjusted = std::find( player_adjusted_ammo_locs.begin(),
                                                  player_adjusted_ammo_locs.end(),
                                                  chosen_loc ) != player_adjusted_ammo_locs.end();
                return { chosen_loc, static_cast<int>( highlighted.chosen_count ) };
            }
        } else if( input.action == "INCREASE_COUNT" ) {
            inventory_entry &highlighted = get_active_column().get_highlighted();
            mod_chosen_count( highlighted, 1 );
        } else if( input.action == "DECREASE_COUNT" ) {
            inventory_entry &highlighted = get_active_column().get_highlighted();
            mod_chosen_count( highlighted, -1 );
        } else {
            on_input( input );
        }
    }
}

void inventory_selector::action_examine( const item_location &sitem )
{
    // Code below pulled from the action_examine function in advanced_inv.cpp
    std::vector<iteminfo> vThisItem;
    std::vector<iteminfo> vDummy;

    ccb::domains::items::info( *(sitem), true, vThisItem, u.world() );
    vThisItem.insert( vThisItem.begin(),
    { {}, string_format( _( "Location: %s" ), sitem.describe( &u ) ) } );

    item_info_data data( sitem->tname( 1, tname::unprefixed_tname, true ), sitem->type_name(),
                         vThisItem, vDummy );
    data.handle_scrolling = true;
    data.arrow_scrolling = true;
    int maxwidth = std::max( FULL_SCREEN_WIDTH, TERMX );
    int width = std::min( 80, maxwidth );
    iteminfo_window info_window( data, point( maxwidth / 2 - width / 2, -1 ), width, 0 );
    info_window.execute();
}

static void mark_parent_and_child_highlights( inventory_entry *entry, bool selected_has_parent,
        const item_location &parent, const inventory_entry &selected )
{
    if( selected_has_parent ) {
        for( const item_location &test_loc : entry->locations ) {
            if( test_loc == parent ) {
                entry->highlight_as_parent = true;
                break;
            }
        }
    }
    if( !entry->any_item().has_parent() ) {
        return;
    }
    for( const item_location &location : selected.locations ) {
        if( entry->any_item().parent_item() == location ) {
            entry->highlight_as_child = true;
        }
    }
}

void inventory_selector::highlight()
{
    const inventory_entry &selected = get_active_column().get_highlighted();
    if( !selected.is_item() ) {
        return;
    }
    item_location parent = item_location::nowhere;
    bool selected_has_parent = false;
    if( selected.is_item() && selected.any_item().has_parent() ) {
        parent = selected.any_item().parent_item();
        selected_has_parent = true;
    }
    for( const inventory_column *column : get_all_columns() ) {
        for( inventory_entry *entry : column->get_entries( return_item ) ) {
            mark_parent_and_child_highlights( entry, selected_has_parent, parent, selected );
        }
    }
}

inventory_multiselector::inventory_multiselector( Character &p,
        const inventory_selector_preset &preset,
        const std::string &selection_column_title,
        const GetStats &get_stats,
        const bool allow_select_contained ) :
    inventory_selector( p, preset ),
    allow_select_contained( allow_select_contained ),
    selection_col( new selection_column( "SELECTION_COLUMN", selection_column_title ) ),
    get_stats( get_stats )
{
    ctxt.register_action( "TOGGLE_ENTRY", to_translation( "Mark/unmark selected item" ) );
    ctxt.register_action( "MARK_WITH_COUNT",
                          to_translation( "Mark a specific amount of selected item" ) );
    ctxt.register_action( "TOGGLE_NON_FAVORITE", to_translation( "Mark/unmark non-favorite items" ) );
    ctxt.register_action( "INCREASE_COUNT" );
    ctxt.register_action( "DECREASE_COUNT" );

    max_chosen_count = std::numeric_limits<decltype( max_chosen_count )>::max();
    set_invlet_type( inventory_selector::SELECTOR_INVLET_ALPHA );

    for( inventory_column * const &elem : get_all_columns() ) {
        elem->set_multiselect( true );
    }
    append_column( *selection_col );
}

void inventory_multiselector::toggle_entry( inventory_entry &entry, size_t count )
{
    set_chosen_count( entry, count );
    on_toggle();
    selection_col->prepare_paging();
}

void inventory_multiselector::rearrange_columns( size_t client_width )
{
    selection_col->set_visibility( true );
    inventory_selector::rearrange_columns( client_width );
    selection_col->set_visibility( !is_overflown( client_width ) );
}

void inventory_multiselector::set_chosen_count( inventory_entry &entry, size_t count )
{
    const item_location &it = entry.any_item();

    /* Since we're modifying selection of this entry, we need to clear out
       anything that's been set before.
     */
    for( const item_location &loc : entry.locations ) {
        for( auto iter = to_use.begin(); iter != to_use.end(); ) {
            if( iter->first == loc ) {
                iter = to_use.erase( iter );
            } else {
                ++iter;
            }
        }
    }

    if( count == 0 ) {
        entry.chosen_count = 0;
    } else {
        size_t size_before = to_use.size();
        entry.chosen_count = std::min( {count, max_chosen_count, entry.get_available_count() } );
        if( it->count_by_charges() ) {
            auto iter = find_if( to_use.begin(),
            to_use.begin() + size_before, [&it]( const drop_location & drop ) {
                return drop.first == it;
            } );
            if( iter == to_use.begin() + size_before ) {
                to_use.emplace_back( it, static_cast<int>( entry.chosen_count ) );
            }
        } else {
            for( const item_location &loc : entry.locations ) {
                if( count == 0 ) {
                    break;
                }
                auto iter = find_if( to_use.begin(),
                to_use.begin() + size_before, [&loc]( const drop_location & drop ) {
                    return drop.first == loc;
                } );
                if( iter == to_use.begin() + size_before ) {
                    to_use.emplace_back( loc, 1 );
                }
                count--;
            }
        }
    }

    on_change( entry );
}

