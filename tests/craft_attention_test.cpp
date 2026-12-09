#include "craft_attention_test_helpers.h"

using namespace craft_attention_test;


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


TEST_CASE( "craft_data_resets_stale_step_tool_allocs_on_size_mismatch",
           "[craft][attention][persist][migration]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item_components comps;
    comps.add( ingredient );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, comps,
                std::vector<item_comp> {} );
    REQUIRE( built.is_craft() );
    REQUIRE( ccb::domains::items::get_making( built ).steps().size() == 2 );

    // A save whose allocation rows do not match the recipe's step count (a
    // legacy flat save deserializes to zero rows the same way).
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::player;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 8;
    alloc.step_count_units = 8;
    alloc.consumed_buckets = 3;
    ccb::domains::items::set_step_tool_allocs( built,  { { alloc } } );
    ccb::domains::items::set_tools_to_continue( built,  true );

    std::ostringstream ss;
    JsonOut jsout( ss );
    built.serialize( jsout );

    item restored;
    restored.deserialize( json_loader::from_string( ss.str() ).get_object() );

    REQUIRE( restored.is_craft() );
    REQUIRE( ccb::domains::items::get_making( restored ).steps().size() == 2 );
    CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
    CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
}


TEST_CASE( "craft_data_resets_step_tool_allocs_on_tool_shape_change",
           "[craft][attention][persist][migration]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item_components comps;
    comps.add( ingredient );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, comps,
                std::vector<item_comp> {} );
    REQUIRE( built.is_craft() );
    REQUIRE( ccb::domains::items::get_making( built ).steps().size() == 2 );

    // Right row count, but the allocation references a tool the recipe's steps
    // no longer list (a tool-group edit that preserved the step count).
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::player;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 8;
    alloc.step_count_units = 8;
    ccb::domains::items::set_step_tool_allocs( built,  { {}, { alloc } } );
    ccb::domains::items::set_tools_to_continue( built,  true );
    // Mid-flight on the unattended step, with live passive timers.
    ccb::domains::items::set_current_step( built,  1 );
    ccb::domains::items::set_passive_started_at( built,  calendar::turn );
    ccb::domains::items::set_ready_at( built,  calendar::turn + 10_minutes );

    std::ostringstream ss;
    JsonOut jsout( ss );
    built.serialize( jsout );

    item restored;
    restored.deserialize( json_loader::from_string( ss.str() ).get_object() );

    REQUIRE( restored.is_craft() );
    REQUIRE( ccb::domains::items::get_making( restored ).steps().size() == 2 );
    CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
    CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
    // Scrubbing the allocs also drops the passive timers, so the step cannot
    // finish unmetered on load.
    CHECK( ccb::domains::items::get_passive_started_at( restored ) == calendar::before_time_starts );
    CHECK( ccb::domains::items::get_ready_at( restored ) == calendar::before_time_starts );
}


