#include "mp_inventory_test_helpers.h"

using namespace mp_inventory_test;



TEST_CASE( "owned_craft_request_completes_for_its_player_once_after_activity_reload",
           "[multiplayer][craft_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const recipe_id recipe( "cudgel_test_charged_fast_stepless" );
    who.learn_recipe( &recipe.obj() );
    who.set_wielded_item( item( &recipe.obj(), 1, item_components{}, {}, false ) );
    item_location workpiece = who.get_wielded_item();
    workpiece->item_counter = 10000000;
    who.assign_activity( craft_activity_actor( workpiece, false, &who ) );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    save_reload_activity( who );
    const std::string step = fixture.request( who, "step" );
    fixture.run( who, step );
    CHECK_FALSE( who.mind().activity );
    CHECK_FALSE( workpiece );
    REQUIRE( who.get_wielded_item() );
    CHECK( who.get_wielded_item()->typeId() == itype_id( "cudgel" ) );
    const int64_t result = who.get_wielded_item()->uid().get_value();
    const auto completed = rng_get_engine();
    fixture.run( who, step );
    CHECK( who.get_wielded_item()->uid().get_value() == result );
    CHECK( rng_get_engine() == completed );
    CHECK_FALSE( get_avatar().get_wielded_item() );
}


TEST_CASE( "owned_craft_pending_outputs_survive_cancel_and_reject_an_old_activity_request",
           "[multiplayer][craft_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const recipe_id recipe( "cudgel_test_charged_fast_stepless" );
    who.learn_recipe( &recipe.obj() );
    who.set_wielded_item( item( &recipe.obj(), 1, item_components{}, {}, false ) );
    item_location workpiece = who.get_wielded_item();
    workpiece->item_counter = 10000000;
    auto &completion = ccb::domains::items::get_craft_results( *(workpiece) );
    completion.stage = craft_completion_stage::primary_results;
    completion.primary_had_results = true;
    completion.pending.emplace_back( itype_id( "gasoline" ), calendar::turn, 20 );
    const int64_t fuel_id = completion.pending.front().uid().get_value();
    who.assign_activity( craft_activity_actor( workpiece, false, &who ) );
    const std::string old_activity = std::to_string( who.mind().activity.identity_generation() );
    fixture.run( who, fixture.request( who, "step" ) );
    const auto *actor = dynamic_cast<const craft_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->waiting_for() == "results" );
    fixture.run( who, fixture.request( who, "cancel" ) );
    CHECK_FALSE( who.mind().activity );
    REQUIRE( workpiece );
    REQUIRE( ccb::domains::items::get_craft_results( *(workpiece) ).pending.size() == 1 );
    CHECK( ccb::domains::items::get_craft_results( *(workpiece) ).pending.front().uid().get_value() == fuel_id );
    who.set_moves( 100 );
    who.assign_activity( craft_activity_actor( workpiece, false, &who ) );
    fixture.run( who, fixture.request( who, "cancel", {}, old_activity ) );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    fixture.run( who, fixture.request( who, "step" ) );
    item &bottle = get_map().add_item_or_charges( who.pos_bub(), item( itype_id( "bottle_plastic" ) ) );
    unload_liquid_choice choice;
    choice.source = fuel_id;
    choice.kind = LD_ITEM;
    choice.container = capture_item_source( who, item_location( map_cursor( get_map(), who.pos_bub() ),
        &bottle ) );
    const std::string collect = fixture.request( who, "results", [&]( JsonOut & out ) {
        out.member( "liquids", std::vector<unload_liquid_choice> { choice } );
    } );
    fixture.run( who, collect );
    CHECK_FALSE( who.mind().activity );
    CHECK_FALSE( workpiece );
    REQUIRE_FALSE( bottle.empty() );
    CHECK( ccb::domains::items::legacy_front( bottle ).charges == 20 );
    const auto received = rng_get_engine();
    fixture.run( who, collect );
    CHECK( ccb::domains::items::legacy_front( bottle ).charges == 20 );
    CHECK( rng_get_engine() == received );
}



TEST_CASE( "owned_workpiece_cannot_be_claimed_by_two_active_players",
           "[multiplayer][craft_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    avatar &other = get_avatar();
    other.setpos( get_map(), who.pos_bub() + tripoint::east );
    const recipe_id recipe( "cudgel_test_charged_fast_stepless" );
    item prepared( &recipe.obj(), 1, item_components{}, {}, false );
    prepared.item_counter = 10000000;
    item_location workpiece = get_map().add_item_or_charges_ret_loc( who.pos_bub(), prepared );
    who.assign_activity( craft_activity_actor( workpiece, false, &who ) );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    other.assign_activity( craft_activity_actor( workpiece, false, &other ) );
    CHECK_FALSE( other.mind().activity );
    CHECK( ccb::domains::items::get_crafter_id( *(workpiece) ) == who.getID() );
    CHECK( cata_mp::owns_inventory_activity( who ) );
}


