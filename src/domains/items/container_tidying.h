#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_CONTAINER_TIDYING_H
#define CATA_SRC_DOMAINS_ITEMS_CONTAINER_TIDYING_H

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/type_id.h"

class Character;
class item;
class map;

namespace ccb::domains::items
{

enum class tidy_scope : int {
    carried = 0,
    around = 1,
    carried_and_around = 2,
};

struct tidy_preferences {
    std::map<itype_id, itype_id> preferred_container;

    itype_id target_for( const itype_id &item_type ) const;
    void assign( const itype_id &item_type, const itype_id &container_type );
    void erase( const itype_id &item_type );
    void discard_invalid();
};

struct tidy_report {
    int transferred = 0;
    int transfers = 0;
    int emptied_containers = 0;
    int preferred_transferred = 0;
    int moves_spent = 0;
};

struct tidy_settings {
    tidy_scope scope = tidy_scope::carried;
    tidy_preferences preferences;
};

struct tidy_choices {
    std::vector<itype_id> items;
    std::vector<itype_id> containers;
};

std::string tidy_scope_token( tidy_scope scope );
std::optional<tidy_scope> tidy_scope_from_token( std::string_view token );
bool load_tidy_settings( const std::filesystem::path &path, tidy_settings &settings );
bool save_tidy_settings( const std::filesystem::path &path, const tidy_settings &settings );

/// Consolidates charged stacks held in reachable containers.
///
/// Explicit per-item container preferences run first. Remaining stacks are then
/// merged between containers of the same type whose contents have the same
/// stack types. The operation only transfers native-compatible charged stacks
/// and never drains a worn or wielded container.
tidy_report tidy_reachable_containers( Character &who, map &here, tidy_scope scope,
                                       const tidy_preferences &preferences );
tidy_choices reachable_tidy_choices( Character &who, map &here, tidy_scope scope );

} // namespace ccb::domains::items

#endif // CATA_SRC_DOMAINS_ITEMS_CONTAINER_TIDYING_H
