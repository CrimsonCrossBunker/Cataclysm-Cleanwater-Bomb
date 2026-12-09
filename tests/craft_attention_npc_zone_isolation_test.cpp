#include "craft_attention_test_helpers.h"

using namespace craft_attention_test;


TEST_CASE( "reserved_providers_are_hidden_from_automation_sources",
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

    GIVEN( "a bound pot on the ground" ) {
        item &pot = here.add_item( pot_pos, item( itype_pot ) );
        const int64_t pot_uid = pot.uid().get_value();
        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
        REQUIRE( get_craft_reservations().is_reserved_uid( pot_uid ) );

        THEN( "zone sorting leaves it alone" ) {
            std::vector<item_location> no_activity_items;
            item &still_there = *here.i_at( pot_pos ).begin();
            CHECK( zone_sorting::sort_skip_item( u, &still_there, no_activity_items, false,
                                                 here.get_abs( pot_pos ), 1.0f, nullptr ) );
        }
    }

    GIVEN( "a live unattended craft in a sort zone" ) {
        here.add_item( pot_pos, item( itype_pot ) );
        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
        REQUIRE( ccb::domains::items::get_passive_started_at( on_map ) != calendar::before_time_starts );

        THEN( "the craft itself is not sorted away from its providers" ) {
            std::vector<item_location> no_activity_items;
            CHECK( zone_sorting::sort_skip_item( u, &on_map, no_activity_items, false,
                                                 here.get_abs( origin ), 1.0f, nullptr ) );
        }
    }
}


