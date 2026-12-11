#include "craft_attention_test_helpers.h"

using namespace craft_attention_test;


TEST_CASE( "reservation_leaves_the_charged_pool_feasible",
           "[craft][attention][reservation][charges]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_qual_and_charges.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "two charged tools, either of which could supply the quality" ) {
        item &first = here.add_item( origin, item( itype_test_reserve_charged_tool ) );
        item &second = here.add_item( origin, item( itype_test_reserve_charged_tool ) );
        first.ammo_set( itype_battery, 200 );
        second.ammo_set( itype_battery, 200 );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "one is bound and the other is left drainable" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                const int64_t bound = ccb::domains::items::get_reservations( on_map )[0].provider_uid;
                int free_charges = 0;
                for( const item &it : here.i_at( origin ) ) {
                    if( it.typeId() == itype_test_reserve_charged_tool &&
                        it.uid().get_value() != bound ) {
                        free_charges += it.ammo_remaining();
                    }
                }
                CHECK( free_charges >= 50 );
            }
        }
    }
}


TEST_CASE( "reservation_preflight_counts_the_power_a_bound_tool_takes_with_it",
           "[craft][attention][reservation][charges]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_qual_and_charges.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );

    // The recipe names the magazine-fed tool; this draw is of the bionic-powered one,
    // whose charges sit outside the item and vanish along with it.
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::player;
    alloc.sel.comp.type = itype_test_reserve_bionic_powered_tool;
    alloc.sel.comp.count = 50;
    alloc.step_count_units = 50;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    ccb::domains::character::set_max_power_level( u,  units::from_kilojoule( 100 ) );
    u.set_power_level( units::from_kilojoule( 100 ) );

    GIVEN( "one carried tool covering both the quality and the charges" ) {
        REQUIRE( u.i_add( item( itype_test_reserve_bionic_powered_tool ) ) );
        u.invalidate_crafting_inventory();
        REQUIRE( u.charges_of( itype_test_reserve_bionic_powered_tool ) >= 50 );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "nothing is bound, since hiding it would take the power with it" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
                CHECK( u.get_power_level() == units::from_kilojoule( 100 ) );
            }
        }
    }

    GIVEN( "a second identical tool" ) {
        REQUIRE( u.i_add( item( itype_test_reserve_bionic_powered_tool ) ) );
        REQUIRE( u.i_add( item( itype_test_reserve_bionic_powered_tool ) ) );
        u.invalidate_crafting_inventory();

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "one is bound and the other still reaches the shared pool" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }

    GIVEN( "the only tool wielded and impossible to drop" ) {
        step_tool_alloc bolted = alloc;
        bolted.sel.comp.type = itype_test_reserve_bolted_powered_tool;
        ccb::domains::items::set_step_tool_allocs( on_map,  { { bolted } } );
        u.set_wielded_item( item( itype_test_reserve_bolted_powered_tool ) );
        REQUIRE( u.get_wielded_item() );
        REQUIRE( !u.can_drop( *u.get_wielded_item() ).success() );
        u.invalidate_crafting_inventory();
        REQUIRE( u.charges_of( itype_test_reserve_bolted_powered_tool ) >= 50 );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "it is still counted as taking its own power with it" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
                CHECK( u.get_power_level() == units::from_kilojoule( 100 ) );
            }
        }
    }
}


TEST_CASE( "reservation_discovery_admits_providers_beside_a_sealed_craft_tile",
           "[craft][attention][reservation][discovery]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms beside( 61, 60, 0 );
    u.setpos( here, beside );

    item ingredient( itype_water, calendar::turn );
    item placed( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "a pot on an accessible tile and the craft on a sealed one" ) {
        item &pot = here.add_item( beside, item( itype_pot ) );
        const int64_t pot_uid = pot.uid().get_value();
        here.furn_set( origin, furn_f_plant_seed );
        REQUIRE( !ccb::domains::maps::accessible_items( here,  origin ) );
        REQUIRE( ccb::domains::maps::accessible_items( here,  beside ) );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the pot is bound, since accessibility is judged per provider tile" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].provider_uid == pot_uid );
            }
        }
    }
}


TEST_CASE( "reservation_binds_a_fire_with_an_occurrence_slot",
           "[craft][attention][reservation][binding][persist]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_fire_tool.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    ccb::domains::items::set_step_tool_allocs( on_map,  { { fire_presence_alloc() } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "a fire beside the craft" ) {
        here.add_field( tripoint_bub_ms( 61, 60, 0 ), field_fd_fire, 1 );
        REQUIRE( ccb::domains::maps::has_nearby_fire( here,  origin, 1 ) );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the fire is bound as an abstract provider holding a slot" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].kind ==
                       craft_reservation::provider_kind::environment );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].occurrence_slot >= 0 );
            }

            THEN( "the binding survives a reload rather than reading as stale" ) {
                std::ostringstream ss;
                JsonOut jsout( ss );
                on_map.serialize( jsout );

                item restored;
                restored.deserialize( json_loader::from_string( ss.str() ).get_object() );
                REQUIRE( restored.is_craft() );
                CHECK( ccb::domains::items::get_reservations( restored ).size() == 1 );
            }
        }
    }
}


TEST_CASE( "reservation_lease_slides_when_a_restored_step_is_not_yet_ready",
           "[craft][attention][reservation][lifecycle]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms furn_pos( 61, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_furn_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    const time_point t0 = calendar::turn;

    GIVEN( "a step that paused when its furniture went away and now has it back" ) {
        here.furn_set( furn_pos, furn_test_f_reserve_qual );
        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
        const time_point entry_expiry = ccb::domains::items::get_reservation_expiry( on_map );

        here.furn_set( furn_pos, furn_str_id::NULL_ID() );
        craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );
        REQUIRE( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
        REQUIRE( ccb::domains::items::get_reservation_expiry( on_map ) == entry_expiry );

        here.furn_set( furn_pos, furn_test_f_reserve_qual );

        WHEN( "the ready path restores it and pushes the deadline out" ) {
            const time_point due = ccb::domains::items::get_saved_ready_at( on_map );
            REQUIRE( due != calendar::before_time_starts );
            craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check, due, loc );
            REQUIRE( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            REQUIRE( due < ccb::domains::items::get_ready_at( on_map ) );

            THEN( "the lease slid, since the tick got past every gate" ) {
                CHECK( ccb::domains::items::get_reservation_expiry( on_map ) > entry_expiry );
            }
        }
    }
}


