#include "craft_attention_test_helpers.h"

using namespace craft_attention_test;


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


TEST_CASE( "reservation_index_generation_tracks_visibility_only",
           "[craft][attention][reservation][perf]" )
{
    clear_avatar();
    clear_map();
    craft_reservation_index &idx = get_craft_reservations();

    const time_point now = calendar::turn;
    const time_point live_until = now + 1_hours;
    const time_point later = now + 2_hours;
    const time_point lapsed_at = now - 1_minutes;

    GIVEN( "a live record" ) {
        idx.set( make_item_record( 100, 4242, live_until ) );
        const uint64_t after_acquire = idx.generation();

        WHEN( "an identical record is rebuilt" ) {
            idx.set( make_item_record( 100, 4242, live_until ) );

            THEN( "the generation does not move" ) {
                CHECK( idx.generation() == after_acquire );
            }
        }

        WHEN( "only the lease is refreshed" ) {
            idx.set( make_item_record( 100, 4242, later ) );

            THEN( "the generation does not move, since nothing became visible or invisible" ) {
                CHECK( idx.generation() == after_acquire );
            }
        }

        WHEN( "the record is released" ) {
            idx.erase( 100 );

            THEN( "the generation moves" ) {
                CHECK( idx.generation() > after_acquire );
            }
        }
    }

    GIVEN( "a record that has expired" ) {
        idx.set( make_item_record( 100, 4242, lapsed_at ) );
        const uint64_t while_expired = idx.generation();

        WHEN( "it is refreshed back to live" ) {
            idx.set( make_item_record( 100, 4242, live_until ) );

            THEN( "the generation moves, because that is a not-reserved to reserved change" ) {
                CHECK( idx.generation() > while_expired );
            }
        }

        WHEN( "the expired records are swept" ) {
            idx.sweep_expired_records();

            THEN( "the generation does not move, since the sweep is pure bookkeeping" ) {
                CHECK( idx.generation() == while_expired );
            }

            THEN( "the record is physically gone" ) {
                CHECK( idx.find( 100 ) == nullptr );
            }
        }
    }
}


TEST_CASE( "reservation_tile_locks_are_tracked_separately",
           "[craft][attention][reservation][tile]" )
{
    clear_avatar();
    clear_map();
    map &here = get_map();
    craft_reservation_index &idx = get_craft_reservations();

    const time_point live_until = calendar::turn + 1_hours;
    const tripoint_abs_ms tile = here.get_abs( tripoint_bub_ms( 60, 60, 0 ) );

    GIVEN( "two crafts sharing one craft site" ) {
        craft_reservation_index::record first;
        first.craft_uid = 100;
        first.craft_tile = tile;
        first.expires_at = live_until;
        idx.set( first );

        craft_reservation_index::record second;
        second.craft_uid = 200;
        second.craft_tile = tile;
        second.expires_at = live_until;
        idx.set( second );

        REQUIRE( idx.craft_site_reserved( tile ) );

        WHEN( "one of them is released" ) {
            idx.erase( 100 );

            THEN( "the other still holds the tile, since the lock is a set of owners" ) {
                CHECK( idx.craft_site_reserved( tile ) );
            }
        }

        WHEN( "both are released" ) {
            idx.erase( 100 );
            idx.erase( 200 );

            THEN( "the tile is free" ) {
                CHECK_FALSE( idx.craft_site_reserved( tile ) );
            }
        }
    }

    GIVEN( "a craft site lock and no provider lock on the same tile" ) {
        craft_reservation_index::record rec;
        rec.craft_uid = 100;
        rec.craft_tile = tile;
        rec.expires_at = live_until;
        idx.set( rec );

        THEN( "provider-tile queries do not see it, so pseudo-tool filtering stays separate" ) {
            CHECK( idx.craft_site_reserved( tile ) );
            CHECK_FALSE( idx.provider_tile_reserved( tile ) );
        }
    }
}


TEST_CASE( "reservation_predicates_differ_on_ancestry", "[craft][attention][reservation]" )
{
    clear_avatar();
    clear_map();
    map &here = get_map();
    craft_reservation_index &idx = get_craft_reservations();

    const tripoint_bub_ms origin( 60, 60, 0 );
    item backpack( itype_backpack );
    item tool( itype_test_reserve_tool_a );
    REQUIRE( backpack.put_in( tool, pocket_type::CONTAINER ).success() );
    item &on_map = here.add_item( origin, backpack );
    REQUIRE( ccb::domains::items::num_item_stacks( on_map ) == 1 );

    item &nested = *on_map.all_items_top( pocket_type::CONTAINER ).front();
    const int64_t nested_uid = nested.uid().get_value();
    REQUIRE( nested_uid != 0 );

    GIVEN( "a reserved item nested inside a free container" ) {
        craft_reservation_index::record rec;
        rec.craft_uid = 100;
        rec.provider_item_uids.push_back( nested_uid );
        rec.expires_at = calendar::turn + 1_hours;
        idx.set( rec );

        THEN( "the ancestry predicate hides the whole container" ) {
            CHECK( craft_reservation::contains_reserved( on_map ) );
        }
    }
}


