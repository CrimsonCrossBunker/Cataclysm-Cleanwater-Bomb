#include "mp_inventory_test_helpers.h"
#include "domains/character/char_movement_ops.h"

using namespace mp_inventory_test;


TEST_CASE( "owned_safe_cracking_keeps_the_operator_and_the_saved_safe",
           "[mp_inventory_activity][safecracking_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    avatar &host = get_avatar();
    const itype_id stethoscope( "stethoscope" );
    host.i_add( item( stethoscope ) );
    REQUIRE( has_safecracking_tool( host ) );

    map &here = get_map();
    const tripoint_bub_ms origin = who.pos_bub( here );
    const tripoint_bub_ms safe = origin + tripoint::east;
    const furn_str_id locked( "f_safe_l" );
    const furn_str_id unlocked( "f_safe_c" );
    REQUIRE( here.furn_set( safe, locked ) );
    safe_interaction choice{ safe_action::crack, who.pos_abs(), here.get_abs( safe ), locked };
    const auto request = [&]() {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "safe_interaction" );
            out.member( "safe", choice );
        } );
    };
    fixture.run( who, request() );
    REQUIRE_FALSE( who.mind().activity );
    REQUIRE( here.furn( safe ) == locked );

    SECTION( "manual guessing rolls and spends the initiating player's moves once" ) {
        choice.action = safe_action::guess;
        const int host_moves = host.get_moves();
        const int owner_moves = who.get_moves();
        rng_set_engine_seed( 701 );
        const std::string guess = request();
        fixture.run( who, guess );
        CHECK( fixture.reload.refresh_observers );
        CHECK( who.get_moves() == owner_moves - to_moves<int>( 10_seconds ) );
        CHECK( host.get_moves() == host_moves );
        const auto after_guess = rng_get_engine();
        who.set_moves( owner_moves );
        fixture.run( who, guess );
        CHECK( who.get_moves() == owner_moves );
        CHECK( rng_get_engine() == after_guess );
    }
    SECTION( "tool-assisted work survives a save and refuses stale or transferred work" ) {
        who.i_add( item( stethoscope ) );
        REQUIRE( has_safecracking_tool( who ) );
        who.set_moves( 100 );
        fixture.run( who, request() );
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_CRACKING" ) );
        REQUIRE( who.mind().activity.execution() == activity_execution::authoritative );
        save_reload_activity( who );

        Character *operator_after_save = &who;
        furn_str_id expected = unlocked;
        SECTION( "the same operator unlocks the saved safe" ) {}
        SECTION( "a replaced safe is not unlocked" ) {
            expected = furn_str_id( "f_chair" );
            here.furn_set( safe, expected );
        }
        SECTION( "a different player cannot resume the work" ) {
            expected = locked;
            who.setpos( here, origin + tripoint::west, false );
            host.setpos( here, origin, false );
            host.mind().activity = std::move( who.mind().activity );
            operator_after_save = &host;
        }
        operator_after_save->mind().activity.moves_left = 1;
        operator_after_save->set_moves( 100 );
        fixture.run( *operator_after_save, fixture.request( *operator_after_save, "step" ) );
        CHECK_FALSE( operator_after_save->mind().activity );
        REQUIRE( here.furn( safe ) == expected );
        if( expected == unlocked ) {
            choice.action = safe_action::open;
            choice.furniture = unlocked;
            who.set_moves( 100 );
            fixture.run( who, request() );
            CHECK( here.furn( safe ) == furn_str_id( "f_safe_o" ) );
        }
    }
    SECTION( "an old save binds its relative target to the current actor on the first turn" ) {
        who.i_add( item( stethoscope ) );
        std::ostringstream encoded;
        JsonOut out( encoded );
        out.start_object();
        out.member( "safe", safe );
        out.member( "exp_step", 0 );
        out.end_object();
        JsonValue value = json_loader::from_string( encoded.str() );
        player_activity legacy;
        legacy.actor = safecracking_activity_actor::deserialize( value );
        legacy.moves_left = legacy.moves_total = 1;
        legacy.actor->finish( legacy, who );
        CHECK( here.furn( safe ) == unlocked );
    }
}


TEST_CASE( "owned_pit_cover_uses_one_charge_of_the_selected_plank",
           "[mp_inventory_activity][terrain_examine_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms origin = who.pos_bub( here );
    const tripoint_bub_ms pit = origin + tripoint::east;
    const tripoint_bub_ms supply = origin + tripoint::west;
    const itype_id plank_type( "2x4" );
    const ter_str_id open( "t_pit_spiked" );
    const ter_str_id covered( "t_pit_spiked_covered" );
    here.ter_set( pit, open );
    item &stock = here.add_item( supply, item( plank_type, calendar::turn, 3 ) );
    REQUIRE( stock.count() == 3 );
    item &other = here.add_item( origin, item( plank_type, calendar::turn, 2 ) );
    terrain_examine_selection choice{ terrain_examine_action::cover_pit, who.pos_abs(),
                                      here.get_abs( pit ), open,
                                      capture_item_source( who, item_location( map_cursor( get_map(), supply ), &stock ) ) };
    const auto request = [&]() {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "terrain_examine" );
            out.member( "examine", choice );
        } );
    };

    SECTION( "replaced terrain leaves both stacks intact" ) {
        here.ter_set( pit, ter_id( "t_pit_glass" ) );
        fixture.run( who, request() );
        CHECK( here.ter( pit ) == ter_str_id( "t_pit_glass" ) );
        CHECK( stock.count() == 3 );
        CHECK( other.count() == 2 );
        CHECK_FALSE( fixture.reload.refresh_observers );
    }
    SECTION( "another player's carried item is refused" ) {
        avatar &host = get_avatar();
        const item_location host_plank = host.i_add( item( plank_type, calendar::turn, 1 ) );
        choice.plank = capture_item_source( host, host_plank );
        fixture.run( who, request() );
        CHECK( here.ter( pit ) == open );
        CHECK( stock.count() == 3 );
        CHECK( host.has_charges( plank_type, 1 ) );
        CHECK_FALSE( fixture.reload.refresh_observers );
    }
    SECTION( "covering and uncovering conserve planks across replays" ) {
        const std::string cover_request = request();
        fixture.run( who, cover_request );
        REQUIRE( here.ter( pit ) == covered );
        CHECK( stock.count() == 2 );
        CHECK( other.count() == 2 );
        CHECK( fixture.reload.refresh_observers );
        const auto &tiles = fixture.reload.changed_tiles;
        CHECK( std::find( tiles.begin(), tiles.end(), here.get_abs( supply ) ) != tiles.end() );
        who.set_moves( 100 );
        fixture.run( who, cover_request );
        CHECK( stock.count() == 2 );

        choice.action = terrain_examine_action::uncover_pit;
        choice.terrain = covered;
        choice.plank.reset();
        const std::string uncover_request = request();
        fixture.run( who, uncover_request );
        REQUIRE( here.ter( pit ) == open );
        who.set_moves( 100 );
        fixture.run( who, uncover_request );
        int planks_at_feet = 0;
        for( const item &entry : here.i_at( origin ) ) {
            if( entry.typeId() == plank_type ) {
                planks_at_feet += entry.count();
            }
        }
        CHECK( planks_at_feet == 3 );
    }
}


