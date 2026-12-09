#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "activities/activity_item_handling.h"
#include "avatar.h"
#include "domains/character/bionics.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_components.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_wakeup.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const itype_id itype_2x4( "2x4" );
static const itype_id itype_soldering_iron_portable( "soldering_iron_portable" );
static const recipe_id recipe_cudgel_test_consecutive_unattended( "cudgel_test_consecutive_unattended" );
static const recipe_id recipe_cudgel_test_first_step_unattended( "cudgel_test_first_step_unattended" );
static const recipe_id recipe_cudgel_test_only_unattended( "cudgel_test_only_unattended" );
static const recipe_id recipe_cudgel_test_steps_basic( "cudgel_test_steps_basic" );
static const recipe_id recipe_cudgel_test_timeout_recipe( "cudgel_test_timeout_recipe" );
static const recipe_id recipe_cudgel_test_unattended_simple( "cudgel_test_unattended_simple" );
static const recipe_id recipe_cudgel_test_unattended_with_qual( "cudgel_test_unattended_with_qual" );

static craft_reservation_index::record make_item_record( const int64_t owner_token,
        const int64_t item_uid, const time_point expires_at )
{
    craft_reservation_index::record rec;
    rec.craft_uid = owner_token;
    rec.provider_item_uids.push_back( item_uid );
    rec.expires_at = expires_at;
    return rec;
}

TEST_CASE( "attention_recipe_loads_attention_field", "[craft][attention][schema]" )
{
    const recipe &r = recipe_cudgel_test_unattended_simple.obj();
    REQUIRE( r.has_steps() );
    const std::vector<recipe_step> &steps = r.steps();
    REQUIRE( steps.size() == 2 );
    CHECK( steps[0].attention == step_attention::none );
    CHECK( steps[1].attention == step_attention::unattended );
}

TEST_CASE( "attention_recipe_loads_max_time_and_grace_period",
           "[craft][attention][schema]" )
{
    const recipe &r = recipe_cudgel_test_timeout_recipe.obj();
    const recipe_step &cure = r.steps().back();
    REQUIRE( cure.attention == step_attention::unattended );
    REQUIRE( cure.max_time.has_value() );
    CHECK( *cure.max_time == 20_minutes );
    REQUIRE( cure.grace_period.has_value() );
    CHECK( *cure.grace_period == 5_minutes );
}

TEST_CASE( "has_attention_steps_detects_unattended_step",
           "[craft][attention][schema]" )
{
    CHECK( recipe_cudgel_test_unattended_simple.obj().has_attention_steps() );
    CHECK( recipe_cudgel_test_first_step_unattended.obj().has_attention_steps() );
    CHECK( recipe_cudgel_test_only_unattended.obj().has_attention_steps() );
    CHECK_FALSE( recipe_cudgel_test_steps_basic.obj().has_attention_steps() );
}

TEST_CASE( "has_remaining_attention_steps_excludes_completed_steps",
           "[craft][attention][schema]" )
{
    const recipe &r = recipe_cudgel_test_unattended_simple.obj();
    REQUIRE( r.steps().size() == 2 );
    CHECK( r.has_remaining_attention_steps( 0 ) );
    CHECK( r.has_remaining_attention_steps( 1 ) );
    CHECK_FALSE( r.has_remaining_attention_steps( 2 ) );
}

TEST_CASE( "has_remaining_attention_steps_negative_clamps_to_zero",
           "[craft][attention][schema]" )
{
    const recipe &r = recipe_cudgel_test_first_step_unattended.obj();
    CHECK( r.has_remaining_attention_steps( -5 ) );
}

TEST_CASE( "has_remaining_attention_steps_consecutive_unattended",
           "[craft][attention][schema]" )
{
    const recipe &r = recipe_cudgel_test_consecutive_unattended.obj();
    REQUIRE( r.steps().size() == 4 );
    CHECK( r.has_remaining_attention_steps( 0 ) );
    CHECK( r.has_remaining_attention_steps( 1 ) );
    CHECK( r.has_remaining_attention_steps( 2 ) );
    CHECK_FALSE( r.has_remaining_attention_steps( 3 ) );
}

