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

#include "ammo.h"
#include "ascii_art.h"
#include "avatar.h"
#include "bionics.h"
#include "body_part_set.h"
#include "bodygraph.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_path.h"
#include "cata_utility.h"
#include "character.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "color.h"
#include "coordinates.h"
#include "coords_fwd.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dispersion.h"
#include "enum_conversions.h"
#include "enum_traits.h"
#include "enums.h"
#include "fault.h"
#include "flag.h"
#include "flat_set.h"
#include "flexbuffer_json.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "global_vars.h"
#include "gun_mode.h"
#include "handle_liquid.h"
#include "item.h"
#include "item_category.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_factory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_uid.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "json_loader.h"
#include "localized_comparator.h"
#include "magic_enchantment.h"
#include "map.h"
#include "martialarts.h"
#include "material.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "mod_manager.h"
#include "mtype.h"
#include "npc.h"
#include "options.h"
#include "domains/systems/output_text.h"
#include "path_info.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "proficiency.h"
#include "ranged.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "skill.h"
#include "stomach.h"
#include "string_formatter.h"
#include "string_id_utils.h"
#include "subbodypart.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "visitable.h"
#include "vitamin.h"
#include "weighted_list.h"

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