TEST_CASE( "reservation_revalidates_abstract_and_vehicle_providers",
           "[craft][attention][reservation][validate]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms beside( 61, 60, 0 );
    u.setpos( here, origin );

    const time_point t0 = calendar::turn;

    GIVEN( "a step bound to a nearby fire" ) {
        item ingredient( itype_2x4, calendar::turn );
        item placed( &recipe_cudgel_test_unattended_fire_tool.obj(), 1, ingredient );
        item &on_map = here.add_item( origin, placed );
        REQUIRE( on_map.is_craft() );
        ccb::domains::items::set_current_step( on_map,  0 );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
        ccb::domains::items::set_step_tool_allocs( on_map,  { { fire_presence_alloc() } } );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        here.add_field( beside, field_fd_fire, 1 );
        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
        REQUIRE( ccb::domains::items::get_reservations( on_map )[0].kind ==
                 craft_reservation::provider_kind::environment );

        WHEN( "the fire goes out" ) {
            here.remove_field( beside, field_fd_fire );
            REQUIRE( !ccb::domains::maps::has_nearby_fire( here,  origin, 1 ) );
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step pauses" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }

        WHEN( "the fire is still burning" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step keeps running" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }

    GIVEN( "a step bound to a vehicle part's pseudo tool" ) {
        item ingredient( itype_2x4, calendar::turn );
        item placed( &recipe_cudgel_test_unattended_furn_qual.obj(), 1, ingredient );
        item &on_map = here.add_item( origin, placed );
        REQUIRE( on_map.is_craft() );
        ccb::domains::items::set_current_step( on_map,  0 );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        vehicle *veh = here.add_vehicle( vehicle_prototype_none, beside, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_frame ) != -1 );
        const int rig_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                               vpart_test_vp_reserve_qual );
        REQUIRE( rig_idx != -1 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );

        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
        REQUIRE( ccb::domains::items::get_reservations( on_map )[0].kind ==
                 craft_reservation::provider_kind::vehicle_part );

        WHEN( "the part is removed" ) {
            ccb::domains::vehicles::topology::remove_part( *(veh),  veh->part( rig_idx ) );
            veh->refresh();
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step pauses" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }

        WHEN( "the part is still installed" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step keeps running" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_pauses_when_an_abstract_multiset_shrinks",
           "[craft][attention][reservation][validate][multiset]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_two_of_a.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    const time_point t0 = calendar::turn;

    GIVEN( "two intrinsic occurrences covering a group that demands two" ) {
        u.set_mutation( trait_TEST_RESERVE_QUALITIES );
        u.set_mutation( trait_TEST_RESERVE_QUALITIES_2 );
        REQUIRE( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_A, 1, 2 ) );

        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 2 );
        REQUIRE( ccb::domains::items::get_reservations( on_map )[0].occurrence_slot !=
                 ccb::domains::items::get_reservations( on_map )[1].occurrence_slot );

        WHEN( "one occurrence goes away and a single one remains" ) {
            u.unset_mutation( trait_TEST_RESERVE_QUALITIES_2 );
            REQUIRE( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_A, 1, 1 ) );
            REQUIRE( !ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_A, 1, 2 ) );
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step pauses, since two slots cannot share one source" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }

        WHEN( "both occurrences remain" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step keeps running" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_binds_the_presence_tool_the_allocation_chose",
           "[craft][attention][reservation][binding]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    const auto presence = []( const itype_id & type, bool root ) -> step_tool_alloc {
        step_tool_alloc a;
        a.sel.use_from = usage_from::map;
        a.sel.comp.type = type;
        a.sel.comp.count = -1;
        a.root_derived = root;
        return a;
    };

    GIVEN( "an OR group whose allocation picked the second alternative" ) {
        item ingredient( itype_2x4, calendar::turn );
        item placed( &recipe_cudgel_test_unattended_presence_or.obj(), 1, ingredient );
        item &on_map = here.add_item( origin, placed );
        REQUIRE( on_map.is_craft() );
        ccb::domains::items::set_current_step( on_map,  0 );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
        ccb::domains::items::set_step_tool_allocs( on_map,  { { presence( itype_test_reserve_tool_a, false ) } } );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        here.add_item( origin, item( itype_hammer ) );
        item &chosen = here.add_item( origin, item( itype_test_reserve_tool_a ) );
        const int64_t chosen_uid = chosen.uid().get_value();

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the chosen alternative is bound and the other stays free" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].tool_type == itype_test_reserve_tool_a );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].provider_uid == chosen_uid );
            }
        }
    }

    GIVEN( "a presence tool that reaches the step only through a root allocation" ) {
        item ingredient( itype_2x4, calendar::turn );
        item placed( &recipe_cudgel_test_unattended_root_presence.obj(), 1, ingredient );
        item &on_map = here.add_item( origin, placed );
        REQUIRE( on_map.is_craft() );
        ccb::domains::items::set_current_step( on_map,  0 );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
        ccb::domains::items::set_step_tool_allocs( on_map,  { { presence( itype_hammer, true ) } } );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        item &hammer = here.add_item( origin, item( itype_hammer ) );
        const int64_t hammer_uid = hammer.uid().get_value();

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the root-derived tool is bound too" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].tool_type == itype_hammer );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].provider_uid == hammer_uid );
            }

            THEN( "the binding survives a reload" ) {
                std::ostringstream ss;
                JsonOut jsout( ss );
                on_map.serialize( jsout );

                item restored;
                restored.deserialize( json_loader::from_string( ss.str() ).get_object() );
                REQUIRE( restored.is_craft() );
                CHECK( ccb::domains::items::get_reservations( restored ).size() == 1 );
            }
        }
    }
}


