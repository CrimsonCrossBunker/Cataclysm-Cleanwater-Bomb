#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include "cata_catch.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/sim_world_bootstrap.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "item.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/pocket_type.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"
#include "domains/worldgen/overmap.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "sim/world/world_runtime.h"

namespace
{

struct isolated_na_world {
    std::unique_ptr<WORLD> world_meta;
    std::unique_ptr<worldfactory> factory;
    std::unique_ptr<ccb::sim::WorldRuntime> runtime;

    isolated_na_world( const std::string &name, std::uint64_t seed ) {
        world_meta = std::make_unique<WORLD>();
        world_meta->world_name = name;
        world_meta->WORLD_OPTIONS = get_options().get_world_defaults();
        std::error_code ec;
        std::filesystem::remove_all( world_meta->folder_path().get_unrelative_path(), ec );
        assure_dir_exist( world_meta->folder_path() );

        factory = std::make_unique<worldfactory>();
        factory->current_world = world_meta.get();

        ccb::domains::game::BootstrapWorldConfig cfg;
        cfg.worlds = factory.get();
        cfg.opts = &get_options();
        cfg.bind_global_singletons = false;
        cfg.seed = seed;
        runtime = ccb::domains::game::bootstrap_world_runtime( std::move( cfg ) );

        ccb::domains::game::set_seed( *runtime, static_cast<unsigned int>( seed ) );
        ccb::internal::game_split::sim_world_ref( *runtime ).north_america_world = true;
        runtime->seed_rng( static_cast<unsigned int>( seed ) );
        calendar::set_start_of_cataclysm( *runtime, calendar::turn_zero );
        calendar::set_start_of_game( *runtime, calendar::turn_zero );
    }

    ~isolated_na_world() {
        north_america::drain_overmap_prefetch( runtime.get() );
        const cata_path dir = world_meta->folder_path();
        runtime.reset();
        factory.reset();
        world_meta.reset();
        std::error_code ec;
        std::filesystem::remove_all( dir.get_unrelative_path(), ec );
    }
};

struct item_summary {
    itype_id type;
    int charges = 0;
    std::vector<item_summary> contents;

    bool operator==( const item_summary &rhs ) const {
        return type == rhs.type && charges == rhs.charges && contents == rhs.contents;
    }
};

item_summary summarize_item( const item &it )
{
    item_summary out;
    out.type = it.typeId();
    out.charges = it.charges;
    for( const item *child : it.all_items_top() ) {
        out.contents.push_back( summarize_item( *child ) );
    }
    return out;
}

std::vector<item_summary> summarize_list( const item_group::ItemList &items )
{
    std::vector<item_summary> out;
    out.reserve( items.size() );
    for( const item &it : items ) {
        out.push_back( summarize_item( it ) );
    }
    return out;
}

int count_type_charges( const item_group::ItemList &items, const itype_id &tid )
{
    int total = 0;
    for( const item &it : items ) {
        if( it.typeId() == tid ) {
            total += it.count_by_charges() ? it.charges : 1;
        }
        for( const item *child : it.all_items_top() ) {
            if( child->typeId() == tid ) {
                total += child->count_by_charges() ? child->charges : 1;
            }
        }
    }
    return total;
}

} // namespace

