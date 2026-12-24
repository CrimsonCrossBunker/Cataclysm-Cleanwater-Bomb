#include "legacy_frontends/menus/pet_inventory_ui.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/creatures/pet_slot.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_location.h"
#include "domains/systems/color.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "item.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/pet_transfer_ui.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/creatures/monster_pet_ops.h"

namespace
{
const damage_type_id damage_bash( "bash" );
const damage_type_id damage_cut( "cut" );
const damage_type_id damage_stab( "stab" );
} // namespace

namespace pet_inventory_ui
{
namespace
{
using ui_detail::draw_detail_box;
using ui_detail::draw_table_pane;
using ui_detail::menu_layout;
using ui_detail::pane_cursor;
using ui_detail::pane_row;
using ui_detail::pane_side;
using ui_detail::pane_visible_lines;
using ui_detail::pet_inventory_context;

struct equipment_candidate {
    item_location location;
    std::vector<pet_slot_id> compatible_slots;
};

std::string equipment_summary( const item &equipment )
{
    if( ccb::domains::items::is_pet_armor( equipment ) ) {
        return string_format( _( "%.1f %s; bash %.1f cut %.1f stab %.1f" ),
                              convert_weight( equipment.weight() ), weight_units(),
                              ccb::domains::items::resist( equipment, damage_bash ),
                              ccb::domains::items::resist( equipment, damage_cut ),
                              ccb::domains::items::resist( equipment, damage_stab ) );
    }
    return string_format( _( "Weight: %.1f %s" ), convert_weight( equipment.weight() ),
                          weight_units() );
}

std::vector<pet_slot_id> collect_eligible_pet_slots( const monster &pet )
{
    std::set<pet_slot_id> eligible_slots;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( ( !slot.mount_only || pet.has_flag( mon_flag_PET_MOUNTABLE ) ) &&
            ( slot.bodytypes.empty() || slot.bodytypes.count( pet.type->bodytype ) != 0 ) ) {
            eligible_slots.insert( slot.id );
        }
    }

