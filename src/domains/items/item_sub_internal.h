#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_ITEM_SUB_INTERNAL_H
#define CATA_SRC_DOMAINS_ITEMS_ITEM_SUB_INTERNAL_H

#include <algorithm> // IWYU pragma: export
#include <array> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <cstdlib> // IWYU pragma: export
#include <filesystem> // IWYU pragma: export
#include <fstream> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <initializer_list> // IWYU pragma: export
#include <iomanip> // IWYU pragma: export
#include <iterator> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <list> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <numeric> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <ostream> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <sstream> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <tuple> // IWYU pragma: export
#include <type_traits> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/items/ammo.h" // IWYU pragma: export
#include "domains/worldgen/ascii_art.h" // IWYU pragma: export
#include "domains/character/bionics.h" // IWYU pragma: export
#include "domains/character/body_part_set.h" // IWYU pragma: export
#include "domains/character/bodygraph.h" // IWYU pragma: export
#include "domains/character/bodypart.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/cata_path.h" // IWYU pragma: export
#include "domains/systems/cata_utility.h" // IWYU pragma: export
#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/character/character_martial_arts.h" // IWYU pragma: export
#include "domains/systems/color.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/map/coords_fwd.h" // IWYU pragma: export
#include "domains/crafting/craft_reservation.h" // IWYU pragma: export
#include "domains/crafting/crafting.h" // IWYU pragma: export
#include "domains/combat/damage.h" // IWYU pragma: export
#include "domains/systems/debug.h" // IWYU pragma: export
#include "domains/dialogue/dialogue.h" // IWYU pragma: export
#include "domains/combat/dispersion.h" // IWYU pragma: export
#include "domains/systems/enum_conversions.h" // IWYU pragma: export
#include "domains/systems/enum_traits.h" // IWYU pragma: export
#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/items/fault.h" // IWYU pragma: export
#include "domains/items/flag.h" // IWYU pragma: export
#include "domains/systems/flat_set.h" // IWYU pragma: export
#include "domains/systems/flexbuffer_json.h" // IWYU pragma: export
#include "domains/systems/game_constants.h" // IWYU pragma: export
#include "domains/systems/generic_factory.h" // IWYU pragma: export
#include "domains/systems/global_vars.h" // IWYU pragma: export
#include "domains/items/gun_mode.h" // IWYU pragma: export
#include "domains/items/handle_liquid.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/items/item_category.h" // IWYU pragma: export
#include "domains/items/item_components.h" // IWYU pragma: export
#include "domains/items/item_contents.h" // IWYU pragma: export
#include "domains/items/item_factory.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/items/item_pocket.h" // IWYU pragma: export
#include "domains/items/item_uid.h" // IWYU pragma: export
#include "domains/items/iteminfo_query.h" // IWYU pragma: export
#include "domains/items/itype.h" // IWYU pragma: export
#include "domains/iuse/iuse.h" // IWYU pragma: export
#include "domains/iuse/iuse_actor.h" // IWYU pragma: export
#include "domains/systems/json.h" // IWYU pragma: export
#include "domains/systems/json_loader.h" // IWYU pragma: export
#include "domains/systems/localized_comparator.h" // IWYU pragma: export
#include "domains/systems/magic_enchantment.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/character/martialarts.h" // IWYU pragma: export
#include "domains/items/material.h" // IWYU pragma: export
#include "domains/systems/math_defines.h" // IWYU pragma: export
#include "domains/systems/math_parser_diag_value.h" // IWYU pragma: export
#include "domains/systems/messages.h" // IWYU pragma: export
#include "domains/systems/mod_manager.h" // IWYU pragma: export
#include "domains/creatures/mtype.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/systems/options.h" // IWYU pragma: export
#include "domains/systems/output_text.h" // IWYU pragma: export
#include "domains/systems/path_info.h" // IWYU pragma: export
#include "domains/character/pimpl.h" // IWYU pragma: export
#include "domains/items/pocket_type.h" // IWYU pragma: export
#include "domains/character/proficiency.h" // IWYU pragma: export
#include "domains/combat/ranged.h" // IWYU pragma: export
#include "domains/crafting/recipe.h" // IWYU pragma: export
#include "domains/crafting/recipe_dictionary.h" // IWYU pragma: export
#include "domains/crafting/requirements.h" // IWYU pragma: export
#include "domains/systems/ret_val.h" // IWYU pragma: export
#include "domains/character/skill.h" // IWYU pragma: export
#include "domains/character/stomach.h" // IWYU pragma: export
#include "domains/systems/string_formatter.h" // IWYU pragma: export
#include "domains/systems/string_id_utils.h" // IWYU pragma: export
#include "domains/character/subbodypart.h" // IWYU pragma: export
#include "domains/dialogue/talker.h" // IWYU pragma: export
#include "domains/crafting/temp_crafting_inventory.h" // IWYU pragma: export
#include "domains/systems/text_snippets.h" // IWYU pragma: export
#include "domains/systems/translation.h" // IWYU pragma: export
#include "domains/systems/translations.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export
#include "domains/systems/units_utility.h" // IWYU pragma: export
#include "domains/systems/value_ptr.h" // IWYU pragma: export
#include "domains/vehicles/veh_type.h" // IWYU pragma: export
#include "domains/items/visitable.h" // IWYU pragma: export
#include "domains/character/vitamin.h" // IWYU pragma: export
#include "domains/systems/weighted_list.h" // IWYU pragma: export

namespace ccb::internal::item_sub_split
{

std::string enumerate_lcsorted_with_limit( const std::vector<std::string> &v, int max = 5 );
int get_ranged_pierce( const common_ranged_data &ranged );
void insert_separation_line( std::vector<iteminfo> &info );
void armor_protect_dmg_info( int dmg, std::vector<iteminfo> &info );
bool is_pocket_in_item( const item *haystack, const item_pocket *needle );
void collect_nearby_pocket_item_names(
    const item_pocket *selected_pocket,
    const cata::flat_set<itype_id> &listed_itypes,
    std::vector<std::pair<itype_id, std::string>> &listed_names,
    std::vector<std::pair<itype_id, std::string>> &nearby_names );
void collect_nearby_pocket_item_names(
    const item_pocket *selected_pocket,
    const cata::flat_set<itype_id> &listed_itypes,
    std::vector<std::pair<itype_id, std::string>> &listed_names,
    std::vector<std::pair<itype_id, std::string>> &nearby_names,
    const Character &viewer );
std::vector<item_category> sorted_pocket_categories(
    const cata::flat_set<item_category_id> &listed_cat );
void whitelist_pocket_contents( item_pocket *selected_pocket );
std::vector<std::pair<const item *, int>> get_item_adjacent_duplicate_counts(
        const std::list<const item *> &items );

} // namespace ccb::internal::item_sub_split

#endif // CATA_SRC_DOMAINS_ITEMS_ITEM_SUB_INTERNAL_H
