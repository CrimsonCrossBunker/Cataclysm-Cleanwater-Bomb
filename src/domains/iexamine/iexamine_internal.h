#pragma once
#ifndef CATA_SRC_DOMAINS_IEXAMINE_IEXAMINE_INTERNAL_H
#define CATA_SRC_DOMAINS_IEXAMINE_IEXAMINE_INTERNAL_H

#include <functional> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/items/item_types.h" // IWYU pragma: export
#include "domains/iuse/iuse_actor.h" // IWYU pragma: export
#include "domains/systems/safe_reference.h" // IWYU pragma: export
#include "domains/crafting/smoking_rack.h" // IWYU pragma: export
#include "domains/systems/string_formatter.h" // IWYU pragma: export
#include "protocol/command.h" // IWYU pragma: export

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class Character;
class item;
class map;
struct farming_command;
struct safe_interaction;
struct terrain_examine_selection;

namespace ccb::internal::iexamine_split
{

void submit_terrain_examine( Character &who, map &here,
                             const terrain_examine_selection &choice );
void submit_safe_interaction( Character &who, map &here, const safe_interaction &choice );
void submit_farming_choice( Character &who, const farming_command &command,
                            bool auto_forage = false );
bool reachable_crop( const Character &who, map &here, const tripoint_bub_ms &position );
bool query_pick( Character &who, const tripoint_bub_ms &target );

void add_firestarter( item *it, std::multimap<int, safe_reference<item>> &firestarters,
                      Character &you, const tripoint_bub_ms &examp );
void submit_smoking_rack_choice( Character &who, map &here,
                                 const smoking_rack::command &command );
void pick_firestarter_and_fire( Character &you, const tripoint_bub_ms &examp,
                                firestarter_actor::start_type st );

Character &player_on_couch( Character &you, const tripoint_bub_ms &autodoc_loc,
                            Character &null_patient, bool &adjacent_couch,
                            tripoint_bub_ms &couch_pos );
Character &operator_present( Character &you, const tripoint_bub_ms &autodoc_loc,
                             Character &null_patient );
item &cyborg_on_couch( map &here, const tripoint_bub_ms &couch_pos, item &null_cyborg );
Character &best_installer( Character &you, Character &null_player, int difficulty );

bool has_choice_answer( const ccb::sim::WorldRuntime *rt, std::string_view choice_id ) noexcept;
std::optional<bool> query_confirm( ccb::sim::WorldRuntime *rt, std::string choice_id,
                                   std::string prompt, bool cancelable = true );
std::optional<bool> query_actor_confirm( const Character &actor, std::string choice_id,
        std::string prompt, bool cancelable = true );
int query_menu_index( ccb::sim::WorldRuntime *rt, std::string choice_id,
                      std::string prompt, std::vector<ccb::protocol::ChoiceOption> options,
                      bool cancelable = true );
std::string query_menu_id( ccb::sim::WorldRuntime *rt, std::string choice_id,
                           std::string prompt, std::vector<ccb::protocol::ChoiceOption> options,
                           bool cancelable = true );
item_location query_nearby_or_inv_item(
    Character &you, map &here, const std::string &choice_id, const std::string &title,
    int radius, const std::string &none_message,
    const std::function<bool( const item_location & )> &filter,
    bool auto_pick_single = false,
    const std::function<bool( const item_location & )> &enabled_filter = {},
    std::vector<Character *> extra_chars = {} );
drop_locations query_nearby_or_inv_items_multi(
    Character &you, map &here, const std::string &choice_id, const std::string &title,
    int radius, const std::string &none_message,
    const std::function<bool( const item_location & )> &filter );
ccb::domains::items::ItemReloadOption query_select_ammo(
    Character &you, const item_location &target, const std::string &choice_id );

} // namespace ccb::internal::iexamine_split

#endif // CATA_SRC_DOMAINS_IEXAMINE_IEXAMINE_INTERNAL_H