TEST_CASE( "owned_curtain_removal_consumes_the_window_state_before_dropping_materials",
           "[mp_inventory_activity][terrain_examine_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms origin = who.pos_bub( here );
    const tripoint_bub_ms window = origin + tripoint::east;
    const ter_str_id open_window( "t_window_open" );
    here.ter_set( window, open_window );
    const terrain_examine_selection choice{ terrain_examine_action::remove_curtains, who.pos_abs(),
                                            here.get_abs( window ), open_window, std::nullopt };
    const auto request = [&]() {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "terrain_examine" );
            out.member( "examine", choice );
        } );
    };
    fixture.run( who, request() );
    REQUIRE( here.ter( window ) == ter_str_id( "t_window_no_curtains_open" ) );
    who.set_moves( 100 );
    fixture.run( who, request() );
    CHECK_FALSE( fixture.reload.refresh_observers );
    int sheets = 0;
    int nails = 0;
    for( const item &entry : here.i_at( origin ) ) {
        if( entry.typeId() == itype_id( "sheet" ) ) {
            sheets += entry.count();
        } else if( entry.typeId() == itype_id( "nail" ) ) {
            nails += entry.count();
        }
    }
    CHECK( sheets == 2 );
    CHECK( nails == 4 );
}


TEST_CASE( "reaching_deployed_furniture_below_uses_owned_choices_and_rejects_stale_requests",
           "[mp_inventory_activity][deployed_furniture_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const auto host_origin = host.pos_abs();
    const int host_moves = host.get_moves();
    const tripoint_bub_ms origin( 60, 60, 1 );
    const auto ledge = origin + tripoint::east;
    const auto below = ledge + tripoint::below;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.i_clear( origin );
    here.ter_set( ledge, ter_id( "t_open_air" ) );
    here.ter_set( below, ter_id( "t_floor" ) );
    who.setpos( here, origin, false );
    const furn_str_id furniture( GENERATE( "f_ladder", "f_aluminum_stepladder", "f_rope_up" ) );
    REQUIRE( here.furn_set( below, furniture ) );
    const itype_id recovered = furniture.obj().deployed_item;
    const auto rng = rng_get_engine();
    const auto prompt = make_ledge_move_prompt( who, here, ledge );
    CHECK( rng_get_engine() == rng );
    const auto reach = std::find_if( prompt.options.begin(),
    prompt.options.end(), []( const auto & entry ) {
        return entry.selection.action == "ledge_reach";
    } );
    REQUIRE( reach != prompt.options.end() );
    CHECK( reach->enabled );
    CHECK_FALSE( reach->confirmation.empty() );
    CHECK( reach->selection.furniture == furniture );
    CHECK( reach->selection.target == here.get_abs( below ) );
    deployed_furniture_selection choice{ reach->selection.origin, reach->selection.target, reach->selection.furniture };
    bool accepted = false;
    bool authorized = true;
    SECTION( "owner pulls up one item" ) {
        accepted = true;
    }
    SECTION( "no authority" ) {
        authorized = false;
    }
    SECTION( "no action grant" ) {
        who.set_moves( 0 );
    }
    SECTION( "operator moved since selection" ) {
        who.setpos( here, origin + tripoint::west, false );
    }
    SECTION( "furniture replaced" ) {
        here.furn_set( below, furn_str_id( "f_chair" ) );
    }
    SECTION( "floor now blocks reach" ) {
        here.ter_set( ledge, ter_id( "t_floor" ) );
    }
    SECTION( "target forged two floors down" ) {
        choice.target += tripoint::below;
    }
    SECTION( "arbitrary furniture is not recoverable" ) {
        here.furn_set( below, furn_str_id( "f_chair" ) );
        choice.furniture = furn_str_id( "f_chair" );
    }
    const auto expected_furniture = here.furn( below ).id();
    const auto actor_origin = who.pos_abs();
    const auto map_origin = here.get_abs_sub();
    const int moves = who.get_moves();
    const auto wire = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "take_down_furniture" );
        out.member( "furniture", choice );
    } );
    fixture.run( who, wire, authorized );
    CHECK( fixture.reload.refresh_observers == accepted );
    CHECK( fixture.reload.changed_tiles.size() == ( accepted ? 2 : 0 ) );
    if( accepted ) {
        CHECK( std::find( fixture.reload.changed_tiles.begin(), fixture.reload.changed_tiles.end(),
                          here.get_abs( origin ) ) != fixture.reload.changed_tiles.end() );
        CHECK( std::find( fixture.reload.changed_tiles.begin(), fixture.reload.changed_tiles.end(),
                          choice.target ) != fixture.reload.changed_tiles.end() );
    }
    CHECK( here.furn( below ).id() == ( accepted ? furn_str_id::NULL_ID() : expected_furniture ) );
    const auto count_recovered = [&]() {
        const auto items = here.i_at( origin );
        return std::count_if( items.begin(), items.end(), [&]( const item & it ) {
            return it.typeId() == recovered;
        } );
    };
    CHECK( count_recovered() == ( accepted ? 1 : 0 ) );
    fixture.run( who, wire, authorized );
    CHECK( count_recovered() == ( accepted ? 1 : 0 ) );
    CHECK( who.pos_abs() == actor_origin );
    CHECK( who.get_moves() == moves );
    CHECK( host.pos_abs() == host_origin );
    CHECK( host.get_moves() == host_moves );
    CHECK( here.get_abs_sub() == map_origin );
}


