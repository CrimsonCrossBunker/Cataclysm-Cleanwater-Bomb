#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>

#include "cata_catch.h"
#include "domains/map/field.h"
#include "domains/map/map_storage_context.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/submap.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "item.h"
#include "session/async_save_writer_test_hooks.h"

namespace
{

namespace ds = ccb::domains::savegame;

const dimension_id dim_default( "default" );
const field_type_str_id field_fd_smoke( "fd_smoke" );
const furn_str_id furn_f_chair( "f_chair" );
const furn_str_id furn_f_rubble( "f_rubble" );
const itype_id itype_rock( "rock" );
const ter_str_id ter_t_floor( "t_floor" );
const ter_str_id ter_t_soil( "t_soil" );
const ter_str_id ter_t_wall( "t_wall" );

struct dirty_rev_temp_storage {
    std::filesystem::path root;
    dirty_rev_temp_storage() {
        const std::filesystem::path base = std::filesystem::temp_directory_path();
        std::error_code ec;
        for( int i = 0; i < 1000; ++i ) {
            const std::filesystem::path candidate =
                base / std::filesystem::u8path( "ccb-mb-dirty-rev-test-" + std::to_string( i ) );
            if( std::filesystem::create_directory( candidate, ec ) ) {
                root = candidate;
                break;
            }
            ec.clear();
        }
        REQUIRE_FALSE( root.empty() );
    }
    ~dirty_rev_temp_storage() {
        std::error_code ec;
        std::filesystem::remove_all( root, ec );
    }
    map_storage_context context( const std::string &world_name ) const {
        const std::filesystem::path dir = root / world_name;
        std::filesystem::create_directories( dir );
        std::ofstream dictionary( dir / "maps.dict", std::ios::binary );
        dictionary << std::string( 512, world_name.front() );
        REQUIRE( dictionary.good() );
        return map_storage_context( world_id( std::string( 32, 'b' ) ),
                                    dim_default,
                                    cata_path( cata_path::root_path::unknown, dir ), true );
    }
};

void populate_non_uniform_quad( mapbuffer &mb, const tripoint_abs_sm &base )
{
    for( int dx = 0; dx < 2; ++dx ) {
        for( int dy = 0; dy < 2; ++dy ) {
            auto sm = std::make_unique<submap>();
            sm->set_all_ter( ter_t_floor, true );
            sm->set_ter( point_sm_ms( 1, 2 ), ter_t_wall );
            sm->set_furn( point_sm_ms( 2, 3 ), furn_f_rubble );
            REQUIRE( mb.add_submap( base + point_rel_sm( dx, dy ), sm ) );
        }
    }
}

} // namespace

TEST_CASE( "mapbuffer_dirty_revision_skips_clean_serialization_and_invalidates_on_write",
           "[save][async_save][mapbuffer]" )
{
    dirty_rev_temp_storage fixture;
    std::shared_ptr<ds::async_save_writer> writer = ccb::session::make_async_save_writer();
    const map_storage_context ctx = fixture.context( "mb_dirty_rev_world" );
    auto uniform_lookup = []( const tripoint_abs_omt & ) {
        return oter_id( "solid_earth" );
    };
    mapbuffer mb( ctx, uniform_lookup );
    mb.set_async_save_writer_for_test( writer.get() );

    const tripoint_abs_sm base( 4, 4, 0 );
    populate_non_uniform_quad( mb, base );

    mb.save_async( false );
    REQUIRE( writer->flush() );
    CHECK( mb.last_skipped_clean_revision() == 0U );
    const std::size_t batches_after_first = writer->inspect().completed_batches;
    REQUIRE( batches_after_first > 0U );

    // Unmodified resident quad must bypass JSON serialization completely.
    mb.save_async( false );
    REQUIRE( writer->flush() );
    CHECK( mb.last_skipped_clean_revision() == 1U );
    CHECK( writer->inspect().completed_batches == batches_after_first );

    submap *sm = mb.lookup_submap( base );
    REQUIRE( sm != nullptr );

    // Terrain write invalidates clean-skip and persists.
    sm->set_ter( point_sm_ms( 3, 3 ), ter_t_soil );
    mb.save_async( false );
    REQUIRE( writer->flush() );
    CHECK( mb.last_skipped_clean_revision() == 0U );

    // Furniture write invalidates clean-skip and persists.
    sm->set_furn( point_sm_ms( 4, 4 ), furn_f_chair );
    mb.save_async( false );
    REQUIRE( writer->flush() );
    CHECK( mb.last_skipped_clean_revision() == 0U );

    // Ground item mutation via non-const get_items() invalidates clean-skip and persists.
    sm->get_items( point_sm_ms( 5, 5 ) ).insert( item( itype_rock, calendar::turn_zero ) );
    mb.save_async( false );
    REQUIRE( writer->flush() );
    CHECK( mb.last_skipped_clean_revision() == 0U );

    // Field mutation via non-const get_field() invalidates clean-skip and persists.
    if( sm->get_field( point_sm_ms( 6, 6 ) ).add_field( field_fd_smoke, 1, 10_turns ) ) {
        ++sm->field_count;
    }
    mb.save_async( false );
    REQUIRE( writer->flush() );
    CHECK( mb.last_skipped_clean_revision() == 0U );

    // Vehicle presence disables clean-skip unconditionally.
    vehicle proto( vproto_id( "test_shopping_cart" ) );
    proto.sm_pos = base;
    proto.pos = point_sm_ms( 2, 2 );
    std::ostringstream vsave;
    JsonOut vout( vsave );
    proto.serialize( vout );
    auto veh = std::make_unique<vehicle>( vproto_id() );
    veh->deserialize( json_loader::from_string( vsave.str() ).get_object() );
    veh->sm_pos = base;
    sm->vehicles.push_back( std::move( veh ) );
    mb.save_async( false );
    REQUIRE( writer->flush() );
    CHECK( mb.last_skipped_clean_revision() == 0U );
    mb.save_async( false );
    REQUIRE( writer->flush() );
    CHECK( mb.last_skipped_clean_revision() == 0U );

    // Reload from disk and verify every single mutation persisted intact.
    mapbuffer fresh( ctx, uniform_lookup );
    const submap *loaded = fresh.lookup_submap( base );
    REQUIRE( loaded != nullptr );
    CHECK( loaded->get_ter( point_sm_ms( 3, 3 ) ) == ter_t_soil );
    CHECK( loaded->get_furn( point_sm_ms( 4, 4 ) ) == furn_f_chair );
    CHECK_FALSE( loaded->get_items( point_sm_ms( 5, 5 ) ).empty() );
    CHECK( loaded->get_field( point_sm_ms( 6, 6 ) ).find_field( field_fd_smoke ) != nullptr );
    CHECK( loaded->vehicles.size() == 1U );
}
