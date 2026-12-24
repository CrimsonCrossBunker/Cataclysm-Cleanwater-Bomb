#include "domains/items/visitable.h"

#include "domains/items/visitable_internal.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <climits>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/character/character_attire.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/systems/debug.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "core/map_fwd.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/mutation.h"
#include "domains/crafting/requirements.h"
#include "domains/character/stomach.h"
#include "domains/map/submap.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_reload.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const bionic_id bio_ups( "bio_ups" );

static const flag_id json_flag_ITEM_BROKEN( "ITEM_BROKEN" );
static const flag_id json_flag_PSEUDO( "PSEUDO" );
static const flag_id json_flag_USES_BIONIC_POWER( "USES_BIONIC_POWER" );
static const flag_id json_flag_USE_UPS( "USE_UPS" );

static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );

static const itype_id itype_UPS( "UPS" );
static const itype_id itype_any( "any" );
static const itype_id itype_apparatus( "apparatus" );

static const quality_id qual_SMOKE_PIPE( "SMOKE_PIPE" );

namespace
{
// Per-tool stock for charges_of dedup. Legacy contributes local charges;
// multimag records per-battery-pocket so shared-pool greedy can bill K uses
// without re-solving firing_requirements.
struct tool_stock_entry {
    enum class kind_t { LEGACY, MULTIMAG };
    kind_t kind = kind_t::LEGACY;
    bool uses_ups = false;
    bool uses_bionic = false;
    int local_charges = 0;
    const item *src = nullptr;
    std::vector<std::pair<int, int>> battery;
};
} // namespace

static tool_stock_entry build_multimag_entry( const item &e )
{
    tool_stock_entry out;
    out.kind = tool_stock_entry::kind_t::MULTIMAG;
    out.uses_ups = e.has_flag( json_flag_USE_UPS );
    out.uses_bionic = e.has_flag( json_flag_USES_BIONIC_POWER );
    out.src = &e;

    // Tools lower consumption_per_use into firing_requirements per_mode[DEFAULT].
    const std::vector<pocket_consumption_entry> *entries =
        e.type->firing_requirements.for_mode( gun_mode_DEFAULT );
    if( entries == nullptr ) {
        return out;
    }
    for( const pocket_consumption_entry &pce : *entries ) {
        const item_pocket *pkt = ccb::domains::items::pocket_by_id( e,  pce.pocket );
        if( pkt == nullptr || pce.qty < 1 ) {
            continue;
        }
        if( ccb::domains::items::pocket_accepts_battery( e,  pkt ) ) {
            out.battery.emplace_back( ccb::domains::items::ammo_remaining_in_pocket( e,  pce.pocket ),
                                      pce.qty );
        }
    }
    return out;
}