TEST_CASE( "automation_leaves_a_container_holding_a_live_craft",
           "[craft][attention][reservation][enforcement]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms bag_pos( 61, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item craft( &recipe_cudgel_test_only_unattended.obj(), 1, ingredient );
    REQUIRE( craft.is_craft() );
    ccb::domains::items::set_current_step( craft,  0 );
    ccb::domains::items::set_crafter_id( craft,  u.getID() );
    ccb::domains::items::set_step_plans( craft,  std::vector<attention_plan>( 1 ) );

    item bag( itype_backpack );
    bag.put_in( craft, pocket_type::CONTAINER );
    item &bag_on_map = here.add_item( bag_pos, bag );
    item *nested = nullptr;
    bag_on_map.visit_items( [&nested]( item * node, item * ) {
        if( node->is_craft() ) {
            nested = node;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    REQUIRE( nested != nullptr );
    item_location bag_loc( map_cursor( here, here.get_abs( bag_pos ) ), &bag_on_map );
    item_location craft_loc( bag_loc, nested );

    GIVEN( "a live site-only craft inside a container" ) {
        craft_stamp_passive_entry( *nested, u, calendar::turn, craft_loc );
        REQUIRE( ccb::domains::items::get_passive_started_at( *(nested) ) != calendar::before_time_starts );
        // site-only recipe binds nothing, so contains_reserved can't stand in for
        // craft check here.
        REQUIRE( ccb::domains::items::get_reservations( *(nested) ).empty() );
        REQUIRE_FALSE( craft_reservation::contains_reserved( bag_on_map ) );

        THEN( "the container reads as holding a live craft" ) {
            CHECK( craft_reservation::contains_live_craft( bag_on_map ) );
        }

        THEN( "zone sorting leaves the container where it is" ) {
            std::vector<item_location> no_activity_items;
            CHECK( zone_sorting::sort_skip_item( u, &bag_on_map, no_activity_items, false,
                                                 here.get_abs( bag_pos ), 1.0f, nullptr ) );
        }
    }

    GIVEN( "same container when craft is not running" ) {
        REQUIRE( ccb::domains::items::get_passive_started_at( *(nested) ) == calendar::before_time_starts );

        THEN( "nothing about it is off limits" ) {
            CHECK_FALSE( craft_reservation::contains_live_craft( bag_on_map ) );
            std::vector<item_location> no_activity_items;
            CHECK_FALSE( zone_sorting::sort_skip_item( u, &bag_on_map, no_activity_items, false,
                    here.get_abs( bag_pos ), 1.0f, nullptr ) );
        }
    }
}


TEST_CASE( "reservation_keeps_node_local_npc_selectors_off_a_bound_item",
           "[craft][attention][reservation][npc]" )
{
    g->sim_world().faction_manager_ptr->create_if_needed();
    clear_avatar();
    clear_map();
    set_time_to_day();

    npc &guy = spawn_npc( point_bub_ms( 60, 62 ), "thug" );
    ccb::domains::character::clear_worn( guy );
    guy.inventory_state().inv->clear();
    guy.remove_weapon();
    guy.wear_item( item( itype_debug_backpack ) );
    guy.set_attitude( NPCATT_NULL );

    const auto claim = [&]( const item_location & what ) {
        craft_reservation_index::record rec;
        rec.craft_uid = 909090 + what->uid().get_value();
        rec.provider_item_uids.push_back( what->uid().get_value() );
        rec.expires_at = calendar::turn + 1_hours;
        get_craft_reservations().set( rec );
        REQUIRE( get_craft_reservations().is_reserved_uid( what->uid().get_value() ) );
    };

    GIVEN( "claimed food item and a free one in the same pack" ) {
        item_location claimed = guy.i_add( item( itype_test_vitfood ) );
        item_location free_meal = guy.i_add( item( itype_test_vitfood ) );
        REQUIRE( claimed );
        REQUIRE( free_meal );
        const int64_t claimed_uid = claimed->uid().get_value();
        const int64_t free_uid = free_meal->uid().get_value();
        claim( claimed );

        THEN( "free meal is still offered, since eating is node-local" ) {
            std::vector<item_location> offered =
                ccb::domains::character::cache_get_items_with( guy,  "is_food", &item::is_food );
            offered.erase( std::remove_if( offered.begin(), offered.end(),
            []( const item_location & e ) {
                return !e || !craft_reservation::usable_by_automation( *e );
            } ), offered.end() );
            bool saw_free = false;
            bool saw_claimed = false;
            for( const item_location &e : offered ) {
                saw_free = saw_free || e->uid().get_value() == free_uid;
                saw_claimed = saw_claimed || e->uid().get_value() == claimed_uid;
            }
            CHECK( saw_free );
            CHECK_FALSE( saw_claimed );
        }
    }
}


TEST_CASE( "reservation_keeps_npc_pickup_off_a_bound_provider",
           "[craft][attention][reservation][npc][pickup]" )
{
    g->sim_world().faction_manager_ptr->create_if_needed();
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms stack_pos( 61, 60, 0 );
    u.setpos( here, origin );

    npc &scavenger = spawn_npc( point_bub_ms( 60, 62 ), "thug" );
    ccb::domains::character::clear_worn( scavenger );
    scavenger.inventory_state().inv->clear();
    scavenger.remove_weapon();
    scavenger.wear_item( item( itype_debug_backpack ) );
    scavenger.set_attitude( NPCATT_NULL );

    // A live craft on the map so its owner token is a real one, and a bound pot beside it.
    item ingredient( itype_water, calendar::turn );
    item placed( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    item &reserved_pot = here.add_item( stack_pos, item( itype_pot ) );
    item &free_pot = here.add_item( stack_pos, item( itype_pot ) );
    const int64_t reserved_uid = reserved_pot.uid().get_value();
    const int64_t free_uid = free_pot.uid().get_value();
    craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
    REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
    const int64_t bound_uid = ccb::domains::items::get_reservations( on_map ).front().provider_uid;
    // Binding picks one, the other is the free instance for the whole case
    const int64_t loose_uid = bound_uid == reserved_uid ? free_uid : reserved_uid;
    REQUIRE( get_craft_reservations().is_reserved_uid( bound_uid ) );
    REQUIRE_FALSE( get_craft_reservations().is_reserved_uid( loose_uid ) );

    GIVEN( "a stack holding one bound provider and one free item" ) {
        WHEN( "the executor sweeps the tile" ) {
            const std::list<item> taken = scavenger.pick_up_item_map( stack_pos );

            THEN( "bound provider is left where it lies" ) {
                bool bound_still_there = false;
                for( const item &left : here.i_at( stack_pos ) ) {
                    bound_still_there = bound_still_there || left.uid().get_value() == bound_uid;
                }
                CHECK( bound_still_there );
                for( const item &got : taken ) {
                    CHECK( got.uid().get_value() != bound_uid );
                }
            }
        }
    }

    GIVEN( "same stack in vehicle cargo" ) {
        const tripoint_bub_ms cart_pos( 62, 62, 0 );
        REQUIRE( here.add_vehicle( vehicle_prototype_test_shopping_cart, cart_pos, 0_degrees, 0,
                                   veh_spawn_status::UNDAMAGED ) != nullptr );
        std::optional<vpart_reference> cargo = here.veh_at( here.get_abs( cart_pos ) ).cargo();
        REQUIRE( cargo );
        item stowed_bound( itype_pot );
        const int64_t stowed_uid = stowed_bound.uid().get_value();
        REQUIRE( cargo->vehicle().add_item( here, cargo->part(), stowed_bound ) );
        item *in_cargo = nullptr;
        for( item &it : cargo->items() ) {
            in_cargo = &it;
        }
        REQUIRE( in_cargo != nullptr );
        craft_reservation_index::record rec;
        rec.craft_uid = ccb::domains::items::peek_reservation_owner_token( on_map );
        rec.provider_item_uids.push_back( in_cargo->uid().get_value() );
        rec.expires_at = calendar::turn + 1_hours;
        get_craft_reservations().set( rec );
        const int64_t claimed_uid = in_cargo->uid().get_value();
        static_cast<void>( stowed_uid );
        REQUIRE( get_craft_reservations().is_reserved_uid( claimed_uid ) );

        WHEN( "the executor sweeps the cargo" ) {
            const std::list<item> taken =
                scavenger.pick_up_item_vehicle( cargo->vehicle(), cargo->part_index() );

            THEN( "claimed item stays in cargo space" ) {
                bool still_stowed = false;
                for( const item &left : cargo->items() ) {
                    still_stowed = still_stowed || left.uid().get_value() == claimed_uid;
                }
                CHECK( still_stowed );
                for( const item &got : taken ) {
                    CHECK( got.uid().get_value() != claimed_uid );
                }
            }
        }
    }

    GIVEN( "a container on the ground whose contents are claimed" ) {
        const tripoint_bub_ms bag_pos( 59, 60, 0 );
        item bag( itype_backpack );
        bag.put_in( item( itype_hammer ), pocket_type::CONTAINER );
        item &grounded = here.add_item( bag_pos, bag );
        item *inner = grounded.all_items_top( pocket_type::CONTAINER ).front();
        REQUIRE( inner != nullptr );
        craft_reservation_index::record rec;
        rec.craft_uid = ccb::domains::items::peek_reservation_owner_token( on_map );
        rec.provider_item_uids.push_back( inner->uid().get_value() );
        rec.expires_at = calendar::turn + 1_hours;
        get_craft_reservations().set( rec );
        const int64_t bag_uid = grounded.uid().get_value();

        WHEN( "the executor sweeps that tile" ) {
            const std::list<item> taken = scavenger.pick_up_item_map( bag_pos );

            THEN( "the whole container is left alone, since taking it moves the child" ) {
                bool bag_still_there = false;
                for( const item &left : here.i_at( bag_pos ) ) {
                    bag_still_there = bag_still_there || left.uid().get_value() == bag_uid;
                }
                CHECK( bag_still_there );
                CHECK( taken.empty() );
            }
        }
    }

    GIVEN( "a live unattended craft lying on the ground" ) {
        WHEN( "the executor sweeps the craft's own tile" ) {
            const int64_t craft_uid = on_map.uid().get_value();
            const std::list<item> taken = scavenger.pick_up_item_map( origin );

            THEN( "the craft is not carried off under a dead identity" ) {
                bool craft_still_there = false;
                for( const item &left : here.i_at( origin ) ) {
                    craft_still_there = craft_still_there || left.uid().get_value() == craft_uid;
                }
                CHECK( craft_still_there );
            }
        }
    }
}


TEST_CASE( "reservation_blocks_npc_pickup_and_bashing",
           "[craft][attention][reservation][npc]" )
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

    here.add_item( pot_pos, item( itype_pot ) );
    craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
    REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );

    GIVEN( "reserved furniture in NPC's way" ) {
        const tripoint_bub_ms wall_pos( 62, 60, 0 );
        here.furn_set( wall_pos, furn_test_f_reserve_qual );
        craft_reservation_index::record rec;
        rec.craft_uid = ccb::domains::items::peek_reservation_owner_token( on_map );
        rec.provider_tiles.push_back( here.get_abs( wall_pos ) );
        rec.expires_at = calendar::turn + 1_hours;
        get_craft_reservations().set( rec );
        REQUIRE( get_craft_reservations().provider_tile_reserved( here.get_abs( wall_pos ) ) );

        THEN( "breaking through it is refused" ) {
            CHECK( craft_reservation::bashing_would_break_reservation( here, u, wall_pos ) );
        }
    }

    GIVEN( "a reserved item lying on a bashable tile" ) {
        const tripoint_bub_ms blocked( 62, 61, 0 );
        here.furn_set( blocked, furn_test_f_reserve_qual );
        item &stashed = here.add_item( blocked, item( itype_hammer ) );
        craft_reservation_index::record rec;
        rec.craft_uid = ccb::domains::items::peek_reservation_owner_token( on_map );
        rec.provider_item_uids.push_back( stashed.uid().get_value() );
        rec.expires_at = calendar::turn + 1_hours;
        get_craft_reservations().set( rec );
        REQUIRE( get_craft_reservations().is_reserved_uid( stashed.uid().get_value() ) );

        THEN( "breaking in to reach it is refused" ) {
            CHECK( craft_reservation::bashing_would_break_reservation( here, u, blocked ) );
        }
    }

    GIVEN( "craft site under a bashable tile" ) {
        const tripoint_bub_ms sited( 62, 62, 0 );
        here.furn_set( sited, furn_test_f_reserve_qual );
        craft_reservation_index::record rec;
        rec.craft_uid = ccb::domains::items::peek_reservation_owner_token( on_map );
        rec.craft_tile = here.get_abs( sited );
        rec.expires_at = calendar::turn + 1_hours;
        get_craft_reservations().set( rec );
        REQUIRE( get_craft_reservations().craft_site_reserved( here.get_abs( sited ) ) );

        THEN( "smashing the craft itself is refused, so the union is what is checked" ) {
            CHECK( craft_reservation::bashing_would_break_reservation( here, u, sited ) );
        }
    }

    GIVEN( "unreserved bashable tile" ) {
        const tripoint_bub_ms free_pos( 63, 60, 0 );
        here.furn_set( free_pos, furn_test_f_reserve_qual );

        THEN( "bashing is still allowed, so the guard didn't disable it wholesale" ) {
            CHECK_FALSE( craft_reservation::bashing_would_break_reservation( here, u, free_pos ) );
        }
    }

    GIVEN( "a passable tile holding a reserved item" ) {
        THEN( "it's fine to walk over it, since only bashing destroys" ) {
            CHECK_FALSE( craft_reservation::bashing_would_break_reservation( here, u, pot_pos ) );
        }
    }

    GIVEN( "a claimed tile behind a closed door the character can open" ) {
        const tripoint_bub_ms door_pos( 60, 61, 0 );
        here.ter_set( door_pos, ter_t_door_c );
        craft_reservation_index::record rec;
        rec.craft_uid = ccb::domains::items::peek_reservation_owner_token( on_map );
        rec.provider_tiles.push_back( here.get_abs( door_pos ) );
        rec.expires_at = calendar::turn + 1_hours;
        get_craft_reservations().set( rec );
        REQUIRE( get_craft_reservations().provider_tile_reserved( here.get_abs( door_pos ) ) );

        THEN( "the door is routable, since opening it breaks nothing" ) {
            CHECK_FALSE( craft_reservation::bashing_would_break_reservation( here, u, door_pos ) );
        }

        WHEN( "same door is locked" ) {
            here.ter_set( door_pos, ter_t_door_locked );

            THEN( "it reads as bash-required again" ) {
                CHECK( craft_reservation::bashing_would_break_reservation( here, u, door_pos ) );
            }
        }
    }
}


TEST_CASE( "reserved_carried_tools_keep_their_charges",
           "[craft][attention][reservation][enforcement][charges]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item_location reserved = u.i_add( item( itype_test_reserve_charged_tool ) );
    item_location spare = u.i_add( item( itype_test_reserve_charged_tool ) );
    REQUIRE( reserved );
    REQUIRE( spare );
    reserved->ammo_set( itype_battery, 100 );
    spare->ammo_set( itype_battery, 100 );

    craft_reservation_index::record rec;
    rec.craft_uid = 4242;
    rec.provider_item_uids.push_back( reserved->uid().get_value() );
    rec.expires_at = calendar::turn + 1_hours;
    get_craft_reservations().set( rec );
    REQUIRE( get_craft_reservations().is_reserved_uid( reserved->uid().get_value() ) );
    u.invalidate_crafting_inventory();

    GIVEN( "another craft debits that tool type from the crafter" ) {
        comp_selection<tool_comp> sel;
        sel.use_from = usage_from::player;
        sel.comp = tool_comp( itype_test_reserve_charged_tool, 40 );

        WHEN( "the charges are consumed" ) {
            ccb::domains::character::consume_tools( u,  sel, 1 );

            THEN( "the reserved tool is untouched" ) {
                CHECK( reserved->ammo_remaining( ) == 100 );
            }

            THEN( "the free one paid instead" ) {
                int reserved_left = -1;
                int spare_left = -1;
                for( const item_location &e : u.all_items_loc() ) {
                    if( e->typeId() != itype_test_reserve_charged_tool ) {
                        continue;
                    }
                    const bool is_reserved =
                        get_craft_reservations().is_reserved_uid( e->uid().get_value() );
                    ( is_reserved ? reserved_left : spare_left ) = e->ammo_remaining();
                }
                CAPTURE( reserved_left );
                CAPTURE( spare_left );
                CHECK( spare_left < 100 );
            }
        }
    }
}


TEST_CASE( "reserved_components_are_not_consumed_by_type",
           "[craft][attention][reservation][enforcement][components]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item &reserved = here.add_item( origin, item( itype_2x4 ) );
    item &spare = here.add_item( origin, item( itype_2x4 ) );
    const int64_t reserved_uid = reserved.uid().get_value();
    const int64_t spare_uid = spare.uid().get_value();

    craft_reservation_index::record rec;
    rec.craft_uid = 4242;
    rec.provider_item_uids.push_back( reserved_uid );
    rec.expires_at = calendar::turn + 1_hours;
    get_craft_reservations().set( rec );

    GIVEN( "a reserved and a free instance of one component type" ) {
        WHEN( "one is consumed from the map by amount" ) {
            int qty = 1;
            const std::list<item> used = here.use_amount( origin, 1, itype_2x4, qty );

            THEN( "the free one is taken" ) {
                CHECK( used.size() == 1 );
                CHECK( qty == 0 );
            }

            THEN( "the reserved one survives" ) {
                bool reserved_still_there = false;
                for( const item &it : here.i_at( origin ) ) {
                    if( it.uid().get_value() == reserved_uid ) {
                        reserved_still_there = true;
                    }
                }
                CHECK( reserved_still_there );
                static_cast<void>( spare_uid );
            }
        }
    }
}


TEST_CASE( "reservation_keeps_farm_actors_off_a_bound_consumable",
           "[craft][attention][reservation][farm]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms plant_pos( 61, 60, 0 );
    u.setpos( here, origin );
    u.inventory_state().worn.wear_item( u, item( itype_backpack ), false, false );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_presence_or.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );

    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::player;
    alloc.sel.comp.type = itype_test_reserve_tool_a;
    alloc.sel.comp.count = -1;
    ccb::domains::items::set_step_tool_allocs( on_map,  { { alloc } } );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    const auto plant_a_seed = [&]() {
        item seed( itype_seed_hops, calendar::turn );
        seed.set_flag( json_flag_HIDDEN_ITEM );
        here.add_item( plant_pos, seed );
        here.furn_set( plant_pos, furn_f_plant_seed );
    };

    GIVEN( "the only fertilizer claimed by a live craft" ) {
        item_location claimed = u.i_add( item( itype_fertilizer ) );
        REQUIRE( claimed );
        const int64_t claimed_uid = claimed->uid().get_value();

        craft_reservation_index::record held;
        held.craft_uid = 424242;
        held.expires_at = calendar::turn + 1_hours;
        held.provider_item_uids.push_back( claimed_uid );
        get_craft_reservations().set( held );
        REQUIRE( get_craft_reservations().is_reserved_uid( claimed_uid ) );

        plant_a_seed();

        WHEN( "the fertilize actor finishes" ) {
            player_activity act;
            fertilize_plant_activity_actor actor( 1_seconds, here, plant_pos, itype_fertilizer );
            actor.finish( act, u );

            THEN( "it consumes nothing rather than taking the claimed one" ) {
                CHECK( u.has_amount( itype_fertilizer, 1 ) );
            }
        }
    }

    GIVEN( "unclaimed fertilizer" ) {
        item_location free_one = u.i_add( item( itype_fertilizer ) );
        REQUIRE( free_one );

        plant_a_seed();

        WHEN( "the fertilize actor finishes" ) {
            player_activity act;
            fertilize_plant_activity_actor actor( 1_seconds, here, plant_pos, itype_fertilizer );
            actor.finish( act, u );

            THEN( "it's consumed, so filter didn't over-block" ) {
                CHECK_FALSE( u.has_amount( itype_fertilizer, 1 ) );
            }
        }
    }
}


TEST_CASE( "reservation_keeps_direct_quality_selection_off_a_bound_tool",
           "[craft][attention][reservation][quality]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );
    u.inventory_state().worn.wear_item( u, item( itype_backpack ), false, false );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_furn_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "a bound high-level provider beside a free lower-level one" ) {
        item better( itype_test_reserve_tool_a_good );
        REQUIRE( u.wield( better ) );
        // Establish the high-level binding before offering a cheaper provider.
        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
        REQUIRE( get_craft_reservations().is_reserved_uid(
                     ccb::domains::items::get_reservations( on_map )[0].provider_uid ) );
        REQUIRE( ccb::domains::items::get_reservations( on_map )[0].provider_uid ==
                 u.get_wielded_item()->uid().get_value() );
        item_location worse = u.i_add( item( itype_test_reserve_tool_a ) );
        REQUIRE( worse );

        THEN( "planning still passes on the free one" ) {
            CHECK( ccb::domains::character::has_unreserved_quality( u,  qual_TEST_RESERVE_A, 1, 1 ) );
        }

        THEN( "selection returns the free one, not the bound better one" ) {
            const item &chosen = ccb::domains::character::best_unreserved_item_with_quality( u,  qual_TEST_RESERVE_A );
            REQUIRE_FALSE( chosen.is_null() );
            CHECK( chosen.typeId() == itype_test_reserve_tool_a );
        }

        THEN( "unfiltered pair still offers the bound one, so its owner can use it" ) {
            CHECK( u.has_quality( qual_TEST_RESERVE_A, 3, 1 ) );
        }
    }

    GIVEN( "only the bound provider" ) {
        item only( itype_test_reserve_tool_a );
        REQUIRE( u.wield( only ) );
        craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );

        THEN( "planning declines rather than selection returning nothing" ) {
            CHECK_FALSE( ccb::domains::character::has_unreserved_quality( u,  qual_TEST_RESERVE_A, 1, 1 ) );
        }
    }
}


