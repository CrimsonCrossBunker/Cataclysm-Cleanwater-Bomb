#include "craft_attention_test_helpers.h"

using namespace craft_attention_test;


TEST_CASE( "craft_unattended_charged_tool_debits_at_step_completion",
           "[craft][attention][charge]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item iron = tool_with_ammo( itype_soldering_iron_portable, 50 );
    REQUIRE( iron.ammo_remaining() == 50 );
    u.i_add( iron );
    u.invalidate_crafting_inventory();

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_charged.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );

    // Position at the unattended Cure step (idx 1) carrying its charged tool.
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::both;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 20;
    alloc.step_count_units = 20;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
    REQUIRE( ccb::domains::character::craft_consume_passive_step_tools( u,  on_map, calendar::turn + 10_minutes, loc ) );

    u.invalidate_crafting_inventory();
    CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 30 );
    REQUIRE( ccb::domains::items::get_step_tool_allocs( on_map ).size() == 2 );
    REQUIRE_FALSE( ccb::domains::items::get_step_tool_allocs( on_map )[1].empty() );
    CHECK( ccb::domains::items::get_step_tool_allocs( on_map )[1][0].consumed_buckets == 20 );
}


TEST_CASE( "craft_unattended_charged_tool_drains_per_tick_and_pauses",
           "[craft][attention][charge]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_charged.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::both;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 20;
    alloc.step_count_units = 20;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
    get_item_wakeups().rebuild_for_item( loc );

    GIVEN( "the crafter carries enough charges for the whole step" ) {
        u.i_add( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
        u.invalidate_crafting_inventory();

        WHEN( "an env tick fires halfway through the step" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check,
                                       calendar::turn + 5_minutes, loc );
            u.invalidate_crafting_inventory();

            THEN( "the buckets so far are drained and the step keeps running" ) {
                CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 39 );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }

    GIVEN( "the step's charged tool is not present" ) {
        u.invalidate_crafting_inventory();

        WHEN( "an env tick fires mid-step" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check,
                                       calendar::turn + 5_minutes, loc );

            THEN( "the step pauses with its real deadline parked" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
                CHECK( ccb::domains::items::get_ready_at( on_map ) == calendar::turn + 6_minutes );
                CHECK( ccb::domains::items::get_saved_ready_at( on_map ) == calendar::turn + 10_minutes );
            }

            AND_WHEN( "the tool returns and the polling tick fires" ) {
                u.i_add( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
                u.invalidate_crafting_inventory();
                craft_actualize_scheduled( on_map, item_wakeup_kind::env_check,
                                           calendar::turn + 6_minutes, loc );

                THEN( "the step unpauses and slides its deadline forward" ) {
                    CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
                    CHECK( ccb::domains::items::get_ready_at( on_map ) == calendar::turn + 11_minutes );
                    // Entry slides with the deadline so the paused minute is not
                    // counted as progress by the passive debit fraction.
                    CHECK( ccb::domains::items::get_passive_started_at( on_map ) == calendar::turn + 1_minutes );
                }
            }

            AND_WHEN( "a ready-check poll fires while the tool is still absent" ) {
                craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                                           calendar::turn + 6_minutes, loc );

                THEN( "the step stays paused instead of resuming on the quality gate" ) {
                    CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
                    CHECK( ccb::domains::items::get_current_step( on_map ) == 1 );
                }
            }
        }
    }
}


TEST_CASE( "craft_unattended_charged_tool_offset_crafter_uses_map_source",
           "[craft][attention][charge]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms craft_pos( 75, 75, 0 );
    // Crafter stands well outside pickup_range of the workbench craft.
    u.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );

    // The charged tool sits on the map at the craft, not in the crafter's pack.
    item &map_iron = here.add_item( craft_pos, tool_with_ammo( itype_soldering_iron_portable, 50 ) );
    REQUIRE( map_iron.ammo_remaining() == 50 );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_charged.obj(), 1, ingredient );
    item &on_map = here.add_item( craft_pos, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::map;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 20;
    alloc.step_count_units = 20;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );

    item_location loc( map_cursor( here, here.get_abs( craft_pos ) ), &on_map );

    REQUIRE( ccb::domains::character::craft_consume_passive_step_tools( u,  on_map, calendar::turn + 10_minutes, loc ) );

    CHECK( map_iron.ammo_remaining() == 30 );
    REQUIRE( ccb::domains::items::get_step_tool_allocs( on_map ).size() == 2 );
    REQUIRE_FALSE( ccb::domains::items::get_step_tool_allocs( on_map )[1].empty() );
    CHECK( ccb::domains::items::get_step_tool_allocs( on_map )[1][0].consumed_buckets == 20 );
}


TEST_CASE( "recipe_unattended_charged_tool_finalizes_without_reject",
           "[craft][attention][charge][schema]" )
{
    const recipe &r = recipe_cudgel_test_unattended_charged.obj();
    REQUIRE( r.has_steps() );
    const recipe_step &cure = r.steps().back();
    REQUIRE( cure.attention == step_attention::unattended );

    bool has_charged_tool = false;
    for( const std::vector<tool_comp> &group : cure.requirements.get_tools() ) {
        for( const tool_comp &tc : group ) {
            if( tc.type == itype_soldering_iron_portable && tc.count > 0 ) {
                has_charged_tool = true;
            }
        }
    }
    CHECK( has_charged_tool );
}


TEST_CASE( "craft_unattended_or_group_uses_noncharged_alternative_free",
           "[craft][attention][charge]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    u.i_add( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
    u.invalidate_crafting_inventory();

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_charged.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "the pinned selection is a non-charged OR alternative" ) {
        step_tool_alloc alloc;
        alloc.sel.use_from = usage_from::none;
        alloc.sel.comp.type = itype_soldering_iron_portable;
        alloc.sel.comp.count = -1;
        alloc.step_count_units = 0;
        ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );

        WHEN( "the step completes" ) {
            REQUIRE( ccb::domains::character::craft_consume_passive_step_tools( u, 
                         on_map, calendar::turn + 10_minutes, loc ) );
            u.invalidate_crafting_inventory();

            THEN( "no charges are drained but the step still trues up" ) {
                CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 50 );
                CHECK( ccb::domains::items::get_step_tool_allocs( on_map )[1][0].consumed_buckets == 20 );
            }
        }
    }

    GIVEN( "the pinned selection is the charged OR alternative" ) {
        step_tool_alloc alloc;
        alloc.sel.use_from = usage_from::both;
        alloc.sel.comp.type = itype_soldering_iron_portable;
        alloc.sel.comp.count = 20;
        alloc.step_count_units = 20;
        ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );

        WHEN( "the step completes" ) {
            REQUIRE( ccb::domains::character::craft_consume_passive_step_tools( u, 
                         on_map, calendar::turn + 10_minutes, loc ) );
            u.invalidate_crafting_inventory();

            THEN( "the full charged amount is drained" ) {
                CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 30 );
            }
        }
    }
}


