#pragma once
#ifndef CATA_SRC_PET_TRANSFER_UI_H
#define CATA_SRC_PET_TRANSFER_UI_H

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "activities/p2_pet_transfer.h"
#include "domains/systems/color.h"
#include "domains/systems/units.h"
#include "legacy_frontends/curses/cursesdef.h"

class Character;
class input_context;
class item;
class item_location;
class item_pocket;
class monster;
class ui_adaptor;

namespace pet_inventory_ui::ui_detail
{

enum class pane_side : int {
    left,
    right
};

struct pane_cursor {
    int selected = 0;
    int offset = 0;

    void normalize( int item_count, int visible_lines ) {
        if( item_count <= 0 ) {
            selected = 0;
            offset = 0;
            return;
        }
        selected = std::clamp( selected, 0, item_count - 1 );
        if( selected < offset ) {
            offset = selected;
        } else if( selected >= offset + visible_lines ) {
            offset = selected - visible_lines + 1;
        }
        offset = std::clamp( offset, 0, std::max( 0, item_count - visible_lines ) );
    }

    void move( int delta, int item_count ) {
        if( item_count <= 0 ) {
            selected = 0;
            return;
        }
        selected = ( selected + delta + item_count ) % item_count;
    }

    void page( int delta, int item_count, int visible_lines ) {
        move( delta * std::max( 1, visible_lines ), item_count );
    }
};

struct pane_row {
    std::string name;
    std::string status;
    nc_color color = c_white;
};

struct menu_layout {
    catacurses::window root;
    catacurses::window left;
    catacurses::window right;
    catacurses::window details;
    catacurses::window controls;
    int body_height = 0;

    void resize( ui_adaptor &adaptor );
};

int pane_visible_lines( const catacurses::window &window );

void draw_table_pane( const catacurses::window &window, const std::string &title,
                      const std::string &name_heading, const std::string &status_heading,
                      const std::vector<pane_row> &rows, pane_cursor &cursor, bool active,
                      const std::string &empty_message );

void draw_detail_box( const catacurses::window &window, const std::string &left_title,
                      const std::string &left_text, const std::string &right_title,
                      const std::string &right_text );

input_context pet_inventory_context( const std::string &id );
std::vector<item_location> character_transfer_items( Character &who );
std::string pet_pocket_name( const item_pocket &pocket, std::size_t index );
units::volume pet_cargo_volume( const std::vector<pet_cargo_entry> &cargo );
bool can_pet_carry( const monster &pet, const item &candidate, std::string &reason,
                    const item *source = nullptr );

} // namespace pet_inventory_ui::ui_detail

#endif // CATA_SRC_PET_TRANSFER_UI_H