TEST_CASE( "reservation_keeps_npc_selectors_off_a_bound_provider",
           "[craft][attention][reservation][npc]" )
{
    g->sim_world().faction_manager_ptr->create_if_needed();
    clear_map_without_vision();
    clear_avatar();
    set_time_to_day();

    Character &player_character = get_player_character();
    const point five_tiles_south( 0, 5 );
    npc &hostile = spawn_npc( player_character.pos_bub().xy() + five_tiles_south, "thug" );
    ccb::domains::character::clear_worn( hostile );
    hostile.invalidate_crafting_inventory();
    hostile.inventory_state().inv->clear();
    hostile.remove_weapon();
    ccb::domains::character::clear_mutations( hostile );
    hostile.set_body();
    hostile.body_state().mutation_category_level.clear();
    ccb::domains::character::clear_bionics( hostile );
    hostile.set_attitude( NPCATT_KILL );
    // Storage, or everything handed over below lands on the floor instead.
    hostile.wear_item( item( itype_debug_backpack ) );

    // weapon selectors only fire when NPC thinks it's in danger
    arm_shooter( player_character, itype_M24 );

    GIVEN( "NPC carrying a reserved good weapon and a free worse one" ) {
        item_location good = hostile.i_add( item( itype_bat ) );
        hostile.i_add( item( itype_leather_belt ) );
        REQUIRE( good );
        const int64_t good_uid = good->uid().get_value();

        craft_reservation_index::record rec;
        rec.craft_uid = 4242;
        rec.provider_item_uids.push_back( good_uid );
        rec.expires_at = calendar::turn + 1_hours;
        get_craft_reservations().set( rec );
        REQUIRE( get_craft_reservations().is_reserved_uid( good_uid ) );

        hostile.regen_ai_cache();
        REQUIRE( hostile.danger_assessment() > 1.0f );

        THEN( "the reserved weapon is not the one it would take" ) {
            const item *best = hostile.evaluate_best_weapon();
            CHECK( ( best == nullptr || best->typeId() != itype_bat ) );
        }

        WHEN( "it wields the best weapon it will consider" ) {
            hostile.wield_better_weapon();

            THEN( "the reserved one keeps the identity its binding names" ) {
                bool still_held = false;
                for( const item_location &e : hostile.all_items_loc() ) {
                    still_held = still_held || e->uid().get_value() == good_uid;
                }
                CHECK( still_held );
            }
        }
    }

    GIVEN( "a free container in the NPC's pack whose contents are reserved" ) {
        item backpack( itype_backpack );
        ccb::domains::items::force_insert_item( backpack,  item( itype_bat ), pocket_type::CONTAINER );
        hostile.i_add( backpack );

        int64_t inner_uid = 0;
        for( const item_location &e : hostile.all_items_loc() ) {
            if( e->typeId() == itype_bat ) {
                inner_uid = e->uid().get_value();
            }
        }
        REQUIRE( inner_uid != 0 );

        craft_reservation_index::record rec;
        rec.craft_uid = 4243;
        rec.provider_item_uids.push_back( inner_uid );
        rec.expires_at = calendar::turn + 1_hours;
        get_craft_reservations().set( rec );
        REQUIRE( get_craft_reservations().is_reserved_uid( inner_uid ) );

        hostile.regen_ai_cache();
        REQUIRE( hostile.danger_assessment() > 1.0f );

        THEN( "it passes over the whole subtree, not just the reserved item" ) {
            const item *best = hostile.evaluate_best_weapon();
            CHECK( ( best == nullptr || best->typeId() != itype_bat ) );
        }

        WHEN( "it wields the best weapon it will consider" ) {
            hostile.wield_better_weapon();

            THEN( "the reserved item inside keeps its identity, since wielding copies" ) {
                bool still_held = false;
                for( const item_location &e : hostile.all_items_loc() ) {
                    still_held = still_held || e->uid().get_value() == inner_uid;
                }
                CHECK( still_held );
            }
        }
    }

    GIVEN( "same container with nothing reserved in it" ) {
        item backpack( itype_backpack );
        ccb::domains::items::force_insert_item( backpack,  item( itype_bat ), pocket_type::CONTAINER );
        hostile.i_add( backpack );
        hostile.regen_ai_cache();
        REQUIRE( hostile.danger_assessment() > 1.0f );

        THEN( "the nested weapon is still reachable, so the guard hid it" ) {
            const item *best = hostile.evaluate_best_weapon();
            REQUIRE( best != nullptr );
            CHECK( best->typeId() == itype_bat );
        }
    }
}


