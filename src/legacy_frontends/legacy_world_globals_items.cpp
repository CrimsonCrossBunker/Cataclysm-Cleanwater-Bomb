#include "legacy_frontends/legacy_world_globals.h"

#include <list>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_item_handling.h"
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting_internal.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_sub_internal.h"
#include "domains/items/item_types.h"
#include "game.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/iteminfo_query.h"
#include "domains/iuse/iuse.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "legacy_frontends/output.h"
#include "domains/items/pickup.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vehicle.h"

namespace zone_sorting
{
zone_items populate_items( const tripoint_bub_ms &src_bub )
{
    return ccb::internal::crafting_split::zone_populate_items(
               g->runtime().current_map(), src_bub );
}
} // namespace zone_sorting

namespace auto_pickup
{
std::list<std::pair<item_location, int>> select_items(
    const std::vector<item_stack::iterator> &from, const tripoint_bub_ms &location )
{
    return select_items( g->runtime().current_map(), from, location );
}
} // namespace auto_pickup

namespace ccb::internal::crafting_split
{
void load_available_constructions(
    std::vector<construction_group_str_id> &available,
    std::map<construction_category_id, std::vector<construction_group_str_id>> &cat_available,
    int filter_mode )
{
    load_available_constructions( g->runtime().u(), available, cat_available, filter_mode );
}

void finish_place_construction(
    const tripoint_bub_ms &pnt,
    const std::map<tripoint_bub_ms, const construction *> &valid,
    const std::vector<const construction *> &cons )
{
    finish_place_construction( g->runtime().u(), pnt, valid, cons );
}
} // namespace ccb::internal::crafting_split

bool can_construct( const construction &con, const tripoint_bub_ms &p )
{
    return can_construct( g->runtime().current_map(), con, p );
}

namespace iexamine
{
bool has_keg( const tripoint_bub_ms &pos )
{
    return has_keg( g->runtime().current_map(), pos );
}

bool pour_into_keg( const tripoint_bub_ms &pos, item &liquid, bool silent )
{
    return pour_into_keg( g->runtime().current_map(), pos, liquid, silent );
}
} // namespace iexamine

npc *find_intercom_operator( const trait_id &marker_trait, const faction_id &fac_id )
{
    return find_intercom_operator( g != nullptr ? &g->runtime() : nullptr, marker_trait, fac_id );
}

heater find_vehicle_heater( const tripoint_bub_ms &position, const item &tool )
{
    return find_vehicle_heater( g->runtime().current_map(), position, tool );
}

namespace ccb::internal::item_sub_split
{
void collect_nearby_pocket_item_names(
    const item_pocket *selected_pocket,
    const cata::flat_set<itype_id> &listed_itypes,
    std::vector<std::pair<itype_id, std::string>> &listed_names,
    std::vector<std::pair<itype_id, std::string>> &nearby_names )
{
    collect_nearby_pocket_item_names( selected_pocket, listed_itypes, listed_names, nearby_names,
                                      g->runtime().player() );
}
} // namespace ccb::internal::item_sub_split

namespace ccb::domains::items
{
int gun_dispersion( const item &item_self, bool with_ammo, bool with_scaling )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr );
    return gun_dispersion( item_self, world, with_ammo, with_scaling );
}

int get_min_str( const item &item_self )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr );
    return get_min_str( item_self, world );
}

void qualities_info( const item &item_self, std::vector<iteminfo> &info,
                     const iteminfo_query *parts, int batch, bool debug )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr );
    qualities_info( item_self, info, parts, batch, debug, world );
}

bool is_worn_by_player( const item &item_self )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr );
    return world != nullptr && world->primary_avatar() != nullptr &&
           world->player().is_worn( item_self );
}

int get_avg_coverage( const item &item_self, const ItemCoverType &type )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr );
    return get_avg_coverage( item_self, world, type );
}

void basic_info( const item &item_self, std::vector<iteminfo> &info,
                 const iteminfo_query *parts, int batch, bool debug )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr );
    basic_info( item_self, info, parts, batch, debug, world );
}

void debug_info( const item &item_self, std::vector<iteminfo> &info,
                 const iteminfo_query *parts, int batch, bool debug )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr );
    debug_info( item_self, info, parts, batch, debug, world );
}

std::vector<iteminfo> get_info( const item &item_self, bool showtext )
{
    return get_info( item_self, showtext, 1 );
}

std::vector<iteminfo> get_info( const item &item_self, bool showtext, int batch )
{
    return get_info( item_self, showtext ? &iteminfo_query::all : &iteminfo_query::notext, batch );
}

std::vector<iteminfo> get_info( const item &item_self, const iteminfo_query *parts, int batch )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr );
    return get_info( item_self, parts, batch, world );
}

std::string info( const item &item_self, bool showtext )
{
    std::vector<iteminfo> dummy;
    return info( item_self, showtext, dummy );
}

std::string info( const item &item_self, bool showtext, std::vector<iteminfo> &iteminfo )
{
    return info( item_self, showtext, iteminfo, 1 );
}

std::string info( const item &item_self, bool showtext, std::vector<iteminfo> &iteminfo, int batch )
{
    return info( item_self, iteminfo, showtext ? &iteminfo_query::all : &iteminfo_query::notext, batch );
}

std::string info( const item &item_self, std::vector<iteminfo> &info,
                  const iteminfo_query *parts, int batch )
{
    info = get_info( item_self, parts, batch );
    return format_item_info( info, {} );
}
} // namespace ccb::domains::items

namespace liquid_handler
{
bool perform_liquid_transfer( item &liquid, const tripoint_bub_ms *const source_pos,
                              const vehicle *const source_veh, const int part_num,
                              const monster *const source_mon, liquid_dest_opt &target,
                              bool silent )
{
    const ccb::sim::WorldRuntime *const rt =
        source_veh != nullptr ? source_veh->world() :
        ( source_mon != nullptr ? source_mon->world() : nullptr );
    ccb::sim::WorldRuntime *const wr =
        rt != nullptr ? const_cast<ccb::sim::WorldRuntime *>( rt ) :
        ( g != nullptr ? &g->runtime() : nullptr );
    return wr != nullptr
           ? perform_liquid_transfer( *wr, liquid, source_pos, source_veh, part_num, target,
                                      silent )
           : false;
}

bool handle_liquid( item &liquid, liquid_dest_opt &liquid_target, const item *const source,
                    const int radius, const tripoint_bub_ms *const source_pos,
                    const vehicle *const source_veh, const int part_num,
                    const monster *const source_mon, bool silent )
{
    return g != nullptr
           ? handle_liquid( g->runtime().player(), liquid, liquid_target, source, radius,
                            source_pos, source_veh, part_num, source_mon, silent )
           : false;
}
} // namespace liquid_handler

item_location find_item_by_uid( int64_t uid, const item_locator_hint &hint )
{
    return find_item_by_uid( g != nullptr ? &g->runtime() : nullptr, uid, hint );
}

namespace Pickup
{
bool do_pickup( std::vector<item_location> &targets, std::vector<int> &quantities,
                bool autopickup, bool &stash_successful, Pickup::pick_info &info )
{
    return do_pickup( g->runtime().player(), targets, quantities, autopickup,
                      stash_successful, info, interaction::interactive );
}

void autopickup( const tripoint_bub_ms &p )
{
    if( g == nullptr ) {
        return;
    }
    autopickup( g->runtime(), p );
}
} // namespace Pickup