template <typename T>
static void scan_tool_charges( const T &self, const ccb::sim::WorldRuntime *&wr,
                               const itype_id &id,
                               const std::function<bool( const item & )> &filter,
                               bool in_tools, std::vector<tool_stock_entry> &entries,
                               int &raw_ups_charges )
{
    self.visit_items( [&]( const item * e, item * ) {
        if( ( id == e->typeId() || ( in_tools && id == e->ammo_current() ) ||
              ( id == itype_UPS && e->has_flag( flag_IS_UPS ) ) ) &&
            filter( *e ) && !e->is_broken() ) {
            const ccb::sim::WorldRuntime *item_wr = e->runtime_state().world;
            if( item_wr == nullptr && ccb::domains::items::has_link_data( *e ) ) {
                const vehicle *const linked_veh = ccb::domains::items::link( *e ).t_veh.get();
                if( linked_veh != nullptr ) {
                    item_wr = linked_veh->world();
                }
            }
            if( wr == nullptr && item_wr != nullptr ) {
                wr = item_wr;
            }
            if( item_wr == nullptr ) {
                item_wr = wr;
            }
            const map *const here = ( item_wr != nullptr && item_wr->active_map_context() != nullptr ) ?
                                    &item_wr->current_map() : nullptr;
            if( id == itype_UPS && e->has_flag( flag_IS_UPS ) ) {
                const int ups = here != nullptr ?
                                ccb::domains::items::ammo_remaining_linked( *( e ), *here, nullptr ) :
                                e->ammo_remaining( nullptr );
                raw_ups_charges = visitable_sum_no_wrap( raw_ups_charges, ups );
            } else if( id != itype_UPS ) {
                if( ccb::domains::items::uses_firing_requirements( *( e ) ) ) {
                    entries.push_back( build_multimag_entry( *e ) );
                } else {
                    tool_stock_entry entry;
                    entry.kind = tool_stock_entry::kind_t::LEGACY;
                    if( e->count_by_charges() ) {
                        entry.local_charges = e->charges;
                    } else {
                        entry.local_charges = here != nullptr ?
                                              ccb::domains::items::ammo_remaining_linked( *( e ), *here, nullptr ) :
                                              e->ammo_remaining( nullptr );
                        entry.uses_ups = e->has_flag( json_flag_USE_UPS );
                        entry.uses_bionic = e->has_flag( json_flag_USES_BIONIC_POWER );
                    }
                    entries.push_back( entry );
                }
            }
        }
        return e->is_container() ? VisitResponse::NEXT : VisitResponse::SKIP;
    } );
}

template <typename M>
static int apply_external_pools_legacy( const M &main, const ccb::sim::WorldRuntime *const wr,
                                        const std::vector<tool_stock_entry> &entries, int limit,
                                        const std::function<void( int )> &visitor )
{
    int qty = 0;
    bool any_ups = false;
    bool any_bionic = false;
    for( const tool_stock_entry &e : entries ) {
        qty = visitable_sum_no_wrap( qty, e.local_charges );
        any_ups = any_ups || e.uses_ups;
        any_bionic = any_bionic || e.uses_bionic;
    }
    // bio_ups: USE_UPS tools also drain active bio_ups bionic energy.
    if( wr != nullptr && any_ups && qty < limit &&
        ccb::domains::character::has_active_bionic( wr->player(), bio_ups ) ) {
        qty = visitable_sum_no_wrap( qty, static_cast<int>( units::to_kilojoule(
                                         wr->player().get_power_level() ) ) );
    }
    if( wr != nullptr && any_bionic ) {
        qty = visitable_sum_no_wrap( qty, static_cast<int>( units::to_kilojoule(
                                         wr->player().get_power_level() ) ) );
    }
    if( qty < limit && any_ups ) {
        const int used_ups = main.charges_of( itype_UPS, limit - qty );
        qty += used_ups;
        if( visitor ) {
            visitor( used_ups );
        }
    }
    return std::min( qty, limit );
}