TEST_CASE( "craft_data_persists_reservation_fields", "[craft][attention][reservation][persist]" )
{
    clear_avatar();
    clear_map();
    map &here = get_map();

    item ingredient( itype_water, calendar::turn, 1, &g->runtime() );
    item built( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );

    const tripoint_abs_ms tile = here.get_abs( tripoint_bub_ms( 60, 60, 0 ) );
    const time_point expiry = calendar::turn + 1_hours;

    craft_reservation::binding item_binding;
    item_binding.group_index = 0;
    item_binding.alternative_index = 0;
    item_binding.req = craft_reservation::requirement_kind::quality;
    item_binding.qual = qual_BOIL;
    item_binding.level = 1;
    item_binding.group_count = 1;
    item_binding.kind = craft_reservation::provider_kind::item;
    item_binding.provider_uid = 4242;

    craft_reservation::binding intrinsic_binding;
    intrinsic_binding.group_index = 0;
    intrinsic_binding.alternative_index = 0;
    intrinsic_binding.req = craft_reservation::requirement_kind::quality;
    intrinsic_binding.qual = qual_BOIL;
    intrinsic_binding.level = 1;
    intrinsic_binding.group_count = 1;
    intrinsic_binding.kind = craft_reservation::provider_kind::intrinsic;
    intrinsic_binding.intrinsic_owner = get_avatar().getID();
    intrinsic_binding.occurrence_slot = 0;

    ccb::domains::items::set_reservations( built,  { item_binding, intrinsic_binding } );
    ccb::domains::items::set_reserved_tile( built,  tile );
    ccb::domains::items::set_reservation_expiry( built,  expiry );
    ccb::domains::items::set_reservation_search_attempts( built,  3 );
    ccb::domains::items::set_reservation_pool_fingerprint( built,  0x1234abcdULL );
    ccb::domains::items::set_reservation_pause_reason( built,  2 );
    const int64_t token = ccb::domains::items::reservation_owner_token( built );
    REQUIRE( token != 0 );

    std::ostringstream ss;
    JsonOut jsout( ss );
    built.serialize( jsout );

    item restored;
    restored.deserialize( json_loader::from_string( ss.str() ).get_object() );
    REQUIRE( restored.is_craft() );

    CHECK( ccb::domains::items::peek_reservation_owner_token( restored ) == token );
    CHECK( ccb::domains::items::get_reserved_tile( restored ) == tile );
    CHECK( ccb::domains::items::get_reservation_expiry( restored ) == expiry );
    CHECK( ccb::domains::items::get_reservation_search_attempts( restored ) == 3 );
    CHECK( ccb::domains::items::get_reservation_pool_fingerprint( restored ) == 0x1234abcdULL );
    CHECK( ccb::domains::items::get_reservation_pause_reason( restored ) == 2 );

    REQUIRE( ccb::domains::items::get_reservations( restored ).size() == 2 );
    const craft_reservation::binding &r_item = ccb::domains::items::get_reservations( restored )[0];
    CHECK( r_item.kind == craft_reservation::provider_kind::item );
    CHECK( r_item.provider_uid == 4242 );
    CHECK( r_item.qual == qual_BOIL );
    CHECK( r_item.level == 1 );
    CHECK( r_item.occurrence_slot == -1 );

    const craft_reservation::binding &r_intrinsic = ccb::domains::items::get_reservations( restored )[1];
    CHECK( r_intrinsic.kind == craft_reservation::provider_kind::intrinsic );
    CHECK( r_intrinsic.intrinsic_owner == get_avatar().getID() );
    CHECK( r_intrinsic.occurrence_slot == 0 );
    CHECK( r_intrinsic.pseudo_type.is_null() );
}