TEST_CASE( "craft_unattended_charged_tools_shared_pool_no_partial_debit",
           "[craft][attention][charge]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    // Enough charges to satisfy one allocation but not both together.
    u.i_add( tool_with_ammo( itype_soldering_iron_portable, 30 ) );
    u.invalidate_crafting_inventory();

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_charged.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::both;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 20;
    alloc.step_count_units = 20;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc, alloc } } );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    REQUIRE_FALSE( ccb::domains::character::craft_consume_passive_step_tools( u, 
                       on_map, calendar::turn + 10_minutes, loc ) );

    u.invalidate_crafting_inventory();
    CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 30 );
    REQUIRE( ccb::domains::items::get_step_tool_allocs( on_map )[1].size() == 2 );
    CHECK( ccb::domains::items::get_step_tool_allocs( on_map )[1][0].consumed_buckets == 0 );
    CHECK( ccb::domains::items::get_step_tool_allocs( on_map )[1][1].consumed_buckets == 0 );
}


TEST_CASE( "craft_unattended_charged_tool_completion_pauses_on_partial_charges",
           "[craft][attention][charge]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    // 25 charges clears the start-only gate for a 40-charge step but cannot
    // cover the full completion debit.
    u.i_add( tool_with_ammo( itype_soldering_iron_portable, 25 ) );
    u.invalidate_crafting_inventory();

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_charged_big.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::both;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 40;
    alloc.step_count_units = 40;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                               calendar::turn + 10_minutes, loc );

    REQUIRE( loc.get_item() != nullptr );
    CHECK( ccb::domains::items::get_current_step( on_map ) == 1 );
    CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::turn + 10_minutes );
    CHECK( ccb::domains::items::get_saved_ready_at( on_map ) == calendar::turn + 10_minutes );
}


TEST_CASE( "craft_unattended_charged_tool_overdue_load_pauses_when_drained",
           "[craft][attention][charge][overdue]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    // No charged tool present anywhere.

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_charged.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::both;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 20;
    alloc.step_count_units = 20;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    craft_resolve_overdue_passive( on_map, calendar::turn + 20_minutes, loc );

    REQUIRE( loc.get_item() != nullptr );
    CHECK( ccb::domains::items::get_current_step( on_map ) == 1 );
    CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
}


TEST_CASE( "craft_unattended_noncharged_tool_offset_crafter_uses_map_source",
           "[craft][attention][charge]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms craft_pos( 75, 75, 0 );
    u.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_charged.obj(), 1, ingredient );
    item &on_map = here.add_item( craft_pos, placed );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::map;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = -1;
    alloc.step_count_units = 0;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( craft_pos ) ), &on_map );

    GIVEN( "the non-charged tool sits on the map at the craft" ) {
        here.add_item( craft_pos, item( itype_soldering_iron_portable, calendar::turn ) );

        THEN( "the step trues up without pausing" ) {
            CHECK( ccb::domains::character::craft_consume_passive_step_tools( u,  on_map, calendar::turn + 10_minutes, loc ) );
            CHECK( ccb::domains::items::get_step_tool_allocs( on_map )[1][0].consumed_buckets == 20 );
        }
    }

    GIVEN( "the non-charged tool is absent from the craft and the crafter" ) {
        THEN( "the step consume fails instead of running free" ) {
            CHECK_FALSE( ccb::domains::character::craft_consume_passive_step_tools( u, 
                             on_map, calendar::turn + 10_minutes, loc ) );
        }
    }

    GIVEN( "the tool is removed after its last bucket but before completion" ) {
        item &tool = here.add_item( craft_pos, item( itype_soldering_iron_portable, calendar::turn ) );
        // A near-end tick reaches bucket 20 while the tool is still present.
        REQUIRE( ccb::domains::character::craft_consume_passive_step_tools( u, 
                     on_map, calendar::turn + 9_minutes + 30_seconds, loc ) );
        REQUIRE( ccb::domains::items::get_step_tool_allocs( on_map )[1][0].consumed_buckets == 20 );

        WHEN( "the tool is gone at the completion true-up" ) {
            here.i_rem( craft_pos, &tool );
            ccb::domains::items::set_tools_to_continue( on_map,  true );

            THEN( "the verifier fails and clears tools_to_continue" ) {
                CHECK_FALSE( ccb::domains::character::verify_step_tools( u,  on_map, 1, craft_pos, pickup_range,
                                                  /*pin_to_map=*/true ) );
                CHECK_FALSE( ccb::domains::items::has_tools_to_continue( on_map ) );
            }
        }
    }

    GIVEN( "ready dispatch fires with the non-charged tool missing" ) {
        ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );
        ccb::domains::items::set_tools_to_continue( on_map,  true );
        std::vector<std::vector<step_tool_alloc>> drift_allocs = ccb::domains::items::get_step_tool_allocs( on_map );
        drift_allocs[1][0].consumed_buckets = 20;
        ccb::domains::items::set_step_tool_allocs( on_map,  drift_allocs );

        WHEN( "craft_actualize_scheduled runs the ready_check handler" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                                       calendar::turn + 10_minutes, loc );

            THEN( "the step pauses without closing and tools_to_continue clears" ) {
                REQUIRE( loc.get_item() != nullptr );
                CHECK( ccb::domains::items::get_current_step( on_map ) == 1 );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::turn + 10_minutes );
                CHECK_FALSE( ccb::domains::items::has_tools_to_continue( on_map ) );
            }
        }
    }
}


TEST_CASE( "craft_resolve_overdue_passive_chains_preserve_wall_time",
           "[craft][attention][resume][overdue]" )
{
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_consecutive_unattended.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );

    // Position at the first unattended step (Cure A, idx 1) with passive
    // state stamped manually.  Step 2 (Cure B) is also unattended; step 3
    // (Finish) is active.
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    std::vector<attention_plan> plans( 4 );
    ccb::domains::items::set_step_plans( on_map,  plans );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    SECTION( "now past both passive deadlines: chain advances to active step" ) {
        // step 1 ends at turn+10m, step 2 chained at turn+10m ends at turn+20m.
        // Now at turn+25m: both overdue, both should drain.
        craft_resolve_overdue_passive( on_map, calendar::turn + 25_minutes, loc );

        CHECK( ccb::domains::items::get_current_step( on_map ) == 3 );
        CHECK( ccb::domains::items::get_passive_started_at( on_map ) == calendar::before_time_starts );
    }

    SECTION( "now past first deadline only: chain stops at second step alive" ) {
        // step 1 ends at turn+10m, step 2 chained at turn+10m ends at turn+20m.
        // Now at turn+15m: step 2 is mid-flight, not overdue.
        craft_resolve_overdue_passive( on_map, calendar::turn + 15_minutes, loc );

        CHECK( ccb::domains::items::get_current_step( on_map ) == 2 );
        CHECK( ccb::domains::items::get_passive_started_at( on_map ) == calendar::turn + 10_minutes );
        CHECK( ccb::domains::items::get_ready_at( on_map ) == calendar::turn + 20_minutes );
    }
}