TEST_CASE( "reservation_binds_a_terrain_pseudo_tool", "[craft][attention][reservation][binding]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms tree_pos( 61, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_tree_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "a tree beside the craft supplying the quality" ) {
        here.ter_set( tree_pos, ter_t_tree );
        REQUIRE( here.ter( tree_pos )->has_flag( ter_furn_flag::TFLAG_TREE ) );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the terrain is bound by tile" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                const craft_reservation::binding &b = ccb::domains::items::get_reservations( on_map )[0];
                CHECK( b.kind == craft_reservation::provider_kind::terrain );
                CHECK( b.tile == here.get_abs( tree_pos ) );
                CHECK( b.ter == ter_t_tree );
            }

            THEN( "the provider tile is locked" ) {
                CHECK( get_craft_reservations().provider_tile_reserved( here.get_abs( tree_pos ) ) );
            }
        }

        WHEN( "the tree is felled after the step bound it" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
            REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
            here.ter_set( tree_pos, ter_t_dirt );
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check,
                                       calendar::turn + 1_minutes, loc );

            THEN( "the step pauses" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_preflight_models_the_charge_debit",
           "[craft][attention][reservation][charges]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    const auto charged = []( usage_from from, int units ) -> step_tool_alloc {
        step_tool_alloc alloc;
        alloc.sel.use_from = from;
        alloc.sel.comp.type = itype_test_reserve_charged_tool;
        alloc.sel.comp.count = 50;
        alloc.step_count_units = units;
        return alloc;
    };

    const auto place_craft = [&]( const step_tool_alloc & alloc ) -> item & {
        item ingredient( itype_2x4, calendar::turn );
        item placed( &recipe_cudgel_test_unattended_qual_and_charges.obj(), 1, ingredient );
        item &on_map = here.add_item( origin, placed );
        ccb::domains::items::set_current_step( on_map,  0 );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
        ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
        return on_map;
    };

    GIVEN( "the only qualifying tool sits in a container holding the step's charges" ) {
        item bag( itype_backpack );
        bag.put_in( item( itype_test_reserve_tool_a ), pocket_type::CONTAINER );
        item powered( itype_test_reserve_charged_tool );
        powered.ammo_set( itype_battery, 100 );
        bag.put_in( powered, pocket_type::CONTAINER );
        here.add_item( origin, bag );

        item &on_map = place_craft( charged( usage_from::map, 50 ) );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "nothing is bound, since binding hides the whole container" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }

    GIVEN( "a batch-scaled allocation that outruns the charges on the floor" ) {
        here.add_item( origin, item( itype_test_reserve_tool_a ) );
        item powered( itype_test_reserve_charged_tool );
        powered.ammo_set( itype_battery, 100 );
        here.add_item( origin, powered );

        item &on_map = place_craft( charged( usage_from::map, 200 ) );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the step pauses rather than committing a draw it cannot make" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }

    GIVEN( "a player-sourced allocation whose charges are only on the ground" ) {
        u.inventory_state().worn.wear_item( u, item( itype_backpack ), false, false );
        u.i_add( item( itype_test_reserve_tool_a ) );
        item powered( itype_test_reserve_charged_tool );
        powered.ammo_set( itype_battery, 100 );
        here.add_item( origin, powered );

        item &on_map = place_craft( charged( usage_from::player, 50 ) );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the step pauses, since the crafter carries none of them" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }

    GIVEN( "the same allocation with the charges carried beside a wielded provider" ) {
        u.inventory_state().worn.wear_item( u, item( itype_backpack ), false, false );
        item tool_a( itype_test_reserve_tool_a );
        REQUIRE( u.wield( tool_a ) );
        item powered( itype_test_reserve_charged_tool );
        powered.ammo_set( itype_battery, 100 );
        u.i_add( powered );

        item &on_map = place_craft( charged( usage_from::player, 50 ) );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the quality provider binds and the charges stay drawable" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].qual == qual_TEST_RESERVE_A );
            }
        }
    }
}


TEST_CASE( "reservation_search_terminates_on_a_shared_abstract_provider",
           "[craft][attention][reservation][search]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_qual_and_charges.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::map;
    alloc.sel.comp.type = itype_test_reserve_charged_tool;
    alloc.sel.comp.count = 50;
    alloc.step_count_units = 50;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "a shared intrinsic provider and a charge demand nothing can meet" ) {
        u.set_mutation( trait_TEST_RESERVE_QUALITIES );
        REQUIRE( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_A, 1, 1 ) );

        WHEN( "the step is entered" ) {
            craft_reservation::reset_search_expansions();
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the search gives up instead of retrying the shared provider forever" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
                CHECK( craft_reservation::search_expansions_total() <
                       craft_reservation::search_budget_initial );
            }
        }
    }
}


TEST_CASE( "reservation_pool_and_root_claims_span_the_whole_unit",
           "[craft][attention][reservation][charges]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    const auto place_craft = [&]( const std::vector<step_tool_alloc> &allocs ) -> item & {
        item ingredient( itype_2x4, calendar::turn );
        item placed( &recipe_cudgel_test_unattended_qual_and_charges.obj(), 1, ingredient );
        item &on_map = here.add_item( origin, placed );
        ccb::domains::items::set_current_step( on_map,  0 );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
        ccb::domains::items::set_step_tool_allocs( on_map,  { allocs } );
        return on_map;
    };
    const auto charged = []( usage_from from, int units ) -> step_tool_alloc {
        step_tool_alloc alloc;
        alloc.sel.use_from = from;
        alloc.sel.comp.type = itype_test_reserve_charged_tool;
        alloc.sel.comp.count = units;
        alloc.step_count_units = units;
        return alloc;
    };

    GIVEN( "one carried stack owed to a player draw and a both draw at once" ) {
        u.inventory_state().worn.wear_item( u, item( itype_backpack ), false, false );
        item tool_a( itype_test_reserve_tool_a );
        REQUIRE( u.wield( tool_a ) );
        item powered( itype_test_reserve_charged_tool );
        powered.ammo_set( itype_battery, 100 );
        u.i_add( powered );

        item &on_map = place_craft( { charged( usage_from::player, 60 ),
                                      charged( usage_from::both, 60 ) } );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the step pauses, since the two draws share one supply" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }

    GIVEN( "a container whose only free tool sits beside another craft's provider" ) {
        item bag( itype_backpack );
        bag.put_in( item( itype_test_reserve_tool_a ), pocket_type::CONTAINER );
        bag.put_in( item( itype_test_reserve_tool_a ), pocket_type::CONTAINER );
        item &on_ground = here.add_item( origin, bag );
        item powered( itype_test_reserve_charged_tool );
        powered.ammo_set( itype_battery, 100 );
        here.add_item( origin, powered );

        std::vector<const item *> nested;
        on_ground.visit_items( [&nested]( const item * node, const item * parent ) {
            if( parent != nullptr ) {
                nested.push_back( node );
            }
            return VisitResponse::NEXT;
        } );
        REQUIRE( nested.size() == 2 );

        craft_reservation_index::record claim;
        claim.craft_uid = 987654;
        claim.expires_at = calendar::turn + 1_hours;
        claim.provider_item_uids.push_back( nested[0]->uid().get_value() );
        get_craft_reservations().set( claim );

        item &on_map = place_craft( { charged( usage_from::map, 50 ) } );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the sibling is unavailable too, since the whole root is claimed" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_reuses_one_provider_across_groups",
           "[craft][attention][reservation][binding]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_two_qualities.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "one multitool covering both quality groups" ) {
        item &multitool = here.add_item( origin, item( itype_test_reserve_multitool_ab ) );
        const int64_t multitool_uid = multitool.uid().get_value();

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "both groups bind it, since reuse across groups costs nothing" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 2 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].provider_uid == multitool_uid );
                CHECK( ccb::domains::items::get_reservations( on_map )[1].provider_uid == multitool_uid );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].group_index !=
                       ccb::domains::items::get_reservations( on_map )[1].group_index );
            }
        }
    }

    GIVEN( "one multitool and one single-quality tool" ) {
        here.add_item( origin, item( itype_test_reserve_tool_a ) );
        item &multitool = here.add_item( origin, item( itype_test_reserve_multitool_ab ) );
        const int64_t multitool_uid = multitool.uid().get_value();

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the group only the multitool can serve still gets it" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 2 );
                CHECK( std::any_of( ccb::domains::items::get_reservations( on_map ).begin(),
                                    ccb::domains::items::get_reservations( on_map ).end(),
                [multitool_uid]( const craft_reservation::binding & b ) {
                    return b.provider_uid == multitool_uid;
                } ) );
            }
        }
    }
}


