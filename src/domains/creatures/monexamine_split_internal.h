#pragma once
#ifndef CATA_SRC_MONEXAMINE_SPLIT_INTERNAL_H
#define CATA_SRC_MONEXAMINE_SPLIT_INTERNAL_H

#include <functional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/cata_assert.h" // IWYU pragma: export
#include "domains/creatures/creature.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "sim/world/choice_session.h" // IWYU pragma: export
#include "sim/world/world_runtime.h" // IWYU pragma: export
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

inline bool is_choice_pending( const ccb::sim::WorldRuntime *const rt ) noexcept
{
    const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( rt );
    return session != nullptr && session->has_pending_choice();
}

int choose_monexamine_menu( ccb::sim::WorldRuntime *world, const char *source,
                            const std::string &title,
                            const std::vector<menu_entry_spec> &entries,
                            int default_selected = 0 );
item_location pick_character_item_loc( ccb::sim::WorldRuntime *world, Character &who,
                                       const char *choice_id, const std::string &title,
                                       const std::function<bool( const item & )> &filter );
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