TEST_CASE( "chained_unattended_step_stays_live_without_resolvable_crafter",
           "[craft][attention][overdue][chain]" )
{
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_consecutive_unattended.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );

    // Cure A (idx 1) in flight with Cure B (idx 2) unattended behind it, so
    // closing Cure A has to chain into another passive step.
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_passive_start_counter( on_map,  2500000 );
    ccb::domains::items::set_passive_end_counter( on_map,  5000000 );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 4 ) );
    // Crafter cannot be looked up: an NPC that left the bubble, or a craft
    // that never got a crafter stamped onto it.
    ccb::domains::items::set_crafter_id( on_map,  character_id() );
    REQUIRE_FALSE( ccb::domains::items::get_crafter_id( on_map ).is_valid() );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "an overdue unattended step whose crafter cannot be resolved" ) {
        WHEN( "the ready dispatch runs" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                                       calendar::turn + 10_minutes, loc );
            REQUIRE( loc.get_item() != nullptr );

            THEN( "the craft still carries a completion deadline" ) {
                CAPTURE( ccb::domains::items::get_current_step( on_map ) );
                CHECK( ccb::domains::items::get_ready_at( on_map ) != calendar::before_time_starts );
            }

            // Equal bounds switch the tname projection off, which pins the
            // displayed percentage to the step that just closed.
            THEN( "progress bounds still span a range" ) {
                CAPTURE( ccb::domains::items::get_current_step( on_map ) );
                CAPTURE( ccb::domains::items::get_passive_start_counter( on_map ) );
                CAPTURE( ccb::domains::items::get_passive_end_counter( on_map ) );
                CHECK( ccb::domains::items::get_passive_end_counter( on_map ) >
                       ccb::domains::items::get_passive_start_counter( on_map ) );
            }

            THEN( "waiting out the remaining passive time reaches the active step" ) {
                craft_resolve_overdue_passive( on_map, calendar::turn + 3_hours, loc );
                REQUIRE( loc.get_item() != nullptr );
                CHECK( ccb::domains::items::get_current_step( on_map ) == 3 );
            }
        }
    }
}


TEST_CASE( "chained_unattended_step_holds_for_absent_npc_crafter",
           "[craft][attention][overdue][chain]" )
{
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_consecutive_unattended.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );

    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_passive_start_counter( on_map,  2500000 );
    ccb::domains::items::set_passive_end_counter( on_map,  5000000 );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 4 ) );
    // A recorded crafter who is not the avatar and is not a loaded NPC: an
    // NPC that walked out of the reality bubble mid-craft.
    const character_id absent_npc( u.getID().get_value() + 1000 );
    ccb::domains::items::set_crafter_id( on_map,  absent_npc );
    REQUIRE( ccb::domains::items::get_crafter_id( on_map ).is_valid() );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "an overdue unattended step whose crafter is an absent NPC" ) {
        WHEN( "the ready dispatch runs" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                                       calendar::turn + 10_minutes, loc );
            REQUIRE( loc.get_item() != nullptr );

            THEN( "the step is held rather than advanced" ) {
                CHECK( ccb::domains::items::get_current_step( on_map ) == 1 );
            }

            THEN( "a retry deadline keeps the craft reachable" ) {
                CHECK( ccb::domains::items::get_ready_at( on_map ) == calendar::turn + 11_minutes );
            }
        }
    }
}


TEST_CASE( "craft_actualize_ready_fail_at_precedes_ready",
           "[craft][attention][overdue][fail]" )
{
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_timeout_recipe.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );

    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_fail_at( on_map,  calendar::turn + 25_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    std::vector<attention_plan> plans( 2 );
    ccb::domains::items::set_step_plans( on_map,  plans );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    craft_resolve_overdue_passive( on_map, calendar::turn + 30_minutes, loc );

    CHECK( loc.get_item() == nullptr );
}


TEST_CASE( "craft_stamp_passive_entry_batch_scales_fail_at",
           "[craft][attention][fail][batch]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    const recipe &rec = recipe_cudgel_test_timeout_recipe.obj();

    // Single unit: ready_at and fail_at match the per-unit values.
    SECTION( "batch of one is unchanged" ) {
        item ingredient( itype_2x4, calendar::turn );
        item placed( &rec, 1, ingredient );
        item &on_map = here.add_item( origin, placed );
        REQUIRE( on_map.is_craft() );
        REQUIRE( ccb::domains::items::get_making_batch_size( on_map ) == 1 );
        ccb::domains::items::set_current_step( on_map,  1 );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

        // Cure: time 10m -> ready; max_time 20m + grace 5m -> fail 25m.
        CHECK( ccb::domains::items::get_ready_at( on_map ) == calendar::turn + 10_minutes );
        CHECK( ccb::domains::items::get_fail_at( on_map ) == calendar::turn + 25_minutes );
    }

    // Batch of eight (no batch_time_factors -> none -> x8):
    //   ready_at = entry + 10m*8 = 80m
    //   fail_at  = entry + (20m + 5m)*8 = 200m
    SECTION( "batch of eight scales both deadlines, fail stays after ready" ) {
        const int batch = 8;
        item ingredient( itype_2x4, calendar::turn );
        item placed( &rec, batch, ingredient );
        item &on_map = here.add_item( origin, placed );
        REQUIRE( on_map.is_craft() );
        REQUIRE( ccb::domains::items::get_making_batch_size( on_map ) == batch );
        ccb::domains::items::set_current_step( on_map,  1 );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

        CHECK( ccb::domains::items::get_ready_at( on_map ) == calendar::turn + 80_minutes );
        CHECK( ccb::domains::items::get_fail_at( on_map ) == calendar::turn + 200_minutes );
        // Ruin deadline must stay strictly after completion.
        CHECK( ccb::domains::items::get_fail_at( on_map ) > ccb::domains::items::get_ready_at( on_map ) );
    }
}


