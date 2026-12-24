#include "domains/items/item_group.h"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include "domains/systems/value_ptr.h"

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/worldgen/north_america.h"
#include "domains/systems/options.h"
#include "domains/items/pocket_type.h"
#include "domains/items/relic.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

#include "sim/world/world_runtime.h"
#include "domains/items/item_group_internal.h"

static const flag_id json_flag_MISSION_ITEM( "MISSION_ITEM" );

static Item_spawn_data *get_local_spawn_group( const item_group_id &id )
{
    const item_group_id *const local = north_america::regional_item_group( id );
    if( local && *local != id ) {
        if( Item_spawn_data *group = item_controller->get_group( *local ) ) {
            return group;
        }
    }
    return item_controller->get_group( id );
}

std::size_t Item_spawn_data::create( ItemList &list,
                                     const time_point &birthday, spawn_flags flags,
                                     const ccb::sim::WorldRuntime *world ) const
{
    RecursionList rec;
    return create( list, birthday, rec, flags, world );
}

item Item_spawn_data::create_single( const time_point &birthday,
                                     const ccb::sim::WorldRuntime *world ) const
{
    RecursionList rec;
    return create_single( birthday, rec, world );
}

void Item_spawn_data::check_consistency(
    bool actually_spawn, std::unordered_set<std::string> * ) const
{
    if( on_overflow != overflow_behaviour::none && !container_item ) {
        debugmsg( "item group %s specifies overflow behaviour but not container", context() );
    }
    // Spawn ourselves with all possible items being definitely spawned, so as
    // to verify e.g. that if a container item was specified it can actually
    // contain what was wanted.
    if( actually_spawn ) {
        ItemList dummy_list;
        dummy_list.reserve( 20 );
        create( dummy_list, calendar::turn_zero, spawn_flags::maximized );
    }
}

void Item_spawn_data::relic_generator::load( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "rules", rules );
    mandatory( jo, was_loaded, "procgen_id", id );
}

relic Item_spawn_data::relic_generator::generate_relic( const itype_id &it_id,
        const ccb::sim::WorldRuntime *world ) const
{
    return id->generate( rules, it_id, world );
}

namespace io
{
template<>
std::string enum_to_string<Item_spawn_data::overflow_behaviour>(
    Item_spawn_data::overflow_behaviour data )
{
    switch( data ) {
        // *INDENT-OFF*
        case Item_spawn_data::overflow_behaviour::none: return "none";
        case Item_spawn_data::overflow_behaviour::spill: return "spill";
        case Item_spawn_data::overflow_behaviour::discard: return "discard";
        // *INDENT-ON*
        case Item_spawn_data::overflow_behaviour::last:
            break;
    }
    cata_fatal( "Invalid overflow_behaviour" );
}
} // namespace io