TEST_CASE( "deployed_furniture_drop_callbacks_use_operator_and_cannot_recover_the_source_twice",
           "[mp_inventory_activity][deployed_furniture_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    auto &recipient = bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 1 );
    const auto below = origin + tripoint( 1, 0, -1 );
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.i_clear( origin );
    here.ter_set( below + tripoint::above, ter_id( "t_open_air" ) );
    here.ter_set( below, ter_id( "t_floor" ) );
    here.furn_set( below, furn_str_id( "f_ladder" ) );
    who.setpos( here, origin, false );
    const deployed_furniture_selection choice{ who.pos_abs(), here.get_abs( below ), furn_str_id( "f_ladder" ) };
    // Populate the real recipient delta cache, including the lower floor.
    cata_mp::serialize_remote_player_state( recipient, { choice.target } );
    const auto adjacent = origin + tripoint::west;
    tripoint_bub_ms landing = origin;
    SECTION( "the recovered item fits at the operator's feet" ) {}
    SECTION( "a full tile forces the recovered item to overflow" ) {
        here.ter_set( adjacent, ter_id( "t_floor" ) );
        here.i_clear( adjacent );
        const item ballast( itype_id( "metal_tank" ) );
        const int tanks = ccb::domains::maps::free_volume( here,  origin ) / ballast.volume() + 1;
        for( int n = 0; n < tanks; ++n ) {
            REQUIRE_FALSE( ccb::domains::maps::add_item_unprocessed( here,  origin, ballast ).is_null() );
        }
        landing = adjacent;
    }
    itype &ladder = *const_cast<itype *>( item::find_type( itype_id( "stepladder" ) ) );
    const restore_on_out_of_scope restore_drop( ladder.drop_action );
    ladder.drop_action = use_function( "owned_furniture_drop", []( Character * actor, item *,
    const tripoint_bub_ms & ) -> std::optional<int> {
        if( !actor->maybe_get_value( "furniture_drop_seen" ) )
        {
            actor->set_value( "furniture_drop_seen", "1" );
            actor->mod_moves( -7 );
            map &here = get_map();
            const auto below = actor->pos_bub( here ) + tripoint( 1, 0, -1 );
            const deployed_furniture_selection again{
                actor->pos_abs(), here.get_abs( below ), furn_str_id( "f_ladder" )
            };
            actor->set_value( "furniture_recovered_twice",
                              take_down_deployed_furniture( *actor, here, again ) ? "1" : "0" );
            // A callback's replacement must survive completion of the old action.
            here.furn_set( below, furn_str_id( "f_aluminum_stepladder" ) );
        }
        return std::nullopt;
    } );
    const int host_moves = host.get_moves();
    const int actor_moves = who.get_moves();
    const auto wire = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "take_down_furniture" );
        out.member( "furniture", choice );
    } );
    fixture.run( who, wire );
    CHECK( who.get_moves() == actor_moves - 7 );
    CHECK( who.get_value( "furniture_recovered_twice" ).str() == "0" );
    CHECK( host.get_moves() == host_moves );
    CHECK_FALSE( host.maybe_get_value( "furniture_drop_seen" ) );
    CHECK( here.furn( below ).id() == furn_str_id( "f_aluminum_stepladder" ) );
    const auto count_ladders = [&]( const tripoint_bub_ms & position ) {
        const auto items = here.i_at( position );
        return std::count_if( items.begin(), items.end(), []( const item & it ) {
            return it.typeId() == itype_id( "stepladder" );
        } );
    };
    CHECK( count_ladders( landing ) == 1 );
    if( landing != origin ) {
        CHECK( count_ladders( origin ) == 0 );
        CHECK( std::find( fixture.reload.changed_tiles.begin(), fixture.reload.changed_tiles.end(),
                          here.get_abs( landing ) ) != fixture.reload.changed_tiles.end() );
    }
    const auto value = json_loader::from_string( cata_mp::serialize_remote_player_state( recipient,
                       fixture.reload.changed_tiles ) );
    const auto message = value.get_object();
    message.allow_omitted_members();
    bool received = false;
    for( const JsonObject cell : message.get_array( "tile_changes" ) ) {
        cell.allow_omitted_members();
        if( cell.get_int( "x" ) == choice.target.x() && cell.get_int( "y" ) == choice.target.y() &&
            cell.get_int( "z" ) == choice.target.z() ) {
            CHECK( cell.get_string( "furn" ) == "f_aluminum_stepladder" );
            received = true;
        }
    }
    CHECK( received );
}


TEST_CASE( "client_furniture_selection_does_not_mutate_the_replica_or_gameplay_rng",
           "[mp_inventory_activity][deployed_furniture_owned]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const auto target = who.pos_bub( here ) + tripoint::east;
    here.furn_set( target, furn_str_id( "f_ladder" ) );
    const deployed_furniture_selection choice{ who.pos_abs(), here.get_abs( target ), furn_str_id( "f_ladder" ) };
    who.set_moves( 100 );
    const auto rng = rng_get_engine();
    cata_mp::set_client_mode( true );
    REQUIRE( cata_mp::client_take_down_furniture( choice ) );
    CHECK( here.furn( target ).id() == choice.furniture );
    CHECK( here.i_at( target ).empty() );
    CHECK( rng_get_engine() == rng );
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
}


TEST_CASE( "peek_viewpoints_belong_to_the_map_and_never_restore_a_stale_character_position",
           "[mp_inventory_activity][peek_owned][vision]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    npc &other = fixture.remote();
    other.setpos( here, tripoint_bub_ms( 70, 70, 0 ), false );
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms first( 62, 60, 0 );
    const tripoint_bub_ms second( 64, 60, 0 );
    who.setpos( here, origin, false );
    ccb::domains::character::activate_crouch_mode( who );
    struct isolated_map : map {
        isolated_map() : map( 1, true ) {}
    } separate;
    const auto mode = who.current_movement_mode();
    const int moves = who.get_moves();
    const auto map_origin = here.get_abs_sub();
    auto expected_position = origin;
    const auto separate_position = ccb::domains::maps::observer_position( separate,  who );
    SECTION( "normal scope exit" ) {}
    bool relocate = false;
    bool replace_context = false;
    SECTION( "actor relocated by a callback or replica update" ) {
        relocate = true;
    }
    SECTION( "map context replaced" ) {
        replace_context = true;
    }
    const auto rng = rng_get_engine();
    {
        const scoped_map_viewpoint outer( here, who, here.get_abs( first ), true );
        CHECK( who.pos_bub( here ) == origin );
        CHECK( ccb::domains::maps::observer_position( here,  who ) == first );
        CHECK( ccb::domains::maps::observer_standing( here,  who ) );
        CHECK( who.current_movement_mode() == mode );
        CHECK( ccb::domains::maps::observer_position( here,  other ) == other.pos_bub( here ) );
        CHECK( ccb::domains::maps::observer_position( separate,  who ) == separate_position );
        {
            const scoped_map_viewpoint inner( here, who, here.get_abs( second ) );
            CHECK( ccb::domains::maps::observer_position( here,  who ) == second );
            CHECK_FALSE( ccb::domains::maps::observer_standing( here,  who ) );
        }
        CHECK( ccb::domains::maps::observer_position( here,  who ) == first );
        if( relocate ) {
            expected_position = origin + tripoint::south;
            who.setpos( here, expected_position, false );
            CHECK( ccb::domains::maps::observer_position( here,  who ) == who.pos_bub( here ) );
            CHECK_FALSE( ccb::domains::maps::observer_standing( here,  who ) );
        }
        if( replace_context ) {
            map_meddler::set_abs_sub( here, map_origin );
            CHECK( ccb::domains::maps::observer_position( here,  who ) == origin );
            CHECK_FALSE( ccb::domains::maps::observer_standing( here,  who ) );
        }
    }
    CHECK( who.pos_bub( here ) == expected_position );
    CHECK( ccb::domains::maps::observer_position( here,  who ) == expected_position );
    CHECK_FALSE( ccb::domains::maps::observer_standing( here,  who ) );
    CHECK( who.current_movement_mode() == mode );
    CHECK( who.get_moves() == moves );
    CHECK( rng_get_engine() == rng );
    CHECK( here.get_abs_sub() == map_origin );
}


