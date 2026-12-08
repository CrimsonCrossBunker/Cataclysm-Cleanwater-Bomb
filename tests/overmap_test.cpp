#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/worldgen/city.h"
#include "domains/systems/common_types.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cube_direction.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "game.h"
#include "domains/systems/global_vars.h"
#include "item.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "map_helpers_tests.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/mapbuffer.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/overmap.h"
#include "overmap_test_helpers.h"
#include "domains/game/worldfactory.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "domains/systems/test_data.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/catacharset.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/systems/color.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/mod_manager.h"
#include "options_helpers.h"
#include "domains/worldgen/overmap_debug.h"
#include "domains/worldgen/overmap_noise.h"
#include "domains/items/item_pockets_ops.h"

static const oter_str_id oter_cabin( "cabin" );
static const oter_str_id oter_cabin_east( "cabin_east" );
static const oter_str_id oter_cabin_north( "cabin_north" );
static const oter_str_id oter_cabin_south( "cabin_south" );
static const oter_str_id oter_cabin_west( "cabin_west" );

static const overmap_connection_id overmap_connection_local_railroad( "local_railroad" );
static const overmap_connection_id overmap_connection_local_road( "local_road" );

static const overmap_special_id overmap_special_Cabin( "Cabin" );
static const overmap_special_id overmap_special_Lab( "Lab" );

static const region_settings_id region_settings_default( "default" );


static std::vector<oter_flags> all_oter_flags()
{
    const int max_flag = static_cast<int>( oter_flags::num_oter_flags );
    std::vector<oter_flags> flags;
    flags.reserve( max_flag );
    for( int i = 0; i < max_flag; ++i ) {
        flags.emplace_back( static_cast<oter_flags>( i ) );
    }
    return flags;
}

static std::vector<std::string> location_flag_strings()
{
    std::unordered_set<std::string> unique_flags;
    for( const overmap_location &loc : overmap_locations::get_all() ) {
        for( const std::string &flag : loc.get_flags() ) {
            unique_flags.insert( flag );
        }
    }
    std::vector<std::string> result( unique_flags.begin(), unique_flags.end() );
    std::sort( result.begin(), result.end() );
    return result;
}

static bool any_terrain_with_flag( const oter_flags flag )
{
    for( const oter_t &ter : overmap_terrains::get_all() ) {
        if( ter.has_flag( flag ) ) {
            return true;
        }
    }
    return false;
}

TEST_CASE( "oter_flags_string_round_trip", "[overmap][flags]" )
{
    const auto &flag_map = io::get_enum_lookup_map<oter_flags>();
    const std::vector<oter_flags> flags = all_oter_flags();

    CHECK( flag_map.size() == flags.size() );

    std::unordered_set<std::string> seen_strings;
    for( const oter_flags flag : flags ) {
        const std::string flag_string = io::enum_to_string( flag );
        CAPTURE( flag_string );
        CHECK_FALSE( flag_string.empty() );
        CHECK( flag_map.count( flag_string ) == 1 );
        CHECK( io::string_to_enum<oter_flags>( flag_string ) == flag );
        CHECK( seen_strings.emplace( flag_string ).second );
    }
}

TEST_CASE( "overmap_location_flags_are_valid", "[overmap][flags]" )
{
    const std::vector<std::string> flags = location_flag_strings();

    for( const std::string &flag : flags ) {
        CAPTURE( flag );
        CHECK( io::enum_is_valid<oter_flags>( flag ) );
        CHECK( io::string_to_enum_optional<oter_flags>( flag ).has_value() );
    }
}

TEST_CASE( "overmap_location_flags_match_terrain_flags", "[overmap][flags]" )
{
    const std::vector<std::string> flags = location_flag_strings();
    const auto &flag_map = io::get_enum_lookup_map<oter_flags>();

    for( const std::string &flag : flags ) {
        const auto iter = flag_map.find( flag );
        if( iter == flag_map.end() ) {
            continue;
        }
        CAPTURE( flag );
        CHECK( any_terrain_with_flag( iter->second ) );
    }
}

TEST_CASE( "set_and_get_overmap_scents", "[overmap]" )
{
    std::unique_ptr<overmap> test_overmap = std::make_unique<overmap>( overmap_buffer, point_abs_om() );

    // By default there are no scents set.
    for( int x = 0; x < 180; ++x ) {
        for( int y = 0; y < 180; ++y ) {
            for( int z = -10; z < 10; ++z ) {
                REQUIRE( test_overmap->scent_at( { x, y, z } ).creation_time ==
                         calendar::before_time_starts );
            }
        }
    }

    time_point creation_time = calendar::turn_zero + 50_turns;
    scent_trace test_scent( creation_time, 90 );
    test_overmap->set_scent( { 75, 85, 0 }, test_scent );
    REQUIRE( test_overmap->scent_at( { 75, 85, 0} ).creation_time == creation_time );
    REQUIRE( test_overmap->scent_at( { 75, 85, 0} ).initial_strength == 90 );
}

TEST_CASE( "default_overmap_generation_always_succeeds", "[overmap][slow]" )
{
    overmap_buffer.clear();
    const int city_size = region_settings_default->get_settings_city().city_size;
    int overmaps_to_construct = 10;
    for( const point_abs_om &candidate_addr : closest_points_first( point_abs_om(), 10 ) ) {
        // Skip populated overmaps.
        if( overmap_buffer.has( candidate_addr ) ) {
            continue;
        }
        overmap_special_batch test_specials = overmap_specials::get_default_batch( candidate_addr,
            city_size );
        overmap_buffer.create_custom_overmap( candidate_addr, test_specials );
        for( const overmap_special_placement &special_placement : test_specials ) {
            const overmap_special *special = special_placement.special_details;
            INFO( "In attempt #" << overmaps_to_construct
                  << " failed to place " << special->id.str() );
            int min_occur = special->get_constraints().occurrences.min;
            CHECK( min_occur <= special_placement.instances_placed );
        }
        if( --overmaps_to_construct <= 0 ) {
            break;
        }
    }
}

TEST_CASE( "default_overmap_generation_has_non_mandatory_specials_at_origin", "[overmap][slow]" )
{
    const point_abs_om origin{};

    overmap_special mandatory;
    overmap_special optional;

    overmap_buffer.clear();
    // Get some specific overmap specials so we can assert their presence later.
    // This should probably be replaced with some custom specials created in
    // memory rather than tying this test to these, but it works for now...
    for( const overmap_special &elem : overmap_specials::get_all() ) {
        if( elem.id == overmap_special_Cabin ) {
            optional = elem;
        } else if( elem.id == overmap_special_Lab ) {
            mandatory = elem;
        }
    }

    // Make this mandatory special impossible to place.
    const_cast<int &>( mandatory.get_constraints().city_size.min ) = 999;

    // Construct our own overmap_special_batch containing only our single mandatory
    // and single optional special, so we can make some assertions.
    std::vector<const overmap_special *> specials;
    specials.push_back( &mandatory );
    specials.push_back( &optional );
    overmap_special_batch test_specials = overmap_special_batch( origin, specials );

    // Run the overmap creation, which will try to place our specials.
    overmap_buffer.create_custom_overmap( origin, test_specials );

    // Get the origin overmap...
    overmap *test_overmap = overmap_buffer.get_existing( origin );

    // ...and assert that the optional special exists on this map.
    bool found_optional = false;
    for( int x = 0; x < OMAPX; ++x ) {
        for( int y = 0; y < OMAPY; ++y ) {
            const oter_id t = test_overmap->ter( { x, y, 0 } );
            if( t->id == oter_cabin ||
                t->id == oter_cabin_north || t->id == oter_cabin_east ||
                t->id == oter_cabin_south || t->id == oter_cabin_west ) {
                found_optional = true;
            }
        }
    }

    INFO( "Failed to place optional special on origin " );
    CHECK( found_optional == true );
}