template <typename M>
static int apply_external_pools_multimag( const M &main, const ccb::sim::WorldRuntime *const wr,
        const std::vector<tool_stock_entry> &entries, int limit )
{
    bool any_ups = false;
    bool any_bionic = false;
    for( const tool_stock_entry &e : entries ) {
        any_ups = any_ups || e.uses_ups;
        any_bionic = any_bionic || e.uses_bionic;
    }
    // UPS goes through main so ground UPS in crafting_inventory is seen.
    // Character::charges_of(itype_UPS) strips bio_ups; add it back here.
    int external = 0;
    if( wr != nullptr && any_bionic ) {
        external = visitable_sum_no_wrap( external, static_cast<int>( units::to_kilojoule(
                                              wr->player().get_power_level() ) ) );
    }
    if( any_ups ) {
        if( wr != nullptr && ccb::domains::character::has_active_bionic( wr->player(), bio_ups ) ) {
            external = visitable_sum_no_wrap( external, static_cast<int>( units::to_kilojoule(
                                                  wr->player().get_power_level() ) ) );
        }
        external = visitable_sum_no_wrap( external, main.charges_of( itype_UPS, INT_MAX ) );
    }

    int total = 0;
    int external_remaining = external;
    map *const here = ( wr != nullptr && wr->active_map_context() != nullptr ) ?
                      &wr->current_map() : nullptr;
    for( const tool_stock_entry &e : entries ) {
        if( e.src == nullptr ) {
            continue;
        }
        // Cable to a linked vehicle battery is per-tool, not shared, so it
        // adds to this tool's budget without affecting the shared external.
        const int cable_pool = here != nullptr ?
                               ccb::domains::items::available_cable_charges( *( e.src ), *here ) : 0;
        const int budget = visitable_sum_no_wrap( external_remaining, cable_pool );
        const int uses = ccb::domains::items::feasible_tool_uses( *( e.src ),  budget );
        // Battery consumed for K uses is sum max(0, K * per_use - local) over
        // battery pockets. Drain cable first (matches firing-loop order), then
        // bill the remainder to the shared external pool.
        int64_t consumed = 0;
        for( const std::pair<int, int> &b : e.battery ) {
            const int64_t per = b.second;
            const int64_t local = b.first;
            consumed += std::max<int64_t>( 0, static_cast<int64_t>( uses ) * per - local );
        }
        const int64_t cable_used = std::min<int64_t>( consumed, cable_pool );
        const int64_t shared_used = consumed - cable_used;
        external_remaining -= static_cast<int>(
                                  std::min<int64_t>( shared_used, external_remaining ) );
        total = visitable_sum_no_wrap( total, uses );
        if( total >= limit ) {
            break;
        }
    }
    return std::min( total, limit );
}

template <typename M>
static int apply_external_pools( const M &main, const ccb::sim::WorldRuntime *const wr,
                                 const std::vector<tool_stock_entry> &entries, int limit,
                                 const std::function<void( int )> &visitor, int raw_ups_charges )
{
    if( raw_ups_charges > 0 ) {
        return std::min( raw_ups_charges, limit );
    }
    std::vector<tool_stock_entry> legacy;
    std::vector<tool_stock_entry> multi;
    legacy.reserve( entries.size() );
    multi.reserve( entries.size() );
    for( const tool_stock_entry &e : entries ) {
        if( e.kind == tool_stock_entry::kind_t::MULTIMAG ) {
            multi.push_back( e );
        } else {
            legacy.push_back( e );
        }
    }
    int total = 0;
    if( !legacy.empty() ) {
        total = visitable_sum_no_wrap( total, apply_external_pools_legacy( main, wr, legacy, limit,
                                       visitor ) );
    }
    if( !multi.empty() && total < limit ) {
        total = visitable_sum_no_wrap( total, apply_external_pools_multimag( main, wr, multi,
                                       limit - total ) );
    }
    return std::min( total, limit );
}

template <typename T, typename M>
static int charges_of_internal( const T &self, const M &main, const ccb::sim::WorldRuntime *wr,
                                const itype_id &id, int limit,
                                const std::function<bool( const item & )> &filter,
                                const std::function<void( int )> &visitor, bool in_tools )
{
    std::vector<tool_stock_entry> entries;
    int raw_ups_charges = 0;
    scan_tool_charges( self, wr, id, filter, in_tools, entries, raw_ups_charges );
    return apply_external_pools( main, wr, entries, limit, visitor, raw_ups_charges );
}

template <typename T>
static std::pair<int, int> kcal_range_of_internal( const T &self, const itype_id &id,
        const std::function<bool( const item & )> &filter, Character &player_character )
{
    std::pair<int, int> result( INT_MAX, INT_MIN );
    self.visit_items( [&result, &id, &filter, &player_character]( const item * e, item * ) {
        if( e->typeId() == id && filter( *e ) ) {
            int kcal = ccb::domains::character::compute_effective_nutrients( player_character,  *e ).kcal();
            if( kcal < result.first ) {
                result.first = kcal;
            }
            if( kcal > result.second ) {
                result.second = kcal;
            }
        }
        return VisitResponse::NEXT;
    } );
    return result;
}