TEST_CASE( "craft_batch_completes_instead_of_vanishing",
           "[craft][attention][fail][batch]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    const recipe &rec = recipe_cudgel_test_timeout_recipe.obj();
    const int batch = 8;
    item ingredient( itype_2x4, calendar::turn );
    item placed( &rec, batch, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
    craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
    get_item_wakeups().rebuild_for_item( loc );

    // Past the batch-scaled ready_at (80m) but well before the scaled fail_at
    // (280m): the step finalizes and spawns the result rather than being
    // destroyed by a ruin deadline that elapsed before completion.
    craft_resolve_overdue_passive( on_map, calendar::turn + 81_minutes, loc );

    bool found_cudgel = false;
    for( const item &it : here.i_at( origin ) ) {
        if( it.typeId() == itype_cudgel ) {
            found_cudgel = true;
        }
    }
    CHECK( found_cudgel );
}


TEST_CASE( "craft_terminal_unattended_liquid_parks_for_collection",
           "[craft][attention][liquid]" )
{
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms craft_pos( 60, 60, 0 );
    // Avatar on the craft tile: a liquid step still parks (collection is always
    // explicit, so proximity does not gate it).
    u.setpos( here, craft_pos );

    SECTION( "liquid result parks at full progress instead of finalizing" ) {
        item ingredient( itype_water, calendar::turn );
        item placed( &recipe_water_clean_test_unattended_liquid.obj(), 1, ingredient );
        item &on_map = here.add_item( craft_pos, placed );
        REQUIRE( on_map.is_craft() );

        ccb::domains::items::set_current_step( on_map,  0 );
        ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
        ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        std::vector<attention_plan> plans( 1 );
        ccb::domains::items::set_step_plans( on_map,  plans );

        item_location loc( map_cursor( here, here.get_abs( craft_pos ) ), &on_map );
        get_item_wakeups().rebuild_for_item( loc );
        const int64_t uid = on_map.uid().get_value();

        // Finalizing a liquid here would hit the pour prompt and abort the test
        // (cata_assert( !test_mode ) in uilist); parking is what prevents that.
        craft_resolve_overdue_passive( on_map, calendar::turn + 10_minutes + 1_turns, loc );

        REQUIRE( loc.get_item() != nullptr );
        item *parked = loc.get_item();
        CHECK( parked->is_craft() );
        CHECK( parked->tname().find( "100%" ) != std::string::npos );
        // Parked, so no ready wakeup remains to re-fire.
        CHECK_FALSE( get_item_wakeups().is_scheduled( uid, item_wakeup_kind::ready_check ) );
    }

    SECTION( "solid result still finalizes when overdue" ) {
        item ingredient( itype_2x4, calendar::turn );
        item placed( &recipe_cudgel_test_only_unattended.obj(), 1, ingredient );
        item &on_map = here.add_item( craft_pos, placed );
        REQUIRE( on_map.is_craft() );

        ccb::domains::items::set_current_step( on_map,  0 );
        ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
        ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        std::vector<attention_plan> plans( 1 );
        ccb::domains::items::set_step_plans( on_map,  plans );

        item_location loc( map_cursor( here, here.get_abs( craft_pos ) ), &on_map );

        craft_resolve_overdue_passive( on_map, calendar::turn + 10_minutes + 1_turns, loc );

        // Non-liquid result finalizes normally; the parking gate is liquid-only.
        CHECK( loc.get_item() == nullptr );
    }
}


TEST_CASE( "craft_stamp_passive_entry_carries_step_progress_fraction",
           "[craft][attention][migration]" )
{
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );

    ccb::domains::items::set_current_step( on_map,  1 );
    std::vector<attention_plan> plans( 2 );
    ccb::domains::items::set_step_plans( on_map,  plans );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    SECTION( "no prior progress: fresh full-duration stamp" ) {
        ccb::domains::items::set_step_progress( on_map,  0.0 );
        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
        CHECK( ccb::domains::items::get_passive_started_at( on_map ) == calendar::turn );
        CHECK( ccb::domains::items::get_ready_at( on_map ) > calendar::turn );
    }

    SECTION( "half-step prior progress: passive entry back-dated half-step" ) {
        const recipe &rec = recipe_cudgel_test_unattended_simple.obj();
        const crafting_cost_context ctx = crafting_cost_context::for_recipe( u, rec );
        const double active_budget = rec.step_budget_moves(
                                         u, 1, ccb::domains::items::get_making_batch_size( on_map ), ctx );
        REQUIRE( active_budget > 0.0 );
        ccb::domains::items::set_step_progress( on_map,  active_budget * 0.5 );

        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

        // Entry back-dated; full passive duration preserved.
        CHECK( ccb::domains::items::get_passive_started_at( on_map ) < calendar::turn );
        const time_duration step_dur = ccb::domains::items::get_ready_at( on_map ) -
                                       ccb::domains::items::get_passive_started_at( on_map );
        const time_duration elapsed = calendar::turn -
                                      ccb::domains::items::get_passive_started_at( on_map );
        CHECK( elapsed > 0_seconds );
        CHECK( elapsed < step_dur );
    }

    SECTION( "step_progress at or beyond budget: clamped to full step elapsed" ) {
        const recipe &rec = recipe_cudgel_test_unattended_simple.obj();
        const crafting_cost_context ctx = crafting_cost_context::for_recipe( u, rec );
        const double active_budget = rec.step_budget_moves(
                                         u, 1, ccb::domains::items::get_making_batch_size( on_map ), ctx );
        REQUIRE( active_budget > 0.0 );
        ccb::domains::items::set_step_progress( on_map,  active_budget * 2.0 );

        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

        // Fraction clamps at 1.0; ready_at lands at now.
        CHECK( ccb::domains::items::get_ready_at( on_map ) == calendar::turn );
    }
}


TEST_CASE( "craft_tname_freezes_projection_during_env_pause",
           "[craft][attention][display]" )
{
    item ingredient( itype_2x4, calendar::turn );
    item built( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );

    const time_point t0 = calendar::turn;
    built.item_counter = 0;
    ccb::domains::items::set_passive_start_counter( built,  1000000 );
    ccb::domains::items::set_passive_end_counter( built,  9000000 );

    // Entered 5m ago, paused 2m ago.  Elapsed clamps to 3m of 10m = 30%
    // of the 1M..9M window -> 3.4M -> 34%.
    ccb::domains::items::set_passive_started_at( built,  t0 - 5_minutes );
    ccb::domains::items::set_pause_started_at( built,  t0 - 2_minutes );
    ccb::domains::items::set_ready_at( built,  t0 + 1_minutes );
    ccb::domains::items::set_saved_ready_at( built,  t0 + 5_minutes );

    const std::string name = built.tname();
    CHECK( name.find( "34%" ) != std::string::npos );
}


TEST_CASE( "craft_terminal_removal_cancels_pending_wakeups",
           "[craft][attention][wakeup]" )
{
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_timeout_recipe.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );

    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_fail_at( on_map,  calendar::turn + 25_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    std::vector<attention_plan> plans( 2 );
    plans[1].choice = step_choice::set_timer;
    plans[1].alarm_offset = 5_minutes;
    ccb::domains::items::set_step_plans( on_map,  plans );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
    ccb::domains::items::set_alarm_at( on_map,  calendar::turn + 5_minutes );
    get_item_wakeups().rebuild_for_item( loc );
    const int64_t uid = on_map.uid().get_value();
    REQUIRE( get_item_wakeups().is_scheduled( uid, item_wakeup_kind::ready_check ) );
    REQUIRE( get_item_wakeups().is_scheduled( uid, item_wakeup_kind::fail_check ) );
    REQUIRE( get_item_wakeups().is_scheduled( uid, item_wakeup_kind::alarm ) );

    craft_resolve_overdue_passive( on_map, calendar::turn + 30_minutes, loc );

    REQUIRE( loc.get_item() == nullptr );
    CHECK_FALSE( get_item_wakeups().is_scheduled( uid, item_wakeup_kind::ready_check ) );
    CHECK_FALSE( get_item_wakeups().is_scheduled( uid, item_wakeup_kind::fail_check ) );
    CHECK_FALSE( get_item_wakeups().is_scheduled( uid, item_wakeup_kind::alarm ) );
}


TEST_CASE( "craft_env_unpause_alarm_clears_when_already_due",
           "[craft][attention][resume][alarm]" )
{
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );

    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    std::vector<attention_plan> plans( 2 );
    plans[1].choice = step_choice::set_timer;
    plans[1].alarm_offset = 5_minutes;
    ccb::domains::items::set_step_plans( on_map,  plans );

    // saved_alarm_at < pause_started_at: slid alarm_at lands in the past
    // after restore; must fire inline.
    const time_point t0 = calendar::turn;
    ccb::domains::items::set_passive_started_at( on_map,  t0 );
    ccb::domains::items::set_ready_at( on_map,  t0 + 1_minutes );
    ccb::domains::items::set_saved_ready_at( on_map,  t0 + 30_minutes );
    ccb::domains::items::set_pause_started_at( on_map,  t0 + 5_minutes );
    ccb::domains::items::set_saved_alarm_at( on_map,  t0 + 2_minutes );
    ccb::domains::items::set_alarm_at( on_map,  calendar::before_time_starts );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                               t0 + 10_minutes, loc );

    CHECK( ccb::domains::items::get_alarm_at( on_map ) == calendar::before_time_starts );
    CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
}


