#include "domains/crafting/craft_reservation_search.h"

#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include <item.h>
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <climits>
#include <map>
#include <memory>
#include <string_view>

#include "domains/systems/calendar.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

#include "domains/crafting/craft_reservation_search_split_internal.h"

// Materialised the way form_from_map materialises it, ammo included.
item furniture_pseudo_item( map &m, const tripoint_bub_ms &p, const furn_id &f )
{
    item pseudo( f->crafting_pseudo_item, calendar::now( m.world() ) );
    if( !ccb::domains::items::has_pocket_type( pseudo,  pocket_type::MAGAZINE ) ) {
        return pseudo;
    }
    const furn_t &fo = f.obj();
    for( const itype *ammo : fo.crafting_ammo_item_types() ) {
        itype_id ammo_id = ammo->get_id();
        const int amount = fo.has_flag( ter_furn_flag::TFLAG_AMMOTYPE_RELOAD )
                           ? count_charges_in_list( &ammo->ammo->type, m.i_at( p ), ammo_id )
                           : count_charges_in_list( ammo, m.i_at( p ) );
        if( amount > 0 ) {
            ccb::domains::items::force_insert_item( pseudo,  item( ammo_id, calendar::now( m.world() ),
                                                    amount ),
                                                    pocket_type::MAGAZINE );
        }
    }
    return pseudo;
}

// Counted the way discovery enumerates them, so capacity and binding cannot disagree.
int intrinsic_exposure( const Character &who, const itype_id &type )
{
    int exposed = 0;
    for( const item &pseudo : ccb::domains::character::crafting_pseudo_items( who ) ) {
        if( pseudo.typeId() == type ) {
            ++exposed;
        }
    }
    return exposed;
}

// The level a non-item provider supplies once materialised.
int provider_pseudo_quality( const provider_candidate &cand, const quality_id &qual,
                             const Character *who )
{
    const item pseudo = cand.synthesized ? *cand.synthesized
                        : item( cand.pseudo_type, calendar::now( who != nullptr ? who->world() : nullptr ) );
    return provider_quality_level( pseudo, qual, who, true );
}

// Mirrors what the crafting inventory admits.
bool furniture_pseudo_available( map &m, const tripoint_bub_ms &p, const furn_id &f )
{
    const itype_id &pseudo_id = f->crafting_pseudo_item;
    return !pseudo_id.is_valid() || !pseudo_id->has_flag( flag_NEEDS_SUNLIGHT ) ||
           tile_has_sufficient_sunlight( m, p );
}

// What the candidate presents to a crafting inventory, which is what stacking looks at.
const item *candidate_item( const provider_candidate &cand )
{
    if( cand.it != nullptr ) {
        return cand.it;
    }
    return cand.synthesized ? &*cand.synthesized : nullptr;
}

// Liquids from every source land in one inventory, so equivalent stacks are one entry
// there whatever kind of provider they came from.
bool candidate_merges_with( const provider_candidate &lhs, const provider_candidate &rhs )
{
    const item *a = candidate_item( lhs );
    const item *b = candidate_item( rhs );
    return a != nullptr && b != nullptr && a->made_of( phase_id::LIQUID ) &&
           b->made_of( phase_id::LIQUID ) && craft_reservation::merge_equivalent( *a, *b );
}

namespace ccb::internal::craft_reservation_search_split
{
provider_key provider_identity( const provider_candidate &cand )
{
    switch( cand.kind ) {
        case craft_reservation::provider_kind::item:
        case craft_reservation::provider_kind::vehicle_part:
            return provider_key{ 1, cand.provider_uid, tripoint_abs_ms() };
        case craft_reservation::provider_kind::furniture:
        case craft_reservation::provider_kind::terrain:
            return provider_key{ 2, 0, cand.tile.value_or( tripoint_abs_ms() ) };
        default:
            return provider_key{ 0, 0, tripoint_abs_ms() };
    }
}

// Abstract providers are shared, so they are never "taken" and never collide.
bool provider_is_exclusive( const provider_candidate &cand )
{
    return std::get<0>( provider_identity( cand ) ) != 0;
}

std::string exclusion_unit_key( const provider_candidate &cand )
{
    switch( cand.kind ) {
        case craft_reservation::provider_kind::item:
            return "i" + std::to_string( cand.root_uid );
        case craft_reservation::provider_kind::vehicle_part:
            return "p" + std::to_string( cand.provider_uid );
        case craft_reservation::provider_kind::furniture:
        case craft_reservation::provider_kind::terrain:
            return cand.tile ? "t" + cand.tile->to_string() : std::string( "t" );
        default:
            return "a";
    }
}
} // namespace ccb::internal::craft_reservation_search_split

// The battery a cabled tool reaches, resolved the way the drain resolves it.  Several
// tools on one vehicle share one charge, so a pool counted per tool reports it as many
// times over as there are tools plugged into it.
const vehicle *linked_power_source( map &here, const item &it )
{
    if( !ccb::domains::items::has_link_data( it ) ) {
        return nullptr;
    }
    if( ccb::domains::items::link( it ).t_veh ) {
        return ccb::domains::items::link( it ).t_veh.get();
    }
    const optional_vpart_position vp = here.veh_at( ccb::domains::items::link( it ).t_abs_pos );
    return vp ? &vp->vehicle() : nullptr;
}