namespace ccb::internal::item_group_split
{

pocket_type guess_pocket_for( const item &container, const item &payload )
{
    if( ccb::domains::items::is_estorage( container ) &&
        ccb::domains::items::is_estorable( payload ) ) {
        return pocket_type::E_FILE_STORAGE;
    }
    if( ( container.is_gun() && payload.is_gunmod() ) || ( container.is_tool() &&
            ccb::domains::items::is_toolmod( payload ) ) ) {
        return pocket_type::MOD;
    }
    if( ( container.is_gun() || container.is_tool() ) && payload.is_magazine() ) {
        return pocket_type::MAGAZINE_WELL;
    } else if( container.is_magazine() && payload.is_ammo() ) {
        return pocket_type::MAGAZINE;
    }
    return pocket_type::CONTAINER;
}

static bool try_partial_fit_charges( item &ctr, item &it, pocket_type pk_type )
{
    if( !it.count_by_charges() || it.charges <= 1 || !it.get_contents().empty() ) {
        return false;
    }
    const pocket_type eff_pk = pk_type == pocket_type::LAST ? pocket_type::CONTAINER : pk_type;
    const bool special_pk = eff_pk != pocket_type::CONTAINER &&
                            eff_pk != pocket_type::MAGAZINE && eff_pk != pocket_type::MAGAZINE_WELL;
    auto match_pk = [eff_pk]( const item_pocket & p ) {
        return p.is_type( eff_pk );
    };
    while( it.charges > 0 ) {
        item probe = it;
        probe.charges = 1;
        item_pocket *pkt = nullptr;
        for( item_pocket *cand : ctr.get_contents().get_pockets( match_pk ) ) {
            if( special_pk || cand->can_contain( probe ).success() ) {
                pkt = cand;
                break;
            }
        }
        if( pkt == nullptr ) {
            break;
        }
        const int hi = std::min( it.charges, std::min( pkt->charges_per_remaining_volume( probe ),
                                 pkt->charges_per_remaining_weight( probe ) ) );
        if( hi <= 0 ) {
            break;
        }
        int fit = 0;
        probe.charges = hi;
        if( pkt->can_contain( probe ).success() ) {
            fit = hi;
        } else {
            for( int lo = 1, r = hi - 1; lo <= r; ) {
                const int mid = lo + ( r - lo ) / 2;
                probe.charges = mid;
                if( pkt->can_contain( probe ).success() ) {
                    fit = mid;
                    lo = mid + 1;
                } else {
                    r = mid - 1;
                }
            }
        }
        if( fit <= 0 ) {
            break;
        }
        item slice = it;
        slice.charges = fit;
        if( !ctr.put_in( slice, pk_type, false, nullptr, /*quiet=*/true ).success() ) {
            break;
        }
        it.charges -= fit;
    }
    return it.charges == 0;
}

static bool try_bulk_stack_single_item( const Single_item_creator &creator,
                                        Item_spawn_data::ItemList &list, const time_point &birthday,
                                        Item_spawn_data::RecursionList &rec, bool use_rate,
                                        float spawn_rate, int &cnt, bool &roll_rate,
                                        const ccb::sim::WorldRuntime *world )
{
    const itype *it_type = item::find_type( creator.cached_item_id );
    if( !can_bulk_stack_single_item( creator, it_type ) ) {
        return false;
    }
    int surviving = cnt;
    if( use_rate && !it_type->has_flag( json_flag_MISSION_ITEM ) ) {
        surviving = 0;
        for( int i = 0; i < cnt; ++i ) {
            surviving += ( rng_float( world, 0, 1 ) <= spawn_rate ) ? 1 : 0;
        }
    }
    cnt = 0;
    if( surviving <= 0 ) {
        return true;
    }
    item proto = creator.create_single_without_container( birthday, rec, world );
    if( !proto.is_null() && proto.count_by_charges() && proto.get_contents().empty() &&
        proto.charges > 0 ) {
        std::int64_t remaining = static_cast<std::int64_t>( proto.charges ) * surviving;
        while( remaining > INT_MAX ) {
            item chunk = proto;
            chunk.charges = INT_MAX;
            list.emplace_back( std::move( chunk ) );
            remaining -= INT_MAX;
        }
        proto.charges = static_cast<int>( remaining );
        list.emplace_back( std::move( proto ) );
        return true;
    }
    if( !proto.is_null() ) {
        list.emplace_back( std::move( proto ) );
    }
    cnt = surviving - 1;
    roll_rate = false;
    return true;
}

void put_into_container(
    Item_spawn_data::ItemList &items, std::size_t num_items,
    const std::optional<itype_id> &container_type, const std::optional<std::string> &container_variant,
    const bool sealed,
    time_point birthday, Item_spawn_data::overflow_behaviour on_overflow,
    const std::string &context, const ccb::sim::WorldRuntime *world )
{
    if( !container_type ) {
        return;
    }

    // Randomly permute the list of items so that when some don't fit it's
    // not always the ones at the end which are rejected.
    cata_assert( items.size() >= num_items );
    if( num_items > 1 ) {
        std::shuffle( items.end() - num_items, items.end(), ccb::sim::random::engine( world ) );
    }

    item ctr( *container_type, birthday, -1, world );
    if( container_variant ) {
        ccb::domains::items::set_itype_variant( ctr,  *container_variant, world );
    }
    Item_spawn_data::ItemList excess;
    // ctr is a fresh, isolated container; nothing else touches its contents
    // during this loop, so its pockets can track volume/weight incrementally
    // and avoid re-walking all prior contents on every insertion (O(n^2) when
    // a group spawns many items into one container, e.g. container depots).
    ccb::domains::items::begin_bulk_fill( ctr );
    const auto handle_one = [&]( item & it ) {
        // quiet=true: caller handles failure via the overflow path below.
        const pocket_type pk_type = guess_pocket_for( ctr, it );
        ret_val<void> ret = ctr.put_in( it, pk_type, false, nullptr, /*quiet=*/true );
        if( ret.success() ) {
            return;
        }
        if( ctr.is_corpse() ) {
            ccb::domains::items::force_insert_item( ctr,  it, pk_type );
            return;
        }
        if( try_partial_fit_charges( ctr, it, pk_type ) ) {
            return;
        }
        switch( on_overflow ) {
            case Item_spawn_data::overflow_behaviour::none:
                debugmsg( "item %s could not be put in container %s when spawning item group %s: %s.  "
                          "This can be resolved either by changing the container or contents "
                          "to ensure that they fit, or by specifying an overflow behaviour via "
                          "\"on_overflow\" on the item group.",
                          it.typeId().str(), container_type->str(), context, ret.str() );
                break;
            case Item_spawn_data::overflow_behaviour::spill:
                excess.push_back( it );
                break;
            case Item_spawn_data::overflow_behaviour::discard:
                break;
            case Item_spawn_data::overflow_behaviour::last:
                debugmsg( "Invalid overflow_behaviour" );
                break;
        }
    };
    for( auto it = items.end() - num_items; it != items.end(); ) {
        if( it->count_by_charges() && it->get_contents().empty() ) {
            auto run_end = it + 1;
            std::int64_t total_charges = it->charges;
            while( run_end != items.end() && run_end->count_by_charges() &&
                   run_end->get_contents().empty() &&
                   total_charges + run_end->charges <= INT_MAX &&
                   it->stacks_with( *run_end ) ) {
                total_charges += run_end->charges;
                ++run_end;
            }
            if( run_end - it > 1 ) {
                item merged = *it;
                merged.charges = static_cast<int>( total_charges );
                const pocket_type pk_type = guess_pocket_for( ctr, merged );
                if( ctr.put_in( merged, pk_type, false, nullptr, /*quiet=*/true ).success() ) {
                    it = run_end;
                    continue;
                }
            }
            for( auto cur = it; cur != run_end; ++cur ) {
                handle_one( *cur );
            }
            it = run_end;
            continue;
        }
        handle_one( *it );
        ++it;
    }
    ccb::domains::items::end_bulk_fill( ctr );
    ccb::domains::items::add_automatic_whitelist( ctr );
    if( sealed ) {
        ccb::domains::items::seal( ctr );
    }

    items.erase( items.end() - num_items, items.end() );
    items.reserve( items.size() + excess.size() + 1 );
    items.insert( items.end(), std::make_move_iterator( excess.begin() ),
                  std::make_move_iterator( excess.end() ) );
    items.emplace_back( std::move( ctr ) );
}

std::size_t create_single_item_entry( const Single_item_creator &creator,
                                      Item_spawn_data::ItemList &list,
                                      const time_point &birthday,
                                      Item_spawn_data::RecursionList &rec,
                                      spawn_flags flags, bool allow_bulk_stack,
                                      const ccb::sim::WorldRuntime *world )
{
    std::size_t prev_list_size = list.size();
    int cnt = 1;
    if( creator.modifier ) {
        auto modifier_count = creator.modifier->count;
        if( flags & spawn_flags::maximized ) {
            cnt = modifier_count.second;
        } else {
            cnt = ( modifier_count.first == modifier_count.second ) ? modifier_count.first :
                  ccb::sim::random::range( world, modifier_count.first, modifier_count.second );
        }
    }
    const bool use_rate = ( flags & spawn_flags::use_spawn_rate ) &&
                          creator.type == Single_item_creator::S_ITEM;
    const float spawn_rate = use_rate ?
                             options_manager::get_option<float>(
                                 world ? world->options() : DynamicDataLoader::get_instance().options(),
                                 "ITEM_SPAWNRATE" ) : 1.0f;
    bool roll_rate = use_rate;
    if( allow_bulk_stack && creator.type == Single_item_creator::S_ITEM && cnt > 1 &&
        creator.id != "corpse" ) {
        try_bulk_stack_single_item( creator, list, birthday, rec, use_rate, spawn_rate, cnt, roll_rate,
                                    world );
    }
    for( ; cnt > 0; cnt-- ) {
        if( creator.type == Single_item_creator::S_ITEM ) {
            item itm = creator.create_single_without_container( birthday, rec, world );
            if( roll_rate && !itm.has_flag( json_flag_MISSION_ITEM ) &&
                rng_float( world, 0, 1 ) > spawn_rate ) {
                continue;
            }
            if( !itm.is_null() ) {
                list.emplace_back( std::move( itm ) );
            }
        } else {
            const item_group_id &group_id = creator.cached_group_id;
            if( std::find( rec.begin(), rec.end(), group_id ) != rec.end() ) {
                debugmsg( "recursion in item spawn list %s", creator.id.c_str() );
                return list.size() - prev_list_size;
            }
            rec.push_back( group_id );
            Item_spawn_data *isd = get_local_spawn_group( group_id );
            if( isd == nullptr ) {
                debugmsg( "unknown item spawn list %s", creator.id.c_str() );
                return list.size() - prev_list_size;
            }
            std::size_t tmp_list_size = isd->create( list, birthday, rec, flags, world );
            cata_assert( list.size() >= tmp_list_size );
            rec.pop_back();
            if( creator.modifier ) {
                for( auto it = list.end() - tmp_list_size; it != list.end(); ++it ) {
                    creator.modifier->modify( *it, creator.context(), world );
                }
            }
        }
    }
    if( creator.artifact ) {
        for( auto it = list.begin() + prev_list_size; it != list.end(); ++it ) {
            ccb::domains::items::overwrite_relic( *( it ), creator.artifact->generate_relic( it->typeId(),
                                                  world ) );
        }
    }
    const std::size_t items_created = list.size() - prev_list_size;
    put_into_container( list, items_created, creator.container_item, creator.container_item_variant,
                        creator.sealed, birthday, creator.on_overflow, creator.context(), world );
    return list.size() - prev_list_size;
}

} // namespace ccb::internal::item_group_split