    std::vector<pet_slot_id> slots;
    std::set<pet_slot_id> added_slots;
    std::function<void( const pet_slot_id & )> append_slot_group;
    append_slot_group = [&]( const pet_slot_id & slot_id ) {
        if( eligible_slots.count( slot_id ) == 0 || !added_slots.insert( slot_id ).second ) {
            return;
        }
        slots.push_back( slot_id );
        for( const pet_slot_id &child : slot_id.obj().sub_slots ) {
            append_slot_group( child );
        }
    };
    for( const pet_slot &slot : get_all_pet_slots() ) {
        const std::optional<pet_slot_id> parent = get_pet_slot_parent( slot.id );
        if( eligible_slots.count( slot.id ) > 0 &&
            ( !parent || eligible_slots.count( *parent ) == 0 ) ) {
            append_slot_group( slot.id );
        }
    }
    for( const pet_slot_id &slot_id : eligible_slots ) {
        append_slot_group( slot_id );
    }
    return slots;
}

std::vector<equipment_candidate> equipment_candidates( Character &who, const monster &pet,
        const std::vector<pet_slot_id> &slots )
{
    std::vector<equipment_candidate> result;
    for( item_location &candidate : ui_detail::character_transfer_items( who ) ) {
        if( !candidate || candidate->typeId().is_empty() || candidate->typeId().is_null() ) {
            continue;
        }
        equipment_candidate entry;
        entry.location = candidate;
        for( const pet_slot_id &slot_id : slots ) {
            if( ccb::domains::creatures::pet_slot_available( pet,  slot_id ) &&
                !ccb::domains::creatures::has_pet_equipment( pet,  slot_id ) &&
                slot_id.obj().accepts( *candidate, pet ) ) {
                entry.compatible_slots.push_back( slot_id );
            }
        }
        if( !entry.compatible_slots.empty() ) {
            result.push_back( std::move( entry ) );
        }
    }
    return result;
}

bool candidate_supports_slot( const equipment_candidate &candidate, const pet_slot_id &slot )
{
    return std::find( candidate.compatible_slots.begin(), candidate.compatible_slots.end(), slot ) !=
           candidate.compatible_slots.end();
}

std::string candidate_slot_names( const equipment_candidate &candidate )
{
    std::string result;
    for( const pet_slot_id &slot : candidate.compatible_slots ) {
        if( !result.empty() ) {
            result += ", ";
        }
        result += slot.obj().name.translated();
    }
    return result;
}

std::optional<pet_slot_id> selected_slot( const std::vector<pet_slot_id> &slots,
        pane_cursor &slot_cursor )
{
    if( slots.empty() ) {
        return std::nullopt;
    }
    slot_cursor.selected = std::clamp( slot_cursor.selected, 0,
                                       static_cast<int>( slots.size() ) - 1 );
    return slots[slot_cursor.selected];
}

std::optional<pet_slot_id> choose_slot_for_candidate( const equipment_candidate &candidate,
        const std::vector<pet_slot_id> &slots, pane_cursor &slot_cursor )
{
    const std::optional<pet_slot_id> current = selected_slot( slots, slot_cursor );
    if( current && candidate_supports_slot( candidate, *current ) ) {
        return current;
    }
    if( candidate.compatible_slots.size() == 1 ) {
        return candidate.compatible_slots.front();
    }
    uilist menu;
    menu.text = string_format( _( "Install %s in which slot?" ),
                               candidate.location->display_name() );
    for( std::size_t index = 0; index < candidate.compatible_slots.size(); ++index ) {
        menu.addentry( static_cast<int>( index ), true, -1,
                       candidate.compatible_slots[index].obj().name.translated() );
    }
    menu.query();
    if( menu.ret < 0 || menu.ret >= static_cast<int>( candidate.compatible_slots.size() ) ) {
        return std::nullopt;
    }
    return candidate.compatible_slots[menu.ret];
}

bool install_candidate( Character &player, monster &pet, const std::vector<pet_slot_id> &slots,
                        const equipment_candidate &candidate, const pet_slot_id &slot_id,
                        pane_cursor &slot_cursor, pane_side &active )
{
    item_location selected = candidate.location;
    if( !selected || !slot_id.is_valid() || !candidate_supports_slot( candidate, slot_id ) ) {
        return false;
    }
    const ret_val<void> installed = install_equipment( player, pet, slot_id, selected );
    if( !installed.success() ) {
        popup( installed.str() );
        return false;
    }
    const auto slot_iter = std::find( slots.begin(), slots.end(), slot_id );
    if( slot_iter != slots.end() ) {
        slot_cursor.selected = std::distance( slots.begin(), slot_iter );
    }
    active = pane_side::right;
    return true;
}

bool remove_from_slot( Character &player, monster &pet, const pet_slot_id &slot_id )
{
    const pet_slot &slot = slot_id.obj();
    if( slot.min_storage > 0_ml && ccb::domains::creatures::pet_storage_count( pet ) == 1 &&
        !pet.inv.empty() ) {
        popup( _( "Move the stored items out of the animal before removing its last storage item." ) );
        return false;
    }
    cata::value_ptr<item> removed = ccb::domains::creatures::remove_pet_equipment( pet,  slot_id );
    if( !removed ) {
        popup( _( "Remove equipment from dependent slots first." ) );
        return false;
    }
    player.i_add( *removed );
    ccb::domains::character::flag_encumbrance( player );
    player.mod_moves( -200 );
    return true;
}

void draw_equipment_panes( const menu_layout &layout, const avatar &player, const monster &pet,
                           const std::vector<equipment_candidate> &candidates,
                           const std::vector<pet_slot_id> &slots, pane_cursor &item_cursor,
                           pane_cursor &slot_cursor, pane_side active )
{
    const std::optional<pet_slot_id> current_slot = selected_slot( slots, slot_cursor );
    std::vector<pane_row> item_rows;
    item_rows.reserve( candidates.size() );
    for( const equipment_candidate &candidate : candidates ) {
        item_rows.push_back( {
            candidate.location->display_name(),
            candidate_slot_names( candidate ),
            current_slot &&candidate_supports_slot( candidate, *current_slot ) ? c_light_green : c_white
        } );
    }

    std::vector<pane_row> slot_rows;
    slot_rows.reserve( slots.size() );
    for( const pet_slot_id &slot_id : slots ) {
        const pet_slot &slot = slot_id.obj();
        const item *equipped = ccb::domains::creatures::get_pet_equipment( pet,  slot_id );
        const bool available = ccb::domains::creatures::pet_slot_available( pet,  slot_id );
        pane_row row;
        row.name = get_pet_slot_parent( slot_id ) ?
                   "  " + slot.name.translated() :
                   string_format( "[ %s ]", slot.name.translated() );
        if( !available ) {
            row.status = _( "[locked]" );
            row.color = c_dark_gray;
        } else if( equipped != nullptr ) {
            row.status = equipped->display_name();
            row.color = c_light_green;
        } else {
            row.status = _( "[empty]" );
            row.color = c_white;
        }
        if( !candidates.empty() && candidate_supports_slot( candidates[item_cursor.selected], slot_id ) ) {
            row.color = c_light_cyan;
        }
        slot_rows.push_back( std::move( row ) );
    }

    draw_table_pane( layout.left, _( "Available equipment" ), _( "Item" ),
                     _( "Compatible slots" ), item_rows, item_cursor, active == pane_side::left,
                     _( "No compatible equipment is available." ) );
    draw_table_pane( layout.right, _( "Animal equipment by slot group" ), _( "Slot group" ),
                     _( "Installed item" ), slot_rows, slot_cursor, active == pane_side::right,
                     _( "This animal has no equipment slots." ) );

    std::string item_title = _( "Selected item" );
    std::string item_text = _( "No item selected." );
    if( !candidates.empty() ) {
        const equipment_candidate &candidate = candidates[item_cursor.selected];
        item_title = candidate.location->display_name();
        item_text = ccb::domains::items::is_pet_armor( *candidate.location )
                    ? equipment_summary( *candidate.location )
                    : string_format( _( "Fits: %s" ), candidate_slot_names( candidate ) );
    }

    std::string slot_title = _( "Selected slot" );
    std::string slot_text = _( "No slot selected." );
    if( current_slot ) {
        const pet_slot &slot = current_slot->obj();
        slot_title = slot.name.translated();
        if( !ccb::domains::creatures::pet_slot_available( pet,  *current_slot ) ) {
            const std::optional<pet_slot_id> parent = get_pet_slot_parent( *current_slot );
            slot_text = parent ? string_format( _( "Requires %s" ),
                                                parent->obj().name.translated() ) : _( "Locked" );
        } else if( const item *equipped = ccb::domains::creatures::get_pet_equipment( pet,
                                          *current_slot ) ) {
            slot_text = equipment_summary( *equipped );
        } else {
            slot_text = slot.description.translated();
        }
    }
    draw_detail_box( layout.details, item_title, item_text, slot_title, slot_text );
    ( void )player;
}

bool handle_equipment_confirm( avatar &player, monster &pet, const std::vector<pet_slot_id> &slots,
                               const std::vector<equipment_candidate> &candidates,
                               pane_cursor &item_cursor, pane_cursor &slot_cursor,
                               pane_side &active )
{
    if( active == pane_side::left ) {
        if( candidates.empty() ) {
            return false;
        }
        const equipment_candidate &candidate = candidates[item_cursor.selected];
        const std::optional<pet_slot_id> target = choose_slot_for_candidate( candidate, slots,
                slot_cursor );
        return target && install_candidate( player, pet, slots, candidate, *target, slot_cursor, active );
    }
    if( slots.empty() ) {
        return false;
    }
    const pet_slot_id slot_id = slots[slot_cursor.selected];
    if( !ccb::domains::creatures::pet_slot_available( pet,  slot_id ) ) {
        popup( _( "Equip the parent slot first." ) );
        return false;
    }
    if( ccb::domains::creatures::has_pet_equipment( pet,  slot_id ) ) {
        return remove_from_slot( player, pet, slot_id );
    }
    if( !candidates.empty() && candidate_supports_slot( candidates[item_cursor.selected], slot_id ) ) {
        return install_candidate( player, pet, slots, candidates[item_cursor.selected],
                                  slot_id, slot_cursor, active );
    }
    const auto found = std::find_if( candidates.begin(), candidates.end(),
    [&slot_id]( const equipment_candidate & candidate ) {
        return candidate_supports_slot( candidate, slot_id );
    } );
    if( found == candidates.end() ) {
        popup( _( "You have no compatible equipment for this slot." ) );
        return false;
    }
    item_cursor.selected = std::distance( candidates.begin(), found );
    active = pane_side::left;
    return false;
}
} // namespace