TEST_CASE( "downtown_junction_markings_deterministic_and_populated", "[town][mapgen][junction]" )
{
    isolated_na_world world_a( "downtown_jct_det_a_tmp", 1337ULL );
    isolated_na_world world_b( "downtown_jct_det_b_tmp", 1337ULL );
    const point_abs_omt center( -76078, -46705 );
    const point_abs_om om_pos = project_to<coords::om>( center );
    overmap &om_a = world_a.runtime->overmaps()->get( om_pos );
    overmap &om_b = world_b.runtime->overmaps()->get( om_pos );
    const point_om_omt local = project_remain<coords::om>( center ).remainder;

    int sampled = 0;
    int non_empty_tiles = 0;
    for( int dy = -10; dy <= 10 && sampled < 20; ++dy ) {
        for( int dx = -10; dx <= 10 && sampled < 20; ++dx ) {
            const point_om_omt p = local + point( dx, dy );
            if( p.x() < 0 || p.y() < 0 || p.x() >= OMAPX || p.y() >= OMAPY ) {
                continue;
            }
            const oter_id ter = om_a.ter( tripoint_om_omt( p, 0 ) );
            const std::string &id = ter->get_mapgen_id();
            if( id != "atlas_highway_north_south" && id != "atlas_highway_east_west" &&
                id != "road_ew" && id != "road_ns" ) {
                continue;
            }
            REQUIRE( om_b.ter( tripoint_om_omt( p, 0 ) ) == ter );
            const tripoint_abs_omt omt( project_combine( om_pos, p ), 0 );
            const auto ma = north_america::transport_detail::junction_markings_at(
                                world_a.runtime.get(), *world_a.runtime->overmaps(), omt, true, true, false );
            const auto mb = north_america::transport_detail::junction_markings_at(
                                world_b.runtime.get(), *world_b.runtime->overmaps(), omt, true, true, false );
            CHECK( std::memcmp( ma.data(), mb.data(), sizeof( ma ) ) == 0 );
            for( const auto tile : ma ) {
                if( tile != north_america::transport_detail::crosswalk_tile::none ) {
                    ++non_empty_tiles;
                }
            }
            ++sampled;
        }
    }
    CHECK( sampled > 0 );
    CHECK( non_empty_tiles > 0 );
}

TEST_CASE( "downtown_item_groups_deterministic_and_container_invariants",
           "[town][item_group][bulk_stack]" )
{
    const char *const groups[] = {
        "hardware_bulk",
        "nail_box_15lb_full",
        "nail_box_10lb_full",
        "borax_box",
        "SUS_spice_collection",
        "SUS_kitchen_sink"
    };
    for( const char *name : groups ) {
        const item_group_id gid( name );
        rng_set_engine_seed( 20261224U );
        const auto run1 = item_group::items_from( gid, calendar::turn_zero, spawn_flags::none, nullptr );
        rng_set_engine_seed( 20261224U );
        const auto run2 = item_group::items_from( gid, calendar::turn_zero, spawn_flags::none, nullptr );
        INFO( "group=" << name );
        REQUIRE( summarize_list( run1 ) == summarize_list( run2 ) );
    }

    const auto check_filled_box = []( const char *grp_name, const char *payload_id,
                                      const int expected_total ) {
        rng_set_engine_seed( 4242U );
        const auto items = item_group::items_from(
                               item_group_id( grp_name ), calendar::turn_zero, spawn_flags::none, nullptr );
        INFO( "group=" << grp_name );
        REQUIRE( count_type_charges( items, itype_id( payload_id ) ) == expected_total );
        const auto box_it = std::find_if( items.begin(), items.end(), []( const item & it ) {
            return it.typeId() == itype_id( "box_small" );
        } );
        REQUIRE( box_it != items.end() );
        const auto pkts = box_it->get_contents().get_container_pockets();
        REQUIRE( pkts.size() == 1 );
        CHECK( pkts.front()->settings.get_item_whitelist().count( itype_id( payload_id ) ) == 1 );
        CHECK( box_it->all_items_top().size() == 1 );
    };

    check_filled_box( "nail_box_15lb_full", "nail", 345 );
    check_filled_box( "borax_box", "chem_borax", 532 );
}