Single_item_creator::Single_item_creator( const std::string &_id, Type _type, int _probability,
        const std::string &context, holiday event )
    : Item_spawn_data( _probability, context, event )
    , id( _id )
    , type( _type )
    , cached_item_id( _type == S_ITEM ? itype_id( _id ) : itype_id() )
    , cached_group_id( _type == S_ITEM_GROUP ? item_group_id( _id ) : item_group_id() )
{
}
item Single_item_creator::create_single( const time_point &birthday, RecursionList &rec,
        const ccb::sim::WorldRuntime *world ) const
{
    item tmp = create_single_without_container( birthday, rec, world );
    if( container_item ) {
        tmp = ccb::domains::items::in_container( tmp, *container_item, tmp.count(), sealed,
                container_item_variant.value_or( "" ), world );
    }
    return tmp;
}

item Single_item_creator::create_single_without_container( const time_point &birthday,
        RecursionList &rec, const ccb::sim::WorldRuntime *world ) const
{
    // Check direct return conditions first.
    if( type == S_NONE ) {
        return item( itype_id::NULL_ID(), birthday );
    }
    Item_spawn_data *isd = nullptr;
    if( type == S_ITEM_GROUP ) {
        const item_group_id &group_id = cached_group_id;
        if( std::find( rec.begin(), rec.end(), group_id ) != rec.end() ) {
            debugmsg( "recursion in item spawn list %s", id.c_str() );
            return item( itype_id::NULL_ID(), birthday );
        }
        rec.push_back( group_id );
        isd = get_local_spawn_group( group_id );
        if( isd == nullptr ) {
            debugmsg( "unknown item spawn list %s", id.c_str() );
            return item( itype_id::NULL_ID(), birthday );
        }
    }

    item tmp = ( [&]() -> item {
        if( isd )
        {
            on_out_of_scope scope{
                [&]{
                    rec.erase( rec.end() - 1 );
                }} ;
            return isd->create_single( birthday, rec, world );
        } else
        {
            cata_assert( type == S_ITEM );
            if( id == "corpse" ) {
                return item::make_corpse( mtype_id::NULL_ID(), birthday, "", -1, world );
            } else {
                return item( cached_item_id, birthday, -1, world );
            }
        }
    } )();

    if( ccb::sim::random::chance( world,  3 ) && tmp.has_flag( flag_VARSIZE ) ) {
        tmp.set_flag( flag_FIT );
    }

    if( active.has_value() ) {
        tmp.active = *active;
    }

    if( components_items ) {
        for( itype_id component_id : *components_items ) {
            if( !component_id.is_valid() ) {
                debugmsg( "Invalid components item %s in %s (could not find matching itype id)",
                          component_id.c_str(), context() );
                continue;
            }
            item component = item( component_id, birthday, -1, world );
            tmp.components.add( component );
        }
    }
    if( modifier ) {
        modifier->modify( tmp, context(), world );
    } else if( tmp.type->default_container.has_value() && !tmp.type->default_container->is_null() ) {
        int qty = tmp.count();
        if( tmp.made_of_from_type( phase_id::LIQUID ) ) {
            qty = item::INFINITE_CHARGES;
        }
        // TODO: change the spawn lists to contain proper references to containers
        tmp = ccb::domains::items::in_its_container( tmp, qty, world );
    }
    if( artifact ) {
        ccb::domains::items::overwrite_relic( tmp,  artifact->generate_relic( tmp.typeId(), world ) );
    }
    return tmp;
}