TEST_CASE( "reservation_hides_a_bound_vehicle_part_from_planning",
           "[craft][attention][reservation][enforcement][vehicle]" )
{
    clear_avatar();
    clear_map();
    clear_vehicles();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms beside( 61, 60, 0 );
    u.setpos( here, origin );

    const auto claim_part = []( int64_t part_uid ) {
        craft_reservation_index::record claim;
        claim.craft_uid = 424242;
        claim.expires_at = calendar::turn + 1_hours;
        claim.provider_part_uids.push_back( part_uid );
        get_craft_reservations().set( claim );
    };

    GIVEN( "welding rig beside the work spot, no welder carried" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_none, beside, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_frame ) != -1 );
        const int rig_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                               vpart_test_vp_reserve_welder );
        REQUIRE( rig_idx != -1 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );
        const int64_t rig_uid = veh->part( rig_idx ).get_base().uid().get_value();

        const std::vector<tripoint_bub_ms> spots{ origin };

        WHEN( "nothing is reserved" ) {
            THEN( "planning fabricates the welder from the part" ) {
                CHECK( multi_activity_actor::are_requirements_nearby(
                           spots, requirement_data_test_reserve_vehicle_weld, u,
                           ACT_MULTIPLE_CONSTRUCTION, false, origin ) );
            }
        }

        WHEN( "supplying part is claimed by a craft" ) {
            claim_part( rig_uid );

            THEN( "planning declines rather than offering a tool it cannot use" ) {
                CHECK_FALSE( multi_activity_actor::are_requirements_nearby(
                                 spots, requirement_data_test_reserve_vehicle_weld, u,
                                 ACT_MULTIPLE_CONSTRUCTION, false, origin ) );
            }
        }
    }

    GIVEN( "faucet + full tank on one vehicle" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_none, beside, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_frame ) != -1 );
        const int faucet_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_water_faucet );
        REQUIRE( faucet_idx != -1 );
        const int tank_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_tank );
        REQUIRE( tank_idx != -1 );
        veh->part( tank_idx ).ammo_set( itype_water_clean, 100 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );
        REQUIRE( veh->fuel_left( here, itype_water_clean ) == 100 );
        const int64_t faucet_uid = veh->part( faucet_idx ).get_base().uid().get_value();

        const optional_vpart_position ovp = here.veh_at( beside );
        REQUIRE( ovp.has_value() );

        WHEN( "nothing is reserved" ) {
            temp_crafting_inventory inv;
            std::set<vehicle *> vehicles_found;
            ovp->form_inventory( here, inv, vehicles_found );

            THEN( "you can reach the water in the tank via the faucet" ) {
                CHECK( inv.charges_of( itype_water_clean ) == 100 );
            }
        }

        WHEN( "faucet part is claimed by craft" ) {
            claim_part( faucet_uid );
            temp_crafting_inventory inv;
            std::set<vehicle *> vehicles_found;
            ovp->form_inventory( here, inv, vehicles_found );

            THEN( "tank's water goes with it" ) {
                CHECK( inv.charges_of( itype_water_clean ) == 0 );
            }
        }
    }
}