TEST_CASE( "owned_craft_start_resume_and_repeat_consume_each_selection_once",
           "[multiplayer][craft_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    set_time( calendar::turn_zero + 12_hours );
    const recipe_id recipe( "cudgel_test_charged_fast_stepless" );
    who.learn_recipe( &recipe.obj() );
    who.set_skill_level( recipe->skill_used, recipe->difficulty );
    who.set_knowledge_level( recipe->skill_used, recipe->difficulty );
    for( const auto &skill : recipe->required_skills ) {
        who.set_skill_level( skill.first, skill.second );
        who.set_knowledge_level( skill.first, skill.second );
    }
    map &here = get_map();
    item_location material = here.add_item_or_charges_ret_loc( who.pos_bub(),
        item( itype_id( "2x4" ) ) );
    item_location tool = here.add_item_or_charges_ret_loc( who.pos_bub(),
        tool_with_ammo( itype_id( "soldering_iron_portable" ), 100 ) );
    who.invalidate_crafting_inventory();
    craft_command selected( &recipe.obj(), 1, true, &who, who.pos_bub() );
    REQUIRE( selected.prepare() );
    REQUIRE( selected.prepare_owned_start() );
    REQUIRE( material );
    const int initial_ammo = tool->ammo_remaining();
    const std::string start = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "craft" );
        out.member( "selection" );
        selected.serialize_selection( out );
    } );
    fixture.run( who, start );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    REQUIRE( who.mind().activity.targets.size() == 1 );
    item_location workpiece = who.mind().activity.targets.front();
    REQUIRE( workpiece );
    CHECK_FALSE( material );
    CHECK( tool->ammo_remaining() < initial_ammo );
    const int paid_ammo = tool->ammo_remaining();
    const int paid_buckets = ccb::domains::items::get_step_tool_allocs( *(workpiece) ).front().front().consumed_buckets;
    fixture.run( who, start );
    CHECK( who.mind().activity.targets.front() == workpiece );
    CHECK( tool->ammo_remaining() == paid_ammo );

    SECTION( "resume_requires_the_owner_plan_and_keeps_paid_tools" ) {
        fixture.run( who, fixture.request( who, "cancel" ) );
        REQUIRE_FALSE( who.mind().activity );
        REQUIRE( workpiece );
        const int progress = workpiece->item_counter;
        who.set_moves( 1000 );
        const std::string resume = fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "craft_resume" );
            out.member( "source", capture_item_source( who, workpiece ) );
        } );
        fixture.run( who, resume );
        REQUIRE( cata_mp::owns_inventory_activity( who ) );
        workpiece = who.get_wielded_item();
        REQUIRE( workpiece );
        auto *actor = dynamic_cast<craft_activity_actor *>( who.mind().activity.actor.get() );
        REQUIRE( actor );
        REQUIRE( actor->waiting_for() == "resume" );
        save_reload_activity( who );
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK( workpiece->item_counter == progress );
        CHECK( who.get_moves() == 100 );
        auto plan = craft_resume_selection::prepare( who, *workpiece );
        REQUIRE( plan );
        const std::string choose = fixture.request( who, "choose", [&]( JsonOut & out ) {
            out.member( "decision", "resume" );
            out.member( "selection", *plan );
            out.member( "plans" );
            write_craft_plans( out, ccb::domains::items::get_step_plans( *(workpiece) ) );
        } );
        fixture.run( who, choose );
        actor = dynamic_cast<craft_activity_actor *>( who.mind().activity.actor.get() );
        REQUIRE( actor );
        CHECK( actor->waiting_for().empty() );
        CHECK( tool->ammo_remaining() == paid_ammo );
        CHECK( ccb::domains::items::get_step_tool_allocs( *(workpiece) ).front().front().consumed_buckets == paid_buckets );
        fixture.run( who, choose );
        CHECK( tool->ammo_remaining() == paid_ammo );
        CHECK( workpiece->item_counter == progress );
    }

    SECTION( "long_craft_restarts_once_with_fresh_materials" ) {
        // Existing progress tests cover ticking; exercise completion and the next
        // command here without a long crafting loop or generated material supply.
        workpiece->item_counter = 10000000;
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        auto *actor = dynamic_cast<craft_activity_actor *>( who.mind().activity.actor.get() );
        REQUIRE( actor );
        REQUIRE( actor->waiting_for() == "repeat" );
        CHECK_FALSE( workpiece );
        item_location next_material = here.add_item_or_charges_ret_loc( who.pos_bub(),
            item( itype_id( "2x4" ) ) );
        who.invalidate_crafting_inventory();
        craft_command next( &recipe.obj(), 1, true, &who, who.pos_bub() );
        REQUIRE( next.prepare() );
        REQUIRE( next.prepare_owned_start() );
        const auto previous = who.mind().activity.identity_generation();
        const std::string restart = fixture.request( who, "restart", [&]( JsonOut & out ) {
            out.member( "selection" );
            next.serialize_selection( out );
        } );
        who.set_moves( 100 );
        fixture.run( who, restart );
        REQUIRE( cata_mp::owns_inventory_activity( who ) );
        CHECK( who.mind().activity.identity_generation() != previous );
        REQUIRE( who.mind().activity.targets.size() == 1 );
        workpiece = who.mind().activity.targets.front();
        REQUIRE( workpiece );
        CHECK( workpiece->item_counter == 0 );
        CHECK_FALSE( next_material );
        const int after_restart = tool->ammo_remaining();
        fixture.run( who, restart );
        CHECK( who.mind().activity.targets.front() == workpiece );
        CHECK( tool->ammo_remaining() == after_restart );
    }
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_craft_keeps_component_liquid_until_its_owner_selects_a_container",
           "[multiplayer][craft_owned][liquid]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const recipe_id recipe( "cudgel_test_charged_fast_stepless" );
    item container( itype_id( "bottle_plastic" ) );
    item fuel( itype_id( "gasoline" ), calendar::turn, 20 );
    REQUIRE( ccb::domains::items::fill_with( container,  fuel, 20 ) == 20 );
    item_components components;
    components.add( container );
    who.set_wielded_item( item( &recipe.obj(), 1, components, {}, false ) );
    item_location workpiece = who.get_wielded_item();
    ccb::domains::items::get_craft_results( *(workpiece) ).components_pending = true;
    who.assign_activity( craft_activity_actor( workpiece, false, &who ) );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    const auto *actor = dynamic_cast<const craft_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    CHECK( actor->waiting_for() == "components" );
    save_reload_activity( who );
    fixture.run( who, fixture.request( who, "results", [&]( JsonOut & out ) {
        out.member( "liquids", std::vector<unload_liquid_choice> {} );
    } ) );
    REQUIRE( craft_has_pending_components( *workpiece ) );
    item &remaining = ccb::domains::items::legacy_front( workpiece->components.begin()->second.front() );
    CHECK( remaining.charges == 20 );
    CHECK( workpiece->item_counter == 0 );
    item_location destination = get_map().add_item_or_charges_ret_loc( who.pos_bub(),
        item( itype_id( "bottle_plastic" ) ) );
    unload_liquid_choice choice;
    choice.source = remaining.uid().get_value();
    choice.kind = LD_ITEM;
    choice.container = capture_item_source( who, destination );
    const std::string pour = fixture.request( who, "results", [&]( JsonOut & out ) {
        out.member( "liquids", std::vector<unload_liquid_choice> { choice } );
    } );
    who.set_moves( 100 );
    fixture.run( who, pour );
    CHECK_FALSE( craft_has_pending_components( *workpiece ) );
    REQUIRE_FALSE( destination->empty() );
    CHECK( ccb::domains::items::legacy_front( *(destination) ).charges == 20 );
    fixture.run( who, pour );
    CHECK( ccb::domains::items::legacy_front( *(destination) ).charges == 20 );
    fixture.run( who, fixture.request( who, "cancel" ) );
    REQUIRE( workpiece );
    CHECK( workpiece->components.size() == 1 );
}


TEST_CASE( "craft_timers_notify_only_the_owning_player", "[multiplayer][craft_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    auto &session = g->multiplayer_session();
    const cata_mp::player_id owner( std::string( 32, '7' ) );
    who.set_value( "mp_player_id", owner.str() );
    auto peer = std::make_unique<cata_mp::remote_player_session>();
    peer->actor.bind_player( who, owner, g->npc_lifetimes(),
                             g->player_controls().claim( owner, who ) );
    peer->connected = true;
    session.remote_players.emplace( 7, std::move( peer ) );
    auto &notices = session.remote_players.at( 7 )->inventory_activity;
    cata_mp::notify_craft_owner( who.getID(), "timer", true );
    cata_mp::notify_craft_owner( get_avatar().getID(), "host only" );
    REQUIRE( notices.notices.size() == 1 );
    CHECK( notices.notices.front().alarm );
    const std::string encoded = cata_mp::take_craft_notifications( notices );
    CHECK( notices.notices.empty() );
    const JsonValue value = json_loader::from_string( "{\"craft_notices\":" + encoded + "}" );
    cata_mp::apply_craft_notifications( value.get_object() );
    const auto &received = session.client_inventory_activity.notices;
    REQUIRE( received.size() == 1 );
    CHECK( received.front().message == "timer" );
    CHECK( received.front().alarm );
    CHECK( cata_mp::take_craft_notifications( notices ) == "[]" );
}