TEST_CASE( "reservation_measures_a_synthesized_provider_as_prepared",
           "[craft][attention][reservation][binding]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms beside( 61, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_powered_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "a powered vehicle rig whose quality depends on its charges" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_none, beside, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_frame ) != -1 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                    vpart_small_storage_battery ) != -1 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                    vpart_test_vp_reserve_qual ) != -1 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );
        ccb::domains::vehicles::power_grid::charge_battery( *(veh),  here, 500 );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the part binds, since the prepared tool carries the charges" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].kind ==
                       craft_reservation::provider_kind::vehicle_part );
            }
        }
    }
}


TEST_CASE( "reservation_shares_one_abstract_source_across_groups",
           "[craft][attention][reservation][multiset]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_two_qualities.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "one mutation supplying both groups' qualities" ) {
        u.set_mutation( trait_TEST_RESERVE_QUALITIES );
        REQUIRE( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_A, 1, 1 ) );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "both groups bind it without claiming a second occurrence" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 2 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].kind ==
                       craft_reservation::provider_kind::intrinsic );
                CHECK( ccb::domains::items::get_reservations( on_map )[1].kind ==
                       craft_reservation::provider_kind::intrinsic );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].group_index !=
                       ccb::domains::items::get_reservations( on_map )[1].group_index );
            }
        }
    }
}


TEST_CASE( "reservation_discovery_skips_an_unreachable_provider",
           "[craft][attention][reservation][discovery]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms walled_in( 62, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_water, calendar::turn );
    item placed( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "the only pot sealed inside a ring of walls" ) {
        here.add_item( walled_in, item( itype_pot ) );
        for( int x = 61; x <= 63; ++x ) {
            for( int y = 59; y <= 61; ++y ) {
                const tripoint_bub_ms wall( x, y, 0 );
                if( wall != walled_in ) {
                    here.ter_set( wall, ter_t_wall );
                }
            }
        }
        here.invalidate_map_cache( 0 );
        ccb::domains::maps::build_map_cache( here,  0, true );

        temp_crafting_inventory reachable;
        reachable.form_from_map( &here, origin, pickup_range, &u );
        REQUIRE_FALSE( reachable.has_quality( qual_BOIL, 1, 1 ) );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "nothing binds, since the gate cannot reach it either" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
            }
        }
    }
}


TEST_CASE( "reservation_binds_an_intrinsic_presence_tool",
           "[craft][attention][reservation][binding][intrinsic]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    GIVEN( "a step whose presence tool only a bionic supplies" ) {
        u.add_bionic( test_bio_reserve_two_pseudo );
        item component( itype_2x4 );
        item placed( &recipe_cudgel_test_unattended_intrinsic_tool.obj(), 1, component );
        item &on_map = here.add_item( origin, placed );
        REQUIRE( on_map.is_craft() );
        ccb::domains::items::set_current_step( on_map,  0 );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
        step_tool_alloc alloc;
        alloc.sel.use_from = usage_from::player;
        alloc.sel.comp.type = itype_test_reserve_bionic_tool_1;
        alloc.sel.comp.count = -1;
        ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        WHEN( "the passive step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the binding names the pseudo item type" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                const craft_reservation::binding &b = ccb::domains::items::get_reservations( on_map )[0];
                CHECK( b.kind == craft_reservation::provider_kind::intrinsic );
                CHECK( b.req == craft_reservation::requirement_kind::presence_tool );
                CHECK( b.pseudo_type == itype_test_reserve_bionic_tool_1 );
                CHECK( b.occurrence_slot >= 0 );
            }

            THEN( "the step is not paused for want of a provider" ) {
                CHECK( ccb::domains::items::get_reservation_pause_reason( on_map ) == 0 );
            }
        }
    }
}


TEST_CASE( "reservation_sizes_a_group_by_the_alternative_it_chose",
           "[craft][attention][reservation][binding]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_qual_or_counts.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "one provider of the alternative that asks for one" ) {
        here.add_item( origin, item( itype_test_reserve_tool_a ) );

        WHEN( "the passive step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the group is covered by that single provider" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].qual == qual_TEST_RESERVE_A );
                CHECK( ccb::domains::items::get_reservation_pause_reason( on_map ) == 0 );
            }
        }
    }

    GIVEN( "one provider of the alternative that asks for two" ) {
        here.add_item( origin, item( itype_test_reserve_tool_b ) );

        WHEN( "the passive step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the step pauses rather than covering the group half way" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_reservation_pause_reason( on_map ) != 0 );
            }
        }
    }
}


TEST_CASE( "reservation_refuses_a_broken_provider", "[craft][attention][reservation][binding]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_furn_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "the only candidate is broken" ) {
        item broken( itype_test_reserve_tool_a );
        broken.set_flag( flag_ITEM_BROKEN );
        here.add_item( origin, broken );

        WHEN( "the passive step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "nothing is bound, since a broken tool satisfies no requirement" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_reservation_pause_reason( on_map ) != 0 );
            }
        }
    }
}