std::size_t Single_item_creator::create( ItemList &list,
        const time_point &birthday, RecursionList &rec, spawn_flags flags,
        const ccb::sim::WorldRuntime *world ) const
{
    return ccb::internal::item_group_split::create_single_item_entry(
               *this, list, birthday, rec, flags, container_item.has_value(), world );
}

void Single_item_creator::check_consistency(
    bool actually_spawn, std::unordered_set<std::string> *consistency_cache ) const
{
    if( type == S_ITEM ) {
        if( !item::type_is_defined( itype_id( id ) ) ) {
            debugmsg( "item id %s is unknown (in %s)", id, context() );
        }
        if( modifier && ( modifier->charges.first != -1 || modifier->charges.second != -1 ) ) {
            itype_id content_final( id );
            if( !modifier->ammo && !content_final->can_have_charges() && !content_final->tool &&
                !content_final->gun && !content_final->magazine ) {
                debugmsg( "itemgroup entry in \"%s\" for spawning item %s defined charges but can't have any",
                          context(), id );
            }
        }
    } else if( type == S_ITEM_GROUP ) {
        if( !item_group::group_is_defined( item_group_id( id ) ) ) {
            debugmsg( "item group id %s is unknown (in %s)", id, context() );
        }
    } else if( type == S_NONE ) {
        // this is okay, it will be ignored
    } else {
        debugmsg( "Unknown type of Single_item_creator: %d", static_cast<int>( type ) );
    }
    if( modifier ) {
        modifier->check_consistency( context(), consistency_cache );
    }
    // If this is to create a group and there's no container to restrain it, no need to actually create it,
    // since groups are processed separately.
    bool spawn = ( type == S_ITEM_GROUP && !container_item ) ? false : actually_spawn;
    if( spawn && consistency_cache != nullptr &&
        type == S_ITEM && !container_item && !modifier &&
        !components_items && !artifact && !active &&
        !consistency_cache->insert( id ).second ) {
        spawn = false;
    }
    Item_spawn_data::check_consistency( spawn, consistency_cache );
}