TEST_CASE( "peek_visibility_and_target_range_follow_the_viewpoint_without_moving_the_actor",
           "[mp_inventory_activity][peek_owned][vision]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms viewpoint( 62, 60, 0 );
    const tripoint_bub_ms target( 63, 60, 0 );
    who.setpos( here, origin, false );
    for( int y = 0; y < MAPSIZE_Y; ++y ) {
        here.ter_set( tripoint_bub_ms( 61, y, 0 ), ter_id( "t_wall" ) );
    }
    monster *critter = g->place_critter_at( mtype_id( "mon_zombie" ), target );
    REQUIRE( critter );
    ccb::domains::maps::build_map_cache( here,  0 );
    CHECK( here.get_cache_ref( 0 ).seen_cache[target.x()][target.y()] == 0.0f );
    CHECK_FALSE( who.sees( here, *critter ) );
    {
        const scoped_map_viewpoint view( here, who, here.get_abs( viewpoint ) );
        ccb::domains::maps::build_map_cache( here,  0 );
        CHECK( here.get_cache_ref( 0 ).seen_cache[target.x()][target.y()] > 0.0f );
        CHECK( who.sees( here, *critter ) );
        const auto targets = ccb::domains::character::get_targetable_creatures( who,  1, false );
        CHECK( std::find( targets.begin(), targets.end(), critter ) != targets.end() );
        CHECK( who.pos_bub( here ) == origin );
    }
    ccb::domains::maps::build_map_cache( here,  0 );
    CHECK( here.get_cache_ref( 0 ).seen_cache[target.x()][target.y()] == 0.0f );
    CHECK_FALSE( who.sees( here, *critter ) );
    CHECK( who.pos_bub( here ) == origin );
}


TEST_CASE( "ledge_peek_derives_a_deep_viewpoint_without_moving_or_paying_during_preview",
           "[mp_inventory_activity][peek_owned][vision]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 2 );
    const auto ledge = origin + tripoint::east;
    const tripoint_bub_ms bottom( 61, 60, -3 );
    here.ter_set( origin, ter_id( "t_floor" ) );
    for( int z = bottom.z() + 1; z <= ledge.z(); ++z ) {
        here.ter_set( tripoint_bub_ms( ledge.xy(), z ), ter_id( "t_open_air" ) );
    }
    here.ter_set( bottom, ter_id( "t_floor" ) );
    const auto target = bottom + tripoint::east;
    here.ter_set( target, ter_id( "t_floor" ) );
    who.setpos( here, origin, false );
    const auto rng = rng_get_engine();
    const int moves = who.get_moves();
    const auto viewpoint = ledge_peek_position( who, here, here.get_abs( ledge ) );
    REQUIRE( viewpoint == here.get_abs( bottom ) );
    CHECK( rng_get_engine() == rng );
    monster *critter = g->place_critter_at( mtype_id( "mon_zombie" ), target );
    REQUIRE( critter );
    {
        const scoped_map_viewpoint view( here, who, *viewpoint );
        ccb::domains::maps::build_map_cache( here,  bottom.z() );
        CHECK( who.sees( here, *critter ) );
        CHECK( who.pos_bub( here ) == origin );
    }
    CHECK( who.get_moves() == moves );
    // Creature creation uses RNG; the pure ledge query is checked separately below.
    const auto rng_after_spawn = rng_get_engine();
    here.ter_set( ledge, ter_id( "t_floor" ) );
    CHECK_FALSE( ledge_peek_position( who, here, here.get_abs( ledge ) ) );
    CHECK( rng_get_engine() == rng_after_spawn );
}