TEST_CASE( "reservation_counts_liquid_providers_post_merge",
           "[craft][attention][reservation][binding][liquid]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    u.inventory_state().worn.wear_item( u, item( itype_backpack ), false, false );
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms east( 61, 60, 0 );
    const tripoint_bub_ms west( 59, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_two_of_a.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "two kegs holding the same liquid" ) {
        here.furn_set( east, furn_f_standing_tank );
        here.furn_set( west, furn_f_standing_tank );
        here.add_item( east, item( itype_test_reserve_liquid, calendar::turn, 10 ) );
        here.add_item( west, item( itype_test_reserve_liquid, calendar::turn, 10 ) );
        REQUIRE( craft_reservation::merge_equivalent(
                     item( itype_test_reserve_liquid, calendar::turn, 10 ),
                     item( itype_test_reserve_liquid, calendar::turn, 10 ) ) );

        WHEN( "a step demanding two providers is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the generated rows are one provider and nothing is bound" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }

    GIVEN( "a keg and a carried container holding the same liquid" ) {
        here.furn_set( east, furn_f_standing_tank );
        item keg_liquid( itype_test_reserve_liquid, calendar::turn, 10 );
        keg_liquid.set_owner( u );
        here.add_item( east, keg_liquid );
        item canteen( itype_canteen, calendar::turn );
        REQUIRE( canteen.put_in( item( itype_test_reserve_liquid, calendar::turn, 10 ),
                                 pocket_type::CONTAINER ).success() );
        u.i_add( canteen );

        WHEN( "a step demanding two providers is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the merge class spans both kinds and nothing is bound" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }

    GIVEN( "two carried liquids that do not merge" ) {
        item marked( itype_test_reserve_liquid, calendar::turn, 10 );
        ccb::domains::items::set_favorite( marked,  true );
        REQUIRE( !craft_reservation::merge_equivalent(
                     item( itype_test_reserve_liquid, calendar::turn, 10 ), marked ) );

        item first( itype_canteen, calendar::turn );
        REQUIRE( first.put_in( item( itype_test_reserve_liquid, calendar::turn, 10 ),
                               pocket_type::CONTAINER ).success() );
        item second( itype_canteen, calendar::turn );
        REQUIRE( second.put_in( marked, pocket_type::CONTAINER ).success() );
        u.i_add( first );
        u.i_add( second );

        WHEN( "a step demanding two providers is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "they are two providers and the step keeps running" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).size() == 2 );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_pauses_when_two_bound_liquids_become_merge_equivalent",
           "[craft][attention][reservation][validate][liquid]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    u.inventory_state().worn.wear_item( u, item( itype_backpack ), false, false );
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_two_of_a.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    const time_point t0 = calendar::turn;

    GIVEN( "two bound liquids kept apart by one being a favorite" ) {
        item marked( itype_test_reserve_liquid, calendar::turn, 10 );
        ccb::domains::items::set_favorite( marked,  true );
        item first( itype_canteen, calendar::turn );
        REQUIRE( first.put_in( item( itype_test_reserve_liquid, calendar::turn, 10 ),
                               pocket_type::CONTAINER ).success() );
        item second( itype_canteen, calendar::turn );
        REQUIRE( second.put_in( marked, pocket_type::CONTAINER ).success() );
        u.i_add( first );
        item_location held = u.i_add( second );

        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 2 );

        WHEN( "the two become merge-equivalent" ) {
            ccb::domains::items::set_favorite( held->only_item(),  false );
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step pauses, since two bindings cannot share one entry" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }

        WHEN( "they stay distinct" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step keeps running" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_prefers_a_free_member_of_a_liquid_merge_class",
           "[craft][attention][reservation][binding][liquid]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    u.inventory_state().worn.wear_item( u, item( itype_backpack ), false, false );
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_furn_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "two equivalent carried liquids, one claimed by another craft" ) {
        item first( itype_canteen, calendar::turn );
        REQUIRE( first.put_in( item( itype_test_reserve_liquid, calendar::turn, 10 ),
                               pocket_type::CONTAINER ).success() );
        item second( itype_canteen, calendar::turn );
        REQUIRE( second.put_in( item( itype_test_reserve_liquid, calendar::turn, 10 ),
                                pocket_type::CONTAINER ).success() );
        const item_location claimed = u.i_add( first );
        const item_location free_one = u.i_add( second );
        REQUIRE( craft_reservation::merge_equivalent( claimed->only_item(),
                free_one->only_item() ) );

        craft_reservation_index::record rec;
        rec.craft_uid = 4242;
        rec.expires_at = calendar::turn + 1_hours;
        rec.provider_item_uids.push_back( claimed->only_item().uid().get_value() );
        get_craft_reservations().set( rec );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the unclaimed member represents the class" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].provider_uid ==
                       free_one->only_item().uid().get_value() );
            }
        }
    }
}


TEST_CASE( "reservation_lets_one_liquid_cover_two_groups",
           "[craft][attention][reservation][validate][liquid]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_liquid_reuse.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::player;
    alloc.sel.comp.type = itype_test_reserve_liquid;
    alloc.sel.comp.count = -1;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    const time_point t0 = calendar::turn;

    GIVEN( "one carried liquid covering both the quality and the presence tool" ) {
        item canteen( itype_canteen, calendar::turn );
        REQUIRE( canteen.put_in( item( itype_test_reserve_liquid, calendar::turn, 10 ),
                                 pocket_type::CONTAINER ).success() );
        u.i_add( canteen );

        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 2 );
        REQUIRE( ccb::domains::items::get_reservations( on_map )[0].provider_uid ==
                 ccb::domains::items::get_reservations( on_map )[1].provider_uid );

        WHEN( "the step revalidates" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "two bindings naming one provider are one occupied class" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_keeps_group_slots_distinct_across_an_abstract_source",
           "[craft][attention][reservation][binding][multiset]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_two_groups_of_a.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "two intrinsic occurrences shared by a one-provider and a two-provider group" ) {
        u.set_mutation( trait_TEST_RESERVE_QUALITIES );
        u.set_mutation( trait_TEST_RESERVE_QUALITIES_2 );
        REQUIRE( ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_A, 1, 2 ) );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the two-provider group holds two distinct slots" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 3 );
                std::set<int> wide_slots;
                for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( on_map ) ) {
                    if( b.group_count == 2 ) {
                        wide_slots.insert( b.occurrence_slot );
                    }
                }
                CHECK( wide_slots.size() == 2 );
            }
        }
    }

    GIVEN( "a single intrinsic occurrence and a group that demands two" ) {
        u.set_mutation( trait_TEST_RESERVE_QUALITIES );
        REQUIRE( !ccb::domains::character::has_intrinsic_quality( u,  qual_TEST_RESERVE_A, 1, 2 ) );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the wide group is not covered by reusing the narrow group's slot" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_offers_a_tried_provider_to_the_next_alternative",
           "[craft][attention][reservation][binding]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_qual_or_wide_first.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "one tool covering both alternatives, too few for the wide one" ) {
        here.add_item( origin, item( itype_test_reserve_multitool_ab, calendar::turn ) );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the narrow alternative binds it" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].qual == qual_TEST_RESERVE_B );
            }
        }
    }
}