TEST_CASE( "downtown_bulk_stack_partial_fit_spill_and_discard", "[town][item_group][bulk_stack]" )
{
    auto build_group = []( const Item_spawn_data::overflow_behaviour overflow_mode ) {
        auto grp = std::make_unique<Item_group>(
                       Item_group::G_DISTRIBUTION, 100, 0, 0, "test_partial_fit" );
        grp->container_item = itype_id( "box_small" );
        grp->on_overflow = overflow_mode;
        auto entry = std::make_unique<Single_item_creator>(
                         "nail", Single_item_creator::S_ITEM, 100, "test_nail_600" );
        entry->modifier.emplace();
        entry->modifier->count = { 600, 600 };
        grp->add_entry( std::move( entry ) );
        return grp;
    };

    const itype_id nail_id( "nail" );
    const itype_id box_id( "box_small" );

    auto spill_grp = build_group( Item_spawn_data::overflow_behaviour::spill );
    Item_group::ItemList spilled_out;
    Item_spawn_data::RecursionList rec;
    spill_grp->create( spilled_out, calendar::turn_zero, rec, spawn_flags::none, nullptr );
    const auto box_it = std::find_if( spilled_out.begin(), spilled_out.end(), [&]( const item & it ) {
        return it.typeId() == box_id;
    } );
    REQUIRE( box_it != spilled_out.end() );
    const auto box_items = box_it->all_items_top();
    REQUIRE( box_items.size() == 1 );
    const int in_box = box_items.front()->charges;
    CHECK( in_box > 0 );
    CHECK( in_box < 600 );

    // Box must be packed to exact capacity: one additional nail cannot fit.
    item one_more( nail_id, calendar::turn_zero, 1 );
    item copy_box = *box_it;
    CHECK_FALSE( copy_box.put_in( one_more, pocket_type::CONTAINER, false, nullptr, true ).success() );

    int excess = 0;
    for( const item &it : spilled_out ) {
        if( it.typeId() == nail_id ) {
            excess += it.charges;
        }
    }
    CHECK( excess == 600 - in_box );
    CHECK( count_type_charges( spilled_out, nail_id ) == 600 );

    // Discard mode fills the container to the exact same maximum with zero excess items.
    auto discard_grp = build_group( Item_spawn_data::overflow_behaviour::discard );
    Item_group::ItemList discarded_out;
    rec.clear();
    discard_grp->create( discarded_out, calendar::turn_zero, rec, spawn_flags::none, nullptr );
    REQUIRE( discarded_out.size() == 1 );
    CHECK( discarded_out.front().typeId() == box_id );
    REQUIRE( discarded_out.front().all_items_top().size() == 1 );
    CHECK( discarded_out.front().all_items_top().front()->charges == in_box );
    CHECK( count_type_charges( discarded_out, nail_id ) == in_box );
}

TEST_CASE( "downtown_add_counted_charges_overflows_past_full_tiles", "[town][map][item_group]" )
{
    const restore_on_out_of_scope restore_cap( max_item_in_square );
    max_item_in_square = 2;
    clear_map_without_vision();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();

    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms full_neighbor( 61, 60, 0 );
    auto fill_tile = [&]( const tripoint_bub_ms & p ) {
        here.spawn_item( p, itype_id( "rock" ) );
        here.spawn_item( p, itype_id( "pipe" ) );
        REQUIRE( static_cast<int>( here.i_at( p ).size() ) == 2 );
    };
    fill_tile( origin );
    fill_tile( full_neighbor );

    const itype_id nail_id( "nail" );
    item nails( nail_id, calendar::turn_zero, 50 );
    here.add_item_or_charges( origin, nails, /*overflow=*/true );

    auto nails_at = [&]( const tripoint_bub_ms & p ) {
        int sum = 0;
        for( const item &it : here.i_at( p ) ) {
            if( it.typeId() == nail_id ) {
                sum += it.charges;
            }
        }
        return sum;
    };
    CHECK( nails_at( origin ) == 0 );
    CHECK( nails_at( full_neighbor ) == 0 );

    int nearby_total = 0;
    for( int dx = -2; dx <= 2; ++dx ) {
        for( int dy = -2; dy <= 2; ++dy ) {
            nearby_total += nails_at( origin + point( dx, dy ) );
        }
    }
    CHECK( nearby_total == 50 );
}