TEST_CASE( "owned_ledge_peek_pays_once_and_synchronizes_the_selected_floor",
           "[mp_inventory_activity][peek_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    auto &peer = bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms ledge( 61, 60, 0 );
    const tripoint_bub_ms bottom( 61, 60, -2 );
    here.ter_set( ledge, ter_id( "t_open_air" ) );
    here.ter_set( ledge + tripoint::below, ter_id( "t_open_air" ) );
    here.ter_set( bottom, ter_id( "t_floor" ) );
    const auto target = bottom + tripoint::east;
    here.ter_set( target, ter_id( "t_floor" ) );
    here.add_item_or_charges( target, item( itype_id( "rock" ) ) );
    monster *critter = g->place_critter_at( mtype_id( "mon_zombie" ), target );
    REQUIRE( critter );
    const auto origin = who.pos_abs();
    const int moves = who.get_moves();
    const int host_moves = get_avatar().get_moves();
    const auto rng = rng_get_engine();
    const auto request = [&]( JsonOut & out ) {
        out.member( "kind", "ledge_peek" );
        out.member( "origin", origin );
        out.member( "ledge", here.get_abs( ledge ) );
    };
    fixture.run( who, fixture.request( who, "start", request ), false );
    CHECK_FALSE( fixture.reload.peek );
    CHECK( who.get_moves() == moves );
    const auto wire = fixture.request( who, "start", request );
    const auto result = json_loader::from_string( fixture.run( who, wire ) );
    const auto message = result.get_object();
    message.allow_omitted_members();
    REQUIRE( message.has_object( "peek" ) );
    REQUIRE( fixture.reload.peek );
    CHECK( fixture.reload.peek->owner == who.getID() );
    CHECK( fixture.reload.peek->origin == origin );
    CHECK( fixture.reload.peek->viewpoint == here.get_abs( bottom ) );
    CHECK( who.get_moves() == moves - 2 * who.get_speed() );
    fixture.run( who, wire );
    CHECK( who.get_moves() == moves - 2 * who.get_speed() );
    CHECK( who.pos_abs() == origin );
    CHECK( get_avatar().get_moves() == host_moves );
    CHECK( rng_get_engine() == rng );

    // A remote view must receive live entities and items from that floor, not
    // the replica's unrelated mapgen population. Restrict the fixture to one floor.
    peer.inventory_activity.peek = fixture.reload.peek;
    peer.inventory_activity.peek->z_range = 0;
    const auto snapshot = json_loader::from_string( cata_mp::serialize_remote_player_state( peer ) );
    const auto state = snapshot.get_object();
    state.allow_omitted_members();
    REQUIRE( state.has_object( "peek" ) );
    bool received_monster = false;
    for( const JsonObject mon : state.get_array( "monsters" ) ) {
        mon.allow_omitted_members();
        if( mon.get_int( "x" ) == critter->pos_abs().x() &&
            mon.get_int( "y" ) == critter->pos_abs().y() &&
            mon.get_int( "z" ) == critter->pos_abs().z() ) {
            received_monster = true;
        }
    }
    CHECK( received_monster );
    bool received_item = false;
    for( const JsonObject cell : state.get_array( "tile_changes" ) ) {
        cell.allow_omitted_members();
        if( cell.get_int( "x" ) == here.get_abs( target ).x() &&
            cell.get_int( "y" ) == here.get_abs( target ).y() && cell.get_int( "z" ) == target.z() ) {
            CHECK_FALSE( cell.get_array( "items" ).empty() );
            received_item = true;
        }
    }
    CHECK( received_item );
    // Revalidate the path on every state delivery, not only at the initial request.
    here.ter_set( ledge, ter_id( "t_floor" ) );
    const auto closed = json_loader::from_string( cata_mp::serialize_remote_player_state( peer ) );
    const auto closed_state = closed.get_object();
    closed_state.allow_omitted_members();
    CHECK_FALSE( closed_state.has_object( "peek" ) );
    CHECK_FALSE( peer.inventory_activity.peek );
}


TEST_CASE( "client_ledge_peek_waits_for_the_authoritative_scene_and_cancel_releases_the_view",
           "[mp_inventory_activity][peek_owned]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    const auto origin = who.pos_abs();
    const auto ledge = origin + tripoint::east;
    const auto rng = rng_get_engine();
    cata_mp::set_client_mode( true );
    who.set_moves( 100 );
    REQUIRE( cata_mp::client_peek_over_ledge( origin, ledge ) );
    CHECK( who.pos_abs() == origin );
    CHECK( rng_get_engine() == rng );
    auto &session = g->multiplayer_session();
    auto &view = session.client_inventory_activity;
    view.pending_request = 0;
    view.finished = true;
    view.peek = cata_mp::peek_authorization{ who.getID(), 7, origin, ledge, ledge, 0 };
    session.client_turn.client_waiting_for_ack = true;
    who.set_moves( 100 );
    cata_mp::client_update_inventory_activity_view();
    CHECK( view.active );
    CHECK( view.peek.has_value() );
    session.client_turn.client_waiting_for_ack = false;
    who.set_moves( 0 );
    cata_mp::client_update_inventory_activity_view();
    CHECK( view.active );
    view.cancel_requested = true;
    cata_mp::client_update_inventory_activity_view();
    CHECK_FALSE( view.active );
    CHECK_FALSE( view.peek );
    CHECK( who.pos_abs() == origin );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "stair_peek_query_and_payment_never_execute_vertical_movement",
           "[mp_inventory_activity][peek_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 2 );
    const tripoint_bub_ms destination( 61, 60, 1 );
    here.ter_set( origin, ter_id( "t_stairs_down" ) );
    here.ter_set( destination, ter_id( "t_stairs_up" ) );
    who.setpos( here, origin, false );
    who.set_moves( 1000 );
    // Native movement would try to get up before proceeding. A peek must not
    // run move_effects, move the actor/mount, or fire movement/landing callbacks.
    who.add_effect( efftype_id( "downed" ), 1_hours );
    const auto rng = rng_get_engine();
    const int stamina = who.get_stamina();
    const auto result = json_loader::from_string( fixture.run( who,
    fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "vertical_query" );
        out.member( "origin", who.pos_abs() );
        out.member( "direction", -1 );
        out.member( "peeking", true );
    } ) ) );
    const auto response = result.get_object();
    response.allow_omitted_members();
    vertical_move_prompt prompt;
    response.read( "vertical_prompt", prompt, true );
    REQUIRE( prompt.options.size() == 1 );
    const auto choice = prompt.options.front().selection;
    CHECK( choice.action == "peek" );
    CHECK( choice.target == here.get_abs( destination ) );
    CHECK( who.get_moves() == 1000 );
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "peek" );
        out.member( "origin", choice.origin );
        out.member( "target", choice.target );
        out.member( "direction", choice.direction );
    } ) );
    REQUIRE( fixture.reload.peek );
    CHECK( fixture.reload.peek->valid_for( who, here ) );
    CHECK( who.get_moves() == 1000 - 2 * who.get_speed() );
    CHECK( who.pos_bub( here ) == origin );
    CHECK( who.has_effect( efftype_id( "downed" ) ) );
    CHECK( who.get_stamina() == stamina );
    CHECK( rng_get_engine() == rng );
    here.ter_set( origin, ter_id( "t_floor" ) );
    CHECK_FALSE( fixture.reload.peek->valid_for( who, here ) );
}


TEST_CASE( "ordinary_peek_rechecks_adjacent_geometry_and_preserves_crouching",
           "[mp_inventory_activity][peek_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    who.set_movement_mode( move_mode_id( "crouch" ) );
    const auto origin = who.pos_abs();
    const auto rng = rng_get_engine();
    const auto peek = cata_mp::authorize_peek( who, here, origin, origin, 0, 1 );
    REQUIRE( peek );
    CHECK( peek->standing );
    CHECK( who.is_crouching() );
    CHECK( who.pos_abs() == origin );
    CHECK( rng_get_engine() == rng );
    who.set_moves( 1000 );
    const auto distant_target = origin + tripoint_rel_ms( 3, 0, 0 );
    CHECK_FALSE( cata_mp::authorize_peek( who, here, origin, distant_target, 0, 2 ) );
    const auto adjacent = origin + tripoint_rel_ms::east;
    here.ter_set( here.get_bub( adjacent ), ter_id( "t_wall" ) );
    CHECK_FALSE( cata_mp::authorize_peek( who, here, origin, adjacent, 0, 3 ) );
    CHECK( who.get_moves() == 1000 );
    CHECK( rng_get_engine() == rng );
    who.set_movement_mode( move_mode_id( "walk" ) );
    CHECK_FALSE( peek->valid_for( who, here ) );
}