TEST_CASE( "craft_data_omits_unset_reservation_fields", "[craft][attention][reservation][persist]" )
{
    item ingredient( itype_water, calendar::turn, 1, &g->runtime() );
    item built( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
    REQUIRE( built.is_craft() );

    std::ostringstream ss;
    JsonOut jsout( ss );
    built.serialize( jsout );
    const std::string out = ss.str();

    CHECK( out.find( "reservations" ) == std::string::npos );
    CHECK( out.find( "reserved_tile" ) == std::string::npos );
    CHECK( out.find( "reservation_owner" ) == std::string::npos );
    CHECK( out.find( "reservation_expires_at" ) == std::string::npos );
}


TEST_CASE( "craft_data_reservation_owner_token_is_stable_and_unique",
           "[craft][attention][reservation][persist]" )
{
    item ingredient( itype_water, calendar::turn, 1, &g->runtime() );
    item first( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
    item second( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
    REQUIRE( first.is_craft() );
    REQUIRE( second.is_craft() );

    GIVEN( "a craft that has been asked for its token" ) {
        const int64_t token = ccb::domains::items::reservation_owner_token( first );

        THEN( "asking again returns the same value" ) {
            CHECK( ccb::domains::items::reservation_owner_token( first ) == token );
        }

        THEN( "another craft gets a different one" ) {
            CHECK( ccb::domains::items::reservation_owner_token( second ) != token );
        }

        THEN( "the token survives the copy that picking a craft up performs" ) {
            // The copy is the subject: item_uid regenerates, the token must not.
            // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
            item copied( first );
            CHECK( ccb::domains::items::peek_reservation_owner_token( copied ) == token );
            CHECK( copied.uid().get_value() != first.uid().get_value() );
        }
    }

    GIVEN( "a craft nobody has claimed" ) {
        THEN( "peeking does not allocate" ) {
            CHECK( ccb::domains::items::peek_reservation_owner_token( second ) == 0 );
        }
    }
}


TEST_CASE( "reservation_index_rebuilds_from_craft_state",
           "[craft][attention][reservation][persist]" )
{
    clear_avatar();
    clear_map();
    map &here = get_map();
    craft_reservation_index &idx = get_craft_reservations();

    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_abs_ms abs_origin = here.get_abs( origin );
    const tripoint_abs_ms provider_tile = here.get_abs( tripoint_bub_ms( 61, 60, 0 ) );

    item ingredient( itype_water, calendar::turn );
    item placed( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );

    craft_reservation::binding item_binding;
    item_binding.kind = craft_reservation::provider_kind::item;
    item_binding.provider_uid = 4242;

    // Two bindings, one provider: release is reference counted.
    craft_reservation::binding same_provider = item_binding;

    craft_reservation::binding furn_binding;
    furn_binding.kind = craft_reservation::provider_kind::furniture;
    furn_binding.tile = provider_tile;

    craft_reservation::binding shared_binding;
    shared_binding.kind = craft_reservation::provider_kind::environment;
    shared_binding.occurrence_slot = 0;

    ccb::domains::items::set_reservations( on_map,  { item_binding, same_provider, furn_binding, shared_binding } );
    ccb::domains::items::set_reserved_tile( on_map,  abs_origin );
    ccb::domains::items::set_reservation_expiry( on_map,  calendar::turn + 1_hours );
    const int64_t token = ccb::domains::items::reservation_owner_token( on_map );

    item_location loc( map_cursor( here, abs_origin ), &on_map );
    idx.rebuild_for_craft( loc );

    THEN( "indexed providers are claimed" ) {
        CHECK( idx.is_reserved_uid( 4242 ) );
        CHECK( idx.provider_tile_reserved( provider_tile ) );
        CHECK( idx.craft_site_reserved( abs_origin ) );
    }

    THEN( "the duplicate binding collapses to one entry" ) {
        const craft_reservation_index::record *rec = idx.find( token );
        REQUIRE( rec != nullptr );
        CHECK( rec->provider_item_uids.size() == 1 );
    }

    THEN( "shared providers are recorded on the craft but never indexed" ) {
        const craft_reservation_index::record *rec = idx.find( token );
        REQUIRE( rec != nullptr );
        CHECK( rec->provider_part_uids.empty() );
        CHECK( ccb::domains::items::get_reservations( on_map ).size() == 4 );
    }

    THEN( "the record copies the craft's lease rather than minting one" ) {
        const craft_reservation_index::record *rec = idx.find( token );
        REQUIRE( rec != nullptr );
        CHECK( rec->expires_at == ccb::domains::items::get_reservation_expiry( on_map ) );
    }
}


TEST_CASE( "reservation_index_rebuild_honours_a_lapsed_lease",
           "[craft][attention][reservation][persist]" )
{
    clear_avatar();
    clear_map();
    map &here = get_map();
    craft_reservation_index &idx = get_craft_reservations();

    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_abs_ms abs_origin = here.get_abs( origin );

    item ingredient( itype_water, calendar::turn );
    item placed( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );

    craft_reservation::binding b;
    b.kind = craft_reservation::provider_kind::item;
    b.provider_uid = 4242;
    ccb::domains::items::set_reservations( on_map,  { b } );
    ccb::domains::items::set_reservation_expiry( on_map,  calendar::turn - 1_minutes );
    ccb::domains::items::reservation_owner_token( on_map );

    item_location loc( map_cursor( here, abs_origin ), &on_map );
    idx.rebuild_for_craft( loc );

    THEN( "the craft reclaims nothing, so load order cannot decide ownership" ) {
        CHECK_FALSE( idx.is_reserved_uid( 4242 ) );
    }
}


TEST_CASE( "reservation_index_retakes_a_claim_the_incumbent_released",
           "[craft][attention][reservation][lifecycle]" )
{
    clear_avatar();
    clear_map();

    const int64_t provider = 987654321;
    craft_reservation_index &idx = get_craft_reservations();

    craft_reservation_index::record incumbent;
    incumbent.craft_uid = 111;
    incumbent.expires_at = calendar::turn + 1_hours;
    incumbent.provider_item_uids.push_back( provider );

    craft_reservation_index::record loser;
    loser.craft_uid = 222;
    loser.expires_at = calendar::turn + 1_hours;
    loser.provider_item_uids.push_back( provider );

    GIVEN( "two live records naming one provider" ) {
        idx.set( incumbent );
        idx.set( loser );
        REQUIRE( idx.record_for_item_uid( provider ) != nullptr );
        REQUIRE( idx.record_for_item_uid( provider )->craft_uid == 111 );

        WHEN( "the incumbent releases and the loser refreshes unchanged" ) {
            idx.erase( 111 );
            REQUIRE_FALSE( idx.is_reserved_uid( provider ) );
            idx.set( loser );

            THEN( "the loser takes the claim rather than leaving it free" ) {
                CHECK( idx.is_reserved_uid( provider ) );
            }
        }
    }
}


TEST_CASE( "reservation_keeps_claims_a_shift_did_not_walk",
           "[craft][attention][reservation][lifecycle]" )
{
    clear_avatar();
    clear_map();
    map &here = get_map();

    GIVEN( "a claim held by a craft this bubble does not hold" ) {
        craft_reservation_index::record held;
        held.craft_uid = 424242;
        held.expires_at = calendar::turn + 1_hours;
        held.provider_item_uids.push_back( 987654321 );
        get_craft_reservations().set( held );
        REQUIRE( get_craft_reservations().is_reserved_uid( 987654321 ) );

        WHEN( "the map shifts" ) {
            here.shift( point_rel_sm::east );

            THEN( "the claim survives, since the shift walked a bubble without it" ) {
                CHECK( get_craft_reservations().is_reserved_uid( 987654321 ) );
            }
        }
    }
}


TEST_CASE( "craft_bindings_survive_a_batched_reload", "[craft][attention][reservation][persist]" )
{
    clear_avatar();
    clear_map();

    // operator* scales components and tool charges, not qualities.
    item ingredient( itype_water, calendar::turn );
    item built( &recipe_water_clean_test_unattended_boil.obj(), 4, ingredient );
    REQUIRE( built.is_craft() );

    const std::vector<std::vector<quality_requirement>> &quals =
        recipe_water_clean_test_unattended_boil.obj().steps()[0].requirements.get_qualities();
    REQUIRE( quals.size() == 1 );
    REQUIRE( quals[0][0].count == 1 );

    craft_reservation::binding b;
    b.group_index = 0;
    b.alternative_index = 0;
    b.req = craft_reservation::requirement_kind::quality;
    b.qual = quals[0][0].type;
    b.level = quals[0][0].level;
    b.group_count = quals[0][0].count;
    b.kind = craft_reservation::provider_kind::item;
    b.provider_uid = 4242;
    ccb::domains::items::set_reservations( built,  { b } );
    ccb::domains::items::set_reservation_expiry( built,  calendar::turn + 1_hours );

    std::ostringstream ss;
    JsonOut jsout( ss );
    built.serialize( jsout );

    item restored;
    restored.deserialize( json_loader::from_string( ss.str() ).get_object() );
    REQUIRE( restored.is_craft() );

    THEN( "the binding is kept rather than dropped as stale" ) {
        CHECK( ccb::domains::items::get_reservations( restored ).size() == 1 );
    }

    THEN( "the recorded count is the unscaled one" ) {
        REQUIRE( ccb::domains::items::get_reservations( restored ).size() == 1 );
        CHECK( ccb::domains::items::get_reservations( restored )[0].group_count == 1 );
    }
}


TEST_CASE( "reserved_items_are_marked_in_use", "[craft][attention][reservation][ui]" )
{
    clear_avatar();
    clear_map();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );

    item &reserved = here.add_item( origin, item( itype_pot ) );
    item &spare = here.add_item( origin, item( itype_pot ) );

    craft_reservation_index::record rec;
    rec.craft_uid = 4242;
    rec.provider_item_uids.push_back( reserved.uid().get_value() );
    rec.expires_at = calendar::turn + 1_hours;
    get_craft_reservations().set( rec );

    THEN( "the reserved item is marked" ) {
        CHECK( reserved.tname().find( "in use" ) != std::string::npos );
    }

    THEN( "an identical free one beside it is not" ) {
        CHECK( spare.tname().find( "in use" ) == std::string::npos );
    }
}


TEST_CASE( "reserved_tiles_refuse_construction_from_a_record",
           "[craft][attention][reservation][tile]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms site_pos( 60, 60, 0 );
    const tripoint_bub_ms provider_pos( 61, 60, 0 );
    const tripoint_bub_ms free_pos( 63, 60, 0 );
    // check_empty refuses a tile a creature stands on, so keep the avatar off all three.
    u.setpos( here, tripoint_bub_ms( 55, 55, 0 ) );

    for( const tripoint_bub_ms &p : {
             site_pos, provider_pos, free_pos
         } ) {
        here.ter_set( p, ter_t_dirt );
    }
    const construction &con = construction_test_constr_pit_shallow.obj();
    REQUIRE( can_construct( here, con, site_pos ) );

    craft_reservation_index::record rec;
    rec.craft_uid = 4242;
    rec.craft_tile = here.get_abs( site_pos );
    rec.provider_tiles.push_back( here.get_abs( provider_pos ) );
    rec.expires_at = calendar::turn + 1_hours;
    get_craft_reservations().set( rec );

    THEN( "the craft site is refused" ) {
        CHECK_FALSE( can_construct( here, con, site_pos ) );
    }

    THEN( "a tile supplying a provider is refused too" ) {
        CHECK_FALSE( can_construct( here, con, provider_pos ) );
    }

    THEN( "an unrelated tile is still buildable" ) {
        CHECK( can_construct( here, con, free_pos ) );
    }
}


TEST_CASE( "craft_relocation_rekeys_its_schedule_and_site_lock",
           "[craft][attention][reservation][lifecycle]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms landing( 62, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_only_unattended.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );
    // Without storage, obtain falls through i_add to wield, which carries a re-key hook
    // of its own; every obtain below would then pass whatever the wrapper does.
    u.wear_item( item( itype_debug_backpack ) );

    craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
    REQUIRE( ccb::domains::items::get_reservations( on_map ).empty() );
    REQUIRE( get_craft_reservations().craft_site_reserved( here.get_abs( origin ) ) );

    GIVEN( "the craft is carried to another tile and put down" ) {
        item_location carried = loc.obtain( u );
        REQUIRE( carried );
        // Not wielded, so the wield hook is not what re-keyed it.
        REQUIRE( u.get_wielded_item().get_item() != carried.get_item() );
        item_location dropped = here.add_item_or_charges_ret_loc( landing, *carried );
        carried.remove_item();
        REQUIRE( dropped );
        craft_relocated( dropped );

        THEN( "the tile it left is buildable again" ) {
            CHECK_FALSE( get_craft_reservations().craft_site_reserved( here.get_abs( origin ) ) );
        }

        THEN( "the tile it landed on is locked" ) {
            CHECK( ccb::domains::items::get_reserved_tile( *(dropped) ) == here.get_abs( landing ) );
            CHECK( get_craft_reservations().craft_site_reserved( here.get_abs( landing ) ) );
        }

        THEN( "it is still polling under its new identity" ) {
            CHECK( get_item_wakeups().is_scheduled( dropped->uid().get_value(),
                                                    item_wakeup_kind::env_check ) );
        }
    }

    GIVEN( "the craft is dropped through the drop activity" ) {
        const tripoint_bub_ms drop_pos( 61, 61, 0 );
        item_location carried = loc.obtain( u );
        REQUIRE( carried );
        REQUIRE_FALSE( ccb::domains::items::get_reserved_tile( *(carried) ).has_value() );
        const std::list<item> to_drop{ *carried };
        carried.remove_item();
        const std::vector<item_location> dropped =
            drop_on_map( u, item_drop_reason::deliberate, to_drop, &here, drop_pos );
        REQUIRE( dropped.size() == 1 );

        THEN( "the landing site re-keys itself with no explicit call" ) {
            CHECK( get_item_wakeups().is_scheduled( dropped.front()->uid().get_value(),
                                                    item_wakeup_kind::env_check ) );
            CHECK( ccb::domains::items::get_reserved_tile( *(dropped.front()) ) == here.get_abs( drop_pos ) );
            CHECK( get_craft_reservations().craft_site_reserved( here.get_abs( drop_pos ) ) );
        }
    }

    GIVEN( "the craft is inserted into a container on the ground" ) {
        const tripoint_bub_ms crate_pos( 61, 61, 0 );
        item &crate = here.add_item( crate_pos, item( itype_backpack ) );
        item_location holster( map_cursor( here, here.get_abs( crate_pos ) ), &crate );
        item_location carried = loc.obtain( u );
        REQUIRE( carried );
        drop_locations to_insert;
        to_insert.emplace_back( carried, 1 );
        insert_item_activity_actor actor( holster, to_insert );
        player_activity act;
        actor.finish( act, u );

        item *inside = nullptr;
        for( item *held : crate.all_items_top( pocket_type::CONTAINER ) ) {
            if( held->is_craft() ) {
                inside = held;
            }
        }
        REQUIRE( inside != nullptr );

        THEN( "the site lock names the container's tile, not the character" ) {
            CHECK( get_item_wakeups().is_scheduled( inside->uid().get_value(),
                                                    item_wakeup_kind::env_check ) );
            CHECK( ccb::domains::items::get_reserved_tile( *(inside) ) == here.get_abs( crate_pos ) );
        }
    }

    GIVEN( "the craft is thrown to a clear tile" ) {
        const tripoint_bub_ms target( 60, 63, 0 );
        item_location carried = loc.obtain( u );
        REQUIRE( carried );
        const item thrown = *carried;
        carried.remove_item();
        u.set_str_bonus( 10 );
        u.throw_item( target, thrown );

        item *landed = nullptr;
        tripoint_bub_ms landing_tile;
        for( const tripoint_bub_ms &p : here.points_in_radius( target, 3 ) ) {
            for( item &ground : here.i_at( p ) ) {
                if( ground.is_craft() ) {
                    landed = &ground;
                    landing_tile = p;
                }
            }
        }
        REQUIRE( landed != nullptr );

        THEN( "the landing re-keys the schedule and the site lock" ) {
            CHECK( get_item_wakeups().is_scheduled( landed->uid().get_value(),
                                                    item_wakeup_kind::env_check ) );
            CHECK( ccb::domains::items::get_reserved_tile( *(landed) ) == here.get_abs( landing_tile ) );
        }
    }

    GIVEN( "the craft rides in vehicle cargo" ) {
        const tripoint_bub_ms cart_pos( 65, 60, 0 );
        vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart, cart_pos,
                                          0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( cart != nullptr );
        std::optional<vpart_reference> cargo = here.veh_at( here.get_abs( cart_pos ) ).cargo();
        REQUIRE( cargo );
        item_location carried = loc.obtain( u );
        REQUIRE( carried );
        std::optional<vehicle_stack::iterator> in_cargo =
            cargo->vehicle().add_item( here, cargo->part(), *carried );
        carried.remove_item();
        REQUIRE( in_cargo );
        item_location cargo_loc( vehicle_cursor( cargo->vehicle(), cargo->part_index() ),
                                 & **in_cargo );
        // The vehicle add copies; re-key once the way the stow hook does, so the GIVENs
        // below start from a coherent schedule.
        craft_relocated( cargo_loc );
        REQUIRE( get_item_wakeups().is_scheduled( cargo_loc->uid().get_value(),
                item_wakeup_kind::env_check ) );
        REQUIRE( ccb::domains::items::get_reserved_tile( *(cargo_loc) ) == here.get_abs( cart_pos ) );

        WHEN( "it is obtained out of the cargo" ) {
            item_location taken = cargo_loc.obtain( u );
            REQUIRE( taken );
            REQUIRE( u.get_wielded_item().get_item() != taken.get_item() );

            THEN( "it polls under its new identity and holds no site lock" ) {
                CHECK( get_item_wakeups().is_scheduled( taken->uid().get_value(),
                                                        item_wakeup_kind::env_check ) );
                CHECK_FALSE( ccb::domains::items::get_reserved_tile( *(taken) ).has_value() );
            }
        }

        WHEN( "the vehicle moves without the craft being touched" ) {
            const int64_t uid_before = cargo_loc->uid().get_value();
            const tripoint_abs_ms old_abs = cargo_loc.pos_abs();
            REQUIRE( ccb::domains::maps::displace_vehicle( here,  *cart, tripoint_rel_ms( 2, 0, 0 ) ) );
            item *riding = nullptr;
            for( item &it : cargo->items() ) {
                if( it.is_craft() ) {
                    riding = &it;
                }
            }
            REQUIRE( riding != nullptr );
            item_location moved_loc( vehicle_cursor( cargo->vehicle(),
                    cargo->part_index() ), riding );
            const tripoint_abs_ms moved_abs = moved_loc.pos_abs();
            REQUIRE( moved_abs != old_abs );

            THEN( "nothing was copied, and the lock lags on the tile it left" ) {
                CHECK( riding->uid().get_value() == uid_before );
                CHECK( get_item_wakeups().is_scheduled( uid_before,
                                                        item_wakeup_kind::env_check ) );
                CHECK( get_craft_reservations().craft_site_reserved( old_abs ) );
                CHECK_FALSE( get_craft_reservations().craft_site_reserved( moved_abs ) );
            }

            WHEN( "the next poll runs" ) {
                craft_actualize_scheduled( *riding, item_wakeup_kind::env_check,
                                           calendar::turn + 1_minutes, moved_loc );

                THEN( "the site lock follows to the tile the craft now occupies" ) {
                    CHECK( ccb::domains::items::get_reserved_tile( *(riding) ) == moved_abs );
                    CHECK( get_craft_reservations().craft_site_reserved( moved_abs ) );
                    CHECK_FALSE( get_craft_reservations().craft_site_reserved( old_abs ) );
                }
            }
        }
    }

    GIVEN( "the hook is handed a location beneath the moved root" ) {
        // A craft type has no container pocket, so obtain can never return a location
        // whose parent is the craft itself; the below-root contract is exercised on
        // the helper directly, with the craft a sibling of the handed child.
        const tripoint_bub_ms bag_pos( 63, 63, 0 );
        item bag( itype_backpack );
        item_location carried = loc.obtain( u );
        REQUIRE( carried );
        REQUIRE( bag.put_in( *carried, pocket_type::CONTAINER ).success() );
        carried.remove_item();
        REQUIRE( bag.put_in( item( itype_2x4, calendar::turn ), pocket_type::CONTAINER ).success() );
        item &grounded_bag = here.add_item( bag_pos, bag );
        item_location bag_loc( map_cursor( here, here.get_abs( bag_pos ) ), &grounded_bag );

        item *plank = nullptr;
        item *nested_craft = nullptr;
        for( item *held : grounded_bag.all_items_top( pocket_type::CONTAINER ) ) {
            if( held->is_craft() ) {
                nested_craft = held;
            } else {
                plank = held;
            }
        }
        REQUIRE( plank != nullptr );
        REQUIRE( nested_craft != nullptr );
        REQUIRE_FALSE( get_item_wakeups().is_scheduled( nested_craft->uid().get_value(),
                item_wakeup_kind::env_check ) );

        WHEN( "a sibling's location is what reaches the hook" ) {
            craft_relocated( item_location( bag_loc, plank ) );

            THEN( "the craft is found through the ascent and re-keyed" ) {
                CHECK( get_item_wakeups().is_scheduled( nested_craft->uid().get_value(),
                                                        item_wakeup_kind::env_check ) );
                CHECK( ccb::domains::items::get_reserved_tile( *(nested_craft) ) == here.get_abs( bag_pos ) );
            }
        }
    }
    GIVEN( "a live craft whose step holds a bound provider" ) {
        const tripoint_bub_ms boil_pos( 64, 64, 0 );
        const tripoint_bub_ms pot_pos( 65, 64, 0 );
        item ingredient( itype_water, calendar::turn );
        item boil_placed( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
        item &boiling = here.add_item( boil_pos, boil_placed );
        REQUIRE( boiling.is_craft() );
        ccb::domains::items::set_current_step( boiling,  0 );
        ccb::domains::items::set_crafter_id( boiling,  u.getID() );
        ccb::domains::items::set_step_plans( boiling,  std::vector<attention_plan>( 1 ) );
        item_location boil_loc( map_cursor( here, here.get_abs( boil_pos ) ), &boiling );
        here.add_item( pot_pos, item( itype_pot ) );
        craft_stamp_passive_entry( boiling, u, calendar::turn, boil_loc );
        REQUIRE( !ccb::domains::items::get_reservations( boiling ).empty() );
        const int64_t bound_token = ccb::domains::items::peek_reservation_owner_token( boiling );
        const int64_t bound_uid = boiling.uid().get_value();
        REQUIRE( get_item_wakeups().is_scheduled( bound_uid, item_wakeup_kind::env_check ) );
        REQUIRE( get_craft_reservations().craft_site_reserved( here.get_abs( boil_pos ) ) );

        WHEN( "it is picked up" ) {
            item_location carried = boil_loc.obtain( u );
            REQUIRE( carried );
            REQUIRE( carried->is_craft() );

            THEN( "it polls under its new identity" ) {
                CHECK( carried->uid().get_value() != bound_uid );
                CHECK( get_item_wakeups().is_scheduled( carried->uid().get_value(),
                                                        item_wakeup_kind::env_check ) );
            }

            THEN( "it keeps its owner token, so the index record is not orphaned" ) {
                CHECK( ccb::domains::items::peek_reservation_owner_token( *(carried) ) == bound_token );
            }

            THEN( "a carried craft holds no site lock" ) {
                CHECK_FALSE( ccb::domains::items::get_reserved_tile( *(carried) ).has_value() );
                CHECK_FALSE( get_craft_reservations().craft_site_reserved(
                                 here.get_abs( boil_pos ) ) );
            }

            WHEN( "it is put back down somewhere else" ) {
                const tripoint_bub_ms boil_landing( 66, 64, 0 );
                item_location dropped =
                    here.add_item_or_charges_ret_loc( boil_landing, *carried );
                carried.remove_item();
                REQUIRE( dropped );
                craft_relocated( dropped );

                THEN( "the site lock follows it to the tile it landed on" ) {
                    CHECK( ccb::domains::items::get_reserved_tile( *(dropped) ) == here.get_abs( boil_landing ) );
                    CHECK( get_craft_reservations().craft_site_reserved(
                               here.get_abs( boil_landing ) ) );
                    CHECK_FALSE( get_craft_reservations().craft_site_reserved(
                                     here.get_abs( boil_pos ) ) );
                }

                THEN( "it polls under the new identity" ) {
                    CHECK( get_item_wakeups().is_scheduled( dropped->uid().get_value(),
                                                            item_wakeup_kind::env_check ) );
                }
            }
        }

        WHEN( "it is stored into a worn container" ) {
            item worn_backpack( itype_backpack );
            u.inventory_state().worn.wear_item( u, worn_backpack, false, false );
            item &worn_pack = u.inventory_state().worn.front();
            item craft_copy = boiling;
            boil_loc.remove_item();
            item_location put_loc = u.i_add( craft_copy );
            REQUIRE( put_loc );
            u.Character::store( worn_pack, *put_loc, false, 0 );

            THEN( "the nested craft is re-keyed even though the hook saw the container" ) {
                item *nested = nullptr;
                worn_pack.visit_items( [&nested]( item * node, item * ) {
                    if( node->is_craft() ) {
                        nested = node;
                        return VisitResponse::ABORT;
                    }
                    return VisitResponse::NEXT;
                } );
                REQUIRE( nested != nullptr );
                CHECK( get_item_wakeups().is_scheduled( nested->uid().get_value(),
                                                        item_wakeup_kind::env_check ) );
            }

            THEN( "a craft in a carried container holds no site lock" ) {
                CHECK_FALSE( get_craft_reservations().craft_site_reserved(
                                 here.get_abs( boil_pos ) ) );
            }
        }

        WHEN( "the container holding it is wielded" ) {
            item holder( itype_backpack );
            holder.put_in( boiling, pocket_type::CONTAINER );
            boil_loc.remove_item();
            item_location carried = u.i_add( holder );
            REQUIRE( carried );
            REQUIRE( u.wield( *carried ) );
            item_location wielded = u.get_wielded_item();
            REQUIRE( wielded );

            THEN( "the craft inside polls under its new identity" ) {
                item *nested = nullptr;
                wielded->visit_items( [&nested]( item * node, item * ) {
                    if( node->is_craft() ) {
                        nested = node;
                        return VisitResponse::ABORT;
                    }
                    return VisitResponse::NEXT;
                } );
                REQUIRE( nested != nullptr );
                CHECK( ccb::domains::items::peek_reservation_owner_token( *(nested) ) == bound_token );
                CHECK( get_item_wakeups().is_scheduled( nested->uid().get_value(),
                                                        item_wakeup_kind::env_check ) );
            }
        }
    }
}


TEST_CASE( "reservation_keeps_polling_a_site_only_step",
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
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    const time_point t0 = calendar::turn;

    GIVEN( "a grounded step holding only its craft site" ) {
        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).empty() );
        REQUIRE( ccb::domains::items::get_reserved_tile( on_map ).has_value() );
        REQUIRE( ccb::domains::items::get_env_check_at( on_map ) != calendar::before_time_starts );

        WHEN( "the first check runs" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the poll is armed again so the lease keeps sliding" ) {
                CHECK( ccb::domains::items::get_env_check_at( on_map ) != calendar::before_time_starts );
            }

            THEN( "the lease itself advanced with the completed tick" ) {
                CHECK( ccb::domains::items::get_reservation_expiry( on_map ) == t0 + 1_minutes + 1_hours );
            }
        }
    }
}


