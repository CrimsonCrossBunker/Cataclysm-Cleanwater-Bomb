#include "mp_inventory_test_helpers.h"

using namespace mp_inventory_test;


TEST_CASE( "owned_vehicle_folding_retains_operator_vehicle_and_part_identity",
           "[mp_inventory_activity][vehicle_fold_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 90, 90, 0 ) );
    const auto position = who.pos_bub() + tripoint::east;
    vehicle &target = owned_foldable_vehicle( who, position );
    const int64_t original_id = target.uid().get_value();
    auto choice = control_choice( who, target, "fold" );
    choice.position = here.get_abs( position );
    const std::string request = control_request( fixture, who, choice );
    fixture.run( who, request );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_VEHICLE_FOLD" ) );
    const int original_time = who.mind().activity.moves_left;
    fixture.run( who, request ); // A replay must not restart the job.
    CHECK( who.mind().activity.moves_left == original_time );
    save_reload_activity( who );
    bool fold = true;
    int64_t replacement_id = 0;
    SECTION( "same saved operator and vehicle" ) {}
    SECTION( "another vehicle replaces it at the same tile" ) {
        fold = false;
        here.destroy_vehicle( &target );
        replacement_id = owned_foldable_vehicle( who, position ).uid().get_value();
    }
    SECTION( "anchor part replaced without changing its type" ) {
        fold = false;
        item replacement( target.part( 0 ).get_base() );
        target.part( 0 ).set_base( std::move( replacement ) );
    }
    SECTION( "vehicle moved away" ) {
        fold = false;
        ccb::domains::maps::displace_vehicle( here,  target, tripoint_rel_ms( 4, 0, 0 ) );
    }
    SECTION( "operator moved out of reach" ) {
        fold = false;
        who.setpos( here, who.pos_bub() + tripoint( 10, 0, 0 ), false );
    }
    SECTION( "vehicle locked after work began" ) {
        fold = false;
        target.is_locked = true;
    }
    SECTION( "a copied activity cannot fold for another body" ) {
        npc &other = fixture.remote();
        other.setpos( here, who.pos_bub() + tripoint::south, false );
        other.mind().activity = who.mind().activity;
        other.mind().activity.actor->finish( other.mind().activity, other );
        CHECK_FALSE( other.mind().activity );
        REQUIRE( vehicle::find_vehicle_by_uid( here, original_id ) );
        CHECK( here.i_at( position ).empty() );
    }
    SECTION( "legacy position-only activity does not adopt a replacement" ) {
        fold = false;
        std::ostringstream stream;
        JsonOut out( stream );
        out.start_object();
        out.member( "target_pos", position );
        out.member( "folding_time", ccb::domains::vehicles::topology::folding_time( target ) );
        out.end_object();
        JsonValue value = json_loader::from_string( stream.str() );
        const auto legacy = vehicle_folding_activity_actor::deserialize( value );
        who.mind().activity = player_activity( *legacy );
    }
    REQUIRE( who.mind().activity.actor );
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK_FALSE( who.mind().activity );
    CHECK( here.i_at( position ).size() == ( fold ? 1 : 0 ) );
    if( fold ) {
        CHECK_FALSE( vehicle::find_vehicle_by_uid( here, original_id ) );
        REQUIRE( here.i_at( position ).begin()->typeId() == itype_id( "generic_folded_vehicle" ) );
    } else {
        CHECK( vehicle::find_vehicle_by_uid( here, replacement_id ? replacement_id : original_id ) );
    }
}


TEST_CASE( "folding_settles_cargo_and_vehicle_before_drop_callbacks_can_replace_work",
           "[mp_inventory_activity][vehicle_fold_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 90, 90, 0 ) );
    const auto position = who.pos_bub() + tripoint::east;
    vehicle &target = owned_foldable_vehicle( who, position );
    const int64_t original_id = target.uid().get_value();
    const auto cargo_parts = target.get_any_parts( VPFLAG_CARGO );
    REQUIRE_FALSE( empty( cargo_parts ) );
    const vpart_reference cargo = *cargo_parts.begin();
    REQUIRE( target.add_item( here, cargo.part(), item( itype_id( "rock" ) ) ) );
    auto choice = control_choice( who, target, "fold" );
    choice.position = here.get_abs( position );
    fixture.run( who, control_request( fixture, who, choice ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_VEHICLE_FOLD" ) );
    bool folded = true;
    bool destroyed_by_callback = false;
    SECTION( "cargo consumption interrupts folding without duplicating the cargo" ) {
        folded = false;
        who.set_value( "fold_drop_mode", "interrupt" );
    }
    SECTION( "a cargo callback destroys the source vehicle" ) {
        folded = false;
        destroyed_by_callback = true;
        who.set_value( "fold_drop_mode", "destroy" );
    }
    SECTION( "packed vehicle callback sees the old vehicle already removed" ) {
        who.set_value( "fold_drop_mode", "packed" );
    }
    itype &rock = *const_cast<itype *>( item::find_type( itype_id( "rock" ) ) );
    const restore_on_out_of_scope restore_rock( rock.drop_action );
    rock.drop_action = use_function( "folding_cargo_drop", []( Character * actor, item *,
    const tripoint_bub_ms & position ) -> std::optional<int> {
        actor->set_value( "fold_cargo_seen", "yes" );
        const std::string mode = actor->get_value( "fold_drop_mode" ).str();
        if( mode == "interrupt" )
    {
        actor->assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
        } else if( mode == "destroy" )
    {
        const auto target = get_map().veh_at( position );
            REQUIRE( target );
            get_map().destroy_vehicle( &target->vehicle() );
        }
        return 1;
    } );
    itype &packed = *const_cast<itype *>( item::find_type( itype_id( "generic_folded_vehicle" ) ) );
    const restore_on_out_of_scope restore_packed( packed.drop_action );
    packed.drop_action = use_function( "folding_packed_drop", []( Character * actor, item *,
    const tripoint_bub_ms & position ) -> std::optional<int> {
        CHECK_FALSE( get_map().veh_at( position ) );
        actor->set_value( "fold_packed_seen", "yes" );
        actor->assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
        return std::nullopt;
    } );
    const int host_moves = host.get_moves();
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK( who.get_value( "fold_cargo_seen" ).str() == "yes" );
    CHECK( host.get_moves() == host_moves );
    CHECK( here.i_at( position ).size() == ( folded ? 1 : 0 ) );
    if( folded ) {
        CHECK( who.get_value( "fold_packed_seen" ).str() == "yes" );
        CHECK_FALSE( vehicle::find_vehicle_by_uid( here, original_id ) );
    } else if( !destroyed_by_callback ) {
        REQUIRE( vehicle::find_vehicle_by_uid( here, original_id ) );
        CHECK( cargo.items().empty() );
    }
    if( !destroyed_by_callback ) {
        CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    }
}


TEST_CASE( "owned_unfolding_keeps_one_detached_item_and_checks_without_world_or_rng_changes",
           "[mp_inventory_activity][vehicle_fold_owned][rng]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 90, 90, 0 ) );
    item folded( itype_id( "folded_bicycle" ) );
    folded.set_damage( 1000 );
    who.set_wielded_item( folded );
    const item_source source = capture_item_source( who, who.get_wielded_item() );
    const auto origin = who.pos_bub();
    const size_t vehicles = here.get_vehicles().size();
    const auto routing = here.pathfinding_cache_revision();
    const std::string start = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", source );
        out.member( "item_type", "folded_bicycle" );
        out.member( "method", "UNFOLD_GENERIC" );
        out.member( "target", who.pos_abs() );
    } );
    fixture.run( who, start );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_VEHICLE_UNFOLD" ) );
    CHECK_FALSE( who.get_wielded_item() );
    CHECK( here.get_vehicles().size() == vehicles );
    CHECK( here.pathfinding_cache_revision() == routing );
    // Native activity-start callbacks run gameplay effects. The detached
    // layout check itself must be pure, independently of those callbacks.
    const auto rng = rng_get_engine();
    who.mind().activity.actor->start( who.mind().activity, who );
    CHECK( rng_get_engine() == rng );
    save_reload_activity( who );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 60_seconds;
    who.mind().activity.actor->do_turn( who.mind().activity, who );
    CHECK( here.get_vehicles().size() == vehicles );
    CHECK( here.pathfinding_cache_revision() == routing );
    CHECK( rng_get_engine() == rng );
    bool unfold = true;
    SECTION( "saved owner completes the native unfold" ) {}
    SECTION( "operator moves before completion" ) {
        unfold = false;
        who.setpos( here, origin + tripoint( 5, 0, 0 ), false );
    }
    SECTION( "placement becomes blocked" ) {
        unfold = false;
        here.ter_set( origin + tripoint::east, ter_id( "t_wall" ) );
    }
    SECTION( "another body cannot publish or cancel the owned item" ) {
        npc &other = fixture.remote();
        other.setpos( here, origin + tripoint( 5, 0, 0 ), false );
        other.mind().activity = who.mind().activity;
        other.mind().activity.actor->do_turn( other.mind().activity, other );
        CHECK_FALSE( other.mind().activity );
        CHECK( here.i_at( other.pos_bub() ).empty() );
        CHECK( here.get_vehicles().size() == vehicles );
    }
    who.mind().activity.moves_left = 1;
    who.set_moves( 1000 );
    const std::string step = fixture.request( who, "step" );
    fixture.run( who, step );
    CHECK_FALSE( who.mind().activity );
    fixture.run( who, step ); // The consumed escrow cannot be replayed.
    CHECK( here.get_vehicles().size() == vehicles + ( unfold ? 1 : 0 ) );
    if( unfold ) {
        REQUIRE( here.veh_at( origin ) );
        CHECK( here.veh_at( origin )->vehicle().is_owned_by( who ) );
        CHECK( here.i_at( origin ).empty() );
    } else {
        REQUIRE( here.i_at( who.pos_bub() ).size() == 1 );
        CHECK( here.i_at( who.pos_bub() ).begin()->typeId() == itype_id( "folded_bicycle" ) );
        CHECK( here.i_at( who.pos_bub() ).begin()->damage() == 1000 );
    }
}


