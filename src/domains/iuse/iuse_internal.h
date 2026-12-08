#pragma once
#ifndef CATA_SRC_DOMAINS_IUSE_IUSE_INTERNAL_H
#define CATA_SRC_DOMAINS_IUSE_IUSE_INTERNAL_H

#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/systems/ret_val.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export

class Character;
class Creature;
class item;
class map;
class vehicle;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::iuse_split
{

void do_purify( Character &p );

std::optional<item_location> try_form_loc( Character &you, map *here, const tripoint_bub_ms &p,
        item &it );
item_location form_loc( Character &you, map *here, const tripoint_bub_ms &p, item &it );

int get_quality_from_string( std::string_view s );
std::string photo_quality_name( int index );

struct object_names_collection {
    std::unordered_map<std::string, int>
    furniture,
    vehicles,
    items,
    terrain;

    std::string figure_text;
    std::string obj_nearby_text;
};

std::string format_object_pair_article( const std::pair<std::string, int> &pair );
std::string format_object_pair_no_article( const std::pair<std::string, int> &pair );
std::string colorized_field_description_at( map &here, const tripoint_bub_ms &point );
std::string colorized_trap_name_at( map &here, const Character &viewer,
                                    const tripoint_bub_ms &point );
std::string colorized_ter_name_flags_at( map &here, const tripoint_bub_ms &point,
        const std::vector<std::string> &flags = {},
        const std::vector<ter_str_id> &ter_whitelist = {} );
std::string colorized_feature_description_at( map &here, const Character &viewer,
        const tripoint_bub_ms &center_point, bool &item_found,
        const units::volume &min_visible_volume );
std::string colorized_item_name( const item &item, const Character *viewer = nullptr );
std::string colorized_item_description( const item &item,
        const ccb::sim::WorldRuntime *world = nullptr );
item get_top_item_at_point( map &here, const tripoint_bub_ms &point,
                            const units::volume &min_visible_volume );
std::string effects_description_for_creature( map &here, Creature *creature, std::string &pose,
        const std::string &pronoun_gender );
object_names_collection enumerate_objects_around_point( map &here, const Character &viewer,
        const tripoint_bub_ms &point,
        int radius, const tripoint_bub_ms &bounds_center_point, int bounds_radius,
        const tripoint_bub_ms &camera_pos, const units::volume &min_visible_volume,
        bool create_figure_desc,
        std::unordered_set<tripoint_bub_ms> &ignored_points,
        std::unordered_set<const vehicle *> &vehicles_recorded );

} // namespace ccb::internal::iuse_split

#endif // CATA_SRC_DOMAINS_IUSE_IUSE_INTERNAL_H