TEST_CASE( "owned_construction_start_and_completion_apply_once",
           "[multiplayer][construction_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    set_time( calendar::turn_zero + 12_hours );
    map &here = get_map();
    const tripoint_bub_ms target = who.pos_bub() + tripoint::east;
    here.ter_set( target, ter_str_id( "t_dirt" ) );
    const construction_str_id id( "constr_wall_half" );
    for( const auto &[skill, level] : id->required_skills ) {
        who.set_skill_level( skill, level );
        who.set_knowledge_level( skill, level );
    }
    for( int i = 0; i < 10; ++i ) {
        here.add_item_or_charges( who.pos_bub(), item( itype_id( "2x4" ) ) );
    }
    here.add_item_or_charges( who.pos_bub(), item( itype_id( "nail" ), calendar::turn, 20 ) );
    here.add_item_or_charges( who.pos_bub(), item( itype_id( "hammer" ) ) );
    who.invalidate_crafting_inventory();
    auto selected = construction_selection::prepare( who, id.obj(), here.get_abs( target ) );
    REQUIRE( selected );
    CHECK_FALSE( ccb::domains::maps::partial_con_at( here,  target ) );

    SECTION( "invalid_material_quantity_does_not_start_or_consume" ) {
        REQUIRE_FALSE( selected->components.empty() );
        selected->components.front().comp.count = 1;
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "construction" );
            out.member( "selection", *selected );
        } ) );
        CHECK_FALSE( ccb::domains::maps::partial_con_at( here,  target ) );
        CHECK_FALSE( who.mind().activity );
        int boards = 0;
        for( const item &it : here.i_at( who.pos_bub() ) ) {
            if( it.typeId() == itype_id( "2x4" ) ) {
                boards += it.count();
            }
        }
        CHECK( boards == 10 );
    }
    SECTION( "automatic_blueprint_selects_materials_on_the_server" ) {
        map_stack ground = here.i_at( who.pos_bub() );
        const auto boards = std::find_if( ground.begin(), ground.end(), []( const item & it ) {
            return it.typeId() == itype_id( "2x4" );
        } );
        REQUIRE( boards != ground.end() );
        REQUIRE( boards->count_by_charges() );
        REQUIRE( boards->charges == 10 );
        item carried = *boards;
        carried.charges = 5;
        ccb::domains::items::mod_charges( *(boards),  -5 );
        who.i_add( carried );
        REQUIRE( who.charges_of( itype_id( "2x4" ) ) == 5 );
        who.invalidate_crafting_inventory();
        // i_add may wield the boards and spend the setup character's moves.
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "construction_auto" );
            out.member( "construction", id );
            out.member( "position", here.get_abs( target ) );
        } ) );
        REQUIRE( cata_mp::owns_inventory_activity( who ) );
        REQUIRE( ccb::domains::maps::partial_con_at( here,  target ) );
        int consumed_boards = 0;
        for( const item &it : ccb::domains::maps::partial_con_at( here,  target )->components ) {
            if( it.typeId() == itype_id( "2x4" ) ) {
                consumed_boards += it.count();
            }
        }
        CHECK( consumed_boards == 10 );
        CHECK( who.amount_of( itype_id( "2x4" ) ) == 0 );
    }
    SECTION( "zone_construction_preserves_its_parent_instead_of_an_id_only_duplicate" ) {
        const auto origin = who.pos_abs();
        who.assign_activity( multi_build_construction_activity_actor() );
        who.mind().activity.set_execution( activity_execution::authoritative );
        auto *planner = dynamic_cast<multi_build_construction_activity_actor *>( who.mind().activity.actor.get() );
        REQUIRE( planner );
        const auto reason = activity_reason_info::build( do_activity_reason::CAN_DO_CONSTRUCTION,
            true, id.id() );
        REQUIRE_FALSE( planner->multi_activity_do( who, reason, here.get_abs( target ), target ) );
        REQUIRE( ccb::domains::maps::partial_con_at( here,  target ) );
        REQUIRE( who.mind().backlog.size() == 1 );
        const auto *parent = dynamic_cast<const multi_build_construction_activity_actor *>(
                                 who.mind().backlog.front().actor.get() );
        REQUIRE( parent );
        CHECK( parent->query_for( who ).origin == origin );
        auto *building = dynamic_cast<build_construction_activity_actor *>( who.mind().activity.actor.get() );
        REQUIRE( building );
        CHECK( building->is_server_owned() );
        CHECK( active_zone_query( who ).origin == origin );
        CHECK( who.mind().activity.execution() == activity_execution::authoritative );
        int boards = 0;
        for( const item &it : ccb::domains::maps::partial_con_at( here,  target )->components ) {
            if( it.typeId() == itype_id( "2x4" ) ) {
                boards += it.count();
            }
        }
        CHECK( boards == 10 );
    }
    SECTION( "start_reload_progress_and_finish" ) {
        const std::string start = fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "construction" );
            out.member( "selection", *selected );
        } );
        fixture.run( who, start );
        REQUIRE( cata_mp::owns_inventory_activity( who ) );
        partial_con *site = ccb::domains::maps::partial_con_at( here,  target );
        REQUIRE( site );
        const int64_t uid = site->uid;
        REQUIRE( uid > 0 );
        const auto components = site->components.size();
        REQUIRE( components > 0 );
        fixture.run( who, start );
        CHECK( site->uid == uid );
        CHECK( site->components.size() == components );
        save_reload_activity( who );
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        REQUIRE( site->counter > 0 );
        site->counter = 9999999;
        who.set_moves( 100 );
        const std::string finish = fixture.request( who, "step" );
        fixture.run( who, finish );
        CHECK_FALSE( ccb::domains::maps::partial_con_at( here,  target ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( here.ter( target ) == ter_str_id( "t_wall_half" ) );
        const auto rng = rng_get_engine();
        fixture.run( who, finish );
        CHECK( rng_get_engine() == rng );
        CHECK( here.ter( target ) == ter_str_id( "t_wall_half" ) );
        CHECK_FALSE( get_avatar().mind().activity );
    }
}


TEST_CASE( "owned_construction_rejects_replaced_sites_and_refunds_only_once",
           "[multiplayer][construction_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    set_time( calendar::turn_zero + 12_hours );
    map &here = get_map();
    const tripoint_bub_ms target = who.pos_bub() + tripoint::east;
    const construction_str_id id( "constr_wall_half" );
    for( const auto &[skill, level] : id->required_skills ) {
        who.set_skill_level( skill, level );
    }
    partial_con original;
    original.id = id.id();
    original.components.emplace_back( itype_id( "2x4" ) );
    ccb::domains::maps::partial_con_set( here,  target, original );
    const int64_t old_uid = ccb::domains::maps::partial_con_at( here,  target )->uid;
    auto change = [&]( const std::string & kind, int64_t uid ) {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", kind );
            out.member( "position", here.get_abs( target ) );
            out.member( "site", uid );
        } );
    };
    fixture.run( who, change( "construction_resume", old_uid ) );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    save_reload_activity( who );
    ccb::domains::maps::partial_con_remove( here,  target );
    ccb::domains::maps::partial_con_set( here,  target, original );
    const int64_t replacement = ccb::domains::maps::partial_con_at( here,  target )->uid;
    REQUIRE( replacement != old_uid );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( ccb::domains::maps::partial_con_at( here,  target )->counter == 0 );
    fixture.run( who, change( "construction_cancel", old_uid ) );
    REQUIRE( ccb::domains::maps::partial_con_at( here,  target ) );
    const std::string cancel = change( "construction_cancel", replacement );
    fixture.run( who, cancel );
    CHECK_FALSE( ccb::domains::maps::partial_con_at( here,  target ) );
    const auto count = [&]() {
        return std::count_if( here.i_at( who.pos_bub() ).begin(), here.i_at( who.pos_bub() ).end(),
        []( const item & it ) {
            return it.typeId() == itype_id( "2x4" );
        } );
    };
    CHECK( count() == 1 );
    fixture.run( who, cancel );
    CHECK( count() == 1 );
}


TEST_CASE( "owned_vehicle_construction_waits_for_its_players_name",
           "[multiplayer][construction_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    set_time( calendar::turn_zero + 12_hours );
    map &here = get_map();
    const tripoint_bub_ms target = who.pos_bub() + tripoint::east;
    partial_con site;
    site.id = construction_str_id( "constr_veh" ).id();
    site.counter = 10000000;
    site.components.emplace_back( itype_id( "frame" ) );
    ccb::domains::maps::partial_con_set( here,  target, site );
    who.assign_activity( build_construction_activity_actor( here.get_abs( target ), &who ) );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    const auto *actor = dynamic_cast<const build_construction_activity_actor *>
                        ( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->waiting_for() == "vehicle_name" );
    save_reload_activity( who );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( here.veh_at( target ) );
    CHECK( who.get_moves() == 100 );
    fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "decision", "vehicle_name" );
        out.member( "text", "Remote workshop" );
    } ) );
    save_reload_activity( who );
    const std::string finish = fixture.request( who, "step" );
    fixture.run( who, finish );
    REQUIRE( here.veh_at( target ) );
    CHECK( here.veh_at( target )->vehicle().name == "Remote workshop" );
    CHECK_FALSE( ccb::domains::maps::partial_con_at( here,  target ) );
    CHECK_FALSE( who.mind().activity );
    const auto rng = rng_get_engine();
    fixture.run( who, finish );
    CHECK( rng_get_engine() == rng );
    CHECK( here.veh_at( target )->vehicle().name == "Remote workshop" );
}