std::pair<int, int> read_only_visitable::kcal_range( const itype_id &id,
        const std::function<bool( const item & )> &filter, Character &player_character ) const
{
    return kcal_range_of_internal( *this, id, filter, player_character );
}

std::pair<int, int> inventory::kcal_range( const itype_id &id,
        const std::function<bool( const item & )> &filter, Character &player_character ) const
{
    return kcal_range_of_internal( *this, id, filter, player_character );
}

std::pair<int, int> ccb::domains::character::kcal_range( const Character &char_self,
        const itype_id &id,
        const std::function<bool( const item & )> &filter, Character &player_character )
{
    return kcal_range_of_internal( char_self, id, filter, player_character );
}

/** @relates visitable */
int read_only_visitable::charges_of( const itype_id &what, int limit,
                                     const std::function<bool( const item & )> &filter,
                                     const std::function<void( int )> &visitor, bool in_tools ) const
{
    return charges_of_internal( *this, *this, nullptr, what, limit,
                                filter, visitor, in_tools );
}

int read_only_visitable::charges_of_in_world( const ccb::sim::WorldRuntime *world,
        const itype_id &what, int limit, const std::function<bool( const item & )> &filter,
        const std::function<void( int )> &visitor, bool in_tools ) const
{
    return charges_of_internal( *this, *this, world, what, limit, filter, visitor, in_tools );
}

namespace
{
// The index already follows the appropriate traversal.  Visiting a candidate
// must not recursively count its children a second time.
struct crafting_index_view {
    const std::vector<item *> &items;
    void visit_items( const std::function<VisitResponse( item *, item * )> &func ) const {
        for( item *node : items ) {
            if( func( node, nullptr ) == VisitResponse::ABORT ) {
                break;
            }
        }
    }
};
} // namespace

int temp_crafting_inventory::charges_of( const itype_id &what, int limit,
        const std::function<bool( const item & )> &filter,
        const std::function<void( int )> &visitor, bool in_tools ) const
{
    // Ammo-type queries can match tools of other types; keep their full traversal.
    if( !in_tools ) {
        if( const std::vector<item *> *matches = cached_items( what, true ) ) {
            return charges_of_internal( crafting_index_view{ *matches }, *this,
                                        world_, what,
                                        limit, filter, visitor, false );
        }
    }
    return read_only_visitable::charges_of_in_world( world_, what, limit, filter, visitor, in_tools );
}

/** @relates visitable */
int inventory::charges_of( const itype_id &what, int limit,
                           const std::function<bool( const item & )> &filter,
                           const std::function<void( int )> &visitor, bool in_tools ) const
{
    const itype_bin &binned = get_binned_items();
    const auto iter = what == itype_UPS ? std::find_if( binned.begin(),
    binned.end(), [&what]( itype_bin::value_type const & it ) {
        return it.first == what || it.first->has_flag( flag_IS_UPS );
    } ) : binned.find( what );
    if( iter == binned.end() ) {
        return 0;
    }

    // Scan every matching item into one entry list so apply_external_pools can
    // dedup the shared UPS / bionic pool across tools (legacy and multimag).
    std::vector<tool_stock_entry> entries;
    int raw_ups_charges = 0;
    const ccb::sim::WorldRuntime *wr = world();
    for( const item *it : iter->second ) {
        scan_tool_charges( *it, wr, what, filter, in_tools, entries, raw_ups_charges );
    }
    return apply_external_pools( *this, wr, entries, limit, visitor, raw_ups_charges );
}