TEST_CASE( "craft_stamp_keeps_max_time_as_entry_deadline",
           "[craft][attention][overdue][fail]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    // Cure step: time 10m, max_time 20m, grace_period 5m, unattended.
    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_timeout_recipe.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
    craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

    // max_time is a hard deadline measured from entry.  Batch scaling and the
    // ready_at clamp prevent a large batch from expiring before completion.
    REQUIRE( ccb::domains::items::get_passive_started_at( on_map ) == calendar::turn );
    CHECK( ccb::domains::items::get_fail_at( on_map ) == calendar::turn + 20_minutes + 5_minutes );
    CHECK( ccb::domains::items::get_fail_at( on_map ) > ccb::domains::items::get_ready_at( on_map ) );
}



TEST_CASE( "craft_stamp_arms_env_check_when_step_has_env_requirements",
           "[craft][attention][env_check]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    u.i_add( item( itype_microwave, calendar::turn ) );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_with_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
    craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

    // Step has OVEN quality requirement -> env_check_at armed at now+1min,
    // clamped under ready_at.
    REQUIRE( ccb::domains::items::get_passive_started_at( on_map ) == calendar::turn );
    CHECK( ccb::domains::items::get_env_check_at( on_map ) != calendar::before_time_starts );
    CHECK( ccb::domains::items::get_env_check_at( on_map ) <= ccb::domains::items::get_ready_at( on_map ) );
    CHECK( get_item_wakeups().is_scheduled( on_map.uid().get_value(),
                                            item_wakeup_kind::env_check ) );
}


TEST_CASE( "craft_stamp_arms_env_check_for_a_grounded_step_with_no_env_requirements",
           "[craft][attention][env_check]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
    craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

    REQUIRE( ccb::domains::items::get_passive_started_at( on_map ) == calendar::turn );
    // A grounded step holds a craft-site lock even with nothing to bind, and the lock
    // needs a poll to refresh it before the lease expires.
    CHECK( ccb::domains::items::get_reserved_tile( on_map ) == here.get_abs( origin ) );
    CHECK( ccb::domains::items::get_env_check_at( on_map ) != calendar::before_time_starts );
    CHECK( get_item_wakeups().is_scheduled( on_map.uid().get_value(),
                                            item_wakeup_kind::env_check ) );
}

TEST_CASE( "craft_stamp_arms_env_check_and_debits_entry_for_charged_alloc",
           "[craft][attention][charge][env_check]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    u.i_add( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
    u.invalidate_crafting_inventory();

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    // A charged (root-derived) allocation on a step with no step-level env
    // requirements still needs metering.
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::both;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 20;
    alloc.step_count_units = 20;
    alloc.root_derived = true;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
    craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

    REQUIRE( ccb::domains::items::get_passive_started_at( on_map ) == calendar::turn );
    CHECK( ccb::domains::items::get_env_check_at( on_map ) != calendar::before_time_starts );
    CHECK( get_item_wakeups().is_scheduled( on_map.uid().get_value(),
                                            item_wakeup_kind::env_check ) );
    u.invalidate_crafting_inventory();
    CHECK( ccb::domains::items::get_step_tool_allocs( on_map )[1][0].consumed_buckets >= 1 );
    CHECK( get_remaining_charges( itype_soldering_iron_portable ) < 50 );
}


TEST_CASE( "craft_env_check_rearms_for_charged_only_step",
           "[craft][attention][charge][env_check]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    u.i_add( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
    u.invalidate_crafting_inventory();

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_passive_started_at( on_map,  calendar::turn );
    ccb::domains::items::set_ready_at( on_map,  calendar::turn + 10_minutes );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::both;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 20;
    alloc.step_count_units = 20;
    alloc.root_derived = true;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    // A mid-step env tick on a step with only a charged allocation (no
    // step-level env requirement) must keep polling so the drain continues.
    craft_actualize_scheduled( on_map, item_wakeup_kind::env_check,
                               calendar::turn + 5_minutes, loc );
    u.invalidate_crafting_inventory();

    CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
    CHECK( ccb::domains::items::get_env_check_at( on_map ) != calendar::before_time_starts );
    CHECK( get_item_wakeups().is_scheduled( on_map.uid().get_value(),
                                            item_wakeup_kind::env_check ) );
}


TEST_CASE( "craft_env_check_restore_rearms_for_charged_only_step",
           "[craft][attention][charge][env_check]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    u.i_add( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
    u.invalidate_crafting_inventory();

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::both;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = 20;
    alloc.step_count_units = 20;
    alloc.root_derived = true;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );

    // Installed pause state, as if a prior shortfall paused the step.
    const time_point t0 = calendar::turn;
    ccb::domains::items::set_passive_started_at( on_map,  t0 - 2_minutes );
    ccb::domains::items::set_ready_at( on_map,  t0 + 1_minutes );
    ccb::domains::items::set_saved_ready_at( on_map,  t0 + 8_minutes );
    ccb::domains::items::set_pause_started_at( on_map,  t0 - 1_minutes );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    // Restoring from pause on a charged-only step must keep polling.
    craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0, loc );

    CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
    CHECK( ccb::domains::items::get_env_check_at( on_map ) != calendar::before_time_starts );
    CHECK( get_item_wakeups().is_scheduled( on_map.uid().get_value(),
                                            item_wakeup_kind::env_check ) );
}


TEST_CASE( "craft_env_check_dispatch_pauses_when_quality_missing",
           "[craft][attention][env_check]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    // No OVEN quality present: the quality gate fails and the step pauses.

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_with_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    const time_point t0 = calendar::turn;
    ccb::domains::items::set_passive_started_at( on_map,  t0 );
    ccb::domains::items::set_ready_at( on_map,  t0 + 10_minutes );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    const time_point fire_time = t0 + 1_minutes;
    craft_actualize_scheduled( on_map, item_wakeup_kind::env_check,
                               fire_time, loc );

    CHECK( ccb::domains::items::get_pause_started_at( on_map ) == fire_time );
    CHECK( ccb::domains::items::get_saved_ready_at( on_map ) == t0 + 10_minutes );
    CHECK( ccb::domains::items::get_ready_at( on_map ) == fire_time + 1_minutes );
    CHECK( ccb::domains::items::get_env_check_at( on_map ) == calendar::before_time_starts );
}