TEST_CASE( "attention_recipe_with_quality_loads_quality_requirement",
           "[craft][attention][schema]" )
{
    const recipe &r = recipe_cudgel_test_unattended_with_qual.obj();
    const recipe_step &bake = r.steps().back();
    REQUIRE( bake.attention == step_attention::unattended );
    bool has_oven = false;
    for( const std::vector<quality_requirement> &group : bake.requirements.get_qualities() ) {
        for( const quality_requirement &q : group ) {
            if( q.type.str() == "OVEN" && q.level >= 1 ) {
                has_oven = true;
            }
        }
    }
    CHECK( has_oven );
}

TEST_CASE( "craft_data_persists_passive_counter_bounds",
           "[craft][attention][persist]" )
{
    item craft( recipe_cudgel_test_unattended_simple.obj().result(), calendar::turn );
    item ingredient( itype_2x4, calendar::turn );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );

    REQUIRE( built.is_craft() );
    ccb::domains::items::set_passive_started_at( built,  calendar::turn );
    ccb::domains::items::set_ready_at( built,  calendar::turn + 10_minutes );
    ccb::domains::items::set_passive_start_counter( built,  3000000 );
    ccb::domains::items::set_passive_end_counter( built,  7000000 );

    std::ostringstream ss;
    JsonOut jsout( ss );
    built.serialize( jsout );

    item restored;
    restored.deserialize( json_loader::from_string( ss.str() ).get_object() );

    REQUIRE( restored.is_craft() );
    CHECK( ccb::domains::items::get_passive_started_at( restored ) == calendar::turn );
    CHECK( ccb::domains::items::get_ready_at( restored ) == calendar::turn + 10_minutes );
    CHECK( ccb::domains::items::get_passive_start_counter( restored ) == 3000000 );
    CHECK( ccb::domains::items::get_passive_end_counter( restored ) == 7000000 );
}

TEST_CASE( "craft_data_default_passive_counters_are_zero",
           "[craft][attention][persist]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );
    CHECK( ccb::domains::items::get_passive_start_counter( built ) == 0 );
    CHECK( ccb::domains::items::get_passive_end_counter( built ) == 0 );
}

TEST_CASE( "craft_data_serialize_omits_zero_passive_counters",
           "[craft][attention][persist]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );

    std::ostringstream ss;
    JsonOut jsout( ss );
    built.serialize( jsout );
    const std::string out = ss.str();
    CHECK( out.find( "passive_start_counter" ) == std::string::npos );
    CHECK( out.find( "passive_end_counter" ) == std::string::npos );
}

TEST_CASE( "craft_tname_projects_progress_during_passive_step",
           "[craft][attention][display]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );

    const time_point t0 = calendar::turn;
    built.item_counter = 1000000; // 10%
    ccb::domains::items::set_passive_started_at( built,  t0 - 5_minutes );
    ccb::domains::items::set_ready_at( built,  t0 + 5_minutes );
    ccb::domains::items::set_passive_start_counter( built,  1000000 );
    ccb::domains::items::set_passive_end_counter( built,  9000000 );

    const std::string name = built.tname();
    // halfway between 10% and 90% = 50%
    CHECK( name.find( "50%" ) != std::string::npos );
}

TEST_CASE( "craft_tname_clamps_projection_at_step_boundaries",
           "[craft][attention][display]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );

    const time_point t0 = calendar::turn;
    built.item_counter = 0;
    ccb::domains::items::set_passive_start_counter( built,  1000000 );
    ccb::domains::items::set_passive_end_counter( built,  9000000 );

    SECTION( "before passive_started_at" ) {
        ccb::domains::items::set_passive_started_at( built,  t0 + 5_minutes );
        ccb::domains::items::set_ready_at( built,  t0 + 15_minutes );
        const std::string name = built.tname();
        CHECK( name.find( "10%" ) != std::string::npos );
    }
    SECTION( "after ready_at" ) {
        ccb::domains::items::set_passive_started_at( built,  t0 - 20_minutes );
        ccb::domains::items::set_ready_at( built,  t0 - 10_minutes );
        const std::string name = built.tname();
        CHECK( name.find( "90%" ) != std::string::npos );
    }
}