TEST_CASE( "unfold_start_events_cannot_leave_a_second_folded_source",
           "[mp_inventory_activity][vehicle_fold_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 90, 90, 0 ) );
    who.set_wielded_item( item( itype_id( "folded_bicycle" ) ) );
    class cancel_on_unfold : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            Character &who;
            bool fired = false;
            explicit cancel_on_unfold( Character &who ) : who( who ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( fired || event.type() != event_type::character_starts_activity ||
                    event.get<character_id>( "character" ) != who.getID() ||
                    who.mind().activity.id() != activity_id( "ACT_VEHICLE_UNFOLD" ) ) {
                    return;
                }
                fired = true;
                CHECK_FALSE( who.get_wielded_item() );
                who.cancel_activity();
                who.assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
            }
    } events( who );
    REQUIRE( iuse::unfold_generic( &who, who.get_wielded_item().get_item(), who.pos_bub() ) );
    REQUIRE( events.fired );
    CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    CHECK_FALSE( who.get_wielded_item() );
    CHECK( here.get_vehicles().empty() );
    REQUIRE( here.i_at( who.pos_bub() ).size() == 1 );
    CHECK( here.i_at( who.pos_bub() ).begin()->typeId() == itype_id( "folded_bicycle" ) );
}


TEST_CASE( "owned_vehicle_start_uses_native_time_survives_save_and_releases_without_unboarding",
           "[multiplayer][vehicle_control_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    auto &recipient = bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 40, 40, 0 ) );
    const int host_moves = host.get_moves();
    const int battery = target.fuel_left( here, itype_id( "battery" ) );
    const std::string request = control_request( fixture, who, control_choice( who, target, "take" ) );
    fixture.run( who, request );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    CHECK( who.mind().activity.id() == activity_id( "ACT_START_ENGINES" ) );
    REQUIRE( who.mind().activity.moves_left > 1 );
    CHECK_FALSE( target.engine_on );
    CHECK( target.fuel_left( here, itype_id( "battery" ) ) == battery );
    CHECK( who.body_state().controlling_vehicle );
    CHECK( who.body_state().in_vehicle );
    CHECK_FALSE( host.body_state().controlling_vehicle );
    CHECK_FALSE( host.mind().activity );
    // Engine starting is time-based. Save the pending native activity before
    // advancing a world turn, which may legitimately complete a warm engine.
    const int total = who.mind().activity.moves_left;
    save_reload_activity( who );
    CHECK( who.mind().activity.moves_left == total );
    const int left = who.mind().activity.moves_left;
    fixture.run( who, request );
    CHECK( who.mind().activity.moves_left == left );
    who.set_moves( 100000 );
    const std::string step = fixture.request( who, "step" );
    const size_t messages_before_start = recipient.feedback.pending.size();
    fixture.run( who, step );
    REQUIRE_FALSE( who.mind().activity );
    REQUIRE( target.engine_on );
    CHECK( recipient.feedback.pending.size() == messages_before_start + 1 );
    const int after_start = target.fuel_left( here, itype_id( "battery" ) );
    fixture.run( who, step );
    CHECK( target.fuel_left( here, itype_id( "battery" ) ) == after_start );
    who.set_moves( 100 );
    fixture.run( who, control_request( fixture, who, control_choice( who, target, "release" ) ) );
    CHECK_FALSE( who.body_state().controlling_vehicle );
    CHECK( who.body_state().in_vehicle );
    CHECK( target.engine_on );
    CHECK( target.get_passenger( here.veh_at( who.pos_bub() )->part_index() ) == &who );
    CHECK( host.get_moves() == host_moves );
}


