#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_ITEM_SUB_INTERNAL_H
#define CATA_SRC_DOMAINS_ITEMS_ITEM_SUB_INTERNAL_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iomanip>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/items/ammo.h"
#include "domains/worldgen/ascii_art.h"
#include "domains/character/bionics.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodygraph.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/map/coords_fwd.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/combat/dispersion.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/global_vars.h"
#include "domains/items/gun_mode.h"
#include "domains/items/handle_liquid.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/character/martialarts.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/path_info.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/combat/ranged.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/string_id_utils.h"
#include "domains/character/subbodypart.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/systems/weighted_list.h"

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

} // namespace ccb::internal::item_sub_split

#endif // CATA_SRC_DOMAINS_ITEMS_ITEM_SUB_INTERNAL_H