TEST_CASE( "reservation_keeps_zone_planning_off_a_bound_tool",
           "[craft][attention][reservation][enforcement][automation]" )
{
    clear_avatar();
    clear_map();
    get_zone_manager().clear();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms work_pos( 61, 60, 0 );
    u.setpos( here, origin );
    u.inventory_state().worn.wear_item( u, item( itype_backpack ), false, false );

    const auto claim = []( const item_location & held ) {
        REQUIRE( held );
        craft_reservation_index::record rec;
        rec.craft_uid = 424242;
        rec.expires_at = calendar::turn + 1_hours;
        rec.provider_item_uids.push_back( held->uid().get_value() );
        get_craft_reservations().set( rec );
        REQUIRE( get_craft_reservations().is_reserved_uid( held->uid().get_value() ) );
    };

    const auto add_farm_zone = [&]( const std::string & seed ) {
        shared_ptr_fast<zone_options> options = zone_options::create( zone_type_FARM_PLOT );
        std::ostringstream ss;
        ss << R"({"mark":")" << seed << R"(","seed":")" << seed << R"(","fertilizer":""})";
        options->deserialize( json_loader::from_string( ss.str() ).get_object() );
        get_zone_manager().add( "test farm", zone_type_FARM_PLOT, u.get_faction()->id,
                                         false, true, here.get_abs( work_pos ),
                                         here.get_abs( work_pos ), options );
    };

    GIVEN( "a spill to mop and one mop in the pack" ) {
        // New water takes the tile's temperature at once. turn_zero's weather at
        // wherever an earlier test left the map can be below freezing.
        restore_on_out_of_scope restore_temp( get_weather().forced_temperature );
        get_weather().forced_temperature = units::from_celsius( 20 );
        here.add_item( work_pos, item( itype_water, calendar::turn, 1 ) );
        REQUIRE( ccb::domains::maps::terrain_moppable( here,  work_pos ) );
        item_location mop = u.i_add( item( itype_mop ) );

        WHEN( "mop is free" ) {
            multi_mop_activity_actor actor;

            THEN( "planning takes the job" ) {
                CHECK( actor.multi_activity_can_do( u, work_pos ).can_do );
            }
        }

        WHEN( "a craft holds the mop" ) {
            claim( mop );
            multi_mop_activity_actor actor;

            THEN( "planning declines rather than trusting the flag cache" ) {
                CHECK_FALSE( actor.multi_activity_can_do( u, work_pos ).can_do );
            }
        }
    }

    GIVEN( "a plant that needs cutting and one grass-cutting tool in the pack" ) {
        add_farm_zone( "seed_hops" );
        item ripe( itype_seed_hops, calendar::turn );
        ripe.set_flag( flag_CUT_HARVEST );
        here.add_item( work_pos, ripe );
        here.furn_set( work_pos, furn_f_plant_harvest );
        REQUIRE( here.has_flag_furn( ter_furn_flag::TFLAG_GROWTH_HARVEST, work_pos ) );
        item_location sickle = u.i_add( item( itype_sickle ) );

        WHEN( "tool is free" ) {
            multi_farm_activity_actor actor;

            THEN( "planning takes the job" ) {
                CHECK( actor.multi_activity_can_do( u, work_pos ).can_do );
            }
        }

        WHEN( "a craft holds the tool" ) {
            claim( sickle );
            multi_farm_activity_actor actor;

            THEN( "planning declines" ) {
                CHECK_FALSE( actor.multi_activity_can_do( u, work_pos ).can_do );
            }
        }
    }

    GIVEN( "a tilled plot and one seed of the zone's kind in the pack" ) {
        add_farm_zone( "seed_hops" );
        // Greenhouse rather than a mound, so the season's forecast cannot refuse the
        // planting before the seed is ever looked at.
        here.ter_set( work_pos, ter_t_greenhouse_tilled );
        item_location seed = u.i_add( item( itype_seed_hops, calendar::turn ) );

        WHEN( "the seed is free" ) {
            multi_farm_activity_actor actor;

            THEN( "planning takes the job" ) {
                CHECK( actor.multi_activity_can_do( u, work_pos ).can_do );
            }
        }

        WHEN( "a craft holds the seed" ) {
            claim( seed );
            multi_farm_activity_actor actor;

            THEN( "planning declines" ) {
                CHECK_FALSE( actor.multi_activity_can_do( u, work_pos ).can_do );
            }
        }
    }

    GIVEN( "fishable water and a rod the character has to power" ) {
        here.ter_set( work_pos, ter_t_water_sh );
        REQUIRE( here.has_flag( ter_furn_flag::TFLAG_FISHABLE, work_pos ) );
        u.i_add( item( itype_test_reserve_bionic_rod ) );
        ccb::domains::character::set_max_power_level( u,  10_kJ );

        WHEN( "the character has power for it" ) {
            u.set_power_level( 10_kJ );
            multi_fish_activity_actor actor;

            THEN( "planning takes the job, judged on that character's power" ) {
                CHECK( actor.multi_activity_can_do( u, work_pos ).can_do );
            }
        }

        WHEN( "the character has no power" ) {
            u.set_power_level( 0_kJ );
            multi_fish_activity_actor actor;

            THEN( "planning declines" ) {
                CHECK_FALSE( actor.multi_activity_can_do( u, work_pos ).can_do );
            }
        }
    }
}