TEST_CASE( "owned_vehicle_controls_reject_wrong_identity_and_competing_driver",
           "[multiplayer][vehicle_control_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    vehicle_control_selection choice = control_choice( who, target, "take" );
    SECTION( "wrong vehicle identity" ) {
        ++choice.vehicle_id;
    }
    SECTION( "out of reach controls" ) {
        who.setpos( here, who.pos_bub() + tripoint_rel_ms( 6, 0, 0 ) );
    }
    SECTION( "another player already driving" ) {
        avatar &host = get_avatar();
        host.setpos( here, who.pos_bub() );
        host.body_state().controlling_vehicle = true;
    }
    SECTION( "locked vehicle" ) {
        target.is_locked = true;
    }
    const auto before = rng_get_engine();
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK_FALSE( who.mind().activity );
    CHECK_FALSE( who.body_state().controlling_vehicle );
    CHECK_FALSE( target.engine_on );
    CHECK( rng_get_engine() == before );
}


TEST_CASE( "owned_vehicle_horn_uses_reachable_controls_and_sounds_once",
           "[multiplayer][vehicle_control_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    const auto position = who.pos_bub( here );
    vehicle *target = here.add_vehicle( vproto_id( "none" ), position, 0_degrees, 0,
                                        veh_spawn_status::UNDAMAGED );
    REQUIRE( target );
    target->set_owner( who );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "controls" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "horn_bicycle" ) ) >= 0 );
    ccb::domains::maps::add_vehicle_to_cache( here,  target );
    target->is_locked = true;
    sounds::reset_sounds();
    const on_out_of_scope clear_sounds( []() {
        sounds::reset_sounds();
    } );

    const auto choice = control_choice( who, *target, "horn" );
    who.setpos( here, position + tripoint_rel_ms( 2, 0, 0 ) );
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK( sounds::get_monster_sounds().first.empty() );

    who.setpos( here, position );
    const std::string request = control_request( fixture, who, choice );
    fixture.run( who, request );
    fixture.run( who, request );
    const auto locations = sounds::get_monster_sounds().first;
    REQUIRE( locations.size() == 1 );
    CHECK( locations.front() == position );
}


TEST_CASE( "owned_vehicle_start_cancels_when_controls_are_lost_or_vehicle_replaced",
           "[multiplayer][vehicle_control_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    fixture.run( who, control_request( fixture, who, control_choice( who, target, "take" ) ) );
    REQUIRE( who.mind().activity );
    SECTION( "player cancels startup" ) {
        fixture.run( who, fixture.request( who, "cancel" ) );
        CHECK_FALSE( who.body_state().controlling_vehicle );
        CHECK( who.body_state().in_vehicle );
        CHECK_FALSE( target.engine_on );
    }
    SECTION( "controls disappear" ) {
        for( const vpart_reference &part : target.get_avail_parts( "CONTROLS" ) ) {
            target.set_hp( part.part(), 0, false );
        }
        who.set_moves( 100000 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( target.engine_on );
    }
    SECTION( "replacement vehicle must not inherit cranking" ) {
        const tripoint_bub_ms original = target.pos_bub( here );
        here.destroy_vehicle( &target );
        vehicle &replacement = owned_test_vehicle( who, original );
        who.set_moves( 100000 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( replacement.engine_on );
    }
    CHECK_FALSE( who.mind().activity );
}


TEST_CASE( "native_engine_start_checks_actual_driver_limbs",
           "[multiplayer][vehicle_control_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ), "bicycle" );
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 40, 40, 0 ) );
    REQUIRE_FALSE( target.engines.empty() );
    vehicle_part &engine = target.part( target.engines.front() );
    engine.enabled = true;
    who.set_part_hp_cur( bodypart_id( "leg_l" ), 0 );
    who.set_part_hp_cur( bodypart_id( "leg_r" ), 0 );
    CHECK_FALSE( target.start_engine( here, engine, who ) );
    who.set_part_hp_cur( bodypart_id( "leg_l" ), who.get_part_hp_max( bodypart_id( "leg_l" ) ) );
    who.set_part_hp_cur( bodypart_id( "leg_r" ), who.get_part_hp_max( bodypart_id( "leg_r" ) ) );
    host.set_part_hp_cur( bodypart_id( "leg_l" ), 0 );
    host.set_part_hp_cur( bodypart_id( "leg_r" ), 0 );
    CHECK( target.start_engine( here, engine, who ) );
}


TEST_CASE( "vehicle_start_client_view_never_executes_native_start",
           "[multiplayer][vehicle_control_owned]" )
{
    vehicle_control_fixture fixture;
    avatar &who = get_avatar();
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    who.set_moves( 100 );
    cata_mp::set_client_mode( true );
    const auto before = rng_get_engine();
    const std::string action = GENERATE( "take", "hotwire", "autopilot_follow", "autopilot_patrol",
                                         "precollision_off" );
    const bool hotwire = action == "hotwire";
    target.is_locked = hotwire;
    CHECK( cata_mp::client_vehicle_control( control_choice( who, target, action ) ) );
    REQUIRE( cata_mp::inventory_activity_view( who.mind().activity ) );
    who.mind().activity.do_turn( who );
    CHECK( target.is_locked == hotwire );
    CHECK_FALSE( target.engine_on );
    CHECK_FALSE( target.is_following );
    CHECK_FALSE( target.is_patrolling );
    CHECK( target.precollision_on );
    CHECK_FALSE( who.body_state().controlling_vehicle );
    CHECK( rng_get_engine() == before );
}


TEST_CASE( "remote_vehicle_binding_is_per_character_and_rejects_replacement_identity",
           "[multiplayer][vehicle_control_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    avatar &host = get_avatar();
    npc &remote = fixture.remote();
    vehicle &first = owned_test_vehicle( host, tripoint_bub_ms( 45, 45, 0 ) );
    vehicle &second = owned_test_vehicle( remote, tripoint_bub_ms( 65, 65, 0 ) );
    for( vehicle *target : {
             &first, &second
         } ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero,
                                       vpart_id( "drive_by_wire_controls" ) ) >= 0 );
    }
    for( Character *who : {
             static_cast<Character *>( &host ), static_cast<Character *>( &remote )
         } ) {
        item controller( itype_id( "remotevehcontrol" ) );
        controller.active = true;
        who->set_wielded_item( controller );
    }
    REQUIRE( set_remote_vehicle( host, here, &first ) );
    REQUIRE( set_remote_vehicle( remote, here, &second ) );
    CHECK( get_remote_vehicle( host, here ) == &first );
    CHECK( get_remote_vehicle( remote, here ) == &second );
    CHECK_FALSE( first.remote_controlled( remote ) );
    const auto before = rng_get_engine();
    CHECK( resolve_remote_vehicle( host, here ) == &first );
    CHECK( rng_get_engine() == before );
    SECTION( "old bubble-coordinate save migrates to identity" ) {
        set_remote_vehicle( remote, here, nullptr );
        remote.set_value( "remote_controlling_vehicle", tripoint_abs_ms( second.pos_bub( here ).raw() ) );
        REQUIRE( get_remote_vehicle( remote, here ) == &second );
        CHECK_FALSE( remote.maybe_get_value( "remote_controlling_vehicle" ) );
        CHECK( remote.maybe_get_value( "remote_vehicle_uid" ) );
    }
    SECTION( "stale position hint cannot select another vehicle" ) {
        remote.set_value( "remote_vehicle_position", first.pos_abs() );
        CHECK( get_remote_vehicle( remote, here ) == &second );
    }
    SECTION( "replaced vehicle does not inherit binding" ) {
        const tripoint_bub_ms position = second.pos_bub( here );
        here.destroy_vehicle( &second );
        owned_test_vehicle( remote, position );
        CHECK( get_remote_vehicle( remote, here ) == nullptr );
    }
    SECTION( "one disconnected controller does not clear the other" ) {
        remote.get_wielded_item()->active = false;
        CHECK( get_remote_vehicle( remote, here ) == nullptr );
    }
    CHECK( get_remote_vehicle( host, here ) == &first );
}