TEST_CASE( "craft_tname_falls_back_to_item_counter_outside_passive",
           "[craft][attention][display]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );
    built.item_counter = 4200000; // 42%

    const std::string name = built.tname();
    CHECK( name.find( "42%" ) != std::string::npos );
}

TEST_CASE( "craft_tname_never_decreases_below_item_counter",
           "[craft][attention][display]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );

    const time_point t0 = calendar::turn;
    built.item_counter = 8500000; // 85%
    ccb::domains::items::set_passive_started_at( built,  t0 );
    ccb::domains::items::set_ready_at( built,  t0 + 10_minutes );
    ccb::domains::items::set_passive_start_counter( built,  1000000 );
    ccb::domains::items::set_passive_end_counter( built,  9000000 );

    const std::string name = built.tname();
    CHECK( name.find( "85%" ) != std::string::npos );
}

TEST_CASE( "craft_tname_uses_saved_ready_at_during_pause",
           "[craft][attention][display]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );

    const time_point t0 = calendar::turn;
    built.item_counter = 1000000;
    ccb::domains::items::set_passive_started_at( built,  t0 - 5_minutes );
    ccb::domains::items::set_passive_start_counter( built,  1000000 );
    ccb::domains::items::set_passive_end_counter( built,  9000000 );

    // While paused, ready_at is repurposed as polling cursor; saved_ready_at
    // holds the original deadline.  Display must use the saved value.
    ccb::domains::items::set_ready_at( built,  t0 + 1_minutes );
    ccb::domains::items::set_saved_ready_at( built,  t0 + 5_minutes );

    const std::string name = built.tname();
    CHECK( name.find( "50%" ) != std::string::npos );
}

TEST_CASE( "craft_data_persists_attention_runtime_fields",
           "[craft][attention][persist]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );

    std::vector<attention_plan> plans( 2 );
    plans[1].choice = step_choice::set_timer;
    plans[1].alarm_offset = 7_minutes;
    ccb::domains::items::set_step_plans( built,  plans );

    ccb::domains::items::set_passive_started_at( built,  calendar::turn );
    ccb::domains::items::set_ready_at( built,  calendar::turn + 10_minutes );
    ccb::domains::items::set_alarm_at( built,  calendar::turn + 7_minutes );
    ccb::domains::items::set_fail_at( built,  calendar::turn + 25_minutes );
    ccb::domains::items::set_pause_started_at( built,  calendar::turn + 2_minutes );
    ccb::domains::items::set_saved_ready_at( built,  calendar::turn + 11_minutes );
    ccb::domains::items::set_saved_alarm_at( built,  calendar::turn + 8_minutes );
    ccb::domains::items::set_saved_fail_at( built,  calendar::turn + 26_minutes );
    ccb::domains::items::set_crafter_id( built,  character_id( 42 ) );

    std::ostringstream ss;
    JsonOut jsout( ss );
    built.serialize( jsout );

    item restored;
    restored.deserialize( json_loader::from_string( ss.str() ).get_object() );

    REQUIRE( restored.is_craft() );
    REQUIRE( ccb::domains::items::get_step_plans( restored ).size() == 2 );
    CHECK( ccb::domains::items::get_step_plans( restored )[1].choice == step_choice::set_timer );
    REQUIRE( ccb::domains::items::get_step_plans( restored )[1].alarm_offset.has_value() );
    CHECK( *ccb::domains::items::get_step_plans( restored )[1].alarm_offset == 7_minutes );
    CHECK( ccb::domains::items::get_alarm_at( restored ) == calendar::turn + 7_minutes );
    CHECK( ccb::domains::items::get_fail_at( restored ) == calendar::turn + 25_minutes );
    CHECK( ccb::domains::items::get_pause_started_at( restored ) == calendar::turn + 2_minutes );
    CHECK( ccb::domains::items::get_saved_ready_at( restored ) == calendar::turn + 11_minutes );
    CHECK( ccb::domains::items::get_saved_alarm_at( restored ) == calendar::turn + 8_minutes );
    CHECK( ccb::domains::items::get_saved_fail_at( restored ) == calendar::turn + 26_minutes );
    CHECK( ccb::domains::items::get_crafter_id( restored ) == character_id( 42 ) );
}