TEST_CASE( "reservation_keeps_a_lapsed_binding_out_of_its_own_debit",
           "[craft][attention][reservation][charges]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms tool_pos( 61, 60, 0 );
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

    item bound_tool( itype_test_reserve_charged_tool );
    bound_tool.ammo_set( itype_battery, 100 );
    item &first = here.add_item( tool_pos, bound_tool );
    item drainable( itype_test_reserve_charged_tool );
    drainable.ammo_set( itype_battery, 100 );
    item &second = here.add_item( tool_pos, drainable );
    u.invalidate_crafting_inventory();

    const time_point t0 = calendar::turn;

    GIVEN( "a step whose quality binding and charge draw share a tool type" ) {
        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
        const int64_t bound_uid = ccb::domains::items::get_reservations( on_map )[0].provider_uid;
        item &bound = first.uid().get_value() == bound_uid ? first : second;
        item &free_one = first.uid().get_value() == bound_uid ? second : first;
        const int bound_charges = bound.ammo_remaining();

        WHEN( "free tool is empty, lease lapsed" ) {
            free_one.ammo_set( itype_battery, 0 );
            ccb::domains::items::set_reservation_expiry( on_map,  t0 - 1_minutes );
            get_craft_reservations().rebuild_for_craft( loc );
            u.invalidate_crafting_inventory();
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step doesn't drain the provider its own binding names" ) {
                CHECK( bound.ammo_remaining() == bound_charges );
            }
        }

        WHEN( "draw is sourced from both pools" ) {
            std::vector<std::vector<step_tool_alloc>> both_allocs = ccb::domains::items::get_step_tool_allocs( on_map );
            both_allocs[0][0].sel.use_from = usage_from::both;
            ccb::domains::items::set_step_tool_allocs( on_map,  both_allocs );
            free_one.ammo_set( itype_battery, 0 );
            ccb::domains::items::set_reservation_expiry( on_map,  t0 - 1_minutes );
            get_craft_reservations().rebuild_for_craft( loc );
            const int paid = ccb::domains::items::get_step_tool_allocs( on_map )[0][0].consumed_buckets;
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "shortfall is seen, not the bucket recorded unpaid" ) {
                CHECK( bound.ammo_remaining() == bound_charges );
                CHECK( ccb::domains::items::get_step_tool_allocs( on_map )[0][0].consumed_buckets == paid );
            }
        }
    }
}