TEST_CASE( "vehicle_start_assignment_handles_removed_owner_or_vehicle",
           "[multiplayer][vehicle_control_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    const bool retire_owner = GENERATE( false, true );
    class remove_on_start : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            character_id owner;
            vehicle *target;
            bool retire;
            bool fired = false;
            remove_on_start( character_id owner, vehicle *target, bool retire ) :
                owner( owner ), target( target ), retire( retire ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( !fired && event.type() == event_type::character_starts_activity &&
                    event.get<character_id>( "character" ) == owner ) {
                    fired = true;
                    if( retire ) {
                        g->remove_npc( owner );
                    } else {
                        get_map().destroy_vehicle( target );
                    }
                }
            }
    } events( who.getID(), &target, retire_owner );
    const std::string reply = fixture.run( who, control_request( fixture, who,
        control_choice( who, target, "take" ) ) );
    REQUIRE( events.fired );
    if( retire_owner ) {
        CHECK( reply.empty() );
        CHECK_FALSE( target.engine_on );
    } else {
        who.set_moves( 100000 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK_FALSE( who.body_state().controlling_vehicle );
    }
}


TEST_CASE( "vehicle_muscle_power_and_training_belong_to_the_seated_driver",
           "[multiplayer][vehicle_driving_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    avatar &host = get_avatar();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_test_vehicle( host, tripoint_bub_ms( 60, 60, 0 ), "bicycle" );
    const tripoint_bub_ms controls = host.pos_bub();
    const proficiency_id driving( "prof_driver" );
    const float host_training = host.get_proficiency_practice( driving );
    const int host_stamina = host.get_stamina();
    // Merely standing over the pedals does not provide a body's fuel or training.
    CHECK( target.fuel_left( here, itype_id( "muscle" ) ) == 0 );
    ccb::domains::vehicles::fuel::consume_fuel( target,  here, 1000, false );
    CHECK( host.get_proficiency_practice( driving ) == host_training );
    CHECK( host.get_stamina() == host_stamina );

    host.setpos( here, tripoint_bub_ms( 40, 40, 0 ) );
    who.setpos( here, controls );
    ccb::domains::maps::board_vehicle( here,  controls, &who );
    who.body_state().controlling_vehicle = true;
    target.engine_on = true;
    REQUIRE( target.get_driver( here ) == &who );
    REQUIRE( vehicle_operator( target, here ) == &who );
    REQUIRE( target.fuel_left( here, itype_id( "muscle" ) ) > 0 );
    const float training = who.get_proficiency_practice( driving );
    const int stamina = who.get_stamina();
    ccb::domains::vehicles::fuel::consume_fuel( target,  here, 1000, false );
    CHECK( who.get_stamina() < stamina );
    CHECK( who.get_proficiency_practice( driving ) > training );
    CHECK( host.get_stamina() == host_stamina );
    CHECK( host.get_proficiency_practice( driving ) == host_training );

    who.body_state().controlling_vehicle = false;
    const int released_stamina = who.get_stamina();
    const float released_training = who.get_proficiency_practice( driving );
    ccb::domains::vehicles::fuel::consume_fuel( target,  here, 1000, false );
    CHECK( who.get_stamina() == released_stamina );
    CHECK( who.get_proficiency_practice( driving ) == released_training );
    CHECK( vehicle_operator( target, here ) == nullptr );
}


TEST_CASE( "vehicle_cruise_and_idle_recognize_seated_and_remote_players",
           "[multiplayer][vehicle_driving_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    get_avatar().setpos( here, tripoint_bub_ms( 40, 40, 0 ) );
    const bool remote_control = GENERATE( false, true );
    if( remote_control ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( target,  here, point_rel_ms::zero,
                                      vpart_id( "drive_by_wire_controls" ) ) >= 0 );
        item controller( itype_id( "remotevehcontrol" ) );
        controller.active = true;
        who.set_wielded_item( controller );
        who.setpos( here, tripoint_bub_ms( 50, 50, 0 ) );
        REQUIRE( set_remote_vehicle( who, here, &target ) );
        REQUIRE( target.get_driver( here ) == nullptr );
    } else {
        ccb::domains::maps::board_vehicle( here,  who.pos_bub(), &who );
        who.body_state().controlling_vehicle = true;
    }
    REQUIRE( controlled_vehicle( who, here ) == &target );
    target.engine_on = true;
    REQUIRE( adjust_vehicle_cruise( who, here, -1 ) );
    REQUIRE( target.cruise_velocity > 0 );
    const int stamina = who.get_stamina();
    ccb::domains::vehicles::kinematics::gain_moves( target,  here );
    CHECK( target.velocity > 0 );
    REQUIRE_FALSE( target.fuel_used_last_turn.empty() );
    const auto used = target.fuel_used_last_turn;
    ccb::domains::vehicles::kinematics::idle( target,  here, true );
    CHECK( target.fuel_used_last_turn == used );
    CHECK( who.get_stamina() == stamina );
    CHECK( who.get_proficiency_practice( proficiency_id( "prof_driver" ) ) > 0.0f );
    CHECK( get_avatar().get_proficiency_practice( proficiency_id( "prof_driver" ) ) == 0.0f );

    const auto snapshot = json_loader::from_string(
                              cata_mp::serialize_remote_player_state( only_test_remote( g->multiplayer_session() ) ) );
    const JsonObject state = snapshot.get_object();
    state.allow_omitted_members();
    CHECK( state.get_bool( "client_ctrl_veh" ) );
    const JsonObject vehicle_position = state.get_object( "client_veh_pos" );
    vehicle_position.allow_omitted_members();
    CHECK( vehicle_position.get_int( "x" ) == target.pos_abs().x() );
}