bool Single_item_creator::remove_item( const itype_id &itemid )
{
    if( modifier ) {
        if( modifier->remove_item( itemid ) ) {
            type = S_NONE;
            return true;
        }
    }
    if( type == S_ITEM ) {
        if( itemid.str() == id ) {
            type = S_NONE;
            cached_item_id = itype_id();
            return true;
        }
    }
    // This part of code is currently only used in Item_factory::finalize_item_blacklist(), not during the game.
    // Else if type == S_ITEM_GROUP, the group must have been indexed in m_template_groups,
    // and finalize_item_blacklist() will deal with it, so no need to find it and call its remove_item().
    return type == S_NONE;
}

void Single_item_creator::replace_items( const std::unordered_map<itype_id, itype_id>
        &replacements )
{
    if( modifier ) {
        modifier->replace_items( replacements );
    }
    if( type == S_ITEM ) {
        auto it = replacements.find( cached_item_id );
        if( it != replacements.end() ) {
            id = it->second.str();
            cached_item_id = it->second;
        }
    }
    // This part of code is currently only used in Item_factory::finalize_item_blacklist(), not during the game.
    // Else if type == S_ITEM_GROUP, the group must have been indexed in m_template_groups,
    // and finalize_item_blacklist() will deal with it, so no need to find it and call its replace_items().
}

