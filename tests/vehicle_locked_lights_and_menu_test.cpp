#include "mp_inventory_test_helpers.h"

using namespace mp_inventory_test;

namespace
{
vehicle &spawn_locked_policecar( map &here, Character &actor )
{
    vehicle &car = owned_test_vehicle( actor, tripoint_bub_ms( 60, 60, 0 ), "policecar" );
    const auto ctrl = car.get_avail_parts( "CTRL_ELECTRONIC" );
    REQUIRE_FALSE( empty( ctrl ) );
    actor.setpos( here, ctrl.begin()->pos_bub( here ) );
    actor.set_moves( 100 );
    for( const vpart_reference &part : car.get_avail_parts( "CONE_LIGHT" ) ) {
        part.part().enabled = true;
    }
    for( const vpart_reference &part : car.get_avail_parts( "CIRCLE_LIGHT" ) ) {
        part.part().enabled = true;
    }
    car.is_locked = true;
    return car;
}

const veh_menu_item *find_menu_action(
    const std::vector<veh_menu_item> &entries, const std::string &action )
{
    for( const veh_menu_item &entry : entries ) {
        if( entry._hotkey_action == action ) {
            return &entry;
        }
    }
    return nullptr;
}
} // namespace

TEST_CASE( "locked_vehicle_allows_turning_off_lights_but_blocks_enabling_and_submenus",
           "[multiplayer][vehicle_electronics_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();

    SECTION( "native electronics menu allows turning off lights on locked police car" ) {
        avatar &player = get_avatar();
        vehicle &target = spawn_locked_policecar( here, player );

        veh_menu menu( target, "test locked electronics" );
        ccb::domains::vehicles::interaction::build_electronics_menu( target, here, menu );
        const auto entries = menu.get_items();
        const veh_menu_item *headlights = find_menu_action( entries, "TOGGLE_HEADLIGHT" );
        const veh_menu_item *overhead = find_menu_action( entries, "TOGGLE_OVERHEAD_LIGHT" );
        REQUIRE( headlights != nullptr );
        REQUIRE( overhead != nullptr );
        CHECK_FALSE( headlights->_check_locked );
        CHECK_FALSE( overhead->_check_locked );
        REQUIRE( overhead->_on_submit );
        overhead->_on_submit();
        for( const vpart_reference &part : target.get_avail_parts( "CIRCLE_LIGHT" ) ) {
            CHECK_FALSE( part.part().enabled );
        }

        veh_menu locked_menu( target, "test locked electronics after off" );
        ccb::domains::vehicles::interaction::build_electronics_menu( target, here, locked_menu );
        const auto locked_entries = locked_menu.get_items();
        const veh_menu_item *overhead_on =
            find_menu_action( locked_entries, "TOGGLE_OVERHEAD_LIGHT" );
        REQUIRE( overhead_on != nullptr );
        CHECK( overhead_on->_check_locked );
        const veh_menu_item *stereo_on = find_menu_action( locked_entries, "TOGGLE_STEREO" );
        REQUIRE( stereo_on != nullptr );
        CHECK( stereo_on->_check_locked );
    }

    SECTION( "multiplayer command allows turning off lights on locked police car" ) {
        npc &who = fixture.remote();
        bind_feedback_player( who, 'a', 701 );
        vehicle &mp_target = spawn_locked_policecar( here, who );
        const auto cone_off = electronic_choice( who, mp_target, "CONE_LIGHT", false );
        fixture.run( who, control_request( fixture, who, cone_off ) );
        require_lights( mp_target, false );
        const auto circle_off = electronic_choice( who, mp_target, "CIRCLE_LIGHT", false );
        fixture.run( who, control_request( fixture, who, circle_off ) );
        for( const vpart_reference &part : mp_target.get_avail_parts( "CIRCLE_LIGHT" ) ) {
            CHECK_FALSE( part.part().enabled );
        }
        const auto cone_on = electronic_choice( who, mp_target, "CONE_LIGHT", true );
        fixture.run( who, control_request( fixture, who, cone_on ) );
        require_lights( mp_target, false );
        const auto forged_off = electronic_choice( who, mp_target, "CONE_LIGHT", false, 123456 );
        fixture.run( who, control_request( fixture, who, forged_off ) );
        const vehicle_electronics_selection doors_off{ "doors_open", 0, false };
        const vehicle_electronics_selection bad_part{ "CONE_LIGHT", 123456, false };
        const vehicle_electronics_selection lights_on{ "CONE_LIGHT", 0, true };
        CHECK_FALSE( vehicle_electronics_allowed_when_locked( doors_off ) );
        CHECK_FALSE( vehicle_electronics_allowed_when_locked( bad_part ) );
        CHECK_FALSE( vehicle_electronics_allowed_when_locked( lights_on ) );
    }
}

TEST_CASE( "vehicle_interact_menu_places_board_seat_after_examine_and_tracking",
           "[vehicle_interact_menu][vehicle_electronics_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    avatar &player = get_avatar();
    vehicle &target = owned_test_vehicle( player, tripoint_bub_ms( 60, 60, 0 ) );
    std::optional<tripoint_bub_ms> seat_pos;
    std::optional<tripoint_bub_ms> outside_pos;
    for( const vpart_reference &part : target.get_avail_parts( "SEAT" ) ) {
        const tripoint_bub_ms pos = part.pos_bub( here );
        const optional_vpart_position vp = here.veh_at( pos );
        if( !vp || !vp->part_with_feature( VPFLAG_BOARDABLE, true ) ) {
            continue;
        }
        for( const tripoint_bub_ms &adj : here.points_in_radius( pos, 1 ) ) {
            if( adj.z() == pos.z() && !here.veh_at( adj ) ) {
                seat_pos = pos;
                outside_pos = adj;
                break;
            }
        }
        if( seat_pos && outside_pos ) {
            break;
        }
    }
    REQUIRE( seat_pos.has_value() );
    REQUIRE( outside_pos.has_value() );
    player.setpos( here, *outside_pos );
    veh_menu menu( target, "test interact order" );
    using ccb::domains::vehicles::interaction::build_interact_menu;
    build_interact_menu( target, menu, &here, *seat_pos, false );
    const auto entries = menu.get_items();
    REQUIRE( entries.size() >= 3 );
    CHECK( entries[0]._hotkey_action == "EXAMINE_VEHICLE" );
    CHECK( entries[1]._hotkey_action == "TOGGLE_TRACKING" );
    CHECK( entries[2]._text == _( "Board seat" ) );
}