TEST_CASE( "vehicle_driving_intents_reject_unowned_controls_and_mutation_uploads",
           "[multiplayer][vehicle_driving_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    auto &recipient = bind_feedback_player( who, 'a', 701 );
    g->multiplayer_session().host_mode = true;
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    get_avatar().setpos( here, tripoint_bub_ms( 40, 40, 0 ) );
    recipient.turn.granted_this_turn = true;
    const auto send = [&]( const std::string & action, int dx, int dy ) {
        std::ostringstream stream;
        JsonOut out( stream );
        out.start_object();
        out.member( "type", "action" );
        out.member( "action", action );
        out.member( "dx", dx );
        out.member( "dy", dy );
        out.member( "grant_seq", recipient.turn.grant_seq );
        out.member( "char_stats" );
        out.start_object();
        out.member( "str", 999 );
        out.end_object();
        out.end_object();
        REQUIRE( cata_mp::get_mp_queue().push( { cata_mp::mp_event::type::action, "player",
                stream.str(), recipient.admission } ) );
        cata_mp::process_mp_events();
    };
    const int strength = who.get_str_base();
    const auto rng_before = rng_get_engine();
    send( "cruise", 0, -1 );
    send( "pldrive", 1, 0 );
    send( "handbrake", 0, 0 );
    CHECK( target.cruise_velocity == 0 );
    CHECK( recipient.turn.remote_moves == 100 );
    CHECK( rng_get_engine() == rng_before );
    CHECK( who.get_str_base() == strength );

    ccb::domains::maps::board_vehicle( here,  who.pos_bub(), &who );
    who.body_state().controlling_vehicle = true;
    target.engine_on = true;
    send( "cruise", 0, std::numeric_limits<int>::min() );
    send( "pldrive", 99, 0 );
    CHECK( target.cruise_velocity == 0 );
    CHECK( rng_get_engine() == rng_before );
    send( "cruise", 0, -1 );
    REQUIRE( target.cruise_velocity > 0 );
    CHECK( recipient.turn.remote_moves == 100 );
    CHECK( who.get_str_base() == strength );
    target.is_on_ramp = true;
    send( "pldrive", 1, 0 );
    CHECK( recipient.turn.remote_moves == 100 );
    CHECK( rng_get_engine() == rng_before );
    target.is_on_ramp = false;
    send( "pldrive", 1, 0 );
    CHECK( recipient.turn.remote_moves < 100 );
    CHECK( who.get_moves() == recipient.turn.remote_moves );
    CHECK( who.get_str_base() == strength );
    next_test_remote_turn( recipient );
    target.last_turn = 0_degrees;
    target.velocity = 2000;
    send( "handbrake", 0, 0 );
    CHECK( target.cruise_velocity == 0 );
    CHECK( target.velocity == 0 );
    CHECK( recipient.turn.remote_moves == 0 );
    CHECK( who.get_moves() == 0 );
    CHECK( recipient.turn.client_acted_this_turn );
    const auto after_brake = rng_get_engine();
    send( "cruise", 0, -1 );
    CHECK( target.cruise_velocity == 0 );
    CHECK( rng_get_engine() == after_brake );
}


TEST_CASE( "remote_driving_feedback_and_sinking_do_not_depend_on_the_host",
           "[multiplayer][vehicle_driving_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    auto &recipient = bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    ccb::domains::maps::board_vehicle( here,  who.pos_bub(), &who );
    who.body_state().controlling_vehicle = true;
    get_avatar().setpos( here, tripoint_bub_ms( 100, 100, 0 ) );
    SECTION( "thrust failure reaches its operator" ) {
        target.engine_on = false;
        target.cruise_velocity = 400;
        const auto count = recipient.feedback.pending.size();
        ccb::domains::vehicles::kinematics::thrust( target,  here, 1 );
        CHECK( recipient.feedback.pending.size() > count );
    }
    SECTION( "standing at controls still permits driving without boarding" ) {
        ccb::domains::maps::unboard_vehicle( here,  who.pos_bub() );
        who.body_state().controlling_vehicle = true;
        REQUIRE_FALSE( who.body_state().in_vehicle );
        CHECK( controlled_vehicle( who, here ) == &target );
        CHECK( drive_vehicle( who, here, tripoint_rel_ms( 0, -1, 0 ) ) );
        CHECK( target.cruise_velocity > 0 );
    }
    SECTION( "broken driving controls stop accepting input" ) {
        const std::optional<vpart_reference> ctrl =
            here.veh_at( who.pos_bub() ).avail_part_with_feature( VPFLAG_CONTROLS );
        REQUIRE( ctrl );
        const int controls = ctrl->part_index();
        REQUIRE( controls >= 0 );
        target.set_hp( target.part( controls ), 0, false );
        const auto before = rng_get_engine();
        CHECK_FALSE( drive_vehicle( who, here, tripoint_rel_ms( 1, 0, 0 ) ) );
        CHECK( rng_get_engine() == before );
        CHECK_FALSE( who.body_state().controlling_vehicle );
    }
    SECTION( "sinking unboards remote passengers even after releasing controls" ) {
        who.body_state().controlling_vehicle = false;
        const int64_t id = target.uid().get_value();
        for( const tripoint_abs_ms &position : target.get_points() ) {
            here.ter_set( here.get_bub( position ), ter_id( "t_water_dp" ) );
        }
        ccb::domains::vehicles::kinematics::check_falling_or_floating( target );
        REQUIRE_FALSE( target.can_float( here ) );
        CHECK( ccb::domains::vehicles::kinematics::act_on_map( target,  here ) == nullptr );
        CHECK_FALSE( who.body_state().in_vehicle );
        CHECK_FALSE( who.body_state().controlling_vehicle );
        CHECK( vehicle::find_vehicle_by_uid( here, id ) == nullptr );
    }
}


TEST_CASE( "owned_hotwire_uses_operator_skill_time_save_and_replay",
           "[multiplayer][vehicle_menu_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    target.is_locked = true;
    who.i_add( item( itype_id( "screwdriver" ) ) );
    who.set_skill_level( skill_id( "mechanics" ), 8 );
    who.set_moves( 100 );
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 40, 40, 0 ) );
    const int host_moves = host.get_moves();
    const std::string request = control_request( fixture, who, control_choice( who, target,
        "hotwire" ) );
    fixture.run( who, request );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_HOTWIRE_CAR" ) );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    CHECK( who.mind().activity.moves_total == to_moves<int>( 750_seconds ) );
    save_reload_activity( who );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( who.mind().activity.moves_left == to_moves<int>( 750_seconds ) - 100 );
    CHECK( target.is_locked );
    CHECK( host.get_moves() == host_moves );
    CHECK_FALSE( host.mind().activity );
    who.set_moves( who.mind().activity.moves_left );
    const std::string finish = fixture.request( who, "step" );
    fixture.run( who, finish );
    REQUIRE_FALSE( who.mind().activity );
    CHECK_FALSE( target.is_locked );
    CHECK_FALSE( target.engine_on );
    const auto after = rng_get_engine();
    fixture.run( who, finish );
    CHECK( rng_get_engine() == after );
}