void show_equipment( monster &pet )
{
    avatar &player = get_avatar();
    const std::vector<pet_slot_id> slots = collect_eligible_pet_slots( pet );
    pane_side active = pane_side::left;
    pane_cursor item_cursor;
    pane_cursor slot_cursor;
    std::vector<equipment_candidate> candidates;

    const auto rebuild = [&]() {
        candidates = equipment_candidates( player, pet, slots );
        item_cursor.normalize( static_cast<int>( candidates.size() ), 1 );
        slot_cursor.normalize( static_cast<int>( slots.size() ), 1 );
    };
    rebuild();

    menu_layout layout;
    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & adaptor ) {
        layout.resize( adaptor );
    } );
    ui.mark_resize();

    input_context context = pet_inventory_context( "PET_EQUIPMENT" );
    ui.on_redraw( [&]( ui_adaptor & ) {
        werase( layout.root );
        draw_border( layout.root );
        center_print( layout.root, 0, c_white, string_format( _( "%s equipment" ), pet.get_name() ) );
        wnoutrefresh( layout.root );

        draw_equipment_panes( layout, player, pet, candidates, slots, item_cursor, slot_cursor, active );

        werase( layout.controls );
        fold_and_print( layout.controls, point::zero, getmaxx( layout.controls ),
                        ccb::domains::creatures::get_load_weight( pet,
                                pet.has_flag( mon_flag_PET_MOUNTABLE ) ? &player : nullptr ) >
                        pet.weight_capacity() ? c_light_red : c_light_gray,
                        load_summary( pet, player ) );
        center_print( layout.controls, 2, c_light_gray,
                      string_format( _( "[%1$s] switch  [%2$s] install/remove  [%3$s] details  [%4$s] exit" ),
                                     context.get_desc( "NEXT_TAB" ), context.get_desc( "CONFIRM" ),
                                     context.get_desc( "EXAMINE" ), context.get_desc( "QUIT" ) ) );
        wnoutrefresh( layout.controls );
    } );

    while( true ) {
        ui_manager::redraw();
        const std::string action = context.handle_input();
        pane_cursor &cursor = active == pane_side::left ? item_cursor : slot_cursor;
        const int count = active == pane_side::left
                          ? static_cast<int>( candidates.size() ) : static_cast<int>( slots.size() );
        const int visible = active == pane_side::left
                            ? pane_visible_lines( layout.left ) : pane_visible_lines( layout.right );

        if( action == "QUIT" ) {
            return;
        } else if( action == "UP" ) {
            cursor.move( -1, count );
        } else if( action == "DOWN" ) {
            cursor.move( 1, count );
        } else if( action == "PAGE_UP" ) {
            cursor.page( -1, count, visible );
        } else if( action == "PAGE_DOWN" ) {
            cursor.page( 1, count, visible );
        } else if( action == "LEFT" || action == "PREV_TAB" ||
                   action == "RIGHT" || action == "NEXT_TAB" ) {
            active = active == pane_side::left ? pane_side::right : pane_side::left;
        } else if( action == "EXAMINE" ) {
            const item *equipment = nullptr;
            if( active == pane_side::left && !candidates.empty() ) {
                equipment = candidates[item_cursor.selected].location.get_item();
            } else if( active == pane_side::right && !slots.empty() ) {
                equipment = ccb::domains::creatures::get_pet_equipment( pet,  slots[slot_cursor.selected] );
            }
            if( equipment != nullptr ) {
                full_screen_popup( "%s\n%s", equipment_summary( *equipment ),
                                   ccb::domains::items::info( *equipment, true, player.world() ) );
            }
        } else if( action == "CONFIRM" &&
                   handle_equipment_confirm( player, pet, slots, candidates, item_cursor,
                                             slot_cursor, active ) ) {
            rebuild();
        }
        ui.invalidate_ui();
    }
}
} // namespace pet_inventory_ui