hidden_units units_hidden_by(
    const std::vector<craft_reservation::binding> &selected,
    const std::vector<provider_candidate> &pool )
{
    hidden_units hidden;
    for( const craft_reservation::binding &b : selected ) {
        switch( b.kind ) {
            case craft_reservation::provider_kind::item: {
                // A binding records the provider, not its root, so the root comes back
                // from the pool the candidate was drawn from.
                const auto found = std::find_if( pool.begin(), pool.end(),
                [&b]( const provider_candidate & c ) {
                    return c.kind == craft_reservation::provider_kind::item &&
                           c.provider_uid == b.provider_uid;
                } );
                hidden.item_roots.insert( found == pool.end() ? b.provider_uid : found->root_uid );
                break;
            }
            case craft_reservation::provider_kind::vehicle_part:
                hidden.parts.insert( b.provider_uid );
                break;
            case craft_reservation::provider_kind::furniture:
            case craft_reservation::provider_kind::terrain:
                if( b.tile ) {
                    hidden.tiles.insert( *b.tile );
                }
                break;
            default:
                break;
        }
    }
    return hidden;
}

// Fixed algorithm over a canonically ordered stream: the value is persisted, so a hash
// that varied with addresses or container order would force a search on every load.
static uint64_t fold_fingerprint( uint64_t hash, std::string_view bytes )
{
    for( const char c : bytes ) {
        hash ^= static_cast<uint64_t>( static_cast<unsigned char>( c ) );
        hash *= 1099511628211ULL;
    }
    return hash;
}

// The whole root state the search reads, so a capped craft re-runs only when something
// it depends on moved.  Cardinality and unit multiplicity are in here because a second
// identical provider changes no class key and still flips a two-provider group.
uint64_t pool_fingerprint( const std::vector<candidate_class> &classes,
                           const std::vector<provider_candidate> &available,
                           Character *who, map &here )
{
    uint64_t hash = 14695981039346656037ULL;
    hash = fold_fingerprint( hash, std::to_string( craft_reservation::pool_fingerprint_version ) );
    std::vector<std::string> rows;
    rows.reserve( classes.size() );
    for( const candidate_class &cls : classes ) {
        // Per-unit counts, not just how many units there are: three members in one unit
        // and two in each of two hide different amounts for the same total.
        std::map<std::string, int> units;
        for( const provider_candidate *member : cls.members ) {
            ++units[ccb::internal::craft_reservation_search_split::exclusion_unit_key( *member )];
        }
        std::vector<int> spread;
        spread.reserve( units.size() );
        for( const std::pair<const std::string, int> &unit : units ) {
            spread.push_back( unit.second );
        }
        std::sort( spread.begin(), spread.end() );
        std::string row = cls.key + '#' + std::to_string( cls.members.size() ) + '#';
        for( const int n : spread ) {
            row += std::to_string( n ) + ',';
        }
        rows.push_back( row );
    }
    // Partitioned the way the debit is: player, map and both draw from different pools,
    // so a charge source changing sides changes feasibility without changing a class.
    std::map<std::pair<bool, itype_id>, int> pool;
    std::set<itype_id> carried_types;
    // Connected batteries get rows of their own rather than a term inside each tool's, so
    // one battery two tools reach reads as one pool and moves the fingerprint once.
    std::map<tripoint_abs_ms, int> linked_pools;
    for( const provider_candidate &cand : available ) {
        if( cand.it != nullptr ) {
            pool[ { cand.carried, cand.it->typeId() }] += cand.it->ammo_remaining();
            if( linked_power_source( here, *cand.it ) != nullptr ) {
                linked_pools[ccb::domains::items::link( *(cand.it) ).t_abs_pos] =
                    ccb::domains::items::ammo_remaining_linked( *(cand.it),  here ) - cand.it->ammo_remaining();
            }
            if( cand.carried ) {
                carried_types.insert( cand.it->typeId() );
            }
        } else {
            pool[ { cand.carried, cand.pseudo_type }] += 1;
        }
    }
    // The carried side is read back the way feasibility reads it, so a UPS or a bionic
    // reserve refilling changes the fingerprint even though every item stayed put and
    // every class key is byte for byte the same.
    if( who != nullptr ) {
        for( const itype_id &type : carried_types ) {
            pool[ { true, type }] = who->charges_of( type, INT_MAX, unreserved_filter );
        }
    }
    for( const std::pair<const std::pair<bool, itype_id>, int> &entry : pool ) {
        rows.push_back( std::string( "pool/" ) + ( entry.first.first ? 'p' : 'm' ) + '/' +
                        entry.first.second.str() + '/' + std::to_string( entry.second ) );
    }
    for( const std::pair<const tripoint_abs_ms, int> &entry : linked_pools ) {
        rows.push_back( "link/" + entry.first.to_string() + '/' + std::to_string( entry.second ) );
    }
    std::sort( rows.begin(), rows.end() );
    for( const std::string &row : rows ) {
        hash = fold_fingerprint( hash, row );
    }
    return hash == 0 ? 1 : hash;
}

bool hidden_units::covers( const provider_candidate &cand ) const
{
    switch( cand.kind ) {
        case craft_reservation::provider_kind::item:
            return item_roots.count( cand.root_uid ) > 0;
        case craft_reservation::provider_kind::vehicle_part:
            return parts.count( cand.provider_uid ) > 0;
        case craft_reservation::provider_kind::furniture:
        case craft_reservation::provider_kind::terrain:
            return cand.tile && tiles.count( *cand.tile ) > 0;
        default:
            return false;
    }
}

// Per-item: draining charges touches only the item it names.
bool unreserved_filter( const item &it )
{
    return craft_reservation::usable_by_automation( it );
}
