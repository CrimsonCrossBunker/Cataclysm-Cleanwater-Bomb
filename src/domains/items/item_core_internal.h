#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_ITEM_CORE_INTERNAL_H
#define CATA_SRC_DOMAINS_ITEMS_ITEM_CORE_INTERNAL_H

#include <functional> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/map/coords_fwd.h" // IWYU pragma: export
#include "domains/systems/generic_factory.h" // IWYU pragma: export
#include "domains/items/itype.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

class Character;
class Item_factory;
class JsonObject;
class JsonValue;
class item;
class map;
struct item_blacklist_t;
struct pocket_consumption_entry;
struct throw_correction_data;

namespace ccb::internal::item_core_split
{

inline constexpr float MIN_LINK_EFFICIENCY = 0.001f;

// Shared item.cpp helpers
int count_valid_recipes( std::string_view csv );

// Shared item_factory.cpp state & helpers
struct deferred_material_weight_adjustment {
    material_id original;
    material_id replacement;
    double mat_percent = 0.0;
};

std::map<itype_id, std::vector<deferred_material_weight_adjustment>> &
pending_material_weight_adjustments();

item_blacklist_t &shared_item_blacklist();
void clear_item_blacklist();

std::optional<std::reference_wrapper<const itype>> find_template_list_const(
    const itype_id &it_id );
std::optional<std::reference_wrapper<itype>> find_template_list_mod( const itype_id &it_id );
bool template_list_contains( const itype_id &it_id );

bool is_physical( const itype &type );
void load_throw_correction( const JsonObject &jo,
                            std::optional<throw_correction_data> &correction );

class gun_modes_reader : public generic_typed_reader<gun_modes_reader>
{
    private:
        static int read_rpm( const JsonValue &value );

    public:
        std::pair<gun_mode_id, gun_modifier_data> get_next( const JsonValue &val ) const;
};

void check_itype_basic_and_armor( const Item_factory &factory, const itype *type,
                                  std::string &msg );
void check_itype_slots_and_links(
    const Item_factory &factory, const itype *type, std::string &msg,
    const std::function<bool( std::string &, const ammotype & )> &check_ammo );

// Shared item_gun_tool_ammo.cpp helpers
const std::vector<pocket_consumption_entry> *resolve_firing_entries(
    const item &host, const gun_mode_id &mode );
bool consumption_uses_battery( const item &host, const std::string &pocket_id );
int feasible_uses( const item &host, const std::vector<pocket_consumption_entry> &entries,
                   int requested, int external_pool );
int feasible_uses_with_external_power( const item &host,
                                       const std::vector<pocket_consumption_entry> &entries,
                                       int requested, map &here, const Character *carrier );
int multimag_drain( item &host, const std::vector<pocket_consumption_entry> &entries,
                    int requested, map &here, const tripoint_bub_ms &pos, Character *carrier );

} // namespace ccb::internal::item_core_split

#endif // CATA_SRC_DOMAINS_ITEMS_ITEM_CORE_INTERNAL_H