TEST_CASE( "peek_travel_is_deferred_and_starts_at_the_real_actor",
           "[mp_inventory_activity][peek_owned][automove]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms viewpoint( 62, 60, 0 );
    const tripoint_bub_ms target( 63, 60, 0 );
    who.setpos( here, origin, false );
    here.ter_set( origin + tripoint::east, ter_id( "t_wall" ) );
    const int moves = who.get_moves();
    const auto rng = rng_get_engine();
    view_action selection;
    {
        const scoped_map_viewpoint view( here, who, here.get_abs( viewpoint ) );
        ccb::domains::maps::build_map_cache( here,  0 );
        selection = select_view_action( view_action::kind::travel, who, here, target );
        CHECK_FALSE( g->apply_view_action( selection ) );
        CHECK_FALSE( who.has_destination() );
    }
    REQUIRE( g->apply_view_action( selection ) );
    REQUIRE( who.has_destination() );
    const auto &route = ccb::domains::character::get_auto_move_route( who );
    CHECK( square_dist( origin, route.front() ) == 1 );
    CHECK( route.front() != viewpoint );
    CHECK( route.back() == target );
    CHECK( who.pos_bub( here ) == origin );
    CHECK( who.get_moves() == moves );
    CHECK( rng_get_engine() == rng );
    ccb::domains::character::clear_destination( who );
    who.setpos( here, origin + tripoint::south, false );
    CHECK_FALSE( g->apply_view_action( selection ) );
    CHECK_FALSE( who.has_destination() );
}


TEST_CASE( "peek_item_list_uses_the_view_floor_and_deferred_names_recheck_subject_identity",
           "[mp_inventory_activity][peek_owned][vision]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms viewpoint( 61, 60, -2 );
    const auto target = viewpoint + tripoint::east;
    here.ter_set( viewpoint, ter_id( "t_floor" ) );
    here.ter_set( target, ter_id( "t_floor" ) );
    who.setpos( here, origin, false );
    here.add_item_or_charges( target, item( itype_id( "rock" ) ) );
    monster *critter = g->place_critter_at( mtype_id( "mon_zombie" ), target );
    REQUIRE( critter );
    view_action selected;
    {
        const scoped_map_viewpoint view( here, who, here.get_abs( viewpoint ) );
        ccb::domains::maps::build_map_cache( here,  viewpoint.z() );
        item_tab_data items;
        items.init( who, here );
        REQUIRE( items.item_list.size() == 1 );
        CHECK( items.item_list.front()->get_selected_pos() == target - viewpoint );
        selected = select_view_action( view_action::kind::rename, who, here, target, critter );
        selected.name = "ledge observer";
        CHECK_FALSE( g->apply_view_action( selected ) );
        CHECK( critter->nickname.empty() );
    }
    REQUIRE( g->apply_view_action( selected ) );
    CHECK( critter->nickname == "ledge observer" );
    CHECK( who.pos_bub( here ) == origin );
    get_creature_tracker().remove( *critter );
    monster *replacement = g->place_critter_at( mtype_id( "mon_zombie" ), target );
    REQUIRE( replacement );
    CHECK_FALSE( g->apply_view_action( selected ) );
    CHECK( replacement->nickname.empty() );
}


TEST_CASE( "remote_monster_names_require_a_live_observation_and_replicate_without_an_action_cost",
           "[mp_inventory_activity][peek_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    auto &peer = bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms ledge( 61, 60, 0 );
    const auto viewpoint = ledge + tripoint::below;
    const auto target = viewpoint + tripoint::east;
    here.ter_set( ledge, ter_id( "t_open_air" ) );
    here.ter_set( viewpoint, ter_id( "t_floor" ) );
    here.ter_set( target, ter_id( "t_floor" ) );
    monster *critter = g->place_critter_at( mtype_id( "mon_zombie" ), target );
    REQUIRE( critter );
    const auto nid = g->multiplayer_session().replication.entity_ids.assign( *critter );
    peer.inventory_activity.peek = cata_mp::authorize_ledge_peek( who, here, who.pos_abs(),
                                   here.get_abs( ledge ), 31 );
    REQUIRE( peer.inventory_activity.peek );
    peer.inventory_activity.peek->z_range = 0;
    peer.turn.granted_this_turn = false; // A nickname is free even while AP recovers.
    const int moves = who.get_moves();
    const auto rng = rng_get_engine();
    const std::string name = "watcher \"below\"";
    const auto send = [&]( int64_t request, const std::string & nickname ) {
        std::ostringstream text;
        JsonOut out( text );
        out.start_object();
        out.member( "type", "action" );
        out.member( "action", "monster_name" );
        out.member( "subject", nid );
        out.member( "origin", who.pos_abs() );
        out.member( "target", here.get_abs( target ) );
        out.member( "peek_request", request );
        out.member( "name", nickname );
        out.end_object();
        REQUIRE( cata_mp::get_mp_queue().push( { cata_mp::mp_event::type::action, "player", text.str(), peer.admission } ) );
        cata_mp::process_mp_events();
    };
    send( 32, name );
    CHECK( critter->nickname.empty() );
    send( 31, name );
    CHECK( critter->nickname == name );
    CHECK( who.get_moves() == moves );
    CHECK( rng_get_engine() == rng );
    const auto snapshot = json_loader::from_string( cata_mp::serialize_remote_player_state( peer ) );
    const auto state = snapshot.get_object();
    state.allow_omitted_members();
    bool received = false;
    for( const JsonObject mon : state.get_array( "monsters" ) ) {
        mon.allow_omitted_members();
        if( mon.get_int( "nid" ) == static_cast<int>( nid ) ) {
            CHECK( mon.get_string( "nickname" ) == name );
            received = true;
        }
    }
    CHECK( received );
    here.ter_set( ledge, ter_id( "t_floor" ) );
    send( 31, "stale view" );
    CHECK( critter->nickname == name );
    CHECK( who.get_moves() == moves );
}