TEST_CASE( "reservation_binds_a_quality_provider_on_step_entry",
           "[craft][attention][reservation][binding]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_water, calendar::turn );
    item placed( &recipe_water_clean_test_unattended_boil.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    GIVEN( "one pot on the ground beside the craft" ) {
        item &pot = here.add_item( origin, item( itype_pot ) );
        const int64_t pot_uid = pot.uid().get_value();
        REQUIRE( pot_uid != 0 );

        WHEN( "the passive step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the step holds a binding naming that pot" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                const craft_reservation::binding &b = ccb::domains::items::get_reservations( on_map )[0];
                CHECK( b.kind == craft_reservation::provider_kind::item );
                CHECK( b.provider_uid == pot_uid );
            }

            THEN( "the binding carries the descriptor it was made against" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                const craft_reservation::binding &b = ccb::domains::items::get_reservations( on_map )[0];
                CHECK( b.req == craft_reservation::requirement_kind::quality );
                CHECK( b.qual == qual_BOIL );
                CHECK( b.level == 1 );
                CHECK( b.group_count == 1 );
            }

            THEN( "the index reports the pot reserved" ) {
                CHECK( get_craft_reservations().is_reserved_uid( pot_uid ) );
            }

            THEN( "the craft holds a live lease and a site lock" ) {
                CHECK( ccb::domains::items::get_reservation_expiry( on_map ) > calendar::turn );
                CHECK( ccb::domains::items::get_reserved_tile( on_map ) == here.get_abs( origin ) );
                CHECK( get_craft_reservations().craft_site_reserved( here.get_abs( origin ) ) );
            }

            THEN( "the poll is armed, so the binding will be revalidated" ) {
                CHECK( ccb::domains::items::get_env_check_at( on_map ) != calendar::before_time_starts );
            }
        }
    }

    GIVEN( "the only pot already reserved by another craft" ) {
        item &pot = here.add_item( origin, item( itype_pot ) );
        craft_reservation_index::record other;
        other.craft_uid = 999;
        other.provider_item_uids.push_back( pot.uid().get_value() );
        other.expires_at = calendar::turn + 1_hours;
        get_craft_reservations().set( other );
        REQUIRE( get_craft_reservations().is_reserved_uid( pot.uid().get_value() ) );

        WHEN( "the passive step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "it binds nothing and pauses" ) {
                CHECK( ccb::domains::items::get_reservations( on_map ).empty() );
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }

    GIVEN( "two equally good pots" ) {
        here.add_item( origin, item( itype_pot ) );
        here.add_item( origin, item( itype_pot ) );

        WHEN( "the passive step is entered twice from the same world" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
            REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
            const int64_t first_choice = ccb::domains::items::get_reservations( on_map )[0].provider_uid;

            THEN( "the choice is stable rather than enumeration-order dependent" ) {
                get_craft_reservations().erase( ccb::domains::items::peek_reservation_owner_token( on_map ) );
                ccb::domains::items::set_reservations( on_map,  {} );
                craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].provider_uid == first_choice );
            }
        }
    }
}