TEST_CASE( "unattended_craft_missing_fire_warns_only_when_first_paused",
           "[craft][attention][env_check][regression]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms craft_pos( 75, 75, 0 );
    u.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_simple.obj(), 1, ingredient );
    item &on_map = here.add_item( craft_pos, placed );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );
    const time_point start = calendar::turn;
    ccb::domains::items::set_passive_started_at( on_map,  start );
    ccb::domains::items::set_ready_at( on_map,  start + 1_minutes );

    step_tool_alloc fire;
    fire.sel.use_from = usage_from::map;
    fire.sel.comp.type = itype_fire;
    fire.sel.comp.count = -1;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { fire } } );
    item_location loc( map_cursor( here, here.get_abs( craft_pos ) ), &on_map );

    Messages::clear_messages();
    const auto warning_count = []() {
        const auto messages = Messages::recent_messages( 32 );
        return std::count_if( messages.begin(), messages.end(),
        []( const std::pair<std::string, std::string> &msg ) {
            return msg.second.find( "continue crafting" ) != std::string::npos ||
                   msg.second.find( "The tools in reach cannot cover every part" ) != std::string::npos;
        } );
    };
    craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                               start + 1_minutes, loc );
    REQUIRE( ccb::domains::items::get_pause_started_at( on_map ) == start + 1_minutes );
    const auto first_warning_count = warning_count();
    REQUIRE( first_warning_count == 1 );

    // The paused craft keeps polling at its original location while the
    // player works elsewhere; another poll must not repeat the same warning.
    craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                               start + 2_minutes, loc );
    CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
    CHECK( warning_count() == first_warning_count );

    REQUIRE( here.add_field( craft_pos, fd_fire, 1 ) );
    craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                               start + 3_minutes, loc );
    CHECK( warning_count() == first_warning_count );
    if( item *remaining = loc.get_item() ) {
        CHECK( ccb::domains::items::get_pause_started_at( *(remaining) ) == calendar::before_time_starts );
    }
    Messages::clear_messages();
}


TEST_CASE( "craft_env_check_dispatch_restores_when_quality_returns",
           "[craft][attention][env_check]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_with_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    // Manually install a pause state, then satisfy env and dispatch env_check.
    const time_point t0 = calendar::turn;
    ccb::domains::items::set_passive_started_at( on_map,  t0 - 2_minutes );
    ccb::domains::items::set_ready_at( on_map,  t0 + 1_minutes ); // pause polling cursor
    ccb::domains::items::set_saved_ready_at( on_map,  t0 + 8_minutes );
    ccb::domains::items::set_pause_started_at( on_map,  t0 - 1_minutes );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    // Restore environment.
    u.i_add( item( itype_microwave, calendar::turn ) );
    craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0, loc );

    CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
    CHECK( ccb::domains::items::get_ready_at( on_map ) == t0 + 8_minutes + 1_minutes );
    CHECK( ccb::domains::items::get_saved_ready_at( on_map ) == calendar::before_time_starts );
    CHECK( ccb::domains::items::get_env_check_at( on_map ) != calendar::before_time_starts );
    CHECK( ccb::domains::items::get_env_check_at( on_map ) <= ccb::domains::items::get_ready_at( on_map ) );
}


TEST_CASE( "craft_env_check_dispatch_clamps_cursor_under_ready_at",
           "[craft][attention][env_check]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    u.i_add( item( itype_microwave, calendar::turn ) );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_with_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    // Short remaining: ready_at is 30s away.  Cursor must clamp to ready_at,
    // not now+1min which would poll past completion.
    const time_point t0 = calendar::turn;
    ccb::domains::items::set_passive_started_at( on_map,  t0 - 9_minutes - 30_seconds );
    ccb::domains::items::set_ready_at( on_map,  t0 + 30_seconds );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
    craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0, loc );

    CHECK( ccb::domains::items::get_env_check_at( on_map ) == t0 + 30_seconds );
}


TEST_CASE( "craft_actualize_ready_via_helper_still_pauses_on_env_loss",
           "[craft][attention][env_check][regression]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_with_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    const time_point t0 = calendar::turn;
    ccb::domains::items::set_passive_started_at( on_map,  t0 );
    ccb::domains::items::set_ready_at( on_map,  t0 + 10_minutes );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    // ready_check at ready_at with no OVEN tool must pause the craft.
    craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                               t0 + 10_minutes, loc );

    CHECK( ccb::domains::items::get_pause_started_at( on_map ) == t0 + 10_minutes );
    CHECK( ccb::domains::items::get_saved_ready_at( on_map ) == t0 + 10_minutes );
    CHECK( ccb::domains::items::get_ready_at( on_map ) == t0 + 11_minutes );
    CHECK( ccb::domains::items::get_env_check_at( on_map ) == calendar::before_time_starts );
}


TEST_CASE( "craft_activity_do_wait_env_check_fires_when_cursor_due",
           "[craft][attention][env_check][actor]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    // No OVEN: the do_wait env_check must trip a pause -- but only when the
    // env_check_at cursor is due, not every single turn (the per-turn rebuild
    // caused severe stutter; the fast-path now honors the 1-minute cursor).

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_with_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    std::vector<attention_plan> plans( 2 );
    plans[1].choice = step_choice::do_wait;
    ccb::domains::items::set_step_plans( on_map,  plans );

    const time_point t0 = calendar::turn;
    ccb::domains::items::set_passive_started_at( on_map,  t0 );
    ccb::domains::items::set_ready_at( on_map,  t0 + 10_minutes );

    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
    REQUIRE( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );

    craft_activity_actor craft_actor( loc, /*is_long=*/false );
    u.mind().activity = player_activity( craft_actor );
    u.mind().activity.targets.push_back( loc );

    SECTION( "cursor not yet due: env_check is throttled, no pause this turn" ) {
        // Cursor armed one minute out (as craft_stamp_passive_entry would).
        ccb::domains::items::set_env_check_at( on_map,  t0 + 1_minutes );
        u.mind().activity.do_turn( u );
        CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
    }

    SECTION( "cursor due: env_check fires and pauses on the missing quality" ) {
        // Cursor due now -> the throttled fast-path runs the env check.
        ccb::domains::items::set_env_check_at( on_map,  t0 );
        u.mind().activity.do_turn( u );
        CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
        CHECK( ccb::domains::items::get_saved_ready_at( on_map ) == t0 + 10_minutes );
    }
}


TEST_CASE( "reconcile_walks_avatar_inventory_for_env_check",
           "[craft][attention][env_check][reconcile]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    u.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );

    item ingredient( itype_2x4, calendar::turn );
    item carried( &recipe_cudgel_test_unattended_with_qual.obj(), 1, ingredient );
    ccb::domains::items::set_current_step( carried,  1 );
    ccb::domains::items::set_crafter_id( carried,  u.getID() );
    ccb::domains::items::set_step_plans( carried,  std::vector<attention_plan>( 2 ) );

    const time_point t0 = calendar::turn;
    ccb::domains::items::set_passive_started_at( carried,  t0 );
    ccb::domains::items::set_ready_at( carried,  t0 + 10_minutes );
    ccb::domains::items::set_env_check_at( carried,  t0 + 1_minutes );

    item_location placed = u.i_add( carried );
    REQUIRE( placed );
    REQUIRE( placed->is_craft() );
    const int64_t uid = placed->uid().get_value();

    // Clear any schedule that i_add may have triggered, then exercise the
    // same iteration map::reconcile_loaded_items uses for character inventory
    // (Character::all_items_loc() + rebuild_for_item per location).
    get_item_wakeups().cancel_all( uid );
    REQUIRE_FALSE( get_item_wakeups().is_scheduled( uid, item_wakeup_kind::env_check ) );

    for( item_location &loc : u.all_items_loc() ) {
        if( loc && loc.get_item() != nullptr ) {
            get_item_wakeups().rebuild_for_item( loc );
        }
    }

    CHECK( get_item_wakeups().is_scheduled( uid, item_wakeup_kind::env_check ) );
    CHECK( get_item_wakeups().is_scheduled( uid, item_wakeup_kind::ready_check ) );
}