TEST_CASE( "construction_site_save_preserves_identity_and_loads_legacy_layout",
           "[multiplayer][construction_owned]" )
{
    reload_fixture fixture;
    submap original;
    original.set_all_ter( ter_str_id( "t_dirt" ) );
    // Two legacy entries exercise the optional metadata delimiter between sites.
    const JsonValue legacy = json_loader::from_string(
                                 R"([0,1,0,5000000,"constr_pit_shallow",[],2,3,0,0,"constr_wall_half",[]])" );
    legacy.bind_world( &g->runtime() );
    original.load( legacy, "partial_constructions", 0 );
    REQUIRE( original.partial_constructions.size() == 2 );
    const tripoint_sm_ms first( 0, 1, 0 );
    const tripoint_sm_ms second( 2, 3, 0 );
    const int64_t first_uid = original.partial_constructions.at( first ).uid;
    const int64_t second_uid = original.partial_constructions.at( second ).uid;
    REQUIRE( first_uid > 0 );
    REQUIRE( second_uid > first_uid );
    std::ostringstream stream;
    JsonOut out( stream );
    out.start_object();
    original.store( out );
    out.end_object();
    JsonValue saved = json_loader::from_string( stream.str() );
    saved.bind_world( &g->runtime() );
    const JsonObject object = saved.get_object();
    object.allow_omitted_members();
    submap restored;
    restored.load( object.get_member( "partial_constructions" ), "partial_constructions", 0 );
    REQUIRE( restored.partial_constructions.size() == 2 );
    CHECK( restored.partial_constructions.at( first ).uid == first_uid );
    CHECK( restored.partial_constructions.at( second ).uid == second_uid );
    CHECK( restored.partial_constructions.at( first ).counter == 5000000 );
    CHECK( g->assign_construction_uid() > second_uid );
}


TEST_CASE( "blueprint_client_only_requests_work_and_preserves_its_planner",
           "[multiplayer][construction_owned]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    who.assign_activity( multi_build_construction_activity_actor() );
    cata_mp::set_client_mode( true );
    who.set_moves( 100 );
    map &here = get_map();
    const tripoint_abs_ms target = who.pos_abs() + tripoint::east;
    REQUIRE( cata_mp::client_start_blueprint_construction(
                 construction_str_id( "constr_wall_half" ), target ) );
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
    CHECK_FALSE( ccb::domains::maps::partial_con_at( here,  here.get_bub( target ) ) );
    REQUIRE_FALSE( who.mind().backlog.empty() );
    CHECK( who.mind().backlog.front().id() == activity_id( "ACT_MULTIPLE_CONSTRUCTION" ) );
    CHECK( who.mind().backlog.front().auto_resume );
    partial_con replica;
    replica.id = construction_str_id( "constr_wall_half" ).id();
    ccb::domains::maps::partial_con_set( here,  here.get_bub( target ), replica );
    const std::string upload = cata_mp::client_enrich_action( R"({"action":"wait"})" );
    CHECK( upload.find( "partial_con" ) == std::string::npos );
    auto &view = g->multiplayer_session().client_inventory_activity;
    view.pending_request = 0;
    view.finished = true;
    SECTION( "accepted_work_resumes_the_blueprint_planner" ) {
        view.activity = "42";
        cata_mp::client_update_inventory_activity_view();
        CHECK( who.mind().activity.id() == activity_id( "ACT_MULTIPLE_CONSTRUCTION" ) );
        CHECK( who.mind().backlog.empty() );
        CHECK_FALSE( view.active );
    }
    SECTION( "rejected_start_does_not_repeat_automatically" ) {
        cata_mp::client_update_inventory_activity_view();
        CHECK_FALSE( who.mind().activity );
        REQUIRE_FALSE( who.mind().backlog.empty() );
        CHECK_FALSE( who.mind().backlog.front().auto_resume );
        CHECK_FALSE( view.active );
    }
    SECTION( "declined_work_does_not_restart_the_planner" ) {
        view.activity = "42";
        who.mind().backlog.front().auto_resume = false;
        cata_mp::client_update_inventory_activity_view();
        CHECK_FALSE( who.mind().activity );
        CHECK_FALSE( view.active );
    }

}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM


TEST_CASE( "mp_item_activation_keeps_character_state_and_delayed_work_owned",
           "[mp_inventory_activity][mp_item_activation][lua][platform]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    reload_fixture fixture;
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const platform_lua_test_directory directory;
    const std::string old_savedir = PATH_INFO::savedir();
    WORLD *old_world = world_generator->current_world;
    WORLD isolated_world( "item_activation_ownership" );
    const on_out_of_scope cleanup( [&]() {
        platform::shutdown();
        world_generator->current_world = old_world;
        g->runtime().set_current_world( old_world );
        PATH_INFO::set_savedir( old_savedir );
    } );
    PATH_INFO::set_savedir( directory.root.string() + "/" );
    world_generator->current_world = &isolated_world;
    g->runtime().set_current_world( &isolated_world );
    REQUIRE( std::filesystem::create_directory( isolated_world.folder_path().get_unrelative_path() ) );
    directory.write( "main.lua", R"lua(
local ccb = require("ccb")
local state = ccb.state.character
ccb.runtime.handler("start", function(event)
    if event.data.activity == "ACT_TEST_OWNED_ITEM" then
        state.set("starts", state.get("starts", 0) + 1)
    end
end)
ccb.runtime.on("game:character_starts_activity", "start")
ccb.runtime.handler("turn", function(event)
    state.set("turns", state.get("turns", 0) + 1)
end)
ccb.runtime.handler("finish", function(event)
    state.set("finished", state.get("finished", 0) + 1)
end)
ccb.runtime.handler("later", function(event)
    state.set("later", state.get("later", 0) + 1)
end)
ccb.runtime.handler("activate", function(context)
    if state.get("uses", 0) > 0 then return 0 end
    local consumed = ccb.services.inventory.consume_by_type(context.character,
        ccb.services.types.id("item", "apple"), 1, 0)
    assert(consumed.ok and consumed.value.matched)
    state.set("uses", 1)
    if previous_task then
        assert(ccb.tasks.get(previous_task) == nil)
        assert(not ccb.tasks.cancel(previous_task))
    end
    previous_task = ccb.tasks.after(3, "later", {}, 1, "character")
    assert(ccb.tasks.list(nil, "character").total == 1)
    local assigned = ccb.services.activities.assign_timed(context.character,
        ccb.services.types.id("activity", "ACT_TEST_OWNED_ITEM"),
        ccb.services.time.duration(2, "second"))
    assert(assigned.ok)
    return 0
end)
local activity = ccb.content.ActivityType {
    id = "ACT_TEST_OWNED_ITEM", verb = "using an owned tool", based_on = "time"
}
activity:on_turn("turn")
activity:on_finish("finish")
ccb.content.add(activity)
local tool = ccb.content.Item {
    id = "test_owned_lua_tool", name = "owned tool", description = "ownership regression", symbol = "?"
}
tool:mass_grams(1)
tool:volume_ml(1)
tool:on_use("activate", "Activate")
ccb.content.add(tool)
)lua" );
    const std::string mod = "item_activation_ownership";
    std::string error;
    const bool prepared = platform::prepare_mods(
    { { mod, directory.root, directory.root / "main.lua" } }, error );
    INFO( error );
    REQUIRE( prepared );
    REQUIRE( platform::apply_prepared_content( error ) );
    REQUIRE( platform::validate_finalized_prepared_content( error ) );
    platform::commit_prepared_mods();
    platform::runtime_world_ready( true );
    const auto runtime = platform::detail::find_active_runtime( mod );
    REQUIRE( runtime );
    avatar &host = get_avatar();
    npc &remote = fixture.remote();
    auto controller = g->player_controls().claim(
                          cata_mp::player_id( std::string( 32, '8' ) ), remote );
    const itype_id tool( "test_owned_lua_tool" );
    const itype_id apple( "apple" );
    for( Character *actor : {
             static_cast<Character *>( &host ), static_cast<Character *>( &remote )
         } ) {
        actor->identity().lua_character_state = {};
        actor->set_wielded_item( item( tool ) );
        actor->inventory_state().inv->add_item( item( apple ), false, false, false );
        actor->inventory_state().inv->add_item( item( apple ), false, false, false );
        actor->set_moves( 1000 );
    }
    const auto value = [&]( Character & who, const std::string & key ) {
        const auto &state = who.identity().lua_character_state.for_mod( mod );
        const auto found = state.find( key );
        return found == state.end() ? int64_t( 0 ) : std::get<int64_t>( found->second );
    };
    const std::string method = "lua_platform:" + mod + ":activate";
    const auto use_request = [&]( const item_source & source ) {
        return fixture.request( remote, "start", [&]( JsonOut & out ) {
            out.member( "kind", "item_use" );
            out.member( "source", source );
            out.member( "item_type", tool );
            out.member( "method", method );
            out.member( "target", remote.pos_abs() );
        } );
    };
    // An item UID in another player's inventory is not an activation grant.
    fixture.run( remote, use_request( capture_item_source( host, host.get_wielded_item() ) ) );
    CHECK( value( host, "uses" ) == 0 );
    CHECK( value( remote, "uses" ) == 0 );
    CHECK( remote.amount_of( apple ) == 2 );
    const std::string denied = use_request( capture_item_source( remote, remote.get_wielded_item() ) );
    fixture.run( remote, denied, false );
    CHECK_FALSE( remote.mind().activity );
    // Even a rejection returns a new inventory revision. Reusing that stale
    // request must still be rejected before a fresh authorized intent starts.
    fixture.run( remote, denied );
    CHECK_FALSE( remote.mind().activity );
    const std::string request = use_request( capture_item_source( remote, remote.get_wielded_item() ) );
    fixture.run( remote, request );
    REQUIRE( remote.mind().activity );
    CHECK( remote.mind().activity.execution() == activity_execution::authoritative );
    CHECK( value( remote, "uses" ) == 1 );
    CHECK( value( remote, "starts" ) == 1 );
    CHECK( value( host, "uses" ) == 0 );
    CHECK( remote.amount_of( apple ) == 1 );
    fixture.run( remote, request );
    CHECK( remote.amount_of( apple ) == 1 );
    CHECK( value( remote, "starts" ) == 1 );

    REQUIRE( execute_owned_item_activation( host, host.get_wielded_item(), method,
                                            host.pos_abs(), false, false ) );
    CHECK( value( host, "uses" ) == 1 );
    CHECK( value( host, "starts" ) == 1 );
    CHECK( host.amount_of( apple ) == 1 );
    REQUIRE( runtime->tasks.size() == 2 );
    CHECK( runtime->tasks.front().state_character_id == remote.getID() );
    CHECK( runtime->tasks.back().state_character_id == host.getID() );

    // Native save data owns the state and activity. The task sidecar owns the
    // pending callback identity; neither may silently rebind to the host.
    std::ostringstream saved_actor;
    JsonOut actor_json( saved_actor );
    remote.serialize( actor_json );
    npc loaded;
    loaded.deserialize( json_loader::from_string( saved_actor.str() ).get_object() );
    CHECK( value( loaded, "uses" ) == 1 );
    CHECK( loaded.mind().activity.execution() == activity_execution::authoritative );
    REQUIRE( platform::runtime_save( error ) );
    runtime->tasks.clear();
    platform::runtime_world_ready( false );
    REQUIRE( runtime->tasks.size() == 2 );
    calendar::turn += 3_seconds;
    platform::runtime_process_tasks();
    CHECK( value( remote, "later" ) == 1 );
    CHECK( value( host, "later" ) == 1 );
    CHECK( runtime->tasks.empty() );

    fixture.reload = {}; // Reconnect reconstructs tracking from saved activity ownership.
    for( int turn = 0; turn < 2; ++turn ) {
        remote.set_moves( 1000 );
        host.set_moves( 1000 );
        fixture.run( remote, fixture.request( remote, "step" ) );
        host.mind().activity.do_turn( host );
        CHECK( remote.mind().activity.moves_left == host.mind().activity.moves_left );
        CHECK( remote.get_moves() == host.get_moves() );
        CHECK( value( remote, "finished" ) == turn );
        CHECK( value( host, "finished" ) == turn );
    }
    CHECK_FALSE( remote.mind().activity );
    CHECK_FALSE( host.mind().activity );
    CHECK( value( host, "finished" ) == 1 );
    CHECK( value( remote, "finished" ) == 1 );

    // A client progress view must not run the Lua activity a second time.
    const int64_t host_starts = value( host, "starts" );
    const int64_t host_turns = value( host, "turns" );
    player_activity view( activity_id( "ACT_TEST_OWNED_ITEM" ), 100 );
    view.set_execution( activity_execution::presentation );
    host.assign_activity( view );
    host.mind().activity.do_turn( host );
    CHECK( value( host, "starts" ) == host_starts );
    CHECK( value( host, "turns" ) == host_turns );
    CHECK( value( host, "finished" ) == 1 );
    host.assign_activity( view );
    host.cancel_activity();
    CHECK( g->multiplayer_session().client_inventory_activity.cancel_requested );
    CHECK( value( host, "starts" ) == host_starts );

    // Native state wins over stale sidecar values, including deliberate deletion.
    host.identity().lua_character_state.for_mod( mod ).clear();
    host.identity().lua_character_state.migrate_legacy( mod, { { "uses", int64_t( 99 ) } } );
    CHECK( value( host, "uses" ) == 0 );
    CHECK( value( remote, "uses" ) == 1 );
    sol::table ccb = ( *runtime->lua )["package"]["loaded"]["ccb"];
    const sol::protected_function get_state = ccb["state"]["character"]["get"];
    {
        platform::detail::callback_scope actor_scope( *runtime, &remote );
        platform::detail::callback_scope nested_actorless( *runtime, nullptr );
        const auto inherited = get_state( "uses", 0 );
        REQUIRE( inherited.valid() );
        CHECK( inherited.get<int>() == 1 );
        g->remove_npc( remote.getID() );
        // A stale explicit actor must never fall back to the host's state.
        const auto expired = get_state( "uses", 0 );
        CHECK_FALSE( expired.valid() );
    }
    CHECK( value( host, "uses" ) == 0 );
}
#endif


TEST_CASE( "mp_native_item_activation_transforms_once",
           "[mp_inventory_activity][mp_item_activation]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    remote.set_wielded_item( item( itype_id( "grenade" ) ) );
    remote.set_moves( 1000 );
    const auto source = capture_item_source( remote, remote.get_wielded_item() );
    const std::string request = fixture.request( remote, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", source );
        out.member( "item_type", "grenade" );
        out.member( "method", "transform" );
        out.member( "target", remote.pos_abs() );
    } );
    fixture.run( remote, request );
    REQUIRE( remote.get_wielded_item() );
    CHECK( remote.get_wielded_item()->typeId() == itype_id( "grenade_act" ) );
    const int moves = remote.get_moves();
    const auto countdown = remote.get_wielded_item()->countdown_point;
    CHECK( countdown == calendar::turn + 5_seconds );
    fixture.run( remote, request );
    CHECK( remote.get_moves() == moves );
    CHECK( remote.get_wielded_item()->countdown_point == countdown );
    CHECK_FALSE( remote.mind().activity );
}