bool Single_item_creator::has_item( const itype_id &itemid ) const
{
    switch( type ) {
        case S_ITEM:
            return itemid.str() == id;
        case S_ITEM_GROUP: {
            Item_spawn_data *isd = item_controller->get_group( item_group_id( id ) );
            if( isd != nullptr ) {
                return isd->has_item( itemid );
            }
            return false;
        }
        case S_NONE:
            return false;
    }
    return false;
}

std::set<const itype *> Single_item_creator::every_item() const
{
    switch( type ) {
        case S_ITEM:
            return { item::find_type( itype_id( id ) ) };
        case S_ITEM_GROUP: {
            Item_spawn_data *isd = item_controller->get_group( item_group_id( id ) );
            if( isd != nullptr ) {
                return isd->every_item();
            }
            return {};
        }
        case S_NONE:
            return {};
    }
    // NOLINTNEXTLINE(misc-static-assert,cert-dcl03-c)
    cata_fatal( "Unexpected type" );
    return {};
}

std::map<const itype *, std::pair<int, int>> Single_item_creator::every_item_min_max() const
{
    switch( type ) {
        case S_ITEM: {
            const itype *i = item::find_type( itype_id( id ) );
            if( i->count_by_charges() ) {
                // TODO: Not technically perfect for only charge_min/charge max and for ammo/liquids but Item_modifier::modify()'s logic is gross and I'd rather not try to replicate it perfectly as is
                const int min_charges = modifier->charges.first == -1 ?
                                        i->charges_default() : modifier->charges.first;
                const int max_charges = modifier->charges.second == -1 ?
                                        i->charges_default() : modifier->charges.second;
                return { std::make_pair( i, std::make_pair( modifier->count.first * min_charges, modifier->count.second * max_charges ) ) };
            }

            // since modifier is std::optional it might not be present
            // if not - we return [0,1] if item has probability to spawn less than a hundred
            // and [1,1] otherwise
            if( modifier ) {
                return { std::make_pair( i, modifier->count ) };
            } else {
                return { std::make_pair( i, std::make_pair( probability < 100 ? 0 : 1, 1 ) ) };
            }
        }
        case S_ITEM_GROUP: {
            Item_spawn_data *isd = item_controller->get_group( item_group_id( id ) );
            if( isd != nullptr ) {
                return isd->every_item_min_max();
            }
            return {};
        }
        case S_NONE:
            return {};
    }
    // NOLINTNEXTLINE(misc-static-assert,cert-dcl03-c)
    cata_fatal( "Unexpected type" );
    return {};
}

void Single_item_creator::inherit_ammo_mag_chances( const int ammo, const int mag )
{
    if( ammo != 0 || mag != 0 ) {
        if( !modifier ) {
            modifier.emplace();
        }
        modifier->with_ammo = ammo;
        modifier->with_magazine = mag;
    }
}