TEST_CASE( "compute_inflight_alarm_choices_for_resume_timer_modal",
           "[craft][attention][modal]" )
{
    const time_point started = calendar::turn_zero;

    GIVEN( "a 10-minute step with ready_at at started+10min" ) {
        const time_point ready = started + 10_minutes;

        WHEN( "8 minutes have passed (2 minutes remaining)" ) {
            const inflight_alarm_choices c = compute_inflight_alarm_choices(
                                                 started, ready, started + 8_minutes );
            THEN( "finish is offered but five-before is disabled" ) {
                CHECK( c.remaining == 2_minutes );
                CHECK( c.finish_enabled );
                CHECK_FALSE( c.five_before_enabled );
            }
            THEN( "finish offset resolves to ready_at when added to step start" ) {
                REQUIRE( c.finish_offset.has_value() );
                CHECK( started + *c.finish_offset == ready );
                CHECK_FALSE( c.five_before_offset.has_value() );
            }
        }

        WHEN( "3 minutes have passed (7 minutes remaining)" ) {
            const inflight_alarm_choices c = compute_inflight_alarm_choices(
                                                 started, ready, started + 3_minutes );
            THEN( "both finish and five-before choices are enabled" ) {
                CHECK( c.remaining == 7_minutes );
                CHECK( c.finish_enabled );
                CHECK( c.five_before_enabled );
            }
            THEN( "both offsets are step-start-anchored and resolve to ready_at and ready_at - 5min" ) {
                REQUIRE( c.finish_offset.has_value() );
                REQUIRE( c.five_before_offset.has_value() );
                CHECK( started + *c.finish_offset == ready );
                CHECK( started + *c.five_before_offset == ready - 5_minutes );
            }
        }

        WHEN( "12 minutes have passed (step is overdue)" ) {
            const inflight_alarm_choices c = compute_inflight_alarm_choices(
                                                 started, ready, started + 12_minutes );
            THEN( "no timer choices are offered" ) {
                CHECK( c.remaining == -2_minutes );
                CHECK_FALSE( c.finish_enabled );
                CHECK_FALSE( c.five_before_enabled );
                CHECK_FALSE( c.finish_offset.has_value() );
                CHECK_FALSE( c.five_before_offset.has_value() );
            }
        }
    }

    GIVEN( "a paused step whose live_ready_at has been slid forward" ) {
        // live_ready_at = passive_started_at + slid duration via env pause.
        const time_point ready = started + 15_minutes;

        WHEN( "evaluated 6 minutes after step start" ) {
            const inflight_alarm_choices c = compute_inflight_alarm_choices(
                                                 started, ready, started + 6_minutes );
            THEN( "finish offset stays step-start-anchored, not slid-ready-anchored" ) {
                REQUIRE( c.finish_offset.has_value() );
                CHECK( *c.finish_offset == 15_minutes );
                CHECK( started + *c.finish_offset == ready );
            }
        }
    }

    GIVEN( "a step env-paused at minute 4 of an originally 10-minute deadline" ) {
        const time_point saved_ready_at = started + 10_minutes;
        const time_point pause_started = started + 4_minutes;

        WHEN( "helper is called with eval_now = pause_started" ) {
            const inflight_alarm_choices c = compute_inflight_alarm_choices(
                                                 started, saved_ready_at, pause_started );
            THEN( "remaining reflects the time left at the moment of pause" ) {
                CHECK( c.remaining == 6_minutes );
                CHECK( c.finish_enabled );
                CHECK( c.five_before_enabled );
            }
            THEN( "offsets stay step-start-anchored against saved_ready_at" ) {
                REQUIRE( c.finish_offset.has_value() );
                REQUIRE( c.five_before_offset.has_value() );
                CHECK( started + *c.finish_offset == saved_ready_at );
                CHECK( started + *c.five_before_offset == saved_ready_at - 5_minutes );
            }
        }
    }
}


TEST_CASE( "provider_quality_level_ignores_merely_contained_items",
           "[craft][attention][reservation][quality]" )
{
    clear_avatar();
    clear_map();

    GIVEN( "a qualifying tool inside a backpack" ) {
        item backpack( itype_backpack );
        item tool( itype_test_reserve_tool_a );
        REQUIRE( ccb::domains::items::get_quality( tool,  qual_TEST_RESERVE_A ) >= 1 );
        REQUIRE( backpack.put_in( tool, pocket_type::CONTAINER ).success() );

        THEN( "the backpack is credited with the tool's quality by the recursive accessor" ) {
            CHECK( ccb::domains::items::get_quality( backpack,  qual_TEST_RESERVE_A ) >= 1 );
        }

        THEN( "but it supplies none of that quality in its own right" ) {
            CHECK( provider_quality_level( backpack, qual_TEST_RESERVE_A,
                                           nullptr, true ) < 1 );
        }

        THEN( "the contained tool still supplies it" ) {
            const item &nested = *backpack.all_items_top( pocket_type::CONTAINER ).front();
            CHECK( provider_quality_level( nested, qual_TEST_RESERVE_A,
                                           nullptr, true ) >= 1 );
        }
    }

    GIVEN( "a plain tool" ) {
        item tool( itype_test_reserve_tool_a );

        THEN( "it supplies its own quality" ) {
            CHECK( provider_quality_level( tool, qual_TEST_RESERVE_A, nullptr,
                                           true ) >= 1 );
        }
    }

    GIVEN( "a pot, which carries BOIL" ) {
        item pot( itype_pot );

        THEN( "it supplies BOIL while empty, which is what a boil step binds" ) {
            CHECK( provider_quality_level( pot, qual_BOIL, nullptr, true ) >= 1 );
        }

        WHEN( "it is filled" ) {
            item water( itype_water, calendar::turn, 1 );
            REQUIRE( pot.put_in( water, pocket_type::CONTAINER ).success() );

            THEN( "it no longer supplies BOIL under strict boiling" ) {
                CHECK( provider_quality_level( pot, qual_BOIL, nullptr,
                                               true ) < 1 );
            }
        }
    }
}