TEST_CASE( "mp_item_activation_timer_uses_player_choice_once",
           "[mp_inventory_activity][mp_item_activation]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    avatar &host = get_avatar();
    host.setpos( get_map(), tripoint_bub_ms( 62, 60, 0 ) );
    host.set_moves( 1000 );
    host.set_wielded_item( item( itype_id( "c4" ) ) );
    remote.set_moves( 1000 );
    remote.set_wielded_item( item( itype_id( "c4" ) ) );
    const auto source = capture_item_source( remote, remote.get_wielded_item() );
    const std::string request = fixture.request( remote, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", source );
        out.member( "item_type", "c4" );
        out.member( "method", "transform" );
        out.member( "target", remote.pos_abs() );
        out.member( "timer_seconds", 37 );
    } );
    const auto before_rng = rng_get_engine();
    fixture.run( remote, request );
    const auto after_rng = rng_get_engine();
    REQUIRE( remote.get_wielded_item() );
    CHECK( remote.get_wielded_item()->typeId() == itype_id( "c4armed" ) );
    CHECK( remote.get_wielded_item()->countdown_point == calendar::turn + 37_seconds );
    const int moves = remote.get_moves();
    fixture.run( remote, request );
    CHECK( remote.get_moves() == moves );
    CHECK( remote.get_wielded_item()->countdown_point == calendar::turn + 37_seconds );
    CHECK( rng_get_engine() == after_rng );

    // The same explicit choice follows the same native operation on the host.
    rng_get_engine() = before_rng;
    item_activation_choices choices;
    choices.timer_seconds = 37;
    REQUIRE( execute_owned_item_activation( host, host.get_wielded_item(), "transform",
                                            host.pos_abs(), false, false, choices ) );
    CHECK( host.get_wielded_item()->typeId() == remote.get_wielded_item()->typeId() );
    CHECK( host.get_wielded_item()->countdown_point == remote.get_wielded_item()->countdown_point );
    CHECK( host.get_moves() == moves );
    CHECK( rng_get_engine() == after_rng );

    // Timer is native item state and survives the normal save format.
    std::ostringstream saved;
    JsonOut out( saved );
    remote.get_wielded_item()->serialize( out );
    item restored;
    JsonValue value = json_loader::from_string( saved.str() );
    restored.deserialize( value.get_object() );
    CHECK( restored.typeId() == itype_id( "c4armed" ) );
    CHECK( restored.countdown_point == calendar::turn + 37_seconds );
}


TEST_CASE( "mp_item_activation_rejects_invalid_choices_before_effects",
           "[mp_inventory_activity][mp_item_activation]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 1_days;
    remote.set_moves( 1000 );
    remote.set_wielded_item( item( itype_id( "c4" ) ) );
    const auto source = capture_item_source( remote, remote.get_wielded_item() );
    const auto before_rng = rng_get_engine();
    for( const std::optional<int> seconds : {
             std::optional<int>(), std::optional<int>( 0 ),
             std::optional<int>( -1 ), std::optional<int>( std::numeric_limits<int>::max() )
         } ) {
        const std::string request = fixture.request( remote, "start", [&]( JsonOut & out ) {
            out.member( "kind", "item_use" );
            out.member( "source", source );
            out.member( "item_type", "c4" );
            out.member( "method", "transform" );
            out.member( "target", remote.pos_abs() );
            if( seconds ) {
                out.member( "timer_seconds", *seconds );
            }
        } );
        const std::string result = fixture.run( remote, request );
        JsonValue value = json_loader::from_string( result );
        JsonObject response = value.get_object();
        response.allow_omitted_members();
        CHECK( response.get_string( "activity" ).empty() );
        CHECK( remote.get_moves() == 1000 );
        CHECK( remote.get_wielded_item()->typeId() == itype_id( "c4" ) );
        CHECK( rng_get_engine() == before_rng );
    }
    // A stale or malicious choice cannot retime a fixed-fuse transformation.
    remote.set_wielded_item( item( itype_id( "grenade" ) ) );
    item_activation_choices choices;
    choices.timer_seconds = 90;
    CHECK_FALSE( execute_owned_item_activation( remote, remote.get_wielded_item(), "transform",
            remote.pos_abs(), false, false, choices ) );
    CHECK( remote.get_wielded_item()->typeId() == itype_id( "grenade" ) );
    CHECK( remote.get_moves() == 1000 );
    CHECK( rng_get_engine() == before_rng );
}


TEST_CASE( "item_activation_choices_preserve_delayed_readiness_and_npc_defaults",
           "[mp_item_activation]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 1_days;
    delayed_transform_iuse action;
    action.transform.target = itype_id( "c4armed" );
    action.set_timer = true;
    action.transform_age = 100;
    item explosive( itype_id( "c4" ), calendar::turn );
    item_activation_choices choices;
    choices.timer_seconds = 23;
    CHECK_FALSE( action.use_with_choices( &remote, explosive, &get_map(), remote.pos_bub(), choices ) );
    CHECK( explosive.typeId() == itype_id( "c4" ) );
    ccb::domains::items::set_age( explosive,  100_seconds, calendar::turn );
    REQUIRE( action.time_to_do( explosive, calendar::turn ) == 0 );
    REQUIRE( action.use_with_choices( &remote, explosive, &get_map(), remote.pos_bub(), choices ) );
    CHECK( explosive.typeId() == itype_id( "c4armed" ) );
    CHECK( explosive.countdown_point == calendar::turn + 23_seconds );

    // An ordinary NPC call, with no player choice channel, keeps the type's fuse.
    item automatic( itype_id( "c4" ) );
    iuse_transform normal;
    normal.transform.target = itype_id( "c4armed" );
    normal.set_timer = true;
    REQUIRE( normal.use( &remote, automatic, &get_map(), remote.pos_bub() ) );
    CHECK( automatic.typeId() == itype_id( "c4armed" ) );
    CHECK( automatic.countdown_point == calendar::turn + 6_seconds );
}