TEST_CASE( "reservation_binds_non_item_providers", "[craft][attention][reservation][binding]" )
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

    GIVEN( "furniture supplying the quality through a pseudo item" ) {
        here.furn_set( furn_pos, furn_test_f_reserve_qual );
        REQUIRE( here.furn( furn_pos ) == furn_test_f_reserve_qual );

        WHEN( "the passive step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the step binds the furniture by tile" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                const craft_reservation::binding &b = ccb::domains::items::get_reservations( on_map )[0];
                CHECK( b.kind == craft_reservation::provider_kind::furniture );
                CHECK( b.tile == here.get_abs( furn_pos ) );
                CHECK( b.furn == furn_test_f_reserve_qual );
            }

            THEN( "the provider tile is locked, and separately from the craft site" ) {
                CHECK( get_craft_reservations().provider_tile_reserved( here.get_abs( furn_pos ) ) );
                CHECK_FALSE( get_craft_reservations().provider_tile_reserved(
                                 here.get_abs( origin ) ) );
                CHECK( get_craft_reservations().craft_site_reserved( here.get_abs( origin ) ) );
            }
        }
    }

    GIVEN( "a loose tool and furniture both supplying the quality" ) {
        here.furn_set( furn_pos, furn_test_f_reserve_qual );
        here.add_item( origin, item( itype_test_reserve_tool_a ) );

        WHEN( "the passive step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "the furniture is preferred, leaving the portable tool to the player" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].kind ==
                       craft_reservation::provider_kind::furniture );
            }
        }
    }

    GIVEN( "the quality available only from the crafter's mutation" ) {
        u.set_mutation( trait_TEST_RESERVE_QUALITIES );
        REQUIRE( u.has_trait( trait_TEST_RESERVE_QUALITIES ) );

        WHEN( "the passive step is entered" ) {
            craft_stamp_passive_entry( on_map, u, calendar::turn, loc );

            THEN( "an intrinsic binding covers the group" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                const craft_reservation::binding &b = ccb::domains::items::get_reservations( on_map )[0];
                CHECK( b.kind == craft_reservation::provider_kind::intrinsic );
                CHECK( b.intrinsic_owner == u.getID() );
                CHECK( b.occurrence_slot >= 0 );
            }

            THEN( "it carries no item type, being keyed by capability" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].pseudo_type.is_null() );
            }

            THEN( "nothing is taken from anyone, so no index entry appears" ) {
                const craft_reservation_index::record *rec =
                    get_craft_reservations().find( ccb::domains::items::peek_reservation_owner_token( on_map ) );
                REQUIRE( rec != nullptr );
                CHECK( rec->provider_item_uids.empty() );
                CHECK( rec->provider_tiles.empty() );
            }
        }
    }
}