TEST_CASE( "reservation_preflight_ignores_charges_another_craft_holds",
           "[craft][attention][reservation][binding][charges]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_qual_and_charges.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::player;
    alloc.sel.comp.type = itype_test_reserve_charged_tool;
    alloc.sel.comp.count = 50;
    alloc.step_count_units = 50;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "the only charge source carried and claimed by another craft" ) {
        u.i_add( item( itype_test_reserve_tool_a, calendar::turn ) );
        item powered( itype_test_reserve_charged_tool, calendar::turn );
        powered.ammo_set( itype_battery, 100 );
        const item_location claimed = u.i_add( powered );

        craft_reservation_index::record rec;
        rec.craft_uid = 4242;
        rec.expires_at = calendar::turn + 1_hours;
        rec.provider_item_uids.push_back( claimed->uid().get_value() );
        get_craft_reservations().set( rec );

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the preflight refuses rather than committing against them" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_search_escalates_then_defers_on_an_unchanged_pool",
           "[craft][attention][reservation][search]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms tool_pos( 61, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_three_of_a.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );

    // Enough charges left over for any two providers to be hidden and not for any three,
    // so every complete assignment fails and the search has to walk the whole space.
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::map;
    alloc.sel.comp.type = itype_test_reserve_charged_tool;
    alloc.sel.comp.count = 2050;
    alloc.step_count_units = 2050;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    // Distinct charge loads, so no two collapse into one equivalence class and the
    // branching factor is the whole pool rather than one representative.
    for( int i = 0; i < 21; ++i ) {
        item tool( itype_test_reserve_charged_tool );
        tool.ammo_set( itype_battery, 100 + i );
        here.add_item( tool_pos, tool );
    }
    u.invalidate_crafting_inventory();

    const time_point t0 = calendar::turn;

    GIVEN( "a pool wide enough to exhaust the search budget" ) {
        craft_reservation::reset_search_expansions();
        craft_stamp_passive_entry( on_map, u, t0, loc );

        THEN( "the first attempt spends its budget and concludes nothing" ) {
            CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
            CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            CHECK( craft_reservation::search_expansions_total() ==
                   craft_reservation::search_budget_for_attempt( 0 ) );
            CHECK( ccb::domains::items::get_reservation_search_attempts( on_map ) == 1 );
            CHECK( ccb::domains::items::get_reservation_pool_fingerprint( on_map ) != 0 );
        }

        WHEN( "the next check runs against the same pool" ) {
            craft_reservation::reset_search_expansions();
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the budget doubles rather than repeating the identical search" ) {
                CHECK( craft_reservation::search_expansions_total() ==
                       craft_reservation::search_budget_for_attempt( 1 ) );
                CHECK( ccb::domains::items::get_reservation_search_attempts( on_map ) == 2 );
            }
        }

        WHEN( "the craft sits at the escalation cap" ) {
            ccb::domains::items::set_reservation_search_attempts( on_map,  craft_reservation::search_escalation_cap );

            THEN( "an untouched pool costs no expansion at all" ) {
                craft_reservation::reset_search_expansions();
                Messages::clear_messages();
                craft_actualize_scheduled( on_map, item_wakeup_kind::env_check,
                                           t0 + 1_minutes, loc );
                CHECK( craft_reservation::search_expansions_total() == 0 );
                CHECK( ccb::domains::items::get_reservation_search_attempts( on_map ) ==
                       craft_reservation::search_escalation_cap );
                // No search ran and the world has not moved, so there is nothing new to
                // report and the stored reason stands.
                CHECK( Messages::size() == 0 );
            }

            THEN( "one more qualifying tool makes the next check search again and bind" ) {
                item extra( itype_test_reserve_charged_tool );
                extra.ammo_set( itype_battery, 150 );
                here.add_item( tool_pos, extra );
                u.invalidate_crafting_inventory();
                craft_reservation::reset_search_expansions();
                craft_actualize_scheduled( on_map, item_wakeup_kind::env_check,
                                           t0 + 1_minutes, loc );
                CHECK( craft_reservation::search_expansions_total() > 0 );
                CHECK( ccb::domains::items::get_reservations( on_map ).size() == 3 );
                CHECK( ccb::domains::items::get_reservation_search_attempts( on_map ) == 0 );
            }
        }

        WHEN( "the player resumes the craft by hand" ) {
            craft_apply_resume_replan( loc );

            THEN( "the next search runs regardless of what the last one concluded" ) {
                CHECK( ccb::domains::items::get_reservation_search_attempts( on_map ) == 0 );
                CHECK( ccb::domains::items::get_reservation_pool_fingerprint( on_map ) == 0 );
            }
        }
    }
}


TEST_CASE( "reservation_preflight_counts_one_shared_battery_once",
           "[craft][attention][reservation][charges]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms beside( 61, 60, 0 );
    u.setpos( here, origin );

    vehicle *veh = here.add_vehicle( vehicle_prototype_none, beside, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_frame ) != -1 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_small_storage_battery ) != -1 );
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    ccb::domains::vehicles::power_grid::charge_battery( *(veh),  here, 100, false );
    REQUIRE( ccb::domains::vehicles::power_grid::battery_left( *(veh),  here ) == 100 );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_qual_and_charges.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );

    // More than the one battery holds and less than two tools would report between them.
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::map;
    alloc.sel.comp.type = itype_test_reserve_cabled_tool;
    alloc.sel.comp.count = 150;
    alloc.step_count_units = 150;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "three empty tools plugged into one vehicle battery" ) {
        for( int i = 0; i < 3; ++i ) {
            item &tool = here.add_item( origin, item( itype_test_reserve_cabled_tool ) );
            REQUIRE( tool.can_link_up() );
            REQUIRE( ccb::domains::items::link_to( tool,  here.veh_at( beside ), link_state::automatic ).success() );
            REQUIRE( tool.ammo_remaining() == 0 );
            REQUIRE( ccb::domains::items::ammo_remaining_linked( tool,  here ) == 100 );
        }
        u.invalidate_crafting_inventory();

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the shared charge is not counted once per tool" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
                CHECK( ccb::domains::vehicles::power_grid::battery_left( *(veh),  here ) == 100 );
            }
        }
    }
}


TEST_CASE( "reservation_fingerprint_reads_the_power_behind_a_carried_tool",
           "[craft][attention][reservation][search]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms tool_pos( 61, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_three_of_a.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );

    // Sized so two hidden providers still clear the draw and any three fall short,
    // which is what makes the search walk the whole space before refusing the step.
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::both;
    alloc.sel.comp.type = itype_test_reserve_bionic_powered_tool;
    alloc.sel.comp.count = 3300;
    alloc.step_count_units = 3300;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    // Distinct charge loads, so no two collapse into one class and the branching factor
    // is the whole pool.
    for( int i = 0; i < 30; ++i ) {
        item tool( itype_test_reserve_bionic_powered_tool );
        tool.ammo_set( itype_battery, 100 + i );
        here.add_item( tool_pos, tool );
    }
    // Empty and carried, so everything it contributes to the draw is bionic power.  That
    // term moves without any item moving, which no class key can see.
    u.inventory_state().worn.wear_item( u, item( itype_debug_backpack ), false, false );
    REQUIRE( u.i_add( item( itype_test_reserve_bionic_powered_tool ) ) );
    ccb::domains::character::set_max_power_level( u,  units::from_kilojoule( 300 ) );
    u.set_power_level( units::from_kilojoule( 150 ) );
    u.invalidate_crafting_inventory();

    const time_point t0 = calendar::turn;

    GIVEN( "a capped craft whose candidate set has stopped changing" ) {
        craft_stamp_passive_entry( on_map, u, t0, loc );
        ccb::domains::items::set_reservation_search_attempts( on_map,  craft_reservation::search_escalation_cap );
        craft_reservation::reset_search_expansions();
        craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );
        REQUIRE( craft_reservation::search_expansions_total() == 0 );

        WHEN( "the bionic reserve fills while every item stays put" ) {
            u.set_power_level( units::from_kilojoule( 250 ) );
            u.invalidate_crafting_inventory();
            craft_reservation::reset_search_expansions();
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 2_minutes, loc );

            THEN( "the next check searches again and clears the escalation" ) {
                CHECK( craft_reservation::search_expansions_total() > 0 );
                CHECK( ccb::domains::items::get_reservation_search_attempts( on_map ) == 0 );
            }
        }
    }
}