TEST_CASE( "craft_data_persists_step_tool_allocs", "[craft][attention][persist]" )
{
    // Round-trip a single allocation directly, so this covers serialization
    // independent of the load-time recipe-shape validation (exercised by the
    // craft_data_validates_* cases).
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::player;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 8;
    alloc.step_count_units = 8;
    alloc.consumed_buckets = 5;
    alloc.root_derived = true;

    std::ostringstream ss;
    JsonOut jsout( ss );
    alloc.serialize( jsout );

    step_tool_alloc restored;
    restored.deserialize( json_loader::from_string( ss.str() ).get_object() );

    CHECK( restored.sel.use_from == usage_from::player );
    CHECK( restored.sel.comp.type == itype_soldering_iron_portable );
    CHECK( restored.sel.comp.count == 8 );
    CHECK( restored.step_count_units == 8 );
    CHECK( restored.consumed_buckets == 5 );
    CHECK( restored.root_derived );
}

TEST_CASE( "reservation_index_expiry_decides_visibility", "[craft][attention][reservation]" )
{
    clear_avatar();
    clear_map();
    craft_reservation_index &idx = get_craft_reservations();

    // calendar::turn is never mutated; leases are set relative to it instead.
    const time_point now = calendar::turn;
    const time_point live_until = now + 1_hours;
    const time_point lapsed_at = now - 1_minutes;

    GIVEN( "a live record claiming an item" ) {
        idx.set( make_item_record( 100, 4242, live_until ) );

        THEN( "the item reads as reserved" ) {
            CHECK( idx.is_reserved_uid( 4242 ) );
        }

        WHEN( "the record is erased" ) {
            idx.erase( 100 );

            THEN( "the item is free again" ) {
                CHECK_FALSE( idx.is_reserved_uid( 4242 ) );
            }
        }
    }

    GIVEN( "a record whose lease has already lapsed" ) {
        idx.set( make_item_record( 100, 4242, lapsed_at ) );

        THEN( "it claims nothing, because an expired record is stored but never indexed" ) {
            CHECK_FALSE( idx.is_reserved_uid( 4242 ) );
        }

        THEN( "it is still findable, so a later refresh and the sweep can both reach it" ) {
            CHECK( idx.find( 100 ) != nullptr );
        }
    }

    GIVEN( "an expired incumbent that the sweep has not yet removed" ) {
        idx.set( make_item_record( 100, 4242, live_until ) );
        REQUIRE( idx.is_reserved_uid( 4242 ) );
        // Nothing runs at the deadline, so the mapping survives until the sweep.
        idx.set( make_item_record( 100, 4242, lapsed_at ) );
        REQUIRE_FALSE( idx.is_reserved_uid( 4242 ) );

        WHEN( "another craft binds the same item" ) {
            idx.set( make_item_record( 200, 4242, live_until ) );

            THEN( "the newcomer owns it, rather than being blocked by a dead mapping" ) {
                CHECK( idx.is_reserved_uid( 4242 ) );
                const craft_reservation_index::record *owner = idx.record_for_item_uid( 4242 );
                REQUIRE( owner != nullptr );
                CHECK( owner->craft_uid == 200 );
            }

            THEN( "the expired craft cannot claim it back" ) {
                CHECK( idx.item_claimed_by_other( 4242, 100 ) );
            }

            THEN( "the new owner does not consider itself blocked" ) {
                CHECK_FALSE( idx.item_claimed_by_other( 4242, 200 ) );
            }
        }
    }

    GIVEN( "a lapsed craft A and a live craft B holding the same item" ) {
        idx.set( make_item_record( 100, 4242, lapsed_at ) );
        idx.set( make_item_record( 200, 4242, live_until ) );
        REQUIRE( idx.record_for_item_uid( 4242 )->craft_uid == 200 );

        WHEN( "A is released" ) {
            idx.erase( 100 );

            THEN( "B still owns the item, since removal is conditional on ownership" ) {
                CHECK( idx.is_reserved_uid( 4242 ) );
                CHECK( idx.record_for_item_uid( 4242 )->craft_uid == 200 );
            }
        }
    }
}