TEST_CASE( "reservation_pauses_when_a_bound_provider_disappears",
           "[craft][attention][reservation][validate]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    // The pot sits on its own tile so it can be removed without touching the craft.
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
    const time_point t0 = calendar::turn;
    craft_stamp_passive_entry( on_map, u, t0, loc );
    REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
    const int64_t bound_uid = ccb::domains::items::get_reservations( on_map )[0].provider_uid;
    const time_point lease_at_entry = ccb::domains::items::get_reservation_expiry( on_map );

    GIVEN( "the bound pot is still there" ) {
        WHEN( "the step polls" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "it keeps running and slides its lease" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
                CHECK( ccb::domains::items::get_reservation_expiry( on_map ) > lease_at_entry );
            }

            THEN( "it still holds the same provider" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].provider_uid == bound_uid );
            }
        }
    }

    GIVEN( "the bound pot is destroyed" ) {
        here.i_clear( pot_pos );

        WHEN( "the step polls" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "it pauses rather than silently rebinding" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }

            THEN( "it keeps the binding, so the identity is not forgotten" ) {
                REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
                CHECK( ccb::domains::items::get_reservations( on_map )[0].provider_uid == bound_uid );
            }

            THEN( "the lease is not slid, so a permanently paused craft still expires" ) {
                CHECK( ccb::domains::items::get_reservation_expiry( on_map ) == lease_at_entry );
            }
        }
    }

    GIVEN( "the bound pot goes out of range and comes back" ) {
        here.i_clear( pot_pos );
        craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );
        REQUIRE( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );

        WHEN( "a different pot appears" ) {
            here.add_item( pot_pos, item( itype_pot ) );
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 2_minutes, loc );

            THEN( "the step stays paused, since the replacement is a different identity" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_ownership_is_first_come", "[craft][attention][reservation][validate]" )
{
    clear_avatar();
    clear_map();
    craft_reservation_index &idx = get_craft_reservations();
    const time_point live_until = calendar::turn + 1_hours;

    GIVEN( "a live craft holding a provider" ) {
        craft_reservation_index::record first;
        first.craft_uid = 100;
        first.provider_item_uids.push_back( 4242 );
        first.expires_at = live_until;
        idx.set( first );
        REQUIRE( idx.record_for_item_uid( 4242 )->craft_uid == 100 );

        WHEN( "another live craft records the same provider" ) {
            craft_reservation_index::record second;
            second.craft_uid = 200;
            second.provider_item_uids.push_back( 4242 );
            second.expires_at = live_until;
            idx.set( second );

            THEN( "the incumbent keeps it" ) {
                CHECK( idx.record_for_item_uid( 4242 )->craft_uid == 100 );
            }

            THEN( "the newcomer sees it as claimed by another" ) {
                CHECK( idx.item_claimed_by_other( 4242, 200 ) );
            }
        }
    }
}


TEST_CASE( "reservation_ready_path_revalidates_before_completing",
           "[craft][attention][reservation][validate]" )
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
    const time_point t0 = calendar::turn;
    craft_stamp_passive_entry( on_map, u, t0, loc );
    REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );

    GIVEN( "the bound pot is destroyed just before the step comes due" ) {
        here.i_clear( pot_pos );

        WHEN( "the ready dispatch fires" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::ready_check,
                                       ccb::domains::items::get_ready_at( on_map ), loc );

            THEN( "the step pauses rather than completing with a provider that is gone" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_revalidates_non_item_providers",
           "[craft][attention][reservation][validate]" )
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

    GIVEN( "a step bound to furniture" ) {
        here.furn_set( furn_pos, furn_test_f_reserve_qual );
        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
        REQUIRE( ccb::domains::items::get_reservations( on_map )[0].kind ==
                 craft_reservation::provider_kind::furniture );

        WHEN( "the furniture is removed" ) {
            here.furn_set( furn_pos, furn_str_id::NULL_ID() );
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step pauses" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }

        WHEN( "the furniture is still there" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step keeps running" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) == calendar::before_time_starts );
            }
        }
    }

    GIVEN( "a step bound to the crafter's mutation" ) {
        u.set_mutation( trait_TEST_RESERVE_QUALITIES );
        craft_stamp_passive_entry( on_map, u, t0, loc );
        REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
        REQUIRE( ccb::domains::items::get_reservations( on_map )[0].kind ==
                 craft_reservation::provider_kind::intrinsic );

        WHEN( "the crafter walks out of range" ) {
            u.setpos( here, tripoint_bub_ms( 60 + pickup_range + 5, 60, 0 ) );
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step pauses, since an intrinsic source is admitted by range too" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }

        WHEN( "the crafter loses the mutation while still in range" ) {
            u.unset_mutation( trait_TEST_RESERVE_QUALITIES );
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            THEN( "the step pauses" ) {
                CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            }
        }
    }
}


TEST_CASE( "reservation_item_info_names_the_crafter_holding_it",
           "[craft][attention][reservation][info]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pot_pos( 61, 60, 0 );
    u.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );

    item &pot = here.add_item( pot_pos, item( itype_pot ) );

    GIVEN( "a claim recorded against the avatar" ) {
        craft_reservation_index::record rec;
        rec.craft_uid = 4242;
        rec.crafter = u.getID();
        rec.provider_item_uids.push_back( pot.uid().get_value() );
        rec.expires_at = calendar::turn + 1_hours;
        get_craft_reservations().set( rec );
        REQUIRE( get_craft_reservations().is_reserved_uid( pot.uid().get_value() ) );

        THEN( "the description says whose craft holds it" ) {
            const std::string text = ccb::domains::items::info( pot, true, &g->runtime() );
            CHECK( text.find( "a craft of yours" ) != std::string::npos );
        }
    }
}