TEST_CASE( "reservation_released_when_an_edit_makes_the_step_attended",
           "[craft][attention][reservation][lifecycle]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms tool_pos( 61, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_presence_tool.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  1 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 2 ) );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::map;
    alloc.sel.comp.type = itype_hammer;
    alloc.sel.comp.count = -1;
    ccb::domains::items::set_step_tool_allocs( on_map,  { {}, { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    item &hammer = here.add_item( tool_pos, item( itype_hammer ) );
    const int64_t hammer_uid = hammer.uid().get_value();

    const time_point t0 = calendar::turn;

    GIVEN( "a live unattended step holding a bound tool" ) {
        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE_FALSE( ccb::domains::items::get_reservations( on_map ).empty() );
        REQUIRE( get_craft_reservations().is_reserved_uid( hammer_uid ) );

        WHEN( "a recipe edit leaves the craft on a step that is now attended" ) {
            ccb::domains::items::set_current_step( on_map,  0 );
            craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                                       ccb::domains::items::get_ready_at( on_map ), loc );

            THEN( "the claims go with the step rather than waiting out the lease" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK_FALSE( get_craft_reservations().is_reserved_uid( hammer_uid ) );
            }
        }
    }
}


TEST_CASE( "reservation_reuses_a_held_provider_across_groups",
           "[craft][attention][reservation][binding]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms tool_pos( 61, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_two_qualities.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );

    // Met by hiding one multitool and not by hiding two.
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::map;
    alloc.sel.comp.type = itype_test_reserve_multitool_ab_charged;
    alloc.sel.comp.count = 90;
    alloc.step_count_units = 90;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    item &first = here.add_item( tool_pos, item( itype_test_reserve_multitool_ab_charged ) );
    item &second = here.add_item( tool_pos, item( itype_test_reserve_multitool_ab_charged ) );
    first.ammo_set( itype_battery, 100 );
    second.ammo_set( itype_battery, 100 );
    const int64_t second_uid = second.uid().get_value();
    u.invalidate_crafting_inventory();

    const time_point t0 = calendar::turn;

    GIVEN( "a craft holding one group on the second of two equivalent multitools" ) {
        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 2 );

        std::vector<craft_reservation::binding> held = ccb::domains::items::get_reservations( on_map );
        held.erase( std::remove_if( held.begin(), held.end(),
        []( const craft_reservation::binding & b ) {
            return b.group_index != 0;
        } ), held.end() );
        REQUIRE( held.size() == 1 );
        held[0].provider_uid = second_uid;
        ccb::domains::items::set_reservations( on_map,  held );
        get_craft_reservations().rebuild_for_craft( loc );
        u.invalidate_crafting_inventory();

        WHEN( "the uncovered group is resolved on the next check" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "it reuses the held provider rather than opening one it cannot afford" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 2 );
                for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( on_map ) ) {
                    CHECK( b.provider_uid == second_uid );
                }
            }
        }
    }
}


TEST_CASE( "reservation_fingerprint_reads_the_unit_spread_of_a_class",
           "[craft][attention][reservation][search]" )
{
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms tool_pos( 61, 60, 0 );

    // Four members of one class, spread over `spread` containers, and one search that
    // runs out of budget so a fingerprint is stored.
    const auto fingerprint_for = [&]( const std::vector<int> &spread ) -> uint64_t {
        clear_avatar();
        clear_map();
        u.setpos( here, origin );

        item ingredient( itype_2x4, calendar::turn );
        item placed( &recipe_cudgel_test_unattended_three_of_a_four_of_b.obj(), 1, ingredient );
        item &on_map = here.add_item( origin, placed );
        REQUIRE( on_map.is_craft() );
        ccb::domains::items::set_current_step( on_map,  0 );
        ccb::domains::items::set_crafter_id( on_map,  u.getID() );
        ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );

        step_tool_alloc alloc;
        alloc.sel.use_from = usage_from::map;
        alloc.sel.comp.type = itype_test_reserve_charged_tool;
        alloc.sel.comp.count = 2050;
        alloc.step_count_units = 2050;
        ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
        item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

        // Distinct charge loads, so the wide group branches over the whole pool and the
        // search runs out of budget rather than settling.
        for( int i = 0; i < 21; ++i )
    {
        item tool( itype_test_reserve_charged_tool );
            tool.ammo_set( itype_battery, 100 + i );
            here.add_item( tool_pos, tool );
        }
        // Chargeless, so how many share a container changes what taking them all hides
        // without changing any class key.
for( const int members : spread )
    {
        item bag( itype_backpack );
            for( int i = 0; i < members; ++i ) {
                bag.put_in( item( itype_test_reserve_tool_b ), pocket_type::CONTAINER );
            }
            here.add_item( tool_pos, bag );
        }
        u.invalidate_crafting_inventory();

        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).empty() );
        REQUIRE( ccb::domains::items::get_reservation_search_attempts( on_map ) == 1 );
        const uint64_t hash = ccb::domains::items::get_reservation_pool_fingerprint( on_map );
        REQUIRE( hash != 0 );
        return hash;
    };

    GIVEN( "four members of one class spread over containers two ways" ) {
        const uint64_t three_and_one = fingerprint_for( { 3, 1 } );
        const uint64_t two_and_two = fingerprint_for( { 2, 2 } );

        THEN( "the same total over a different spread hashes differently" ) {
            CHECK( three_and_one != two_and_two );
        }

        THEN( "rebuilding the same spread hashes the same, so the difference is the spread" ) {
            CHECK( fingerprint_for( { 3, 1 } ) == three_and_one );
        }
    }
}