TEST_CASE( "is_ot_match", "[overmap][terrain]" )
{
    SECTION( "exact match" ) {
        // Matches the complete string
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "forest", oter_id( "forest" ), ot_match_type::exact ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "forest_thick", oter_id( "forest_thick" ), ot_match_type::exact ) );

        // Does not exactly match if rotation differs
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK_FALSE( is_ot_match( "sub_station", oter_id( "sub_station_north" ), ot_match_type::exact ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK_FALSE( is_ot_match( "sub_station", oter_id( "sub_station_south" ), ot_match_type::exact ) );
    }

    SECTION( "type match" ) {
        // Matches regardless of rotation
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "sub_station", oter_id( "sub_station_north" ), ot_match_type::type ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "sub_station", oter_id( "sub_station_south" ), ot_match_type::type ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "sub_station", oter_id( "sub_station_east" ), ot_match_type::type ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "sub_station", oter_id( "sub_station_west" ), ot_match_type::type ) );

        // Does not match if base type does not match
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK_FALSE( is_ot_match( "forest", oter_id( "forest_thick" ), ot_match_type::type ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK_FALSE( is_ot_match( "sub_station", oter_id( "sewer_sub_station" ), ot_match_type::type ) );
    }

    SECTION( "prefix match" ) {
        // Matches the complete string
        CHECK( is_ot_match( "forest", oter_id( "forest" ), ot_match_type::prefix ) );
        CHECK( is_ot_match( "forest_thick", oter_id( "forest_thick" ),
                            ot_match_type::prefix ) );

        // Prefix matches when an underscore separator exists
        CHECK( is_ot_match( "forest", oter_id( "forest_thick" ), ot_match_type::prefix ) );
        CHECK( is_ot_match( "underground", oter_id( "underground_sub_station" ), ot_match_type::prefix ) );

        // Prefix itself may contain underscores
        CHECK( is_ot_match( "sewer_end", oter_id( "sewer_end_north" ), ot_match_type::prefix ) );
        CHECK( is_ot_match( "test_forest_very", oter_id( "test_forest_very_thick" ),
                            ot_match_type::prefix ) );

        // Prefix does not match without an underscore separator
        CHECK_FALSE( is_ot_match( "fore", oter_id( "forest" ), ot_match_type::prefix ) );
        CHECK_FALSE( is_ot_match( "fore", oter_id( "forest_thick" ), ot_match_type::prefix ) );

        // Prefix does not match the middle or end
        CHECK_FALSE( is_ot_match( "sub", oter_id( "sewer_sub_station" ), ot_match_type::prefix ) );
        CHECK_FALSE( is_ot_match( "station", oter_id( "sewer_sub_station" ), ot_match_type::prefix ) );
    }

    SECTION( "contains match" ) {
        // Matches the complete string
        CHECK( is_ot_match( "forest", oter_id( "forest" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "forest_thick", oter_id( "forest_thick" ),
                            ot_match_type::contains ) );

        // Matches the beginning/middle/end of an underscore-delimited id
        CHECK( is_ot_match( "sewer", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "sub", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "station", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );

        // Matches the beginning/middle/end without undercores as well
        CHECK( is_ot_match( "sewe", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "er_su", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "_sub_", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "tion", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );

        // Does not match if substring is not contained
        CHECK_FALSE( is_ot_match( "forest", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK_FALSE( is_ot_match( "forestry", oter_id( "forest" ), ot_match_type::contains ) );
    }
}

TEST_CASE( "mutable_overmap_placement", "[overmap][slow]" )
{
    const overmap_special &special =
        *overmap_special_id( GENERATE( "test_crater", "test_microlab" ) );
    const city cit;

    constexpr int num_overmaps = 100;
    constexpr int num_trials_per_overmap = 100;

    global_variables &globvars = get_globals();
    globvars.clear_global_values();

    for( int j = 0; j < num_overmaps; ++j ) {
        // overmap objects are really large, so we don't want them on the
        // stack.  Use unique_ptr and put it on the heap
        std::unique_ptr<overmap> om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
        om_direction::type dir = om_direction::type::north;

        int successes = 0;

        for( int i = 0; i < num_trials_per_overmap; ++i ) {
            tripoint_om_omt try_pos( rng( 0, OMAPX - 1 ), rng( 0, OMAPY - 1 ), 0 );

            // This test can get very spammy, so abort once an error is
            // observed
            if( debug_has_error_been_observed() ) {
                return;
            }

            if( om->can_place_special( special, try_pos, dir, false ) ) {
                std::vector<tripoint_om_omt> placed_points =
                    om->place_special( special, try_pos, dir, cit, false, false );
                CHECK( !placed_points.empty() );
                ++successes;
            }
        }

        CAPTURE( special.id.str() );
        CHECK( successes > num_trials_per_overmap / 2 );
    }
}

static bool tally_items( std::unordered_map<itype_id, float> &global_item_count,
                         std::unordered_map<itype_id, int> &item_count, tinymap &tm )
{
    bool found = false;
    for( const tripoint_omt_ms &p : tm.points_on_zlevel() ) {
        for( item &i : tm.i_at( p ) ) {
            std::unordered_map<itype_id, float>::iterator iter = global_item_count.find( i.typeId() );
            if( iter != global_item_count.end() ) {
                found = true;
                item_count.emplace( i.typeId(), 0 ).first->second += i.count();
            }
            for( const item *it : ccb::domains::items::all_items_ptr( i ) ) {
                iter = global_item_count.find( it->typeId() );
                if( iter != global_item_count.end() ) {
                    found = true;
                    item_count.emplace( i.typeId(), 0 ).first->second += i.count();
                }
            }
        }
        if( const optional_vpart_position ovp = tm.veh_at( p ) ) {
            vehicle *const veh = &ovp->vehicle();
            for( const int elem : veh->parts_at_relative( ovp->mount_pos(), true ) ) {
                const vehicle_part &vp = veh->part( elem );
                for( item &i : veh->get_items( vp ) ) {
                    std::unordered_map<itype_id, float>::iterator iter = global_item_count.find( i.typeId() );
                    if( iter != global_item_count.end() ) {
                        found = true;
                        item_count.emplace( i.typeId(), 0 ).first->second += i.count();
                    }
                    for( const item *it : ccb::domains::items::all_items_ptr( i ) ) {
                        iter = global_item_count.find( it->typeId() );
                        if( iter != global_item_count.end() ) {
                            found = true;
                            item_count.emplace( i.typeId(), 0 ).first->second += i.count();
                        }
                    }
                }
            }
        }
    }
    return found;
}

TEST_CASE( "enumerate_items", "[.]" )
{
    for( const itype *id : Item_factory::find(
    []( const itype & type ) -> bool {
    return !!type.gun;
} ) ) {
        printf( "%s ", id->gun->skill_used.str().c_str() );
        printf( "%s\n", id->get_id().str().c_str() );
    }
}

static void finalize_item_counts( std::unordered_map<itype_id, float> &item_counts )
{
    for( std::pair<const std::string, item_demographic_test_data> &category :
         test_data::item_demographics ) {
        // Scan for match ing ammo types and shim them into the provided data so
        // the test doesn't break every time we add a new item variant.
        // Ammo has a lot of things in it we don't consider "real ammo" so there's a list
        // of item types to ignore that are applied here.
        if( category.first == "ammo" ) {
            for( const itype *id : Item_factory::find( []( const itype & type ) -> bool {
            return !!type.ammo;
        } ) ) {
                if( category.second.ignored_items.find( id->get_id() ) != category.second.ignored_items.end() ) {
                    continue;
                }
                category.second.item_weights[id->get_id()] = 1;
                auto ammotype_map_iter = category.second.groups.find( id->ammo->type.str() );
                if( ammotype_map_iter == category.second.groups.end() ) {
                    // If there's no matching ammotype in the test data,
                    // stick the item in the "other" group.
                    category.second.groups["other"].second[id->get_id()];
                } else {
                    // If there is a matching ammotype and the item id isn't already populated,
                    // add it.
                    if( ammotype_map_iter->second.second.find( id->get_id() ) ==
                        ammotype_map_iter->second.second.end() ) {
                        ammotype_map_iter->second.second[id->get_id()] = 1;
                    }
                }
            }
        } else if( category.first == "gun" ) {
            for( const itype *id : Item_factory::find( []( const itype & type ) -> bool {
            return !!type.gun;
        } ) ) {
                if( category.second.ignored_items.find( id->get_id() ) != category.second.ignored_items.end() ) {
                    continue;
                }
                category.second.item_weights[id->get_id()] = 1; // ???
                for( const ammotype &ammotype_id : id->gun->ammo ) {
                    auto ammotype_map_iter = category.second.groups.find( ammotype_id.str() );
                    if( ammotype_map_iter == category.second.groups.end() ) {
                        // If there's no matching ammotype in the test data,
                        // stick the item in the "other" group.
                        category.second.groups["other"].second[id->get_id()];
                    } else {
                        // If there is a matching ammotype and the item id isn't already populated,
                        // add it.
                        if( ammotype_map_iter->second.second.find( id->get_id() ) ==
                            ammotype_map_iter->second.second.end() ) {
                            ammotype_map_iter->second.second[id->get_id()] = 1; // ???
                        }
                    }
                }
            }
        }
        for( const std::pair<const itype_id, int> &demographics : category.second.item_weights ) {
            item_counts[demographics.first] = 0.0;
        }
    }
}

// Toggle this to enable the (very very very expensive) item demographics test.
static bool enable_item_demographics = false;

TEST_CASE( "overmap_terrain_coverage", "[overmap][slow]" )
{
    // The goal of this test is to generate a lot of overmaps, and count up how
    // many times we see each terrain, so that we can check that everything
    // generates at least sometimes.
    struct omt_stats {
        explicit omt_stats( const tripoint_abs_omt &p ) : last_observed( p ) {}

        tripoint_abs_omt last_observed;
        int count = 0;
        int samples = 0;
        bool found = false;
        std::unordered_map<itype_id, int> item_counts;
    };
    std::unordered_map<oter_type_id, omt_stats> stats;
    std::unordered_map<itype_id, float> item_counts;
    finalize_item_counts( item_counts );
    map &main_map = get_map();
    point_abs_om overmap_origin = project_to<coords::om>( main_map.get_abs_sub().xy() );
    g->place_player_overmap( { project_to<coords::omt>( overmap_origin + ( 6 * point::north_west ) ), 0 } );
    // Don't inherit overmap state from initialization or previous tests.
    overmap_buffer.clear();
    // Build the set of terrain types we expect to find. Anything still in this
    // set after generation is reported as missing.
    std::unordered_set<oter_type_id> yet_to_be_seen;
    {
        std::unordered_set<oter_type_id> dedup;
        for( const oter_t &ter : overmap_terrains::get_all() ) {
            oter_type_id id = ter.get_type_id();
            oter_type_str_id id_s = id.id();
            if( id_s.is_empty() || id_s.is_null() || !dedup.insert( id ).second ) {
                continue;
            }
            if( id->has_flag( oter_flags::should_not_spawn ) ) {
                continue;
            }
            const recipe_id recipe( id_s.c_str() );
            if( recipe.is_valid() && recipe->is_blueprint() ) {
                continue;
            }
            if( id->has_flag( oter_flags::ocean ) || id->has_flag( oter_flags::highway ) ) {
                continue;
            }
            bool is_whitelisted = false;
            for( const std::regex &wl : test_data::overmap_terrain_coverage_whitelist ) {
                std::cmatch m;
                if( std::regex_match( id_s.c_str(), m, wl ) &&
                    m.prefix().length() == 0 && m.suffix().length() == 0 ) {
                    is_whitelisted = true;
                    break;
                }
            }
            if( !is_whitelisted ) {
                yet_to_be_seen.insert( id );
            }
        }
    }

    // Build reverse map: oter_type_id -> info about specials that produce it.
    // Used for the filtered generation phase and diagnostic logging.
    struct special_spawn_info {
        overmap_special_id id;
        bool is_unique;
        bool is_optional;
        bool needs_water;
        int occ_min;
        int occ_max;
    };
    std::unordered_map<oter_type_id, std::vector<special_spawn_info>> terrain_to_specials;
    const int city_size = region_settings_default->get_settings_city().city_size;
    for( const overmap_special &sp : overmap_specials::get_all() ) {
        if( !sp.can_spawn( city_size ) ) {
            continue;
        }
        const overmap_special_placement_constraints &constraints = sp.get_constraints();
        special_spawn_info info;
        info.id = sp.id;
        info.is_unique = sp.has_flag( "OVERMAP_UNIQUE" ) || sp.has_flag( "GLOBALLY_UNIQUE" );
        info.is_optional = constraints.occurrences.min == 0;
        info.needs_water = sp.has_flag( "LAKE" ) || sp.has_flag( "OCEAN" );
        info.occ_min = constraints.occurrences.min;
        info.occ_max = constraints.occurrences.max;

        for( const oter_type_id &tid : sp.get_terrain_type_ids() ) {
            terrain_to_specials[tid].push_back( info );
        }
    }

    constexpr int max_attempts = 3;
    for( int attempt_no = 0; attempt_no < max_attempts && !yet_to_be_seen.empty();
         ++attempt_no ) {
        if( attempt_no > 0 ) {
            overmap_buffer.reset();
        }
        // First we just touch all the overmaps in an area to cause them to generate.
        for( const point_abs_om &om_cur : closest_points_first( overmap_origin, 0, 3 ) ) {
            point_abs_omt omt_start = project_to<coords::omt>( om_cur );
            overmap_buffer.ter( { omt_start, 0 } );
        }
        // Then we scan the generated overmaps.
        for( const point_abs_om &om_cur : closest_points_first( overmap_origin, 0, 5 ) ) {
            point_abs_omt omt_start = project_to<coords::omt>( om_cur );
            // In the two rows of overmaps outside the central area, special placement logic.
            // Can trigger additional overmap placement, this checcks to see if an overmap
            // Has already been placed, and skips it if it hasn't.
            // This insures we can scan all the overmaps we generate.
            if( overmap_buffer.ter_existing( { omt_start, 0 } ) == oter_id() ) {
                continue;
            }
            point_abs_omt omt_end = omt_start + ( point::south_east * OMAPX );
            for( point_abs_omt p = omt_start; p.y() < omt_end.y(); p.y()++ ) {
                for( p.x() = omt_start.x(); p.x() < omt_end.x(); p.x()++ ) {
                    REQUIRE( !main_map.inbounds( tripoint_abs_ms( project_to<coords::ms>( p ), 0 ) ) );
                    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                        tripoint_abs_omt tp( p, z );
                        oter_type_id id = overmap_buffer.ter( tp )->get_type_id();
                        auto iter_bool = stats.emplace( id, tp );
                        if( iter_bool.second ) {
                            yet_to_be_seen.erase( id );
                        }
                        iter_bool.first->second.last_observed = tp;
                        ++iter_bool.first->second.count;
                    }
                }
            }
        }
        // The second phase of this test is to perform the tile-level mapgen
        // for each oter_type, in hopes of triggering any errors that might arise
        // with that.
        // In addition, if enable_item_demographics == true,
        // perform extensive mapgen analysis and make assertions about
        // the ratios of selected item occurrence rates.
        for( std::pair<const oter_type_id, omt_stats> &p : stats ) {
            const std::string oter_type_id = p.first->id.str();
            const tripoint_abs_omt pos = p.second.last_observed;
            const int count = p.second.count;
            // Once we find items of interest in an oter_type, increase the sampling for it.
            int sampling_exponent = p.second.found ? 3 : 2;
            int goal_samples = std::pow( std::log( std::max( 10, count ) ), sampling_exponent );
            if( !enable_item_demographics ) {
                goal_samples = 1;
            }
            // We are sampling with logarithmic falloff. Once we pass a threshold where
            // log( total_count ) yields the next-higher integer value, we take another sample.
            int sample_size = goal_samples - p.second.samples;
            if( sample_size <= 0 ) {
                continue;
            }
            CAPTURE( oter_type_id );
            const std::string msg = capture_debugmsg_during( [pos,
            &item_counts, &p, &sample_size, &goal_samples, count, oter_type_id]() {
                for( int i = 0; i < sample_size; ++i ) {
                    // clear the generated maps so we keep getting new results.
                    MAPBUFFER.clear_outside_reality_bubble();
                    smallmap tm( &g->runtime() );
                    tm.generate( pos, calendar::turn, false );
                    // Map edits without the "mapgen_in_progress" variable set will toggle
                    // player_adjusted_map to true, this should find callers that fail to do so.
                    CHECK( !map_meddler::has_altered_submaps( *tm.cast_to_map() ) );
                    bool found = tally_items( item_counts, p.second.item_counts, tm );
                    if( enable_item_demographics && found && !p.second.found ) {
                        goal_samples = std::pow( std::log( std::max( 10, count ) ), 3 );
                        sample_size = goal_samples - p.second.samples;
                        p.second.found = true;
                    }
                    tm.delete_unmerged_submaps();
                }
            } );
            p.second.samples = goal_samples;
            CAPTURE( msg );
            CAPTURE( msg.empty() );
        }
    }
    // Last attempt's overmaps are still in memory for the forced placement phase.

    // Check that no SHOULD_NOT_SPAWN terrain was generated.
    for( const auto &entry : stats ) {
        if( entry.first->has_flag( oter_flags::should_not_spawn ) ) {
            CAPTURE( entry.first );
            FAIL( "oter_type_id was found in map but had SHOULD_NOT_SPAWN flag" );
        }
    }

    global_variables &globvars = get_globals();
    globvars.clear_global_values();

    // Filtered generation: for terrains still missing after normal generation,
    // run one more attempt with a custom batch containing only the specials that
    // produce those terrains. With all other specials removed from competition,
    // the remaining ones get all 144 sectors to themselves.
    if( !yet_to_be_seen.empty() ) {
        std::vector<const overmap_special *> filtered;
        std::unordered_set<overmap_special_id> seen_ids;
        for( const oter_type_id &tid : yet_to_be_seen ) {
            auto it = terrain_to_specials.find( tid );
            if( it == terrain_to_specials.end() ) {
                continue;
            }
            for( const special_spawn_info &info : it->second ) {
                if( seen_ids.insert( info.id ).second ) {
                    filtered.push_back( &info.id.obj() );
                }
            }
        }

        if( !filtered.empty() ) {
            overmap_buffer.reset();
            overmap_special_batch custom_batch( overmap_origin, filtered );
            for( const point_abs_om &om_cur :
                 closest_points_first( overmap_origin, 0, 9 ) ) {
                overmap_buffer.create_custom_overmap( om_cur, custom_batch );
            }
            // Scan the custom overmaps for newly-placed terrains.
            for( const point_abs_om &om_cur :
                 closest_points_first( overmap_origin, 0, 9 ) ) {
                point_abs_omt omt_start = project_to<coords::omt>( om_cur );
                if( overmap_buffer.ter_existing( { omt_start, 0 } ) == oter_id() ) {
                    continue;
                }
                point_abs_omt omt_end = omt_start + ( point::south_east * OMAPX );
                for( point_abs_omt p = omt_start; p.y() < omt_end.y(); p.y()++ ) {
                    for( p.x() = omt_start.x(); p.x() < omt_end.x(); p.x()++ ) {
                        for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                            tripoint_abs_omt tp( p, z );
                            oter_type_id id = overmap_buffer.ter( tp )->get_type_id();
                            auto iter_bool = stats.emplace( id, tp );
                            if( iter_bool.second ) {
                                yet_to_be_seen.erase( id );
                            }
                            iter_bool.first->second.last_observed = tp;
                            ++iter_bool.first->second.count;
                        }
                    }
                }
            }
            // Mapgen sampling for newly observed terrains.
            for( std::pair<const oter_type_id, omt_stats> &p : stats ) {
                int goal_samples = 1;
                int sample_size = goal_samples - p.second.samples;
                if( sample_size <= 0 ) {
                    continue;
                }
                const std::string oter_type_id = p.first->id.str();
                const tripoint_abs_omt pos = p.second.last_observed;
                CAPTURE( oter_type_id );
                const std::string msg = capture_debugmsg_during( [pos]() {
                    MAPBUFFER.clear_outside_reality_bubble();
                    smallmap tm( &g->runtime() );
                    tm.generate( pos, calendar::turn, false );
                    CHECK( !map_meddler::has_altered_submaps( *tm.cast_to_map() ) );
                    tm.delete_unmerged_submaps();
                } );
                p.second.samples = goal_samples;
                CAPTURE( msg );
                CAPTURE( msg.empty() );
            }
            WARN( "Ran filtered generation with " << filtered.size()
                  << " specials for unobserved terrains" );
        }
    }
    overmap_buffer.reset();

    // Final check: anything still in yet_to_be_seen after both normal generation
    // and forced placement must be in the manual whitelist or it's a failure.
    {
        std::vector<oter_type_id> missing( yet_to_be_seen.begin(), yet_to_be_seen.end() );
        size_t num_missing = missing.size();
        CAPTURE( num_missing );
        constexpr size_t max_to_report = 100;
        if( num_missing > max_to_report ) {
            std::shuffle( missing.begin(), missing.end(), rng_get_engine() );
            missing.erase( missing.begin() + max_to_report, missing.end() );
        }
        std::sort( missing.begin(), missing.end() );
        const std::string missing_oter_type_ids = enumerate_as_string( missing,
        []( const oter_type_id & id ) {
            return id->id.str();
        } );
        CAPTURE( missing_oter_type_ids );
        for( const oter_type_id &tid : missing ) {
            auto it = terrain_to_specials.find( tid );
            if( it != terrain_to_specials.end() ) {
                for( const special_spawn_info &info : it->second ) {
                    UNSCOPED_INFO( tid->id.str() << " expected from special "
                                   << info.id.str() << " (occ=" << info.occ_min
                                   << "/" << info.occ_max
                                   << ( info.is_unique ? " unique" : "" )
                                   << ( info.is_optional ? " optional" : "" )
                                   << ( info.needs_water ? " water" : "" )
                                   << ")" );
                }
            }
        }
        INFO( "To resolve errors about missing terrains you can either give the terrain the "
              "SHOULD_NOT_SPAWN flag, intended for terrains that should never spawn, for example "
              "test terrains or work in progress, or tweak the constraints so that the terrain "
              "can spawn more reliably, or add them to the whitelist at "
              "/data/mods/TEST_DATA/overmap_terrain_coverage_test/overmap_terrain_coverage_whitelist.json "
              "intended for terrains that sometimes spawn, but cannot be expected to spawn "
              "reliably enough for this test." );
        CHECK( num_missing == 0 );
    }

    if( !enable_item_demographics ) {
        // This should be SKIP() but we haven't updated to Catch 3.3.0 yet.
        return;;
    }
    // Copy and scale the final results from all oter_types to the global item_count map for analysis.
    for( const std::pair<const oter_type_id, omt_stats> &omt_entry : stats ) {
        REQUIRE( omt_entry.second.samples != 0 );
        float sampling_factor = static_cast<float>( omt_entry.second.count ) /
                                static_cast<float>( omt_entry.second.samples );
        for( std::pair<const itype_id, int> item_entry : omt_entry.second.item_counts ) {
            const itype *item_type = item::find_type( item_entry.first );
            // Adjust this filter to limit output.
            if( !!item_type->gun ) {
                printf( "Found %f %s in %d instances of %s (scaled)\n",
                        static_cast<float>( item_entry.second ) * sampling_factor,
                        item_entry.first.c_str(), omt_entry.second.count,
                        omt_entry.first.id().c_str() );
            }
            item_counts[item_entry.first] += static_cast<float>( item_entry.second ) * sampling_factor;
        }
    }

    // We're asserting ratios for three things here.
    // 1. global weight within a category, so e.g. number of glock 19s / all guns spawned.
    // 2. weight of a sub-category within a category, e.g. number of 9mm firearms / all guns.
    // 3. weight of individual items within a sub-category, e.g. number of glock 19s / all 9mm firearms.
    for( std::pair<const std::string, item_demographic_test_data> &category :
         test_data::item_demographics ) {
        if( category.second.tests.count( "items" ) ) {
            float category_weight_total = 0.0;
            float category_actual_total = 0.0;
            // I don't see an alternative to just walking this twice?
            for( std::pair<const itype_id, int> &item_ratio : category.second.item_weights ) {
                category_weight_total += item_ratio.second;
                category_actual_total += item_counts[item_ratio.first];
            }
            for( std::pair<const itype_id, int> &item_ratio : category.second.item_weights ) {
                float actual_item_count = item_counts[item_ratio.first];
                float actual_item_ratio = actual_item_count / category_actual_total;
                float expected_item_total = item_ratio.second;
                float expected_item_ratio = expected_item_total / category_weight_total;
                CAPTURE( item_ratio.first );
                CAPTURE( actual_item_count );
                CAPTURE( expected_item_total );
                CHECK_THAT( actual_item_ratio, Catch::Matchers::WithinRel( expected_item_ratio, 0.1f ) );
            }
        }
        if( category.second.tests.count( "groups" ) ) {
            float all_type_weight_total = 0.0;
            float all_type_actual_total = 0.0;
            // I don't see an alternative to just walking this twice?
            for( std::pair < const std::string,
                 std::pair<int, std::map<itype_id, int>>> &group : category.second.groups ) {
                all_type_weight_total += group.second.first;
                for( std::pair<const itype_id, int> &item_ratio : group.second.second ) {
                    all_type_actual_total += item_counts[item_ratio.first];
                }
            }
            for( std::pair < const std::string,
                 std::pair<int, std::map<itype_id, int>>> &group : category.second.groups ) {
                float current_type_actual_total = 0.0;
                float current_type_weight_total = group.second.first;
                for( std::pair<const itype_id, int> &item_ratio : group.second.second ) {
                    current_type_actual_total += item_counts[item_ratio.first];
                }
                if( category.second.tests.count( "inner-group" ) ) {
                    for( std::pair<const itype_id, int> &item_ratio : group.second.second ) {
                        float actual_item_count = item_counts[item_ratio.first];
                        float actual_item_ratio = actual_item_count / current_type_actual_total;
                        float expected_item_ratio = item_ratio.second / current_type_weight_total;
                        CAPTURE( category.first );
                        CAPTURE( item_ratio.first );
                        CAPTURE( actual_item_count );
                        CAPTURE( expected_item_ratio );
                        CHECK_THAT( actual_item_ratio,
                                    Catch::Matchers::WithinRel( expected_item_ratio, 0.1f ) );
                    }
                }
                float current_type_expected_ratio = current_type_weight_total / all_type_weight_total;
                float current_type_actual_ratio = current_type_actual_total / all_type_actual_total;
                CAPTURE( category.first );
                CAPTURE( group.first );
                CAPTURE( current_type_expected_ratio );
                CAPTURE( current_type_actual_ratio );
                INFO( "Difference: " << current_type_actual_ratio - current_type_expected_ratio );
                CHECK_THAT( current_type_actual_ratio,
                            Catch::Matchers::WithinRel( current_type_expected_ratio, 0.1f ) );
            }
        }
    }
}

TEST_CASE( "highway_find_intersection_bounds", "[overmap]" )
{
    overmap_buffer.clear();
    highway_intersection_grid &highway_grid =
        overmap_buffer.global_state.highway_intersections;
    highway_grid.set_grid_origin( point_abs_om::zero );
    point_abs_om pos = highway_grid.get_grid_origin();

    const int c_separation = get_option<int>( "HIGHWAY_GRID_COLUMN_SEPARATION" );
    const int r_separation = get_option<int>( "HIGHWAY_GRID_ROW_SEPARATION" );

    const int col_test = c_separation / 2;
    const int row_test = r_separation / 2;
    const int col_test_2 = c_separation * 1.5;
    const int row_test_2 = r_separation * 1.5;

    //check points in 8 directions of origin
    std::vector<std::pair<point_rel_om, point_rel_om>> input_output_pairs = {
        //inside quadrants surrounding origin + 0,0
        { point_rel_om( col_test, 0 ), point_rel_om( 0, 0 ) },
        { point_rel_om( -col_test, 0 ), point_rel_om( -c_separation, 0 ) },
        { point_rel_om( 0, row_test ), point_rel_om( 0, 0 ) },
        { point_rel_om( 0, -row_test ), point_rel_om( 0, -r_separation ) },
        { point_rel_om( col_test, row_test ), point_rel_om( 0, 0 ) },
        { point_rel_om( -col_test, row_test ), point_rel_om( -c_separation, 0 ) },
        { point_rel_om( col_test, -row_test ), point_rel_om( 0, -r_separation ) },
        //on grid points
        { point_rel_om( 0, 0 ), point_rel_om( 0, 0 ) },
        { point_rel_om( -c_separation, 0 ), point_rel_om( -c_separation, 0 ) },
        { point_rel_om( c_separation, 0 ), point_rel_om( c_separation, 0 ) },
        { point_rel_om( 0, -r_separation ), point_rel_om( 0, -r_separation ) },
        { point_rel_om( 0, r_separation ), point_rel_om( 0, r_separation ) },
        //outside quadrants surrounding origin + 0,0
        { point_rel_om( col_test_2, 0 ), point_rel_om( c_separation, 0 ) },
        { point_rel_om( -col_test_2, 0 ), point_rel_om( -c_separation * 2, 0 ) },
        { point_rel_om( 0, row_test_2 ), point_rel_om( 0, r_separation ) },
        { point_rel_om( 0, -row_test_2 ), point_rel_om( 0, -r_separation * 2 ) },
        { point_rel_om( col_test_2, row_test_2 ), point_rel_om( c_separation, r_separation ) },
        { point_rel_om( -col_test_2, row_test_2 ), point_rel_om( -c_separation * 2, r_separation ) },
        { point_rel_om( col_test_2, -row_test_2 ), point_rel_om( c_separation, -r_separation * 2 ) },
        { point_rel_om( -col_test_2, -row_test_2 ), point_rel_om( -c_separation * 2, -r_separation * 2 ) }
    };

    for( const std::pair<point_rel_om, point_rel_om> &p : input_output_pairs ) {
        std::vector<point_abs_om> bounds = highway_grid.find_feature_point_bounds( pos + p.first );
        CHECK( bounds.back() == pos + p.second );
    }

}

TEST_CASE( "highway_connections_default_to_invalid", "[overmap][highway]" )
{
    overmap_buffer.clear();

    point_abs_om pos;
    bool found = false;
    for( const point_abs_om &candidate : closest_points_first( point_abs_om(), 50 ) ) {
        if( !overmap_buffer.has( candidate ) ) {
            pos = candidate;
            found = true;
            break;
        }
    }
    REQUIRE( found );

    // Heap-allocated because overmap's map_layer arrays overflow the stack.
    auto om = std::make_unique<overmap>( overmap_buffer, pos );
    const auto &conns = overmap_test_helper::get_highway_connections( *om );
    for( int i = 0; i < 4; i++ ) {
        CAPTURE( i );
        CHECK( conns[i] == tripoint_om_omt::invalid );
        CHECK( conns[i] != tripoint_om_omt::zero );
    }
}

TEST_CASE( "highway_neighbor_missing_connections_no_crash", "[overmap][highway]" )
{
    const int broken_direction = GENERATE( 0, 1, 2, 3 );
    const tripoint_om_omt missing_connection = GENERATE( tripoint_om_omt::zero,
        tripoint_om_omt::invalid );
    const bool include_valid_neighbor = GENERATE( false, true );
    CAPTURE( broken_direction, missing_connection, include_valid_neighbor );
    const int valid_direction = ( broken_direction + 2 ) % 4;
    const std::array<tripoint_om_omt, 4> border_points = {
        tripoint_om_omt( OMAPX / 2, 0, 0 ), tripoint_om_omt( OMAPX - 1, OMAPY / 2, 0 ),
        tripoint_om_omt( OMAPX / 2, OMAPY - 1, 0 ), tripoint_om_omt( 0, OMAPY / 2, 0 )
    };
    auto victim = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    auto broken_neighbor = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    auto valid_neighbor = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    std::array<tripoint_om_omt, 4> broken_connections;
    broken_connections.fill( missing_connection );
    overmap_test_helper::set_highway_connections( *broken_neighbor, broken_connections );
    overmap_test_helper::set_highway_connections( *valid_neighbor, border_points );
    std::vector<const overmap *> neighbors( 4, nullptr );
    neighbors[broken_direction] = broken_neighbor.get();
    neighbors[valid_direction] = include_valid_neighbor ? valid_neighbor.get() : nullptr;
    std::bitset<4> connections;
    connections.set( broken_direction );
    connections.set( valid_direction, include_valid_neighbor );
    std::array<tripoint_om_omt, 4> end_points;
    end_points.fill( tripoint_om_omt::invalid );

    const std::string diagnostics = capture_debugmsg_during( [&]() {
        REQUIRE( overmap_test_helper::select_highway_end_points( *victim, neighbors,
            end_points, connections ) );
    } );
    CHECK( diagnostics.empty() );
    CHECK_FALSE( connections[broken_direction] );
    CHECK( end_points[broken_direction] == tripoint_om_omt::invalid );
    CHECK( connections.count() == ( include_valid_neighbor ? 1 : 0 ) );
    CHECK( connections[valid_direction] == include_valid_neighbor );
    CHECK( end_points[valid_direction] == ( include_valid_neighbor ? border_points[valid_direction] :
                                            tripoint_om_omt::invalid ) );
}

TEST_CASE( "overmap_generation_is_deterministic", "[overmap]" )
{
    // Verify that overmap generation produces identical results when the RNG
    // engine starts from the same state.  Catches stale distribution cache
    // bugs and any other hidden nondeterminism in the generation pipeline.

    // NOLINTNEXTLINE(cata-determinism)
    const cata_default_random_engine saved_engine = rng_get_engine();

    map &main_map = get_map();
    const point_abs_om origin = project_to<coords::om>( main_map.get_abs_sub().xy() );

    // Generate a 2x2 cluster of overmaps (origin + 3 neighbors).
    const std::vector<point_abs_om> cluster = closest_points_first( origin, 0, 1 );

    constexpr int runs = 3;
    std::vector<std::vector<oter_id>> snapshots( runs );

    for( int run = 0; run < runs; ++run ) {
        overmap_buffer.clear();
        rng_get_engine() = saved_engine;

        // Touch all overmaps in the cluster to trigger generation.
        for( const point_abs_om &om : cluster ) {
            const point_abs_omt omt = project_to<coords::omt>( om );
            overmap_buffer.ter( { omt, 0 } );
        }

        // Snapshot every z=0 tile across the cluster.
        std::vector<oter_id> &snap = snapshots[run];
        snap.reserve( cluster.size() * OMAPX * OMAPY );
        for( const point_abs_om &om : cluster ) {
            const point_abs_omt omt_start = project_to<coords::omt>( om );
            const point_abs_omt omt_end = omt_start + point::south_east * OMAPX;
            for( int y = omt_start.y(); y < omt_end.y(); ++y ) {
                for( int x = omt_start.x(); x < omt_end.x(); ++x ) {
                    snap.push_back( overmap_buffer.ter( { point_abs_omt( x, y ), 0 } ) );
                }
            }
        }
    }

    // Compare each run against the first.
    for( int run = 1; run < runs; ++run ) {
        REQUIRE( snapshots[run].size() == snapshots[0].size() );
        bool match = true;
        for( size_t i = 0; i < snapshots[0].size(); ++i ) {
            if( snapshots[run][i] != snapshots[0][i] ) {
                // Report the first mismatch with tile coordinates.
                const int tiles_per_om = OMAPX * OMAPY;
                const int om_idx = static_cast<int>( i ) / tiles_per_om;
                const int local = static_cast<int>( i ) % tiles_per_om;
                const int y = local / OMAPX;
                const int x = local % OMAPX;
                CAPTURE( run, om_idx, x, y );
                CAPTURE( snapshots[0][i]->id );
                CAPTURE( snapshots[run][i]->id );
                FAIL( "overmap terrain mismatch between run 0 and run " << run );
                match = false;
                break;
            }
        }
        if( match ) {
            SUCCEED( "run " << run << " matches run 0" );
        }
    }
}

namespace
{
void fill_railroad_test_overmap( overmap &om )
{
    for( int x = 0; x < OMAPX; ++x ) {
        for( int y = 0; y < OMAPY; ++y ) {
            om.ter_set( tripoint_om_omt( x, y, 0 ), oter_id( "field" ) );
        }
    }
}

bool railroad_reaches( const overmap &om, const tripoint_om_omt &start,
                       const std::function<bool( const tripoint_om_omt & )> &goal )
{
    const overmap_connection &rails = *overmap_connection_local_railroad;
    std::vector<tripoint_om_omt> pending{ start };
    std::set<tripoint_om_omt> visited;
    while( !pending.empty() ) {
        const tripoint_om_omt p = pending.back();
        pending.pop_back();
        if( !overmap::inbounds( p ) || !visited.insert( p ).second || !rails.has( om.ter( p ) ) ) {
            continue;
        }
        if( goal( p ) ) {
            return true;
        }
        for( const om_direction::type dir : om_direction::all ) {
            const tripoint_om_omt next = p + om_direction::displace( dir );
            if( overmap::inbounds( next ) && rails.has( om.ter( next ) ) &&
                om_lines::has_segment( om.ter( p )->get_line(), dir ) &&
                om_lines::has_segment( om.ter( next )->get_line(), om_direction::opposite( dir ) ) ) {
                pending.push_back( next );
            }
        }
    }
    return false;
}
} // namespace

// Requires --mods=railroads; the Mod is not part of the default test world.
TEST_CASE( "railroad_stations_join_the_network", "[.][overmap][railroads]" )
{
    const overmap_special_id id( GENERATE( "Railway Station", "railroad_station_city" ) );
    const om_direction::type direction = GENERATE( om_direction::type::north,
        om_direction::type::east, om_direction::type::south,
        om_direction::type::west );
    CAPTURE( id.str(), direction );
    REQUIRE( id.is_valid() );
    REQUIRE( overmap_connection_local_railroad.is_valid() );
    auto om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    fill_railroad_test_overmap( *om );
    const tripoint_om_omt origin( 60, 60, 0 );
    const city cit( point_om_omt( 100, 120 ), 4 );

    SECTION( "station placed after the regional railroad" ) {
        for( int x = 20; x <= 120; ++x ) {
            om->ter_set( tripoint_om_omt( x, 40, 0 ), oter_id( "railroad_ew" ) );
        }
        REQUIRE_FALSE( om->place_special( *id, origin, direction, cit, false, false ).empty() );
        for( const tripoint_rel_omt offset : {
                 tripoint_rel_omt( 0, 0, 0 ), tripoint_rel_omt( 0, 5, 0 )
             } ) {
            const tripoint_om_omt entrance = origin + om_direction::rotate( offset, direction );
            CHECK( railroad_reaches( *om, entrance, []( const tripoint_om_omt & p ) {
                return p.y() == 40;
            } ) );
        }
        CHECK_FALSE( overmap_connection_local_railroad->has(
                         om->ter( tripoint_om_omt( cit.pos, 0 ) ) ) );
    }
    SECTION( "city station placed before the regional railroad" ) {
        REQUIRE_FALSE( om->place_special( *id, origin, direction, cit, false, false ).empty() );
        overmap_test_helper::generate_railroads( *om );
        for( const tripoint_rel_omt offset : {
                 tripoint_rel_omt( 0, 0, 0 ), tripoint_rel_omt( 0, 5, 0 )
             } ) {
            const tripoint_om_omt entrance = origin + om_direction::rotate( offset, direction );
            CHECK( railroad_reaches( *om, entrance, []( const tripoint_om_omt & p ) {
                return p.x() == 0 || p.y() == 0 || p.x() == OMAPX - 1 || p.y() == OMAPY - 1;
            } ) );
        }
    }
    // Network generation must preserve the station, its parking lot and other levels.
    for( const overmap_special_terrain &terrain : id->get_terrains() ) {
        // Road entrance line shapes are extended by the existing road connector.
        if( terrain.terrain->is_linear() ) {
            continue;
        }
        const tripoint_om_omt pos = origin + om_direction::rotate( terrain.p, direction );
        CHECK( om->ter( pos ) == terrain.terrain->get_rotated( direction ) );
    }
}

TEST_CASE( "railroad_special_connection_skips_unreachable_track", "[.][overmap][railroads]" )
{
    REQUIRE( overmap_connection_local_railroad.is_valid() );
    auto om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    fill_railroad_test_overmap( *om );
    for( int x = 29; x <= 31; ++x ) {
        for( int y = 29; y <= 31; ++y ) {
            om->ter_set( tripoint_om_omt( x, y, 0 ), oter_id( "solid_earth" ) );
        }
    }
    om->ter_set( tripoint_om_omt( 30, 30, 0 ), oter_id( "railroad_ew" ) );
    om->ter_set( tripoint_om_omt( 45, 40, 0 ), oter_id( "railroad_ew" ) );
    const tripoint_om_omt entrance( 30, 40, 0 );
    om->build_special_connection( point_om_omt( 100, 100 ), entrance,
                                  *overmap_connection_local_railroad, false, cube_direction::north );
    CHECK( railroad_reaches( *om, entrance, []( const tripoint_om_omt & p ) {
        return p == tripoint_om_omt( 45, 40, 0 );
    } ) );
    CHECK_FALSE( railroad_reaches( *om, entrance, []( const tripoint_om_omt & p ) {
        return p == tripoint_om_omt( 30, 30, 0 );
    } ) );
}

TEST_CASE( "special_road_connections_keep_their_city_target", "[overmap][connections]" )
{
    auto om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    fill_railroad_test_overmap( *om );
    const tripoint_om_omt entrance( 40, 40, 0 );
    const point_om_omt target( 70, 70 );
    const overmap_connection &road = *overmap_connection_local_road;
    om->ter_set( tripoint_om_omt( 45, 40, 0 ), oter_id( "road_ew" ) );
    om->build_special_connection( target, entrance, road, false, cube_direction::north );
    CHECK( road.has( om->ter( entrance ) ) );
    CHECK( road.has( om->ter( tripoint_om_omt( target, 0 ) ) ) );
}

namespace merged_overmap_label_visibility_test
{

TEST_CASE( "overmap_labels_do_not_reveal_underground_camps", "[overmap][ui]" )
{
    CHECK( ui::omap::label_visible_at_z( -2, -2 ) );
    CHECK_FALSE( ui::omap::label_visible_at_z( -2, -1 ) );
    CHECK_FALSE( ui::omap::label_visible_at_z( -2, 0 ) );
    CHECK_FALSE( ui::omap::label_visible_at_z( -2, 3 ) );
    CHECK_FALSE( ui::omap::label_visible_at_z( 0, -2 ) );
    CHECK( ui::omap::label_visible_at_z( 0, 0 ) );
    CHECK( ui::omap::label_visible_at_z( 0, 3 ) );
    CHECK( ui::omap::label_visible_at_z( 3, 3 ) );
    CHECK_FALSE( ui::omap::label_visible_at_z( 3, 0 ) );
}

} // namespace merged_overmap_label_visibility_test

namespace merged_overmap_map_data_cache_test
{

static const oter_str_id oter_road_nesw( "road_nesw" );
static const oter_str_id oter_solid_earth( "solid_earth" );

static const string_id<map_data_summary> map_data_summary_empty_omt( "empty_omt" );
static const string_id<map_data_summary> map_data_summary_full_omt( "full_omt" );

TEST_CASE( "default_OMT_is_passable", "[hordes][overmap][map_data]" )
{
    std::unique_ptr<overmap> test_overmap = std::make_unique<overmap>( overmap_buffer, point_abs_om() );
    // Pick an arbitrary OMT.weapname_
    tripoint_om_omt arbitrary_omt{ rng( 0, 179 ), rng( 0, 179 ), 0 };
    CAPTURE( test_overmap->ter( arbitrary_omt ) );
    for( point_omt_ms omt_cursor; omt_cursor.y() < 24; ++omt_cursor.y() ) {
        for( omt_cursor.x() = 0; omt_cursor.x() < 24; ++omt_cursor.x() ) {
            CAPTURE( omt_cursor );
            CHECK( test_overmap->passable( project_combine( arbitrary_omt, omt_cursor ) ) );
        }
    }
    // Toggle to impassable.
    test_overmap->ter_set( arbitrary_omt, oter_solid_earth );
    CAPTURE( test_overmap->ter( arbitrary_omt ) );
    for( point_omt_ms omt_cursor; omt_cursor.y() < 24; ++omt_cursor.y() ) {
        for( omt_cursor.x() = 0; omt_cursor.x() < 24; ++omt_cursor.x() ) {
            CAPTURE( omt_cursor );
            CHECK( !test_overmap->passable( project_combine( arbitrary_omt, omt_cursor ) ) );
        }
    }
    // Toggle back to passable.
    test_overmap->ter_set( arbitrary_omt, oter_road_nesw );
    CAPTURE( test_overmap->ter( arbitrary_omt ) );
    for( point_omt_ms omt_cursor; omt_cursor.y() < 24; ++omt_cursor.y() ) {
        for( omt_cursor.x() = 0; omt_cursor.x() < 24; ++omt_cursor.x() ) {
            CAPTURE( omt_cursor );
            CHECK( test_overmap->passable( project_combine( arbitrary_omt, omt_cursor ) ) );
        }
    }
}

TEST_CASE( "check_placeholders_in_isolation", "[map_data]" )
{
    const map_data_summary &full_omt = *map_data_summary_full_omt;
    for( point cursor; cursor.y < 24; ++cursor.y ) {
        for( cursor.x = 0; cursor.x < 24; ++cursor.x ) {
            CAPTURE( cursor );
            CHECK( !full_omt.passable[ cursor.y * 24 + cursor.x ] );
        }
    }
    const map_data_summary &empty_omt = *map_data_summary_empty_omt;
    for( point cursor; cursor.y < 24; ++cursor.y ) {
        for( cursor.x = 0; cursor.x < 24; ++cursor.x ) {
            CAPTURE( cursor );
            CHECK( empty_omt.passable[ cursor.y * 24 + cursor.x ] );
        }
    }
}

TEST_CASE( "round_trip_bitset_to_base64", "[map_data][hordes]" )
{
    map_data_summary test_summary;
    int bitset_size = test_summary.passable.size();
    REQUIRE( bitset_size == 576 );
    REQUIRE( test_summary.passable.none() );
    // Set some bits to yes at random.
    for( int i = 0; i < bitset_size; ++i ) {
        test_summary.passable.set( i, one_in( 5 ) );
    }
    // Verify we set at least something.
    REQUIRE( test_summary.passable.any() );
    std::string packed_bitset = base64_encode_bitset( test_summary.passable );
    CAPTURE( packed_bitset );
    map_data_summary copied_summary;
    base64_decode_bitset( packed_bitset, copied_summary.passable );
    CHECK( test_summary.passable == copied_summary.passable );
}

} // namespace merged_overmap_map_data_cache_test

namespace merged_overmap_mission_visibility_test
{

TEST_CASE( "overmap_mission_markers_indicate_the_target_level", "[overmap][ui][mission]" )
{
    const int viewed_z = GENERATE( -2, 0, 2 );
    const int target_z = GENERATE( -2, 0, 2 );
    const bool highlight_mission = GENERATE( false, true );
    const bool blink = GENERATE( false, true );
    const tripoint_abs_omt viewed( 10, 20, viewed_z );
    oter_display_options opts( viewed, 0 );
    opts.blink = blink;
    opts.hilite_mission = highlight_mission;
    opts.show_pc = false;
    opts.showhordes = false;
    oter_display_args args( om_vision_level::unseen );
    args.los = 0;
    const std::pair<std::string, nc_color> terrain = oter_symbol_and_color( viewed, args, opts );

    opts.mission_target = tripoint_abs_omt( viewed.xy() + point::east, target_z );
    CHECK( oter_symbol_and_color( viewed, args, opts ) == terrain );

    opts.mission_target = tripoint_abs_omt( viewed.xy(), target_z );
    const std::pair<std::string, nc_color> marker = oter_symbol_and_color( viewed, args, opts );
    if( target_z == viewed_z && highlight_mission ) {
        CHECK( marker.first == terrain.first );
        CHECK( marker.second == red_background( terrain.second ) );
    } else if( blink || highlight_mission ) {
        CHECK( marker.first == ( target_z > viewed_z ? "^" : target_z < viewed_z ? "v" : "*" ) );
        CHECK( marker.second == c_red );
    } else {
        CHECK( marker == terrain );
    }
}

} // namespace merged_overmap_mission_visibility_test

namespace merged_overmap_mod_source_test
{

static const oter_str_id oter_test_forest_very_thick( "test_forest_very_thick" );

TEST_CASE( "overmap_mod_source_can_be_hidden_at_every_elevation", "[overmap][mod_source]" )
{
    const int z = GENERATE( -1, 0, 1 );
    const tripoint_abs_omt pos( 60, 60, z );
    const oter_id old_terrain = overmap_buffer.ter( pos );
    const om_vision_level old_vision = overmap_buffer.seen( pos );
    on_out_of_scope restore( [&]() {
        overmap_buffer.ter_set( pos, old_terrain );
        overmap_buffer.set_seen( pos, old_vision );
    } );
    overmap_buffer.ter_set( pos, oter_test_forest_very_thick.id() );
    overmap_buffer.set_seen( pos, om_vision_level::full );

    const mod_manager *const mman = g->runtime().worlds() != nullptr
                                    ? &g->runtime().worlds()->get_mod_manager() : nullptr;
    const std::string origin = get_origin( oter_test_forest_very_thick->get_type_id()->src, mman );
    REQUIRE_FALSE( oter_test_forest_very_thick->get_type_id()->src.empty() );
    const tripoint_abs_sm where = project_to<coords::sm>( pos );
    std::string shown;
    {
        const override_option enabled( "SHOW_OVERMAP_MOD_SOURCE", "true" );
        shown = overmap_buffer.get_description_at( where,
            get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) );
        CHECK( shown.find( origin ) != std::string::npos );
    }
    {
        const override_option disabled( "SHOW_OVERMAP_MOD_SOURCE", "false" );
        const std::string hidden = overmap_buffer.get_description_at( where,
            get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) );
        CHECK( hidden.find( origin ) == std::string::npos );
        // Hiding attribution must not change the terrain or city description.
        CHECK( shown == hidden + "\n" + origin );
    }
}

} // namespace merged_overmap_mod_source_test

namespace merged_overmap_noise_test
{

TEST_CASE( "om_noise_layer_forest_export", "[.]" )
{
    const om_noise::om_noise_layer_forest f( point_abs_omt(), 1920237457 );
    om_debug::export_raw_noise( "forest-map-raw.pgm", f, OMAPX, OMAPY );
}

TEST_CASE( "om_noise_layer_floodplain_export", "[.]" )
{
    const om_noise::om_noise_layer_floodplain f( point_abs_omt(), 1920237457 );
    om_debug::export_raw_noise( "floodplain-map-raw.pgm", f, OMAPX, OMAPY );
}

TEST_CASE( "om_noise_layer_lake_export", "[.]" )
{
    const om_noise::om_noise_layer_lake f( point_abs_omt(), 1920237457 );
    om_debug::export_raw_noise( "lake-map-raw.pgm", f, OMAPX * 5, OMAPY * 5 );
    om_debug::export_interpreted_noise( "lake-map-interp.pgm", f, OMAPX * 5, OMAPY * 5, 0.25, false );
}

} // namespace merged_overmap_noise_test