TEST_CASE( "authoritative_automove_result_retries_an_opened_door_but_not_a_blocked_or_replaced_route",
           "[mp_inventory_activity][automove]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const auto door = origin + tripoint::east;
    const auto goal = door + tripoint::east;
    who.setpos( here, origin, false );
    here.ter_set( door, ter_id( "t_door_c" ) );
    ccb::domains::character::set_destination( who,  { door, goal } );
    REQUIRE( ccb::domains::character::get_next_auto_move_direction( who ) != ACTION_NULL );
    const auto pending = capture_automove_step( who, here, here.get_abs( door ) );
    REQUIRE( pending );
    const auto rng = rng_get_engine();
    const int moves = who.get_moves();
    SECTION( "door_opened_without_moving_retries_that_same_step" ) {
        here.ter_set( door, ter_id( "t_door_o" ) );
        pending->finish( who, here, false );
        REQUIRE( ccb::domains::character::get_auto_move_route( who ).size() == 2 );
        CHECK( ccb::domains::character::get_auto_move_route( who ).front() == door );
        CHECK( ccb::domains::character::get_auto_move_route( who ).back() == goal );
    }
    SECTION( "blocked_action_does_not_skip_a_tile_or_start_destination_work" ) {
        pending->finish( who, here, false );
        CHECK_FALSE( who.has_destination() );
        CHECK_FALSE( who.mind().destination_point );
    }
    SECTION( "a_canceled_route_cannot_be_resurrected" ) {
        ccb::domains::character::clear_destination( who );
        here.ter_set( door, ter_id( "t_door_o" ) );
        pending->finish( who, here, false );
        CHECK_FALSE( who.has_destination() );
    }
    SECTION( "a_new_route_to_the_same_goal_keeps_its_own_steps" ) {
        const std::vector<tripoint_bub_ms> replacement{ origin + tripoint::south,
                door + tripoint::south, goal };
        ccb::domains::character::set_destination( who,  replacement );
        here.ter_set( door, ter_id( "t_door_o" ) );
        pending->finish( who, here, false );
        CHECK( ccb::domains::character::get_auto_move_route( who ) == replacement );
    }
    CHECK( who.pos_bub( here ) == origin );
    CHECK( who.get_moves() == moves );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "client_automove_continuation_waits_for_the_position_and_tile_ack",
           "[mp_inventory_activity][automove]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const auto door = origin + tripoint::east;
    const auto goal = door + tripoint::east;
    who.setpos( here, origin, false );
    here.ter_set( door, ter_id( "t_door_c" ) );
    ccb::domains::character::set_destination( who,  { door, goal } );
    REQUIRE( ccb::domains::character::get_next_auto_move_direction( who ) != ACTION_NULL );
    cata_mp::set_client_mode( true );
    who.set_moves( 100 );
    walk_move_choices choices;
    choices.destination = here.get_abs( door );
    REQUIRE( cata_mp::client_walk( tripoint_rel_ms::east, choices ) );
    auto &session = g->multiplayer_session();
    auto &view = session.client_inventory_activity;
    REQUIRE( view.pending_automove );
    view.pending_request = 0;
    view.finished = true;
    session.client_turn.client_waiting_for_ack = true;
    who.set_moves( 100 );
    cata_mp::client_update_inventory_activity_view();
    CHECK( view.active );
    CHECK( ccb::domains::character::get_auto_move_route( who ).front() == goal );
    // The following ordered player-state message delivers changed tiles and AP.
    here.ter_set( door, ter_id( "t_door_o" ) );
    session.client_turn.client_waiting_for_ack = false;
    cata_mp::client_update_inventory_activity_view();
    CHECK_FALSE( view.active );
    REQUIRE( ccb::domains::character::get_auto_move_route( who ).size() == 2 );
    CHECK( ccb::domains::character::get_auto_move_route( who ).front() == door );
    CHECK( who.pos_bub( here ) == origin );
    CHECK( who.get_moves() == 100 );
}