TEST_CASE( "reservation_excludes_a_whole_provider_tile_across_both_kinds",
           "[craft][attention][reservation][search]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms loaded_tile( 61, 60, 0 );
    const tripoint_bub_ms bare_tile( 62, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_tree_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::map;
    alloc.sel.comp.type = itype_test_reserve_pseudo_kiln_charged;
    alloc.sel.comp.count = 60;
    alloc.step_count_units = 60;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "two qualifying trees, one sharing its tile with the only charge source" ) {
        here.ter_set( loaded_tile, ter_t_tree );
        here.ter_set( bare_tile, ter_t_tree );
        here.furn_set( loaded_tile, furn_test_f_reserve_charged );
        here.add_item( loaded_tile, item( itype_battery, calendar::turn, 100 ) );
        u.invalidate_crafting_inventory();

        WHEN( "the step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "it binds the bare tile and keeps the charges it still needs" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].tile == here.get_abs( bare_tile ) );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_does_not_renew_a_lapsed_site_lease",
           "[craft][attention][reservation][lifecycle]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_only_unattended.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );

    // Charges nothing in range can pay, so every tick pauses and none of them completes.
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::map;
    alloc.sel.comp.type = itype_test_reserve_charged_tool;
    alloc.sel.comp.count = 50;
    alloc.step_count_units = 50;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    const time_point t0 = calendar::turn;

    GIVEN( "a site-only step that pauses on its entry debit" ) {
        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).empty() );
        REQUIRE( ccb::domains::items::get_reserved_tile( on_map ).has_value() );
        REQUIRE( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
        REQUIRE( ccb::domains::items::get_reservation_expiry( on_map ) == t0 + 1_hours );

        WHEN( "a check runs after the lease has lapsed" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 2_hours, loc );

            THEN( "the deadline stands rather than being minted again" ) {
                CHECK( ccb::domains::items::get_reservation_expiry( on_map ) == t0 + 1_hours );
            }

            THEN( "the index copy stands with it" ) {
                const craft_reservation_index::record *rec =
                    get_craft_reservations().find( ccb::domains::items::peek_reservation_owner_token( on_map ) );
                REQUIRE( rec != nullptr );
                CHECK( rec->expires_at == t0 + 1_hours );
            }
        }
    }
}


TEST_CASE( "reservation_counts_a_carried_held_provider_once",
           "[craft][attention][reservation][charges]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    u.inventory_state().worn.wear_item( u, item( itype_backpack ), false, false );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_two_qualities.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );

    // Met by hiding one multitool and not by hiding two.
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::player;
    alloc.sel.comp.type = itype_test_reserve_multitool_ab_charged;
    alloc.sel.comp.count = 90;
    alloc.step_count_units = 90;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    // Separate roots, or hiding either one hides the pack holding both.
    item_location packed = u.i_add( item( itype_test_reserve_multitool_ab_charged ) );
    REQUIRE( packed );
    packed->ammo_set( itype_battery, 100 );
    item wielded_tool( itype_test_reserve_multitool_ab_charged );
    wielded_tool.ammo_set( itype_battery, 100 );
    REQUIRE( u.wield( wielded_tool ) );
    item_location held = u.get_wielded_item();
    REQUIRE( held );
    const int64_t second_uid = held->uid().get_value();
    u.invalidate_crafting_inventory();

    const time_point t0 = calendar::turn;

    GIVEN( "a craft holding one carried group on the second of two multitools" ) {
        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 2 );

        std::vector<craft_reservation::binding> held = ccb::domains::items::get_reservations( on_map );
        held.erase( std::remove_if( held.begin(), held.end(),
        []( const craft_reservation::binding & b ) {
            return b.group_index != 0;
        } ), held.end() );
        REQUIRE( held.size() == 1 );
        held[0].provider_uid = second_uid;
        ccb::domains::items::set_reservations( on_map,  held );
        get_craft_reservations().rebuild_for_craft( loc );
        u.invalidate_crafting_inventory();

        WHEN( "the uncovered group is resolved on the next check" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the held provider is charged against the pool once, so the step runs" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 2 );
                for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( on_map ) ) {
                    CHECK( b.provider_uid == second_uid );
                }
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_checks_the_pseudo_tool_a_provider_tile_supplies",
           "[craft][attention][reservation][validate]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms bench_pos( 61, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_furn_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    here.furn_set( bench_pos, furn_test_f_reserve_qual );
    const time_point t0 = calendar::turn;

    GIVEN( "a step bound to a furniture pseudo tool" ) {
        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
        REQUIRE( ccb::domains::items::get_reservations( on_map )[0].kind ==
                 craft_reservation::provider_kind::furniture );

        WHEN( "the tile keeps its furniture but supplies a different tool" ) {
            std::vector<craft_reservation::binding> bound = ccb::domains::items::get_reservations( on_map );
            bound[0].pseudo_type = itype_test_reserve_pseudo_kiln_b;
            ccb::domains::items::set_reservations( on_map,  bound );
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step pauses rather than validating the tool it no longer has" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }

        WHEN( "the tool is unchanged" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step keeps running" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reserved_providers_are_hidden_from_crafting_inventory",
           "[craft][attention][reservation][enforcement]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms pot_pos( 61, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_water, calendar::turn );
    item placed( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "ground pot bound by a live step" ) {
        here.add_item( pot_pos, item( itype_pot ) );
        REQUIRE( u.crafting_inventory( origin, pickup_range ).has_quality( qual_BOIL, 1, 1 ) );

        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );

        THEN( "it is gone from the crafting inventory, including the owner's own" ) {
            u.invalidate_crafting_inventory();
            CHECK_FALSE( u.crafting_inventory( origin,
                                               pickup_range ).has_quality( qual_BOIL, 1, 1 ) );
        }
    }

    GIVEN( "a carried pot bound by a live step" ) {
        u.i_add( item( itype_pot ) );
        u.invalidate_crafting_inventory();
        REQUIRE( u.crafting_inventory( origin, pickup_range ).has_quality( qual_BOIL, 1, 1 ) );

        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );

        THEN( "crafter's own carried provider is hidden too" ) {
            u.invalidate_crafting_inventory();
            CHECK_FALSE( u.crafting_inventory( origin,
                                               pickup_range ).has_quality( qual_BOIL, 1, 1 ) );
        }
    }

    GIVEN( "a bound pot inside a worn container" ) {
        item backpack( itype_backpack );
        REQUIRE( backpack.put_in( item( itype_pot ), pocket_type::CONTAINER ).success() );
        u.inventory_state().worn.wear_item( u, backpack, false, false );
        u.invalidate_crafting_inventory();
        REQUIRE( u.crafting_inventory( origin, pickup_range ).has_quality( qual_BOIL, 1, 1 ) );

        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );

        THEN( "whole container is pruned, since the guard cuts at the root" ) {
            u.invalidate_crafting_inventory();
            CHECK_FALSE( u.crafting_inventory( origin,
                                               pickup_range ).has_quality( qual_BOIL, 1, 1 ) );
        }
    }

    GIVEN( "two pots, one bound" ) {
        here.add_item( pot_pos, item( itype_pot ) );
        here.add_item( pot_pos, item( itype_pot ) );

        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );

        THEN( "the free one is still offered" ) {
            u.invalidate_crafting_inventory();
            CHECK( u.crafting_inventory( origin, pickup_range ).has_quality( qual_BOIL, 1, 1 ) );
        }
    }
}