/** @relates visitable */
int Character::charges_of( const itype_id &what, int limit,
                           const std::function<bool( const item & )> &filter,
                           const std::function<void( int )> &visitor, bool in_tools ) const
{
    if( what == itype_UPS ) {
        int ups_power = units::to_kilojoule( ccb::domains::character::available_ups( *this ) );
        if( ccb::domains::character::has_active_bionic( *this,  bio_ups ) ) {
            // Subtract bionic UPS as that is not handled here
            ups_power -= units::to_kilojoule( get_power_level() );
        }
        return std::min( ups_power, limit );
    }
    return charges_of_internal( *this, *this, world(), what, limit, filter, visitor, in_tools );
}

template <typename T>
static int amount_of_internal( const T &self, const itype_id &id, bool pseudo, int limit,
                               const std::function<bool( const item & )> &filter )
{
    int qty = 0;
    self.visit_items( [&qty, &id, &pseudo, &limit, &filter]( const item * e, item * ) {
        if( ( id == itype_any || e->typeId() == id ) &&
            !e->has_flag( json_flag_ITEM_BROKEN ) && filter( *e ) &&
            ( pseudo || !e->has_flag( json_flag_PSEUDO ) ) ) {
            qty = visitable_sum_no_wrap( qty, 1 );
        }
        return qty != limit ? VisitResponse::NEXT : VisitResponse::ABORT;
    } );
    return qty;
}

/** @relates visitable */
int read_only_visitable::amount_of( const itype_id &what, bool pseudo, int limit,
                                    const std::function<bool( const item & )> &filter ) const
{
    return amount_of_internal( *this, what, pseudo, limit, filter );
}

int temp_crafting_inventory::amount_of( const itype_id &what, bool pseudo, int limit,
                                        const std::function<bool( const item & )> &filter ) const
{
    // A zero limit makes the generic visitor stop even at an unrelated first item.
    if( what != itype_any && limit != 0 ) {
        if( const std::vector<item *> *matches = cached_items( what ) ) {
            return amount_of_internal( crafting_index_view{ *matches }, what, pseudo, limit, filter );
        }
    }
    return read_only_visitable::amount_of( what, pseudo, limit, filter );
}

/** @relates visitable */
int inventory::amount_of( const itype_id &what, bool pseudo, int limit,
                          const std::function<bool( const item & )> &filter ) const
{
    const itype_bin &binned = get_binned_items();
    const auto iter = binned.find( what );
    if( iter == binned.end() && what != itype_any ) {
        return 0;
    }

    int res = 0;
    if( what == itype_any ) {
        for( const auto &kv : binned ) {
            for( const item *it : kv.second ) {
                res = visitable_sum_no_wrap( res, it->amount_of( what, pseudo, limit, filter ) );
            }
        }
    } else {
        for( const item *it : iter->second ) {
            res = visitable_sum_no_wrap( res, it->amount_of( what, pseudo, limit, filter ) );
        }
    }

    return std::min( limit, res );
}

/** @relates visitable */
int Character::amount_of( const itype_id &what, bool pseudo, int limit,
                          const std::function<bool( const item & )> &filter ) const
{
    if( pseudo ) {
        for( const item *pseudos : ccb::domains::character::get_pseudo_items( *this ) ) {
            if( pseudos->typeId() == what ) {
                return 1;
            }
        }
    }

    if( what == itype_apparatus && pseudo ) {
        int qty = 0;
        visit_items( [&qty, &limit, &filter]( const item * e, item * ) {
            if( ccb::domains::items::get_quality( *( e ),  qual_SMOKE_PIPE ) >= 1 && filter( *e ) ) {
                qty = visitable_sum_no_wrap( qty, 1 );
            }
            return qty < limit ? VisitResponse::SKIP : VisitResponse::ABORT;
        } );
        return std::min( qty, limit );
    }

    return amount_of_internal( *this, what, pseudo, limit, filter );
}

/** @relates visitable */
bool read_only_visitable::has_amount( const itype_id &what, int qty, bool pseudo,
                                      const std::function<bool( const item & )> &filter ) const
{
    return amount_of( what, pseudo, qty, filter ) == qty;
}