TEST_CASE( "reservation_pause_reports_itself_once_per_transition",
           "[craft][attention][reservation][pause]" )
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
    const time_point t0 = calendar::turn;
    craft_stamp_passive_entry( on_map, u, t0, loc );
    REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );
    REQUIRE( ccb::domains::items::get_reservation_pause_reason( on_map ) == 0 );

    GIVEN( "the bound pot destroyed under a running step" ) {
        here.i_clear( pot_pos );

        // Each section clears the message log as it starts, so every tick whose output
        // is being counted has to run inside the section that counts it.
        THEN( "the pause explains itself" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );

            CHECK( ccb::domains::items::get_pause_started_at( on_map ) != calendar::before_time_starts );
            CHECK( ccb::domains::items::get_reservation_pause_reason( on_map ) != 0 );
            CHECK( Messages::size() == 1 );
        }

        THEN( "the next check fails the same way and stays quiet" ) {
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 1_minutes, loc );
            REQUIRE( ccb::domains::items::get_reservation_pause_reason( on_map ) != 0 );
            Messages::clear_messages();
            craft_actualize_scheduled( on_map, item_wakeup_kind::env_check, t0 + 2_minutes, loc );

            CHECK( Messages::size() == 0 );
        }
    }
}


TEST_CASE( "reserved_tiles_refuse_construction", "[craft][attention][reservation][tile]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms furn_pos( 61, 60, 0 );
    const tripoint_bub_ms free_pos( 63, 60, 0 );
    u.setpos( here, origin );

    item ingredient( itype_2x4, calendar::turn );
    item placed( &recipe_cudgel_test_unattended_furn_qual.obj(), 1, ingredient );
    item &on_map = here.add_item( origin, placed );
    REQUIRE( on_map.is_craft() );
    ccb::domains::items::set_current_step( on_map,  0 );
    ccb::domains::items::set_crafter_id( on_map,  u.getID() );
    ccb::domains::items::set_step_plans( on_map,  std::vector<attention_plan>( 1 ) );
    item_location loc( map_cursor( here, here.get_abs( origin ) ), &on_map );

    here.furn_set( furn_pos, furn_test_f_reserve_qual );
    craft_stamp_passive_entry( on_map, u, calendar::turn, loc );
    REQUIRE( ccb::domains::items::get_reservations( on_map ).size() == 1 );

    THEN( "the craft site is refused" ) {
        CHECK( get_craft_reservations().craft_site_reserved( here.get_abs( origin ) ) );
    }

    THEN( "the provider tile is refused" ) {
        CHECK( get_craft_reservations().provider_tile_reserved( here.get_abs( furn_pos ) ) );
    }

    THEN( "an unrelated tile is not" ) {
        CHECK_FALSE( get_craft_reservations().craft_site_reserved( here.get_abs( free_pos ) ) );
        CHECK_FALSE( get_craft_reservations().provider_tile_reserved( here.get_abs( free_pos ) ) );
    }

    THEN( "construction itself refuses the provider tile a binding claimed" ) {
        here.furn_set( furn_pos, furn_str_id::NULL_ID() );
        here.ter_set( furn_pos, ter_t_dirt );
        CHECK_FALSE( can_construct( here, construction_test_constr_pit_shallow.obj(), furn_pos ) );
    }
}