TEST_CASE( "reservation_scans_past_a_claimed_colocated_vehicle_tool",
           "[craft][attention][reservation][enforcement][vehicle]" )
{
    clear_avatar();
    clear_map();
    clear_vehicles();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms beside( 61, 60, 0 );
    u.setpos( here, origin );

    GIVEN( "two welding rigs on one mount" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_none, beside, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_frame ) != -1 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                    vpart_test_vp_reserve_welder ) != -1 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                    vpart_test_vp_reserve_welder_b ) != -1 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );

        const optional_vpart_position ovp = here.veh_at( beside );
        REQUIRE( ovp.has_value() );
        const std::optional<vpart_reference> first = ovp->part_with_tool( here, itype_welder );
        REQUIRE( first );

        const std::vector<tripoint_bub_ms> spots{ origin };

        WHEN( "first one is claimed by a craft" ) {
            craft_reservation_index::record rec;
            rec.craft_uid = 424242;
            rec.expires_at = calendar::turn + 1_hours;
            rec.provider_part_uids.push_back( first->part().get_base().uid().get_value() );
            get_craft_reservations().set( rec );

            THEN( "planning still reaches the free one beside it" ) {
                CHECK( multi_activity_actor::are_requirements_nearby(
                           spots, requirement_data_test_reserve_vehicle_weld, u,
                           ACT_MULTIPLE_CONSTRUCTION, false, origin ) );
            }
        }
    }
}