TEST_CASE( "requirement_gate_counting_rules",
           "[craft][attention][reservation][enforcement][quality][counting]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    const requirement_data &req =
        recipe_cudgel_test_unattended_two_of_a.obj().steps()[0].requirements;
    REQUIRE( req.get_qualities().size() == 1 );
    REQUIRE( req.get_qualities()[0][0].count == 2 );

    // same itype as both consumed material and quality provider. that's the path
    // check_enough_materials takes, and it counts by a different rule than "amount"
    const requirement_data overlap( {},
    { { quality_requirement( qual_TEST_RESERVE_A, 1, 1 ) } },
    { { item_comp( itype_test_reserve_charge_stack, 1 ) } } );

    // Two providers must outlive the craft, consumed one is a plain tool. The stack cannot
    // stand in for the tool it loses, so this is refused however many charges it holds.
    const requirement_data overlap_two_tool( {},
    { { quality_requirement( qual_TEST_RESERVE_A, 2, 1 ) } },
    { { item_comp( itype_test_reserve_tool_a, 1 ) } } );

    // same demand but consuming a charge. both providers outlive the craft, so the refusal
    // below is the known-conservative boundary, not the intended answer.
    const requirement_data overlap_two_charge( {},
    { { quality_requirement( qual_TEST_RESERVE_A, 2, 1 ) } },
    { { item_comp( itype_test_reserve_charge_stack, 1 ) } } );

    GIVEN( "one qualifying tool inside a container" ) {
        item bag( itype_backpack );
        REQUIRE( bag.put_in( item( itype_test_reserve_tool_a ), pocket_type::CONTAINER ).success() );
        here.add_item( origin, bag );
        u.invalidate_crafting_inventory();
        const temp_crafting_inventory &crafting_inv = u.crafting_inventory();

        THEN( "the container is not credited beside the tool it holds" ) {
            CHECK_FALSE( req.can_make_with_inventory( &u, crafting_inv, return_true<item> ) );
        }

        THEN( "the default metric still counts them both" ) {
            CHECK( crafting_inv.has_quality( qual_TEST_RESERVE_A, 1, 2 ) );
        }
    }

    GIVEN( "one stack of a charge-counted qualifying item" ) {
        item stack( itype_test_reserve_charge_stack );
        stack.charges = 100;
        here.add_item( origin, stack );
        u.invalidate_crafting_inventory();
        const temp_crafting_inventory &crafting_inv = u.crafting_inventory();

        THEN( "the stack is one provider rather than its charge count" ) {
            CHECK_FALSE( req.can_make_with_inventory( &u, crafting_inv, return_true<item> ) );
        }

        // the two rules have to disagree on one fixture: as "amount" of two the stack is
        // one tool, but as material+tool it's two items out of the one stack
        THEN( "the same stack still covers a quality it is also consumed for" ) {
            CHECK( overlap.can_make_with_inventory( &u, crafting_inv, return_true<item> ) );
        }

        THEN( "the default metric still counts its charges" ) {
            CHECK( crafting_inv.has_quality( qual_TEST_RESERVE_A, 1, 2 ) );
        }
    }

    GIVEN( "two loose qualifying tools" ) {
        here.add_item( origin, item( itype_test_reserve_tool_a ) );
        here.add_item( origin, item( itype_test_reserve_tool_a ) );
        u.invalidate_crafting_inventory();
        const temp_crafting_inventory &crafting_inv = u.crafting_inventory();

        THEN( "two genuine providers satisfy the requirement" ) {
            CHECK( req.can_make_with_inventory( &u, crafting_inv, return_true<item> ) );
        }
    }

    GIVEN( "a single charge of a qualifying item" ) {
        item stack( itype_test_reserve_charge_stack );
        stack.charges = 1;
        here.add_item( origin, stack );
        u.invalidate_crafting_inventory();
        const auto &crafting_inv = u.crafting_inventory();

        THEN( "it cannot be both the tool and the material at once" ) {
            CHECK_FALSE( overlap.can_make_with_inventory( &u, crafting_inv, return_true<item> ) );
        }
    }

    GIVEN( "two charges of a qualifying item" ) {
        item stack( itype_test_reserve_charge_stack );
        stack.charges = 2;
        here.add_item( origin, stack );
        u.invalidate_crafting_inventory();
        const auto &crafting_inv = u.crafting_inventory();

        THEN( "one craft spends one charge and swings the other" ) {
            CHECK( overlap.can_make_with_inventory( &u, crafting_inv, return_true<item>, 1 ) );
        }

        // a batch eats its component once per unit, so the spare has to scale with it
        THEN( "a batch of two would spend both, leaving nothing to swing" ) {
            CHECK_FALSE( overlap.can_make_with_inventory( &u, crafting_inv, return_true<item>, 2 ) );
        }
    }

    GIVEN( "a qualifying tool that is consumed, beside a charge stack" ) {
        here.add_item( origin, item( itype_test_reserve_tool_a ) );
        item stack( itype_test_reserve_charge_stack );
        stack.charges = 100;
        here.add_item( origin, stack );
        u.invalidate_crafting_inventory();
        const auto &crafting_inv = u.crafting_inventory();

        THEN( "two providers before the craft" ) {
            CHECK( req.can_make_with_inventory( &u, crafting_inv, return_true<item> ) );
        }

        THEN( "but consuming the tool would leave only one, so two are refused" ) {
            CHECK_FALSE( overlap_two_tool.can_make_with_inventory( &u, crafting_inv,
                    return_true<item> ) );
        }

        // Over-strict, and deliberately left so.  Consuming one charge of a hundred destroys
        // no provider, so both survive the craft.  Counting providers cannot see that, and no
        // shipped requirement asks for more than one.
        THEN( "consuming a charge is refused too, though both providers would survive" ) {
            CHECK_FALSE( overlap_two_charge.can_make_with_inventory( &u, crafting_inv,
                    return_true<item> ) );
        }
    }
}


TEST_CASE( "intrinsic_qualities_count_provider_occurrences",
           "[craft][attention][reservation][binding][intrinsic]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    GIVEN( "a bionic exposing two pseudo items of one quality" ) {
        u.add_bionic( test_bio_reserve_two_pseudo );

        THEN( "each pseudo item is its own occurrence" ) {
            CHECK( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_A, 1, 2 ) );
        }

        THEN( "a third occurrence is not invented" ) {
            CHECK_FALSE( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_A, 1, 3 ) );
        }

    }

    GIVEN( "a bionic whose weapon supplies a quality" ) {
        u.add_bionic( test_bio_reserve_weapon );

        THEN( "it supplies one occurrence while unpowered" ) {
            CHECK( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_B, 1, 1 ) );
        }

        THEN( "the direct and pseudo routes are not counted twice" ) {
            CHECK_FALSE( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_B, 1, 2 ) );
        }

        WHEN( "the bionic is powered" ) {
            bionic &bio = ccb::domains::character::bionic_at_index( u,  ccb::domains::character::get_bionics( u ).size() - 1 );
            bio.powered = true;

            THEN( "the exposed weapon is still the occurrence it already was" ) {
                CHECK( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_B, 1, 1 ) );
                CHECK_FALSE( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_B, 1, 2 ) );
            }
        }
    }

    GIVEN( "a bionic that exposes its pseudo tool only while it is on" ) {
        u.add_bionic( test_bio_reserve_toggled_pseudo );
        bionic &bio = ccb::domains::character::bionic_at_index( u,  ccb::domains::character::get_bionics( u ).size() - 1 );

        WHEN( "the bionic is off" ) {
            REQUIRE_FALSE( bio.powered );

            THEN( "it supplies no occurrence" ) {
                CHECK_FALSE( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_A, 1, 1 ) );
            }
        }

        WHEN( "the bionic is on" ) {
            bio.powered = true;

            THEN( "the pseudo tool counts" ) {
                CHECK( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_A, 1, 1 ) );
            }
        }
    }

    GIVEN( "both digging traits at once" ) {
        u.set_mutation( trait_BURROW );
        u.set_mutation( trait_BURROWLARGE );
        // Of the innate pair only the shovel carries a DIG quality; the pickaxe digs
        // through its use action.  One occurrence is therefore the whole supply.
        THEN( "the innate pair is granted once, not once per trait" ) {
            CHECK( ccb::domains::character::has_intrinsic_quality( u,  qual_DIG, 1, 1 ) );
            CHECK_FALSE( ccb::domains::character::has_intrinsic_quality( u,  qual_DIG, 1, 2 ) );
        }
    }
}