TEST_CASE( "mp_adjacent_tools_complete_once_and_cancel_competing_work",
           "[mp_inventory_activity][mp_adjacent_tool]" )
{
    const std::string method = GENERATE( "CROWBAR", "PICKAXE", "JACKHAMMER", "PICK_LOCK" );
    CAPTURE( method );
    reload_fixture fixture;
    map &here = get_map();
    npc &remote = fixture.remote();
    auto controller = g->player_controls().claim(
                          cata_mp::player_id( std::string( 32, '9' ) ), remote );
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 62, 60, 0 ) );
    const tripoint_bub_ms target( 61, 60, 0 );
    const ter_id original = ter_str_id( method == "CROWBAR" ? "test_t_prying1" :
                                        method == "PICK_LOCK" ? "t_door_locked" : "t_rock" ).id();
    here.ter_set( target, original );
    const itype_id tool_id( method == "CROWBAR" ? "test_halligan" :
                            method == "PICKAXE" ? "pickaxe" :
                            method == "JACKHAMMER" ? "jackhammer_mining" : "test_sonic_screwdriver" );
    for( Character *who : {
             static_cast<Character *>( &host ), static_cast<Character *>( &remote )
         } ) {
        item tool( tool_id );
        if( method == "JACKHAMMER" ) {
            tool.ammo_set( itype_id( "gasoline" ), 1200 );
        }
        who->set_wielded_item( std::move( tool ) );
        who->set_moves( 1000 );
    }
    const std::string start = fixture.request( remote, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( remote, remote.get_wielded_item() ) );
        out.member( "item_type", tool_id );
        out.member( "method", method );
        out.member( "target", here.get_abs( target ) );
    } );
    fixture.run( remote, start );
    REQUIRE( remote.mind().activity );
    CHECK( remote.mind().activity.execution() == activity_execution::authoritative );
    CHECK( remote.mind().activity.moves_total > 0 );
    const int work = remote.mind().activity.moves_left;
    fixture.run( remote, start );
    CHECK( remote.mind().activity.moves_left == work );
    save_reload_activity( remote );
    CHECK( remote.mind().activity.execution() == activity_execution::authoritative );

    REQUIRE( execute_owned_item_activation( host, host.get_wielded_item(), method,
                                            here.get_abs( target ), false, false ) );
    REQUIRE( host.mind().activity );
    const auto host_ammo = host.get_wielded_item()->ammo_remaining();
    remote.mind().activity.moves_left = 1;
    remote.set_moves( 100 );
    const std::string finish = fixture.request( remote, "step" );
    if( method == "PICK_LOCK" ) {
        rng_set_engine_seed( 424242 );
    }
    fixture.run( remote, finish );
    CHECK_FALSE( remote.mind().activity );
    CHECK( here.ter( target ) != original );
    if( method == "PICK_LOCK" ) {
        CHECK( remote.get_skill_level_object( skill_id( "traps" ) ).exercise() > 0 );
        CHECK( host.get_skill_level_object( skill_id( "traps" ) ).exercise() == 0 );
    }
    if( method == "JACKHAMMER" ) {
        CHECK( remote.get_wielded_item()->ammo_remaining() < host_ammo );
    }
    const auto after_rng = rng_get_engine();
    const auto drops = here.i_at( target ).size();
    const auto remote_ammo = remote.get_wielded_item()->ammo_remaining();
    fixture.run( remote, finish );
    CHECK( rng_get_engine() == after_rng );
    CHECK( here.i_at( target ).size() == drops );
    CHECK( remote.get_wielded_item()->ammo_remaining() == remote_ammo );

    // The host's old activity must not harvest the replacement surface.
    host.mind().activity.moves_left = 1;
    host.set_moves( 100 );
    host.mind().activity.do_turn( host );
    CHECK_FALSE( host.mind().activity );
    CHECK( here.i_at( target ).size() == drops );
    CHECK( host.get_wielded_item()->ammo_remaining() == host_ammo );
    CHECK( rng_get_engine() == after_rng );
}


TEST_CASE( "mp_adjacent_tools_reject_bad_targets_and_lost_access",
           "[mp_inventory_activity][mp_adjacent_tool]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &remote = fixture.remote();
    remote.set_wielded_item( item( itype_id( "test_halligan" ) ) );
    remote.set_moves( 1000 );
    const auto before_rng = rng_get_engine();
    for( const tripoint_bub_ms &target : {
             remote.pos_bub(), tripoint_bub_ms( 64, 60, 0 ),
             tripoint_bub_ms( 60, 60, 1 )
         } ) {
        here.ter_set( target, ter_str_id( "test_t_prying1" ) );
        CHECK_FALSE( execute_owned_item_activation( remote, remote.get_wielded_item(), "CROWBAR",
                here.get_abs( target ), false, false ) );
        CHECK_FALSE( remote.mind().activity );
        CHECK( remote.get_moves() == 1000 );
        CHECK( rng_get_engine() == before_rng );
    }
    const tripoint_bub_ms target( 61, 60, 0 );
    here.ter_set( target, ter_str_id( "test_t_prying1" ) );
    REQUIRE( execute_owned_item_activation( remote, remote.get_wielded_item(), "CROWBAR",
                                            here.get_abs( target ), false, false ) );
    SECTION( "tool_removed" ) {
        remote.remove_weapon();
    }
    SECTION( "actor_moved_away" ) {
        remote.setpos( here, tripoint_bub_ms( 64, 60, 0 ) );
    }
    SECTION( "target_changed_while_saved" ) {
        save_reload_activity( remote );
        here.ter_set( target, ter_str_id( "t_door_locked" ) );
    }
    remote.mind().activity.moves_left = 1;
    remote.set_moves( 100 );
    remote.mind().activity.do_turn( remote );
    CHECK_FALSE( remote.mind().activity );
    CHECK( here.i_at( target ).empty() );
}