TEST_CASE( "automove_arrival_requires_the_destination_tile_and_new_routes_reset_old_expectations",
           "[mp_inventory_activity][automove]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const auto destination = origin + tripoint::east;
    who.setpos( here, origin, false );
    ccb::domains::character::set_destination( who,  { destination }, player_activity(
                activity_id( "ACT_WAIT" ), 100 ) );
    REQUIRE( ccb::domains::character::get_next_auto_move_direction( who ) != ACTION_NULL );
    REQUIRE_FALSE( who.has_destination() );

    SECTION( "last_step_in_flight_is_not_arrival" ) {
        CHECK_FALSE( ccb::domains::character::has_destination_activity( who ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( who.is_auto_moving() );
    }
    SECTION( "displacement_is_not_arrival" ) {
        who.setpos( here, origin + tripoint::south, false );
        CHECK_FALSE( ccb::domains::character::has_destination_activity( who ) );
    }
    SECTION( "actual_arrival_starts_the_activity_once" ) {
        who.setpos( here, destination, false );
        REQUIRE( ccb::domains::character::has_destination_activity( who ) );
        ccb::domains::character::start_destination_activity( who );
        CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
        CHECK_FALSE( ccb::domains::character::has_destination_activity( who ) );
        CHECK_FALSE( who.is_auto_moving() );
    }
    SECTION( "replacement_route_does_not_inherit_an_old_expected_position" ) {
        const auto relocated = origin + tripoint( 5, 5, 0 );
        who.setpos( here, relocated, false );
        ccb::domains::character::set_destination( who,  { relocated + tripoint::east } );
        CHECK( ccb::domains::character::get_next_auto_move_direction( who ) != ACTION_NULL );
    }
    SECTION( "a_distant_xy_step_with_a_z_difference_is_not_a_stair_command" ) {
        const auto invalid = origin + tripoint( 2, 0, 1 );
        ccb::domains::character::set_destination( who,  { invalid } );
        CHECK( ccb::domains::character::get_next_auto_move_direction( who ) == ACTION_NULL );
        REQUIRE( ccb::domains::character::get_auto_move_route( who ).size() == 1 );
        CHECK( ccb::domains::character::get_auto_move_route( who ).front() == invalid );
    }
    SECTION( "an_adjacent_ramp_step_keeps_its_horizontal_direction" ) {
        ccb::domains::character::set_destination( who,  { origin + tripoint( 1, 0, 1 ) } );
        CHECK( ccb::domains::character::get_next_auto_move_direction( who ) ==
               get_movement_action_from_delta( tripoint_rel_ms::east, iso_rotate::yes ) );
    }
}


TEST_CASE( "destination_activity_start_callbacks_keep_their_new_route",
           "[mp_inventory_activity][automove]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    const auto arrived = who.pos_bub() + tripoint::east;
    const auto next = arrived + tripoint::south;
    ccb::domains::character::set_destination( who,  { arrived }, player_activity(
                activity_id( "ACT_WAIT" ), 100 ) );
    REQUIRE( ccb::domains::character::get_next_auto_move_direction( who ) != ACTION_NULL );
    who.setpos( here, arrived, false );
    class route_on_start : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            Character &who;
            tripoint_bub_ms target;
            bool fired = false;
            route_on_start( Character &who, const tripoint_bub_ms &target ) : who( who ), target( target ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( !fired && event.type() == event_type::character_starts_activity &&
                    event.get<character_id>( "character" ) == who.getID() ) {
                    fired = true;
                    CHECK_FALSE( who.is_auto_moving() );
                    ccb::domains::character::set_destination( who,  { target } );
                }
            }
    } events( who, next );
    REQUIRE( ccb::domains::character::has_destination_activity( who ) );
    ccb::domains::character::start_destination_activity( who );
    REQUIRE( events.fired );
    REQUIRE( ccb::domains::character::get_auto_move_route( who ).size() == 1 );
    CHECK( ccb::domains::character::get_auto_move_route( who ).front() == next );
    CHECK( who.mind().destination_point == here.get_abs( next ) );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "native_automove_result_retries_doors_once_and_stops_at_collisions",
           "[mp_inventory_activity][automove][walking_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    const auto origin = who.pos_bub();
    const auto target = origin + tripoint::east;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( target, ter_id( "t_floor" ) );
    bool blocked = false;
    SECTION( "closed_door" ) {
        here.ter_set( target, ter_id( "t_door_c" ) );
    }
    SECTION( "wall" ) {
        here.ter_set( target, ter_id( "t_wall" ) );
        blocked = true;
    }
    SECTION( "npc_in_the_last_step" ) {
        npc &other = spawn_npc( { target.x(), target.y() }, "test_talker" );
        other.setpos( here, target, false );
        blocked = true;
    }
    who.set_moves( 1000 );
    ccb::domains::character::set_destination( who,  { target }, player_activity(
                activity_id( "ACT_WAIT" ), 100 ) );
    REQUIRE( ccb::domains::character::get_next_auto_move_direction( who ) != ACTION_NULL );
    const auto pending = capture_automove_step( who, here, here.get_abs( target ) );
    REQUIRE( pending );
    walk_move_choices choices;
    choices.destination = here.get_abs( target );
    const bool handled = avatar_action::move( who, here, tripoint_rel_ms::east, &choices );
    pending->finish( who, here, !handled );
    CHECK( who.pos_bub() == origin );
    CHECK_FALSE( ccb::domains::character::has_destination_activity( who ) );
    if( blocked ) {
        CHECK_FALSE( handled );
        CHECK_FALSE( who.is_auto_moving() );
        CHECK_FALSE( who.mind().activity );
    } else {
        REQUIRE( handled );
        REQUIRE( here.ter( target ) == ter_id( "t_door_o" ) );
        REQUIRE( ccb::domains::character::get_auto_move_route( who ).size() == 1 );
        CHECK( ccb::domains::character::get_auto_move_route( who ).front() == target );
        // The native door code already deferred the step. Reconciliation must
        // neither append a duplicate nor reject that existing retry.
        REQUIRE( ccb::domains::character::get_next_auto_move_direction( who ) != ACTION_NULL );
        const auto retry = capture_automove_step( who, here, here.get_abs( target ) );
        REQUIRE( retry );
        const bool walked = avatar_action::move( who, here, tripoint_rel_ms::east, &choices );
        retry->finish( who, here, !walked );
        CHECK( who.pos_bub() == target );
        CHECK( ccb::domains::character::has_destination_activity( who ) );
    }
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "client_last_automove_step_waits_for_position_before_destination_work",
           "[mp_inventory_activity][automove]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const auto target = origin + tripoint::east;
    who.setpos( here, origin, false );
    ccb::domains::character::set_destination( who,  { target }, player_activity(
                activity_id( "ACT_WAIT" ), 100 ) );
    REQUIRE( ccb::domains::character::get_next_auto_move_direction( who ) != ACTION_NULL );
    cata_mp::set_client_mode( true );
    who.set_moves( 100 );
    walk_move_choices choices;
    choices.destination = here.get_abs( target );
    REQUIRE( cata_mp::client_walk( tripoint_rel_ms::east, choices ) );
    auto &session = g->multiplayer_session();
    auto &view = session.client_inventory_activity;
    REQUIRE( view.pending_automove );
    view.pending_request = 0;
    view.finished = true;
    session.client_turn.client_waiting_for_ack = true;
    who.set_moves( 100 );
    cata_mp::client_update_inventory_activity_view();
    CHECK( view.active );
    CHECK_FALSE( ccb::domains::character::has_destination_activity( who ) );
    const bool arrived = GENERATE( false, true );
    if( arrived ) {
        who.setpos( here, target, false );
    }
    session.client_turn.client_waiting_for_ack = false;
    cata_mp::client_update_inventory_activity_view();
    CHECK_FALSE( view.active );
    CHECK( ccb::domains::character::has_destination_activity( who ) == arrived );
    CHECK( who.is_auto_moving() == arrived );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.get_moves() == 100 );
}


TEST_CASE( "native_deferred_work_preserves_the_retry_without_reviving_a_replaced_route",
           "[mp_inventory_activity][automove]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    const auto target = who.pos_bub() + tripoint::east;
    here.ter_set( target, ter_id( "t_rock" ) );
    ccb::domains::character::set_destination( who,  { target } );
    REQUIRE( ccb::domains::character::get_next_auto_move_direction( who ) != ACTION_NULL );
    const auto pending = capture_automove_step( who, here, here.get_abs( target ) );
    REQUIRE( pending );
    who.assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
    REQUIRE( ccb::domains::character::defer_move( who,  target ) );
    SECTION( "native_work_has_already_deferred_the_step" ) {
        pending->finish( who, here, false );
        REQUIRE( ccb::domains::character::get_auto_move_route( who ).size() == 1 );
        CHECK( ccb::domains::character::get_auto_move_route( who ).front() == target );
        CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    }
    SECTION( "a_replacement_route_survives_an_old_failed_movement" ) {
        const auto replacement = who.pos_bub() + tripoint::south;
        ccb::domains::character::set_destination( who,  { replacement } );
        pending->finish( who, here, true );
        REQUIRE( ccb::domains::character::get_auto_move_route( who ).size() == 1 );
        CHECK( ccb::domains::character::get_auto_move_route( who ).front() == replacement );
    }
    SECTION( "manual_deferred_mining_also_has_a_real_route" ) {
        ccb::domains::character::clear_destination( who );
        REQUIRE( ccb::domains::character::defer_move( who,  target ) );
        CHECK( who.is_auto_moving() );
        CHECK( who.mind().destination_point == here.get_abs( target ) );
        CHECK_FALSE( ccb::domains::character::has_destination_activity( who ) );
    }
}