TEST_CASE( "craft_data_validates_step_tool_alloc_shape_on_load",
           "[craft][attention][persist][migration]" )
{
    REQUIRE( recipe_cudgel_test_steps_charged.obj().steps().size() == 3 );

    const auto round_trip = []( const std::vector<std::vector<step_tool_alloc>> &allocs ) -> item {
        item ingredient( itype_2x4, calendar::turn );
        item_components comps;
        comps.add( ingredient );
        item built( &recipe_cudgel_test_steps_charged.obj(), 1, comps,
        std::vector<item_comp> {} );
        ccb::domains::items::set_step_tool_allocs( built,  allocs );
        ccb::domains::items::set_tools_to_continue( built,  true );
        std::ostringstream ss;
        JsonOut jsout( ss );
        built.serialize( jsout );
        item restored;
        restored.deserialize( json_loader::from_string( ss.str() ).get_object() );
        return restored;
    };

    step_tool_alloc good;
    good.sel.use_from = usage_from::both;
    good.sel.comp.type = itype_soldering_iron_portable;
    good.sel.comp.count = 40;
    good.step_count_units = 40;
    good.consumed_buckets = 4;

    GIVEN( "allocations matching the recipe's tool groups" ) {
        item restored = round_trip( { {}, { good }, {} } );
        REQUIRE( restored.is_craft() );

        THEN( "they are preserved on load" ) {
            REQUIRE( ccb::domains::items::get_step_tool_allocs( restored ).size() == 3 );
            REQUIRE_FALSE( ccb::domains::items::get_step_tool_allocs( restored )[1].empty() );
            CHECK( ccb::domains::items::get_step_tool_allocs( restored )[1][0].consumed_buckets == 4 );
            CHECK( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }

    GIVEN( "an allocation whose count no longer matches the tool group" ) {
        step_tool_alloc stale = good;
        stale.sel.comp.count = 99;
        item restored = round_trip( { {}, { stale }, {} } );
        REQUIRE( restored.is_craft() );

        THEN( "the allocations are dropped for a rebuild" ) {
            CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
            CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }

    GIVEN( "an allocation with an out-of-range consumed bucket count" ) {
        step_tool_alloc corrupt = good;
        corrupt.consumed_buckets = 99;
        item restored = round_trip( { {}, { corrupt }, {} } );
        REQUIRE( restored.is_craft() );

        THEN( "the allocations are dropped for a rebuild" ) {
            CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
            CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }

    GIVEN( "an allocation whose units disagree with its selected count" ) {
        step_tool_alloc inconsistent = good;
        inconsistent.step_count_units = 7;
        item restored = round_trip( { {}, { inconsistent }, {} } );
        REQUIRE( restored.is_craft() );

        THEN( "the allocations are dropped for a rebuild" ) {
            CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
            CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }

    GIVEN( "a charged allocation with no usable source" ) {
        step_tool_alloc sourceless = good;
        sourceless.sel.use_from = usage_from::none;
        item restored = round_trip( { {}, { sourceless }, {} } );
        REQUIRE( restored.is_craft() );

        THEN( "the allocations are dropped for a rebuild" ) {
            CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
            CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }
}


TEST_CASE( "craft_data_validates_stepless_step_tool_allocs_on_load",
           "[craft][attention][persist][migration]" )
{
    const recipe &rec = recipe_cudgel_test_charged_fast_stepless.obj();
    REQUIRE_FALSE( rec.has_steps() );
    REQUIRE( rec.simple_requirements().get_tools().size() == 1 );
    const tool_comp tool = rec.simple_requirements().get_tools()[0].front();

    const auto round_trip = [&rec]( const std::vector<std::vector<step_tool_alloc>> &allocs ) -> item {
        item ingredient( itype_2x4, calendar::turn );
        item_components comps;
        comps.add( ingredient );
        item built( &rec, 1, comps, std::vector<item_comp> {} );
        ccb::domains::items::set_step_tool_allocs( built,  allocs );
        ccb::domains::items::set_tools_to_continue( built,  true );
        std::ostringstream ss;
        JsonOut jsout( ss );
        built.serialize( jsout );
        item restored;
        restored.deserialize( json_loader::from_string( ss.str() ).get_object() );
        return restored;
    };

    const auto alloc_for = [&tool]( int count, int consumed ) -> step_tool_alloc {
        step_tool_alloc a;
        a.sel.use_from = usage_from::both;
        a.sel.comp.type = tool.type;
        a.sel.comp.count = count;
        a.step_count_units = std::max( 0, count );
        a.consumed_buckets = consumed;
        return a;
    };

    GIVEN( "a stepless allocation matching the recipe tool" ) {
        item restored = round_trip( { { alloc_for( tool.count, 4 ) } } );
        REQUIRE( restored.is_craft() );
        THEN( "it is preserved" ) {
            REQUIRE( ccb::domains::items::get_step_tool_allocs( restored ).size() == 1 );
            REQUIRE( ccb::domains::items::get_step_tool_allocs( restored )[0].size() == 1 );
            CHECK( ccb::domains::items::get_step_tool_allocs( restored )[0][0].consumed_buckets == 4 );
            CHECK( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }

    GIVEN( "a stepless charged allocation with no usable source" ) {
        step_tool_alloc sourceless = alloc_for( tool.count, 4 );
        sourceless.sel.use_from = usage_from::none;
        item restored = round_trip( { { sourceless } } );
        REQUIRE( restored.is_craft() );
        THEN( "the unsourced allocation is dropped for a rebuild" ) {
            CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
            CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }

    GIVEN( "a stepless allocation whose count the recipe no longer offers" ) {
        item restored = round_trip( { { alloc_for( tool.count + 1, 4 ) } } );
        REQUIRE( restored.is_craft() );
        THEN( "the stale allocation is dropped for a rebuild" ) {
            CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
            CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }

    GIVEN( "more allocations than the recipe has tool groups" ) {
        item restored = round_trip( { { alloc_for( tool.count, 4 ), alloc_for( tool.count, 4 ) } } );
        REQUIRE( restored.is_craft() );
        THEN( "the mismatched shape is dropped for a rebuild" ) {
            CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
            CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }

    GIVEN( "no allocations when the recipe needs a tool" ) {
        item restored = round_trip( {} );
        REQUIRE( restored.is_craft() );
        THEN( "the unmetered shape is dropped for a rebuild" ) {
            CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
            CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }
}


TEST_CASE( "craft_data_resets_step_tool_allocs_on_group_reorder",
           "[craft][attention][persist][migration]" )
{
    REQUIRE( recipe_cudgel_test_steps_two_tools.obj().steps().size() == 1 );

    const auto round_trip = []( const std::vector<std::vector<step_tool_alloc>> &allocs ) -> item {
        item ingredient( itype_2x4, calendar::turn );
        item_components comps;
        comps.add( ingredient );
        item built( &recipe_cudgel_test_steps_two_tools.obj(), 1, comps,
        std::vector<item_comp> {} );
        ccb::domains::items::set_step_tool_allocs( built,  allocs );
        ccb::domains::items::set_tools_to_continue( built,  true );
        std::ostringstream ss;
        JsonOut jsout( ss );
        built.serialize( jsout );
        item restored;
        restored.deserialize( json_loader::from_string( ss.str() ).get_object() );
        return restored;
    };

    const auto presence = []( const itype_id & type ) -> step_tool_alloc {
        step_tool_alloc a;
        a.sel.use_from = usage_from::map;
        a.sel.comp.type = type;
        a.sel.comp.count = -1;
        return a;
    };

    GIVEN( "allocations lined up with the step's tool groups in order" ) {
        item restored = round_trip( { { presence( itype_soldering_iron_portable ), presence( itype_hammer ) } } );
        REQUIRE( restored.is_craft() );

        THEN( "they are preserved" ) {
            REQUIRE( ccb::domains::items::get_step_tool_allocs( restored ).size() == 1 );
            CHECK( ccb::domains::items::get_step_tool_allocs( restored )[0].size() == 2 );
            CHECK( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }

    GIVEN( "a duplicate that no longer fits the second group positionally" ) {
        item restored = round_trip( { { presence( itype_soldering_iron_portable ), presence( itype_soldering_iron_portable ) } } );
        REQUIRE( restored.is_craft() );

        THEN( "the stale shape is dropped" ) {
            CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
            CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }
}


TEST_CASE( "craft_data_root_alloc_shape_follows_timed_steps",
           "[craft][attention][persist][migration]" )
{
    const recipe &rec = recipe_cudgel_test_root_unattended.obj();
    REQUIRE( rec.steps().size() == 2 );
    REQUIRE( rec.steps()[0].attention != step_attention::unattended );
    REQUIRE( rec.steps()[1].attention == step_attention::unattended );
    const std::vector<std::vector<tool_comp>> &root_groups =
        rec.root_requirements().get_tools();
    REQUIRE( root_groups.size() == 1 );
    REQUIRE_FALSE( root_groups[0].empty() );
    const tool_comp root_tool = root_groups[0].front();

    const auto round_trip = [&rec]( const std::vector<std::vector<step_tool_alloc>> &allocs ) -> item {
        item ingredient( itype_2x4, calendar::turn );
        item_components comps;
        comps.add( ingredient );
        item built( &rec, 1, comps, std::vector<item_comp> {} );
        ccb::domains::items::set_step_tool_allocs( built,  allocs );
        ccb::domains::items::set_tools_to_continue( built,  true );
        std::ostringstream ss;
        JsonOut jsout( ss );
        built.serialize( jsout );
        item restored;
        restored.deserialize( json_loader::from_string( ss.str() ).get_object() );
        return restored;
    };

    const auto root_alloc = [&root_tool]( int units ) -> step_tool_alloc {
        step_tool_alloc a;
        a.sel.use_from = usage_from::both;
        a.sel.comp.type = root_tool.type;
        a.sel.comp.count = root_tool.count;
        a.step_count_units = units;
        a.root_derived = true;
        return a;
    };

    GIVEN( "a root allocation on every timed step" ) {
        // Per-step shares must sum to the tool's whole-craft total.
        const int half = root_tool.count / 2;
        item restored = round_trip( { { root_alloc( root_tool.count - half ) }, { root_alloc( half ) } } );
        REQUIRE( restored.is_craft() );

        THEN( "it is preserved" ) {
            REQUIRE( ccb::domains::items::get_step_tool_allocs( restored ).size() == 2 );
            CHECK( ccb::domains::items::get_step_tool_allocs( restored )[0].size() == 1 );
            CHECK( ccb::domains::items::get_step_tool_allocs( restored )[1].size() == 1 );
            CHECK( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }

    GIVEN( "a root allocation missing from a timed step" ) {
        item restored = round_trip( { { root_alloc( root_tool.count ) }, {} } );
        REQUIRE( restored.is_craft() );

        THEN( "the stale shape is dropped" ) {
            CHECK( ccb::domains::items::get_step_tool_allocs( restored ).empty() );
            CHECK_FALSE( ccb::domains::items::has_tools_to_continue( restored ) );
        }
    }
}


TEST_CASE( "craft_data_default_step_plan_serializes_minimally",
           "[craft][attention][persist]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );

    std::vector<attention_plan> plans( 2 );  // all defaults: do_wait, no alarm_offset
    ccb::domains::items::set_step_plans( built,  plans );

    std::ostringstream ss;
    JsonOut jsout( ss );
    built.serialize( jsout );

    item restored;
    restored.deserialize( json_loader::from_string( ss.str() ).get_object() );

    REQUIRE( restored.is_craft() );
    REQUIRE( ccb::domains::items::get_step_plans( restored ).size() == 2 );
    CHECK( ccb::domains::items::get_step_plans( restored )[0].choice == step_choice::do_wait );
    CHECK_FALSE( ccb::domains::items::get_step_plans( restored )[0].alarm_offset.has_value() );
}


TEST_CASE( "craft_data_resets_stale_passive_state_on_step_plan_size_mismatch",
           "[craft][attention][persist][migration]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item_components comps;
    comps.add( ingredient );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, comps,
                std::vector<item_comp> {} );
    REQUIRE( built.is_craft() );

    // Simulate a save written under a different recipe (3 steps) before the
    // recipe was edited down to 2 steps.
    std::vector<attention_plan> stale( 3 );
    stale[1].choice = step_choice::set_timer;
    stale[1].alarm_offset = 5_minutes;
    ccb::domains::items::set_step_plans( built,  stale );
    ccb::domains::items::set_passive_started_at( built,  calendar::turn );
    ccb::domains::items::set_ready_at( built,  calendar::turn + 10_minutes );
    ccb::domains::items::set_alarm_at( built,  calendar::turn + 5_minutes );
    ccb::domains::items::set_fail_at( built,  calendar::turn + 25_minutes );
    ccb::domains::items::set_passive_start_counter( built,  1000000 );
    ccb::domains::items::set_passive_end_counter( built,  5000000 );

    std::ostringstream ss;
    JsonOut jsout( ss );
    built.serialize( jsout );

    item restored;
    restored.deserialize( json_loader::from_string( ss.str() ).get_object() );

    REQUIRE( restored.is_craft() );
    CHECK( ccb::domains::items::get_step_plans( restored ).empty() );
    CHECK( ccb::domains::items::get_passive_started_at( restored ) == calendar::before_time_starts );
    CHECK( ccb::domains::items::get_ready_at( restored ) == calendar::before_time_starts );
    CHECK( ccb::domains::items::get_alarm_at( restored ) == calendar::before_time_starts );
    CHECK( ccb::domains::items::get_fail_at( restored ) == calendar::before_time_starts );
    CHECK( ccb::domains::items::get_passive_start_counter( restored ) == 0 );
    CHECK( ccb::domains::items::get_passive_end_counter( restored ) == 0 );
}


TEST_CASE( "craft_apply_resume_replan_targets_correct_alarm_slot",
           "[craft][attention][resume][alarm]" )
{
    clear_map();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    SECTION( "live passive step: arms alarm_at" ) {
        ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
        ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
        std::vector<attention_plan> plans( 2 );
        plans[1].choice = step_choice::set_timer;
        plans[1].alarm_offset = 8_minutes;
        ccb::domains::items::set_step_plans( on_map,  plans );

        craft_apply_resume_replan( loc );

        CHECK( ccb::domains::items::get_alarm_at( on_map ) == calendar::turn + 8_minutes );
        CHECK( ccb::domains::items::get_saved_alarm_at( on_map ) == calendar::before_time_starts );
    }

    SECTION( "env-paused passive step: arms saved_alarm_at" ) {
        ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
        ccb::domains::items::set_ready_at( on_map,  calendar::turn + 1_minutes );
        ccb::domains::items::set_saved_ready_at( on_map,  calendar::turn + 10_minutes );
        std::vector<attention_plan> plans( 2 );
        plans[1].choice = step_choice::set_timer;
        plans[1].alarm_offset = 8_minutes;
        ccb::domains::items::set_step_plans( on_map,  plans );

        craft_apply_resume_replan( loc );

        CHECK( ccb::domains::items::get_alarm_at( on_map ) == calendar::before_time_starts );
        CHECK( ccb::domains::items::get_saved_alarm_at( on_map ) == calendar::turn + 8_minutes );
    }

    SECTION( "removing timer clears both alarm slots" ) {
        ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
        ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
        ccb::domains::items::set_alarm_at( on_map,  calendar::turn + 8_minutes );
        ccb::domains::items::set_saved_alarm_at( on_map,  calendar::turn + 8_minutes );
        std::vector<attention_plan> plans( 2 );
        plans[1].choice = step_choice::do_wait;
        ccb::domains::items::set_step_plans( on_map,  plans );

        craft_apply_resume_replan( loc );

        CHECK( ccb::domains::items::get_alarm_at( on_map ) == calendar::before_time_starts );
        CHECK( ccb::domains::items::get_saved_alarm_at( on_map ) == calendar::before_time_starts );
    }

    SECTION( "before passive entry: no-op" ) {
        // passive_started_at left at before_time_starts.
        std::vector<attention_plan> plans( 2 );
        plans[1].choice = step_choice::set_timer;
        plans[1].alarm_offset = 8_minutes;
        ccb::domains::items::set_step_plans( on_map,  plans );

        craft_apply_resume_replan( loc );

        CHECK( ccb::domains::items::get_alarm_at( on_map ) == calendar::before_time_starts );
        CHECK( ccb::domains::items::get_saved_alarm_at( on_map ) == calendar::before_time_starts );
    }
}