TEST_CASE( "owned_tool_target_tracks_absolute_surface_and_vehicle_identity",
           "[mp_adjacent_tool]" )
{
    reload_fixture fixture;
    map &here = get_map();
    const tripoint_bub_ms target( 61, 60, 0 );
    here.ter_set( target, ter_str_id( "t_door_locked" ) );
    const auto captured = tool_activity_target::capture( here, here.get_abs( target ) );
    std::ostringstream stream;
    JsonOut out( stream );
    captured.serialize( out );
    tool_activity_target restored;
    JsonValue value = json_loader::from_string( stream.str() );
    restored.deserialize( value.get_object() );
    CHECK( restored.position == here.get_abs( target ) );
    CHECK( restored.matches( here ) );
    here.ter_set( target, ter_str_id( "t_door_c" ) );
    CHECK_FALSE( restored.matches( here ) );
    here.ter_set( target, ter_str_id( "t_pavement" ) );
    const auto empty = tool_activity_target::capture( here, here.get_abs( target ) );
    vehicle *car = here.add_vehicle( vproto_id( "car" ), target, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( car );
    const auto occupied = tool_activity_target::capture( here, here.get_abs( target ) );
    CHECK( occupied.vehicle == car->uid().get_value() );
    CHECK_FALSE( empty.matches( here ) );
    bool checked_lock = false;
    for( int i = 0; i < car->part_count(); ++i ) {
        if( car->part( i ).info().has_flag( "LOCKABLE_DOOR" ) ) {
            if( !ccb::domains::vehicles::interaction::part_has_lock( *(car),  i ) ) {
                const point_rel_ms mount = car->part( i ).mount;
                REQUIRE( ccb::domains::vehicles::topology::install_part( *(car),  here, mount, vpart_id( "door_lock" ) ) >= 0 );
            }
            car->part( i ).locked = true;
            const auto door = tool_activity_target::capture( here,
                here.get_abs( car->bub_part_pos( here, i ) ) );
            REQUIRE( door.locked_part != 0 );
            CHECK( door.matches( here ) );
            car->part( i ).locked = false;
            CHECK_FALSE( door.matches( here ) );
            checked_lock = true;
            break;
        }
    }
    CHECK( checked_lock );
    here.destroy_vehicle( car );
    CHECK_FALSE( occupied.matches( here ) );
}


TEST_CASE( "automatic_mining_is_authoritative_and_only_completed_work_queues_movement",
           "[multiplayer][mp_auto_tool]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &remote = fixture.remote();
    auto controller = g->player_controls().claim(
                          cata_mp::player_id( std::string( 32, '9' ) ), remote );
    avatar &local = get_avatar();
    ccb::domains::character::clear_destination( local );
    const on_out_of_scope clear_route( [&local]() {
        ccb::domains::character::clear_destination( local );
    } );
    const tripoint_bub_ms target = remote.pos_bub() + tripoint::east;
    here.ter_set( target, ter_str_id( "t_rock" ) );
    local.setpos( here, remote.pos_bub(), false );
    const auto pending_mining = capture_automove_step( local, here, here.get_abs( target ), true );
    REQUIRE( pending_mining );
    local.setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    remote.set_wielded_item( item( itype_id( "jackhammer_mining" ) ) );
    item_location tool = remote.get_wielded_item();
    tool->ammo_set( itype_id( "gasoline" ), 1200 );
    const std::string outcome = GENERATE( "finish", "cancel", "empty", "stunned", "lost_tool" );
    CAPTURE( outcome );
    if( outcome == "empty" ) {
        tool->ammo_set( itype_id( "gasoline" ), 0 );
    } else if( outcome == "stunned" ) {
        remote.add_effect( efftype_id( "stunned" ), 1_minutes );
    }
    const auto rng_before_start = rng_get_engine();
    const std::string wire = fixture.request( remote, "start", [&]( JsonOut & out ) {
        out.member( "kind", "auto_mine" );
        out.member( "source", cata_mp::capture_item_source( remote, tool ) );
        out.member( "item_type", tool->typeId() );
        out.member( "method", "JACKHAMMER" );
        out.member( "target", here.get_abs( target ) );
    } );
    const std::string started = fixture.run( remote, wire );
    const auto rng_after_start = rng_get_engine();
    fixture.run( remote, wire );
    const bool accepted = outcome != "empty" && outcome != "stunned";
    CHECK( static_cast<bool>( remote.mind().activity ) == accepted );
    CHECK( static_cast<bool>( fixture.reload.automatic_mining_target ) == accepted );
    CHECK( rng_get_engine() == rng_after_start );
    if( !accepted ) {
        CHECK( rng_get_engine() == rng_before_start );
    }
    CHECK( here.ter( target ) == ter_str_id( "t_rock" ).id() );
    std::string result = started;
    if( accepted ) {
        save_reload_activity( remote );
        if( outcome == "lost_tool" ) {
            remote.remove_weapon();
        }
        remote.set_moves( 100 );
        remote.mind().activity.moves_left = 0;
        result = fixture.run( remote, fixture.request( remote, outcome == "cancel" ? "cancel" : "step" ) );
        CHECK_FALSE( remote.mind().activity );
    }
    const bool finished = outcome == "finish";
    CHECK( here.passable( target ) == finished );
    CHECK( ( result.find( "automatic_mining_destination" ) != std::string::npos ) == finished );
    CHECK_FALSE( fixture.reload.automatic_mining_target );
    if( finished ) {
        CHECK( tool->ammo_remaining() < 1200 );
    } else if( outcome != "lost_tool" ) {
        CHECK( tool->ammo_remaining() == ( outcome == "empty" ? 0 : 1200 ) );
    }

    // Apply the real authority result to a client view. It must queue the
    // follow-up step exactly once without executing the mining actor locally.
    local.setpos( here, remote.pos_bub() );
    cata_mp::set_client_mode( true );
    player_activity view_activity{ invoke_item_activity_actor( item_location(), std::string() ) };
    view_activity.set_execution( activity_execution::presentation );
    local.assign_activity( view_activity );
    auto &view = g->multiplayer_session().client_inventory_activity;
    view.active = true;
    view.pending_request = fixture.sequence;
    view.pending_automove = pending_mining;
    view.automatic_mining = true;
    const auto rng_before_replica = rng_get_engine();
    REQUIRE( cata_mp::client_apply_message( result ) );
    CHECK_FALSE( local.has_destination() );
    REQUIRE( cata_mp::client_apply_message( result ) );
    auto &turn = g->multiplayer_session().client_turn;
    turn.client_waiting_for_ack = true;
    local.set_moves( 100 );
    cata_mp::client_update_inventory_activity_view();
    CHECK( view.active );
    CHECK_FALSE( local.has_destination() );
    turn.client_waiting_for_ack = false;
    cata_mp::client_update_inventory_activity_view();
    CHECK( local.has_destination() == finished );
    CHECK_FALSE( local.mind().activity );
    CHECK( rng_get_engine() == rng_before_replica );
    if( finished ) {
        CHECK( ccb::domains::character::get_next_auto_move_direction( local ) == ACTION_MOVE_RIGHT );
        CHECK_FALSE( local.has_destination() );
    }
}


TEST_CASE( "automatic_and_examine_tool_entries_only_create_client_views",
           "[multiplayer][mp_auto_tool]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    ccb::domains::character::clear_destination( who );
    const on_out_of_scope clear_route( [&who]() {
        ccb::domains::character::clear_destination( who );
    } );
    map &here = get_map();
    const tripoint_bub_ms target = who.pos_bub() + tripoint::east;
    const override_option auto_features( "AUTO_FEATURES", "true" );
    const override_option auto_mining( "AUTO_MINING", "true" );
    restore_on_out_of_scope restore_mostseen( g->sim_world().mostseen );
    g->sim_world().mostseen = 0;
    cata_mp::set_client_mode( true );
    who.set_moves( 100 );
    auto rng_before = rng_get_engine();
    SECTION( "automatic_mining" ) {
        here.ter_set( target, ter_str_id( "t_rock" ) );
        who.set_wielded_item( item( itype_id( "pickaxe" ) ) );
        rng_before = rng_get_engine();
        REQUIRE( cata_mp::client_auto_mine( here.get_abs( target ) ) );
        REQUIRE( g->multiplayer_session().client_inventory_activity.pending_automove );
        CHECK( g->multiplayer_session().client_inventory_activity.automatic_mining );
        CHECK( here.ter( target ) == ter_str_id( "t_rock" ).id() );
        CHECK_FALSE( who.has_destination() );
    }
    SECTION( "examine_pry" ) {
        here.ter_set( target, ter_str_id( "test_t_prying1" ) );
        who.set_wielded_item( item( itype_id( "test_halligan" ) ) );
        rng_before = rng_get_engine();
        iexamine::locked_object( who, target );
        CHECK( here.ter( target ) == ter_str_id( "test_t_prying1" ).id() );
    }
    SECTION( "explicit_lockpick_target" ) {
        here.ter_set( target, ter_str_id( "t_door_locked" ) );
        who.set_wielded_item( item( itype_id( "test_sonic_screwdriver" ) ) );
        std::string method = "PICK_LOCK";
        rng_before = rng_get_engine();
        REQUIRE( cata_mp::client_activate_item( who.get_wielded_item(), method, here.get_abs( target ) ) );
        CHECK( here.ter( target ) == ter_str_id( "t_door_locked" ).id() );
    }
    CHECK( who.mind().activity.execution() == activity_execution::presentation );
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
    CHECK( rng_get_engine() == rng_before );
    CHECK_FALSE( dynamic_cast<prying_activity_actor *>( who.mind().activity.actor.get() ) );
    CHECK_FALSE( dynamic_cast<lockpick_activity_actor *>( who.mind().activity.actor.get() ) );
}


TEST_CASE( "examine_prying_preserves_tools_without_a_manual_use_action",
           "[multiplayer][mp_auto_tool]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    const tripoint_bub_ms target = who.pos_bub() + tripoint::east;
    here.ter_set( target, ter_str_id( "test_t_prying1" ) );
    who.set_wielded_item( item( itype_id( "nail_puller_bronze" ) ) );
    item_location tool = who.get_wielded_item();
    REQUIRE_FALSE( supports_owned_item_activation( *tool, "CROWBAR" ) );
    const std::string start = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "examine_pry" );
        out.member( "source", cata_mp::capture_item_source( who, tool ) );
        out.member( "item_type", tool->typeId() );
        out.member( "target", here.get_abs( target ) );
    } );
    fixture.run( who, start );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_PRYING" ) );
    CHECK( who.mind().activity.execution() == activity_execution::authoritative );
    who.mind().activity.moves_left = 1;
    who.set_moves( 100 );
    const std::string finish = fixture.request( who, "step" );
    fixture.run( who, finish );
    CHECK( here.ter( target ) == ter_str_id( "t_dirt" ).id() );
    const auto count = here.i_at( target ).size();
    const auto rng_after = rng_get_engine();
    fixture.run( who, finish );
    CHECK( here.i_at( target ).size() == count );
    CHECK( rng_get_engine() == rng_after );
}