std::string item_group::potential_items( const item_group_id &group_id )
{
    std::string ret;
    const Item_spawn_data *spawn_data = spawn_data_from_group( group_id );
    if( spawn_data ) {
        const std::map<const itype *, std::pair<int, int>> items_min_max =
                    spawn_data->every_item_min_max();
        for( const auto &item_min_max : items_min_max ) {
            const int &min = item_min_max.second.first;
            const int &max = item_min_max.second.second;
            if( min != max ) {
                ret += string_format( "- <color_cyan>%d-%d %s</color>\n", min, max,
                                      item_min_max.first->nname( max ) );
            } else {
                ret += string_format( "- <color_cyan>%d %s</color>\n", max, item_min_max.first->nname( max ) );
            }
        }
    }
    return ret;
}

item_group::ItemList item_group::items_from( const item_group_id &group_id,
        const time_point &birthday, spawn_flags flags, const ccb::sim::WorldRuntime *world )
{
    const Item_spawn_data *group = get_local_spawn_group( group_id );
    if( group == nullptr ) {
        return ItemList();
    }
    ItemList result;
    result.reserve( 20 );
    group->create( result, birthday, flags, world );
    return result;
}

item_group::ItemList item_group::items_from( const item_group_id &group_id,
        const ccb::sim::WorldRuntime *world )
{
    return items_from( group_id, calendar::turn_zero, spawn_flags::none, world );
}

item item_group::item_from( const item_group_id &group_id, const time_point &birthday,
                            const ccb::sim::WorldRuntime *world )
{
    const Item_spawn_data *group = get_local_spawn_group( group_id );
    if( group == nullptr ) {
        return item();
    }
    return group->create_single( birthday, world );
}

item item_group::item_from( const item_group_id &group_id, const ccb::sim::WorldRuntime *world )
{
    return item_from( group_id, calendar::turn_zero, world );
}

bool item_group::group_is_defined( const item_group_id &group_id )
{
    return item_controller->get_group( group_id ) != nullptr;
}

Item_spawn_data *item_group::spawn_data_from_group( const item_group_id &group_id )
{
    return item_controller->get_group( group_id );
}

bool item_group::group_contains_item( const item_group_id &group_id, const itype_id &type_id )
{
    const Item_spawn_data *group = item_controller->get_group( group_id );
    if( group == nullptr ) {
        return false;
    }
    return group->has_item( type_id );
}

std::set<const itype *> item_group::every_possible_item_from( const item_group_id &group_id )
{
    Item_spawn_data *group = item_controller->get_group( group_id );
    if( group == nullptr ) {
        return {};
    }
    return group->every_item();
}

void item_group::load_item_group( const JsonObject &jsobj, const item_group_id &group_id,
                                  const std::string &subtype )
{
    item_controller->load_item_group( jsobj, group_id, subtype );
}

static item_group_id get_unique_group_id()
{
    // Prefixing with a character outside the ASCII range, so it is hopefully unique and
    // (if actually printed somewhere) stands out. Theoretically those auto-generated group
    // names should not be seen anywhere.
    static const std::string unique_prefix = "\u01F7 ";
    for( std::size_t idx = item_controller->get_all_group_names().size(); ; ++idx ) {
        item_group_id new_group( unique_prefix + std::to_string( idx ) );
        if( !item_group::group_is_defined( new_group ) ) {
            return new_group;
        }
    }
}

item_group_id item_group::load_item_group( const JsonValue &value,
        const std::string &default_subtype, const std::string &context )
{
    if( value.test_string() ) {
        return item_group_id( value.get_string() );
    } else if( value.test_object() ) {
        item_group_id group = get_unique_group_id();

        JsonObject jo = value.get_object();
        const std::string subtype = jo.get_string( "subtype", default_subtype );
        item_controller->load_item_group( jo, group, subtype, context );

        return group;
    } else if( value.test_array() ) {
        item_group_id group = get_unique_group_id();

        JsonArray jarr = value.get_array();
        // load_item_group needs a bool, invalid subtypes are unexpected and most likely errors
        // from the caller of this function.
        if( default_subtype != "collection" && default_subtype != "distribution" ) {
            debugmsg( "invalid subtype for item group: %s", default_subtype.c_str() );
        }
        item_controller->load_item_group( jarr, group, default_subtype == "collection", 0, 0,
                                          context );

        return group;
    }
    value.throw_error( "invalid item group, must be string (group id) or object/array (the group data)" );
}