TEST_CASE( "owned_hotwire_cancels_lost_tools_controls_and_replaced_vehicles",
           "[multiplayer][vehicle_menu_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    target.is_locked = true;
    // Prototype cargo can supply extra screwdrivers. This case removes the
    // only available tool, rather than merely the operator's personal one.
    for( const vpart_reference &part : target.get_avail_parts( "CARGO" ) ) {
        target.get_items( part.part() ).clear();
    }
    item_location tool = who.i_add( item( itype_id( "screwdriver" ) ) );
    who.set_moves( 100 );
    fixture.run( who, control_request( fixture, who, control_choice( who, target, "hotwire" ) ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_HOTWIRE_CAR" ) );
    SECTION( "tool removed" ) {
        tool.remove_item();
        who.invalidate_crafting_inventory();
        REQUIRE_FALSE( who.crafting_inventory( &here ).has_quality( quality_id( "SCREW" ) ) );
    }
    SECTION( "operator moved away" ) {
        who.setpos( here, tripoint_bub_ms( 80, 80, 0 ) );
    }
    SECTION( "controls destroyed" ) {
        const std::optional<vpart_reference> ctrl =
            here.veh_at( who.pos_bub() ).avail_part_with_feature( VPFLAG_CONTROLS );
        REQUIRE( ctrl );
        const int controls = ctrl->part_index();
        REQUIRE( controls >= 0 );
        target.set_hp( target.part( controls ), 0, false );
    }
    SECTION( "vehicle replaced at the same coordinates" ) {
        const tripoint_bub_ms position = target.pos_bub( here );
        here.destroy_vehicle( &target );
        vehicle &replacement = owned_test_vehicle( who, position );
        replacement.is_locked = true;
        save_reload_activity( who );
    }
    who.set_moves( 1000000 );
    const auto before = rng_get_engine();
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( rng_get_engine() == before );
    for( const wrapped_vehicle &entry : here.get_vehicles() ) {
        CHECK( entry.v->is_locked );
        CHECK_FALSE( entry.v->engine_on );
    }
}


TEST_CASE( "owned_engine_configuration_validates_all_choices_before_applying",
           "[multiplayer][vehicle_menu_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    REQUIRE_FALSE( target.engines.empty() );
    vehicle_part &engine = target.part( target.engines.front() );
    engine.enabled = true;
    target.engine_on = true;
    vehicle_control_selection selection = control_choice( who, target, "engines" );
    selection.engines.push_back( { engine.get_base().uid().get_value(), engine.fuel_current().str(), false } );
    SECTION( "stale part after a valid choice" ) {
        selection.engines.push_back( { std::numeric_limits<int64_t>::max(), engine.fuel_current().str(), false } );
    }
    SECTION( "duplicate part" ) {
        selection.engines.push_back( selection.engines.front() );
    }
    SECTION( "unsupported fuel" ) {
        selection.engines.front().fuel = "water_clean";
    }
    SECTION( "wrong vehicle identity" ) {
        ++selection.vehicle_id;
    }
    const auto before = rng_get_engine();
    fixture.run( who, control_request( fixture, who, selection ) );
    CHECK( engine.enabled );
    CHECK( target.engine_on );
    CHECK_FALSE( who.mind().activity );
    CHECK( rng_get_engine() == before );
}


TEST_CASE( "owned_engine_configuration_stops_all_and_restarts_with_native_time",
           "[multiplayer][vehicle_menu_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    get_avatar().setpos( here, tripoint_bub_ms( 40, 40, 0 ) );
    vehicle_control_selection selection = control_choice( who, target, "engines" );
    for( const int index : target.engines ) {
        vehicle_part &part = target.part( index );
        part.enabled = true;
        selection.engines.push_back( { part.get_base().uid().get_value(), part.fuel_current().str(), false } );
    }
    REQUIRE_FALSE( selection.engines.empty() );
    target.engine_on = true;
    const std::string disable = control_request( fixture, who, selection );
    fixture.run( who, disable );
    CHECK_FALSE( target.engine_on );
    CHECK_FALSE( who.mind().activity );
    for( const int index : target.engines ) {
        CHECK_FALSE( target.part( index ).enabled );
    }
    fixture.run( who, disable );
    CHECK_FALSE( target.engine_on );
    selection.engines.front().enabled = true;
    const int battery = target.fuel_left( here, itype_id( "battery" ) );
    who.set_moves( 100 );
    fixture.run( who, control_request( fixture, who, selection ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_START_ENGINES" ) );
    CHECK_FALSE( target.engine_on );
    CHECK( target.fuel_left( here, itype_id( "battery" ) ) == battery );
    CHECK_FALSE( get_avatar().mind().activity );
    save_reload_activity( who );
    who.set_moves( 100000 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( target.engine_on );
    CHECK_FALSE( who.mind().activity );
}


TEST_CASE( "obsolete_vehicle_toggles_cannot_upload_state_or_change_engines",
           "[multiplayer][vehicle_menu_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    auto &recipient = bind_feedback_player( who, 'a', 701 );
    g->multiplayer_session().host_mode = true;
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    ccb::domains::maps::board_vehicle( here,  who.pos_bub(), &who );
    who.body_state().controlling_vehicle = true;
    target.engine_on = true;
    const int strength = who.get_str_base();
    const auto before = rng_get_engine();
    for( const char *action : {
             "control_vehicle", "stop_engine", "toggle_engine"
         } ) {
        next_test_remote_turn( recipient );
        const std::string wire = test_granted_action( std::string( "{\"action\":\"" ) + action +
            "\",\"char_stats\":{\"str\":999}}", recipient.turn.grant_seq );
        REQUIRE( cata_mp::get_mp_queue().push( { cata_mp::mp_event::type::action, "player", wire,
                recipient.admission } ) );
        cata_mp::process_mp_events();
        CHECK( target.engine_on );
        CHECK( who.body_state().in_vehicle );
        CHECK( who.body_state().controlling_vehicle );
        CHECK( who.get_str_base() == strength );
        CHECK_FALSE( who.mind().activity );
    }
    CHECK( rng_get_engine() == before );
}


TEST_CASE( "vehicle_alarm_operations_use_the_actual_operator",
           "[multiplayer][vehicle_menu_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    auto &recipient = bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    const std::optional<vpart_reference> ctrl =
        here.veh_at( who.pos_bub() ).avail_part_with_feature( VPFLAG_CONTROLS );
    REQUIRE( ctrl );
    const int controls = ctrl->part_index();
    REQUIRE( controls >= 0 );
    if( !ccb::domains::vehicles::interaction::has_security_working( target,  here ) ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( target,  here, target.part( controls ).mount,
                                      vpart_id( "vehicle_alarm" ) ) >= 0 );
    }
    REQUIRE( ccb::domains::vehicles::interaction::has_security_working( target,  here ) );
    get_avatar().set_skill_level( skill_id( "mechanics" ), 0 );
    who.set_skill_level( skill_id( "mechanics" ), 10 );
    target.is_locked = false;
    target.is_alarm_on = false;
    const auto unlocked_rng = rng_get_engine();
    fixture.run( who, control_request( fixture, who, control_choice( who, target, "alarm" ) ) );
    CHECK_FALSE( target.is_alarm_on );
    CHECK( rng_get_engine() == unlocked_rng );
    target.is_locked = true;
    const auto count = recipient.feedback.pending.size();
    fixture.run( who, control_request( fixture, who, control_choice( who, target, "alarm" ) ) );
    REQUIRE( target.is_alarm_on );
    CHECK( recipient.feedback.pending.size() > count );
    const int controls_hp = target.part( controls ).hp();
    // Select a roll where a skilled operator stops the alarm, but the unskilled
    // host would damage the controls.  Keep this independent of setup RNG use.
    auto alarm_rng = rng_get_engine();
    bool selected_roll = false;
    for( int attempt = 0; attempt < 100 && !selected_roll; ++attempt ) {
        alarm_rng = rng_get_engine();
        const int roll = rng( 1, 100 );
        selected_roll = roll >= 10 && roll <= 20;
    }
    REQUIRE( selected_roll );
    rng_get_engine() = alarm_rng;
    const std::string request = control_request( fixture, who, control_choice( who, target,
        "smash_alarm" ) );
    fixture.run( who, request );
    CHECK_FALSE( target.is_alarm_on );
    CHECK( target.part( controls ).hp() == controls_hp );
    CHECK( target.is_locked );
    const auto after = rng_get_engine();
    fixture.run( who, request );
    CHECK( rng_get_engine() == after );
}


TEST_CASE( "legacy_hotwire_save_binds_nearby_controls_to_vehicle_identity",
           "[multiplayer][vehicle_menu_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    target.is_locked = true;
    who.i_add( item( itype_id( "screwdriver" ) ) );
    who.set_skill_level( skill_id( "mechanics" ), 8 );
    const tripoint_abs_ms controls = who.pos_abs();
    bool adjacent = false;
    for( const tripoint_abs_ms &position : target.get_points() ) {
        if( rl_dist( controls, position ) == 1 ) {
            who.setpos( here, here.get_bub( position ) );
            adjacent = true;
            break;
        }
    }
    REQUIRE( adjacent );
    std::ostringstream stream;
    JsonOut out( stream );
    out.start_object();
    out.member( "target", target.pos_abs() );
    out.member( "moves_total", 100 );
    out.end_object();
    JsonValue value = json_loader::from_string( stream.str() );
    const auto actor = hotwire_car_activity_actor::deserialize( value );
    player_activity activity( *actor );
    actor->start( activity, who );
    REQUIRE( activity );
    CHECK( activity.moves_left == 100 );
    actor->finish( activity, who );
    CHECK_FALSE( target.is_locked );
}


TEST_CASE( "owned_autopilot_follow_uses_operator_startup_and_persists_target",
           "[multiplayer][vehicle_autopilot_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_autopilot_vehicle( who );
    avatar &host = get_avatar();
    host.setpos( get_map(), tripoint_bub_ms( 40, 40, 0 ) );
    const int host_moves = host.get_moves();
    const auto request = control_request( fixture, who, control_choice( who, target,
        "autopilot_follow" ) );
    fixture.run( who, request );
    REQUIRE( target.is_following );
    CHECK( ccb::domains::vehicles::autopilot::get_follow_target( target ) == &who );
    CHECK( target.following_character == who.getID() );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_START_ENGINES" ) );
    CHECK( cata_mp::owns_inventory_activity( who ) );
    CHECK_FALSE( host.mind().activity );
    CHECK( host.get_moves() == host_moves );
    const int startup = who.mind().activity.moves_left;
    const auto rng = rng_get_engine();
    fixture.run( who, request );
    CHECK( who.mind().activity.moves_left == startup );
    CHECK( rng_get_engine() == rng );

    std::ostringstream encoded;
    JsonOut out( encoded );
    target.serialize( out );
    vehicle restored( vproto_id( "" ) );
    restored.bind_world( &g->runtime() );
    restored.deserialize( json_loader::from_string( encoded.str() ).get_object() );
    CHECK( restored.following_character == who.getID() );
    CHECK( ccb::domains::vehicles::autopilot::get_follow_target( restored ) == &who );
    save_reload_activity( who );
    who.set_moves( startup );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( target.engine_on );
    CHECK( ccb::domains::vehicles::autopilot::get_follow_target( target ) == &who );
}


TEST_CASE( "autopilot_tracks_remote_player_and_suspends_for_their_boarding",
           "[multiplayer][vehicle_autopilot_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_autopilot_vehicle( who );
    target.engine_on = true;
    fixture.run( who, control_request( fixture, who, control_choice( who, target,
            "autopilot_follow" ) ) );
    REQUIRE( ccb::domains::vehicles::autopilot::get_follow_target( target ) == &who );
    avatar &host = get_avatar();
    owned_test_vehicle( host, tripoint_bub_ms( 30, 30, 0 ) );
    ccb::domains::maps::board_vehicle( here,  host.pos_bub(), &host );
    REQUIRE( host.body_state().in_vehicle );
    who.setpos( here, tripoint_bub_ms( 100, 60, 0 ) );
    // Actual movement dispatch must ignore the host's boarded state and target.
    ccb::domains::maps::vehmove( here );
    CHECK( target.is_following );
    CHECK( target.cruise_velocity > 0 );
    CHECK( ccb::domains::vehicles::autopilot::get_follow_target( target ) == &who );

    const auto seats = target.get_avail_parts( "BOARDABLE" );
    REQUIRE_FALSE( empty( seats ) );
    who.setpos( here, seats.begin()->pos_bub( here ) );
    ccb::domains::maps::board_vehicle( here,  who.pos_bub(), &who );
    REQUIRE( who.body_state().in_vehicle );
    ccb::domains::vehicles::autopilot::autopilot_follow( target,  here );
    CHECK_FALSE( target.is_following );
    CHECK_FALSE( target.autopilot_on );
    CHECK( target.cruise_velocity == 0 );
}


TEST_CASE( "autopilot_missing_target_never_falls_back_to_host_and_legacy_binds_once",
           "[multiplayer][vehicle_autopilot_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    vehicle &target = owned_autopilot_vehicle( who );
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    who.setpos( here, tripoint_bub_ms( 100, 60, 0 ) );
    target.engine_on = target.autopilot_on = target.is_following = true;
    SECTION( "missing assigned player" ) {
        target.following_character = character_id( 2000000000 );
        CHECK( ccb::domains::vehicles::autopilot::get_follow_target( target ) == nullptr );
        ccb::domains::vehicles::autopilot::autopilot_follow( target,  here );
        CHECK_FALSE( target.is_following );
        CHECK( target.cruise_velocity == 0 );
    }
    SECTION( "assigned player outside loaded map" ) {
        target.following_character = who.getID();
        // Leave the reality bubble without generating distant overmaps.
        const tripoint_bub_ms outside( here.getmapsize() * SEEX, 60, 0 );
        REQUIRE_FALSE( here.inbounds( outside ) );
        who.setpos( here, outside, false );
        ccb::domains::vehicles::autopilot::autopilot_follow( target,  here );
        CHECK_FALSE( target.is_following );
    }
    SECTION( "legacy save without an assigned player" ) {
        target.following_character.reset();
        CHECK( ccb::domains::vehicles::autopilot::get_follow_target( target ) == &get_avatar() );
        ccb::domains::vehicles::autopilot::autopilot_follow( target,  here );
        CHECK( target.following_character == get_avatar().getID() );
    }
}


TEST_CASE( "autopilot_collision_checks_followed_player_and_other_bodies_separately",
           "[multiplayer][vehicle_autopilot_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    vehicle &target = owned_autopilot_vehicle( who );
    target.is_following = target.autopilot_on = target.engine_on = true;
    target.following_character = who.getID();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    std::optional<tripoint_bub_ms> ahead;
    for( const point_abs_ms &point : ccb::domains::vehicles::autopilot::immediate_path( target,  &here ) ) {
        const tripoint_bub_ms p = here.get_bub( tripoint_abs_ms( point, 0 ) );
        if( !here.veh_at( p ) && here.passable( p ) ) {
            ahead = p;
            break;
        }
    }
    REQUIRE( ahead );
    who.setpos( here, *ahead );
    units::angle angle = 0_degrees;
    CHECK_FALSE( ccb::domains::vehicles::autopilot::precollision_check( target,  angle, here, true ) );
    who.setpos( here, tripoint_bub_ms( 100, 100, 0 ) );
    host.setpos( here, *ahead );
    CHECK( ccb::domains::vehicles::autopilot::precollision_check( target,  angle, here, true ) );
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    npc &other = spawn_npc( { ahead->x(), ahead->y() }, "test_talker" );
    CHECK( ccb::domains::vehicles::autopilot::precollision_check( target,  angle, here, true ) );
    CHECK( other.pos_bub() == *ahead );
}


TEST_CASE( "owned_autopilot_settings_validate_parts_access_and_replay",
           "[multiplayer][vehicle_autopilot_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    auto &recipient = bind_feedback_player( who, 'a', 701 );
    vehicle &target = owned_autopilot_vehicle( who );
    target.engine_on = target.autopilot_on = target.is_following = true;
    target.following_character = who.getID();
    const auto disable = control_request( fixture, who, control_choice( who, target,
        "precollision_off" ) );
    fixture.run( who, disable );
    REQUIRE_FALSE( target.precollision_on );
    const auto rng = rng_get_engine();
    fixture.run( who, disable );
    CHECK_FALSE( target.precollision_on );
    CHECK( rng_get_engine() == rng );
    REQUIRE_FALSE( recipient.feedback.pending.empty() );
    fixture.run( who, control_request( fixture, who, control_choice( who, target,
            "precollision_on" ) ) );
    REQUIRE( target.precollision_on );
    const auto stop = control_choice( who, target, "autopilot_stop" );
    SECTION( "stopping uses native state and engine shutdown" ) {
        fixture.run( who, control_request( fixture, who, stop ) );
        CHECK_FALSE( target.engine_on );
        CHECK_FALSE( target.is_following );
        CHECK_FALSE( target.is_patrolling );
        CHECK_FALSE( target.following_character );
    }
    SECTION( "lost access" ) {
        who.setpos( here, tripoint_bub_ms( 90, 90, 0 ) );
        fixture.run( who, control_request( fixture, who, stop ) );
        CHECK( target.engine_on );
        CHECK( target.is_following );
    }
    SECTION( "broken autopilot" ) {
        const auto parts = target.get_avail_parts( "AUTOPILOT" );
        REQUIRE_FALSE( empty( parts ) );
        target.set_hp( parts.begin()->part(), 0, false );
        CHECK_FALSE( vehicle_control_accessible( who, here, target, who.pos_abs(), "autopilot_follow" ) );
        fixture.run( who, control_request( fixture, who, stop ) );
        CHECK_FALSE( target.engine_on );
        CHECK_FALSE( target.is_following );
    }
}


TEST_CASE( "owned_autopilot_patrol_uses_initiating_faction_zones_and_survives_save",
           "[multiplayer][vehicle_autopilot_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    zone_manager &zones = get_zone_manager();
    zones.clear();
    const on_out_of_scope clear_zones( [&]() {
        zones.clear();
    } );
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    who.set_fac( faction_id( "free_merchants" ) );
    vehicle &target = owned_autopilot_vehicle( who );
    target.engine_on = true;
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const auto start = here.get_abs( tripoint_bub_ms( 80, 70, 0 ) );
    const auto end = here.get_abs( tripoint_bub_ms( 85, 75, 0 ) );
    zones.add( "Host patrol", zone_type_id( "VEHICLE_PATROL" ), your_fac, false, true, start, end );
    zones.cache_data();
    fixture.run( who, control_request( fixture, who, control_choice( who, target,
            "autopilot_patrol" ) ) );
    CHECK_FALSE( target.is_patrolling );
    zones.add( "Operator patrol", zone_type_id( "VEHICLE_PATROL" ), who.get_faction()->id,
               false, true, start, end );
    zones.cache_data();
    fixture.run( who, control_request( fixture, who, control_choice( who, target,
            "autopilot_patrol" ) ) );
    REQUIRE( target.is_patrolling );
    CHECK_FALSE( target.is_following );
    CHECK( target.patrol_faction == who.get_faction()->id );
    std::ostringstream encoded;
    JsonOut out( encoded );
    target.serialize( out );
    vehicle restored( vproto_id( "" ) );
    restored.bind_world( &g->runtime() );
    restored.deserialize( json_loader::from_string( encoded.str() ).get_object() );
    CHECK( restored.patrol_faction == who.get_faction()->id );
    ccb::domains::vehicles::autopilot::autopilot_patrol( target,  &here );
    const auto points = zones.get_near( zone_type_id( "VEHICLE_PATROL" ), target.pos_abs(),
                                        MAX_VIEW_DISTANCE, nullptr, who.get_faction()->id );
    std::ostringstream updated;
    JsonOut waypoint_out( updated );
    target.serialize( waypoint_out );
    JsonObject snapshot = json_loader::from_string( updated.str() ).get_object();
    snapshot.allow_omitted_members();
    tripoint_abs_ms waypoint;
    snapshot.read( "autodrive_local_target", waypoint, true );
    CHECK( points.count( waypoint ) == 1 );
    ccb::domains::vehicles::autopilot::enable_patrol( target,  here, who );
    zones.clear();
    target.cruise_velocity = 400;
    ccb::domains::vehicles::autopilot::autopilot_patrol( target,  &here );
    CHECK_FALSE( target.is_patrolling );
    CHECK_FALSE( target.autopilot_on );
    CHECK( target.cruise_velocity == 0 );
}
