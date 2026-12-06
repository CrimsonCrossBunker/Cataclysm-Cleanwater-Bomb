#pragma once
#ifndef CATA_SRC_MONEXAMINE_SPLIT_INTERNAL_H
#define CATA_SRC_MONEXAMINE_SPLIT_INTERNAL_H

#include <string>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export

class map;
class monster;

namespace monexamine_detail
{

inline map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}

struct menu_entry_spec {
    int retval = -1;
    bool enabled = true;
    int hotkey = -1;
    std::string label;
};

int choose_monexamine_menu( const char *source, const std::string &title,
                            const std::vector<menu_entry_spec> &entries,
                            int default_selected = 0 );
void attach_saddle_to( monster &z );
void bandage_animal( monster &z );
void remove_saddle_from( monster &z );
void mount_pet( monster &z );
void swap( monster &z );
void push( monster &z );
void rename_pet( monster &z );
void attach_bag_to( monster &z );
void dump_items( monster &z );
void remove_bag_from( monster &z );
bool give_items_to( monster &z );
bool add_armor( monster &z );
void remove_harness( monster &z );
void remove_armor( monster &z );
void play_with( monster &z );
void cull( monster &z );
void add_leash( monster &z );
void remove_leash( monster &z );
void tie_pet( monster &z );
void untie_pet( monster &z );
void start_leading( monster &z );
void stop_leading( monster &z );
void milk_source( monster &source_mon );
void shear_animal( monster &z );
void remove_battery( monster &z );
void insert_battery( monster &z );

} // namespace monexamine_detail

#endif // CATA_SRC_MONEXAMINE_SPLIT_INTERNAL_H
