#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "activities/actor_defs_build_camp.h"
#include "activities/player_activity.h"
#include "avatar.h"
#include "sim/world/choice_session.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "item.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "session/multiplayer/mp_actor_binding.h"
#include "session/multiplayer/mp_admission.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_item_source.h"
#include "session/multiplayer/mp_pickup.h"
#include "session/multiplayer/mp_player_identity.h"
#include "session/multiplayer/mp_queue.h"
#include "mp_test_helpers.h"
#include "session/multiplayer/mp_world_session.h"
#include "session/multiplayer/mp_world_state.h"
#include "domains/npc/npc.h"
#include "domains/character/player_control.h"
#include "player_helpers.h"
#include "domains/character/player_identity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "rng_helpers.h"
#include "domains/systems/type_id.h"
#include "domains/items/item_pockets_ops.h"

static const faction_id faction_hells_raiders( "hells_raiders" );
static const faction_id faction_your_followers( "your_followers" );

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_2x4( "2x4" );
static const itype_id itype_bat( "bat" );
static const itype_id itype_bucket( "bucket" );
static const itype_id itype_glock_19( "glock_19" );
static const itype_id itype_jeans( "jeans" );
static const itype_id itype_nail( "nail" );
static const itype_id itype_tshirt( "tshirt" );
static const itype_id itype_water( "water" );

namespace
{
class equipment_fixture
{
    public:
        restore_on_out_of_scope<time_point> time{ calendar::turn };
        restore_on_out_of_scope<cata_default_random_engine> rng{ rng_get_engine() };
        equipment_fixture() {
            clear_avatar();
            clear_map();
            g->multiplayer_session().reset();
            calendar::turn = calendar::turn_zero + 12_hours;
            get_avatar().setpos( get_map(), tripoint_bub_ms( 90, 90, 0 ) );
        }
        ~equipment_fixture() {
            g->multiplayer_session().reset();
            cata_mp::get_mp_queue().clear();
            clear_npcs();
            get_creature_tracker().clear();
            clear_avatar();
        }
        npc &remote() {
            npc &who = spawn_npc( { 60, 60 }, "test_talker" );
            clear_character( who, true );
            who.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
            const cata_mp::player_id owner( std::string( 32, '8' ) );
            who.set_value( "mp_proxy", std::string( "1" ) );
            who.set_value( "mp_player_id", owner.str() );
            cata_mp::remote_player_session &peer = make_test_remote( g->multiplayer_session() );
            peer.actor.bind_player( who, owner, g->npc_lifetimes(),
                                    g->player_controls().claim( owner, who ) );
            peer.connected = true;
            peer.turn.remote_moves = 1000;
            peer.turn.granted_this_turn = true;
            who.set_moves( 1000 );
            return who;
        }
};

class equipment_events : public event_subscriber
{
    public:
        using event_subscriber::notify;

        int wear = 0;
        int takeoff = 0;
        int wield = 0;
        equipment_events() {
            get_event_bus().subscribe( this );
        }
        void notify( const cata::event &e ) override {
            if( e.type() == event_type::character_wears_item ) {
                ++wear;
            } else if( e.type() == event_type::character_takeoff_item ) {
                ++takeoff;
            } else if( e.type() == event_type::character_wields_item ) {
                ++wield;
            }
        }
};

item_location ground_item( Character &who, const itype_id &type )
{
    item &placed = get_map().add_item_or_charges( who.pos_bub(), item( type ) );
    return item_location( map_cursor( get_map(), who.pos_bub() ), &placed );
}

item_location bag_item( Character &who, const itype_id &type )
{
    const auto worn = who.wear_item( item( itype_backpack ), false );
    REQUIRE( worn );
    item_location bag( who, & **worn );
    REQUIRE( bag->put_in( item( type ), pocket_type::CONTAINER ).success() );
    REQUIRE( bag->all_items_top().size() == 1 );
    return item_location( bag, bag->all_items_top().front() );
}
} // namespace

TEST_CASE( "owned_equipment_wear_takeoff_matches_native_cost_and_callbacks",
           "[multiplayer][equipment]" )
{
    equipment_fixture fixture;
    npc &who = fixture.remote();
    avatar &local = get_avatar();
    local.set_moves( 1000 );
    const bool held = GENERATE( false, true );
    item_location source;
    item_location reference;
    if( held ) {
        who.set_wielded_item( item( itype_tshirt ) );
        local.set_wielded_item( item( itype_tshirt ) );
        source = who.get_wielded_item();
        reference = local.get_wielded_item();
    } else {
        source = ground_item( who, itype_tshirt );
        reference = ground_item( local, itype_tshirt );
    }
    REQUIRE( local.wear( reference ) );
    equipment_events events;
    cata_mp::equipment_intent intent = cata_mp::make_equipment_intent( who, source, "wear" );
    REQUIRE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
    CHECK( who.get_moves() == local.get_moves() );
    CHECK( who.amount_worn( itype_tshirt ) == 1 );
    CHECK( events.wear == 1 );
    CHECK( events.wield == ( held ? 1 : 0 ) );
    CHECK_FALSE( source );
    item *remote_shirt = who.items_with( []( const item & it ) {
        return it.typeId() == itype_tshirt;
    } ).front();
    item *local_shirt = local.items_with( []( const item & it ) {
        return it.typeId() == itype_tshirt;
    } ).front();
    who.set_moves( 1000 );
    local.set_moves( 1000 );
    intent = cata_mp::make_equipment_intent( who, item_location( who, remote_shirt ), "takeoff" );
    REQUIRE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
    CHECK( events.takeoff == 1 );
    REQUIRE( local.takeoff( item_location( local, local_shirt ).obtain( local ) ) );
    CHECK( who.get_moves() == local.get_moves() );
    CHECK( who.amount_worn( itype_tshirt ) == 0 );
    CHECK( who.items_with( []( const item & it ) {
        return it.typeId() == itype_tshirt;
    } ).size() == 1 );
}

TEST_CASE( "owned_wield_uses_native_retrieval_and_selected_old_weapon_destination",
           "[multiplayer][equipment]" )
{
    equipment_fixture fixture;
    npc &who = fixture.remote();
    avatar &local = get_avatar();
    who.set_wielded_item( item( itype_bat ) );
    local.set_wielded_item( item( itype_bat ) );
    const bool nested = GENERATE( false, true );
    const item_location source = nested ? bag_item( who, itype_glock_19 ) :
                                 ground_item( who, itype_glock_19 );
    const item_location reference = nested ? bag_item( local, itype_glock_19 ) :
                                    ground_item( local, itype_glock_19 );
    const cata_mp::equipment_intent base = cata_mp::make_equipment_intent( who, source, "wield",
                                           nested );
    cata_mp::equipment_intent intent = base;
    intent.disposition = item_disposition{ "drop", 0, 0 };
    equipment_events events;
    REQUIRE( execute_item_disposition( local, local.get_wielded_item(), *intent.disposition ) );
    local.set_moves( 1000 );
    REQUIRE( local.wield( reference ) );
    const int expected_wield_events = events.wield;
    events.wield = 0;
    REQUIRE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
    CHECK( who.get_moves() == local.get_moves() );
    REQUIRE( who.get_wielded_item() );
    CHECK( who.get_wielded_item()->typeId() == itype_glock_19 );
    CHECK_FALSE( source );
    CHECK( events.wield == expected_wield_events );
    bool found = false;
    for( const item &it : get_map().i_at( who.pos_bub() ) ) {
        found = found || it.typeId() == itype_bat;
    }
    CHECK( found );
    who.set_moves( 1000 );
    cata_mp::equipment_intent put_away = cata_mp::make_equipment_intent( who, who.get_wielded_item(),
                                         "wield" );
    put_away.disposition = item_disposition{ "drop", 0, 0 };
    REQUIRE( cata_mp::execute_equipment_intent( who, get_map(), put_away ) );
    CHECK_FALSE( who.get_wielded_item() );
}

TEST_CASE( "owned_wield_takes_exact_selected_charges_and_rejects_stale_retries",
           "[multiplayer][equipment]" )
{
    equipment_fixture fixture;
    npc &who = fixture.remote();
    who.set_wielded_item( item( itype_bat ) );
    item_location source = ground_item( who, itype_nail );
    source->charges = 20;
    cata_mp::equipment_intent intent = cata_mp::make_equipment_intent( who, source, "wield" );
    intent.disposition = item_disposition{ "drop", 0, 0 };
    intent.quantity = 21;
    CHECK_FALSE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
    CHECK( who.get_wielded_item()->typeId() == itype_bat );
    CHECK( source->charges == 20 );

    intent.quantity = 7;
    REQUIRE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
    const item_location wielded = who.get_wielded_item();
    REQUIRE( wielded );
    CHECK( wielded->typeId() == itype_nail );
    CHECK( wielded->charges == 7 );
    REQUIRE( source );
    CHECK( source->charges == 13 );
    bool dropped_bat = false;
    for( const item &it : get_map().i_at( who.pos_bub() ) ) {
        dropped_bat = dropped_bat || it.typeId() == itype_bat;
    }
    CHECK( dropped_bat );
    who.set_moves( 1000 );
    CHECK_FALSE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
    CHECK( source->charges == 13 );
    CHECK( wielded->charges == 7 );
}

TEST_CASE( "owned_equipment_rejects_inaccessible_stale_and_forbidden_items",
           "[multiplayer][equipment]" )
{
    equipment_fixture fixture;
    npc &who = fixture.remote();
    item_location source = bag_item( who, itype_tshirt );
    cata_mp::equipment_intent intent = cata_mp::make_equipment_intent( who, source, "wear" );
    SECTION( "stale_uid" ) {
        ++intent.source.path.back();
    }
    SECTION( "stale_ancestry" ) {
        ++intent.source.path.front();
    }
    SECTION( "stale_wielded" ) {
        ++intent.wielded;
    }
    SECTION( "other_player" ) {
        item_location foreign = bag_item( get_avatar(), itype_tshirt );
        intent.source = cata_mp::capture_item_source( get_avatar(), foreign );
    }
    SECTION( "out_of_reach" ) {
        intent.source = cata_mp::capture_item_source( get_avatar(),
                        ground_item( get_avatar(), itype_tshirt ) );
    }
    SECTION( "unknown_operation" ) {
        intent.operation = "delete";
    }
    SECTION( "not_worn" ) {
        intent.operation = "takeoff";
    }
    SECTION( "no_moves" ) {
        who.set_moves( 0 );
    }
    const std::string before = capture_rng_state();
    const int moves = who.get_moves();
    CHECK_FALSE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
    CHECK( who.get_moves() == moves );
    CHECK( capture_rng_state() == before );
    CHECK( source );
    CHECK( who.amount_worn( itype_tshirt ) == 0 );
}

TEST_CASE( "owned_equipment_does_not_implicitly_spill_or_remove_integrated_armor",
           "[multiplayer][equipment]" )
{
    equipment_fixture fixture;
    npc &who = fixture.remote();
    SECTION( "rejected_wear_leaves_the_item_at_its_source" ) {
        const item_location source = ground_item( who, itype_bat );
        const auto intent = cata_mp::make_equipment_intent( who, source, "wear" );
        CHECK_FALSE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
        REQUIRE( source );
        CHECK( source.where() == item_location::type::map );
        CHECK( who.amount_of( itype_bat ) == 0 );
        CHECK( who.get_moves() == 1000 );
    }
    SECTION( "open_bucket_disposal" ) {
        who.set_wielded_item( item( itype_bucket ) );
        item_location bucket = who.get_wielded_item();
        REQUIRE( bucket->put_in( item( itype_water, calendar::turn, 4 ),
                                 pocket_type::CONTAINER ).success() );
        const item_location source = ground_item( who, itype_bat );
        cata_mp::equipment_intent intent = cata_mp::make_equipment_intent( who, source, "wield" );
        intent.disposition = item_disposition{ "inventory", 0, 0 };
        CHECK_FALSE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
        REQUIRE( bucket );
        CHECK_FALSE( ccb::domains::items::is_container_empty( *( bucket ) ) );
        CHECK( source );
        CHECK( who.get_moves() == 1000 );
    }
    SECTION( "integrated_armor" ) {
        const auto worn = who.wear_item( item( itype_tshirt ), false );
        REQUIRE( worn );
        item_location shirt( who, & **worn );
        shirt->set_flag( flag_INTEGRATED );
        cata_mp::equipment_intent intent = cata_mp::make_equipment_intent( who, shirt, "takeoff" );
        CHECK_FALSE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
        CHECK( who.is_worn( *shirt ) );
        CHECK( who.get_moves() == 1000 );
    }
}

TEST_CASE( "equipment_requests_reject_retries_and_client_inventory_or_stats",
           "[multiplayer][equipment]" )
{
    equipment_fixture fixture;
    npc &who = fixture.remote();
    const item_location source = ground_item( who, itype_tshirt );
    const cata_mp::equipment_intent intent = cata_mp::make_equipment_intent( who, source, "wear" );
    cata_mp::remote_player_session &peer = only_test_remote( g->multiplayer_session() );
    const auto encode = [&]( int revision ) {
        std::ostringstream buffer;
        JsonOut out( buffer );
        out.start_object();
        out.member( "type", "action" );
        out.member( "action", "equipment" );
        out.member( "equipment", intent );
        out.member( "inventory_revision", revision );
        out.member( "grant_seq", peer.turn.grant_seq );
        out.member( "char_stats" );
        out.start_object();
        out.member( "str", 999 );
        out.end_object();
        out.member( "wielded", "forged" );
        out.end_object();
        return buffer.str();
    };
    const auto send = [&]( const std::string & wire ) {
        REQUIRE( cata_mp::get_mp_queue().push( { cata_mp::mp_event::type::action,
                                               "player", wire, peer.admission } ) );
        cata_mp::process_mp_events();
    };
    send( encode( peer.pickup.revision + 1 ) );
    CHECK( source );
    CHECK( who.amount_worn( itype_tshirt ) == 0 );
    const std::string request = encode( peer.pickup.revision );
    equipment_events events;
    send( request );
    CHECK( who.amount_worn( itype_tshirt ) == 1 );
    CHECK( who.get_str_base() == 8 );
    CHECK( events.wear == 1 );
    const int moves = peer.turn.remote_moves;
    const std::string after = capture_rng_state();
    send( request );
    CHECK( who.amount_worn( itype_tshirt ) == 1 );
    CHECK( peer.turn.remote_moves == moves );
    CHECK( capture_rng_state() == after );
    CHECK( events.wear == 1 );
}

TEST_CASE( "equipment_client_selection_and_replication_never_rerun_gameplay",
           "[multiplayer][equipment]" )
{
    equipment_fixture fixture;
    npc &who = fixture.remote();
    avatar &client = get_avatar();
    item_location source = ground_item( who, itype_tshirt );
    cata_mp::equipment_intent intent = cata_mp::make_equipment_intent( who, source, "wear" );
    REQUIRE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
    cata_mp::pickup_host_state host_state;
    cata_mp::pickup_client_state client_state;
    const std::string result = cata_mp::make_combat_result( who, host_state );
    equipment_events events;
    const std::string before = capture_rng_state();
    JsonValue value = json_loader::from_string( result );
    JsonObject message = value.get_object();
    REQUIRE( message.get_string( "type" ) == "combat_result" );
    REQUIRE( cata_mp::apply_combat_result( client, message, client_state ) );
    CHECK( client.amount_worn( itype_tshirt ) == 1 );
    CHECK( events.wear == 0 );
    CHECK( events.wield == 0 );
    CHECK( capture_rng_state() == before );
    item *shirt = client.items_with( []( const item & it ) {
        return it.typeId() == itype_tshirt;
    } ).front();
    intent = cata_mp::make_equipment_intent( client, item_location( client, shirt ), "takeoff" );
    cata_mp::set_client_mode( true );
    client.set_moves( 1000 );
    cata_mp::client_request_equipment( intent );
    CHECK( client.is_worn( *shirt ) );
    CHECK( events.takeoff == 0 );
    CHECK( capture_rng_state() == before );
    CHECK( cata_mp::is_client_waiting_for_ack() );
    CHECK( client.get_moves() == 0 );
}

TEST_CASE( "equipment_wear_retains_native_hand_validation_order", "[multiplayer][equipment]" )
{
    equipment_fixture fixture;
    npc &who = fixture.remote();
    item armor( itype_tshirt );
    armor.set_flag( flag_RESTRICT_HANDS );
    armor.set_flag( flag_ALWAYS_TWOHAND );
    who.set_wielded_item( armor );
    item_location source = who.get_wielded_item();
    REQUIRE_FALSE( who.can_wear( *source ).success() );
    const cata_mp::equipment_intent intent = cata_mp::make_equipment_intent( who, source, "wear" );
    REQUIRE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
    CHECK_FALSE( who.get_wielded_item() );
    CHECK( who.amount_worn( itype_tshirt ) == 1 );
}

TEST_CASE( "equipment_wear_uses_explicit_theft_consent_without_host_prompt",
           "[multiplayer][equipment]" )
{
    equipment_fixture fixture;
    npc &who = fixture.remote();
    who.set_fac( faction_your_followers );
    item_location source = ground_item( who, itype_tshirt );
    source->set_owner( faction_hells_raiders );
    REQUIRE_FALSE( source->is_owned_by( who, true ) );
    cata_mp::equipment_intent intent = cata_mp::make_equipment_intent( who, source, "wear" );
    CHECK_FALSE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
    REQUIRE( source );
    CHECK( who.get_moves() == 1000 );
    intent.allow_theft = true;
    REQUIRE( cata_mp::execute_equipment_intent( who, get_map(), intent ) );
    CHECK_FALSE( source );
    CHECK( who.amount_worn( itype_tshirt ) == 1 );
}

TEST_CASE( "wearing_filled_bulky_backpack_from_ground_keeps_wielded_weapon",
           "[equipment][wear]" )
{
    equipment_fixture fixture;
    avatar &you = get_avatar();
    clear_character( you, true );
    you.set_moves( 1000 );
    REQUIRE( you.wear_item( item( itype_jeans ), false ).has_value() );
    you.set_wielded_item( item( itype_bat ) );
    REQUIRE( you.get_wielded_item() );
    REQUIRE( you.get_wielded_item()->typeId() == itype_bat );

    item full_pack( itype_backpack );
    for( int i = 0; i < 4; ++i ) {
        REQUIRE( full_pack.put_in( item( itype_2x4 ), pocket_type::CONTAINER ).success() );
    }
    REQUIRE_FALSE( ccb::domains::character::can_stash( you, full_pack ) );

    item &placed = get_map().add_item_or_charges( you.pos_bub(), full_pack );
    item_location ground_pack( map_cursor( get_map(), you.pos_bub() ), &placed );
    const int expected_obtain = ground_pack.obtain_cost( you );
    const int expected_wear = ccb::domains::character::item_wear_cost( you, *ground_pack );
    REQUIRE( expected_obtain > 0 );
    REQUIRE( expected_wear > 0 );

    const units::mass weight_before_wear = you.weight_carried();
    equipment_events events;
    REQUIRE( you.wear( ground_pack ).has_value() );
    CHECK_FALSE( ground_pack );
    REQUIRE( you.get_wielded_item() );
    CHECK( you.get_wielded_item()->typeId() == itype_bat );
    CHECK( events.wield == 0 );
    CHECK( events.wear == 1 );
    CHECK( you.amount_worn( itype_backpack ) == 1 );
    CHECK( you.charges_of( itype_2x4 ) == 4 );
    CHECK( you.weight_carried() > weight_before_wear );
    CHECK( you.get_moves() == 1000 - expected_obtain - expected_wear );

    // A conflicting bulky ground armor must stay on the ground without unwielding weapon.
    item blocked_armor( itype_backpack );
    blocked_armor.set_flag( flag_RESTRICT_HANDS );
    you.get_wielded_item()->set_flag( flag_ALWAYS_TWOHAND );
    item &placed_blocked = get_map().add_item_or_charges( you.pos_bub(), blocked_armor );
    item_location ground_blocked( map_cursor( get_map(), you.pos_bub() ), &placed_blocked );
    const int moves_before_reject = you.get_moves();
    CHECK_FALSE( you.wear( ground_blocked ).has_value() );
    REQUIRE( ground_blocked );
    CHECK( ground_blocked.where() == item_location::type::map );
    REQUIRE( you.get_wielded_item() );
    CHECK( you.get_wielded_item()->typeId() == itype_bat );
    CHECK( you.get_moves() == moves_before_reject );
}

TEST_CASE( "inserting_wielded_spear_into_backpack_holster_offers_wear_first",
           "[equipment][wear][holster]" )
{
    equipment_fixture fixture;
    avatar &you = get_avatar();
    clear_character( you, true );
    you.set_moves( 1000 );
    g->runtime().activity_choices().clear();

    auto pack_it = you.wear_item( item( itype_backpack ), false );
    REQUIRE( pack_it.has_value() );
    REQUIRE( ( *pack_it )->put_in(
                 item( itype_id( "spearsling_canvas" ) ), pocket_type::CONTAINER ).success() );

    item *strap_ptr = nullptr;
    for( item *it : ( *pack_it )->all_items_top( pocket_type::CONTAINER ) ) {
        if( it->typeId() == itype_id( "spearsling_canvas" ) ) {
            strap_ptr = it;
            break;
        }
    }
    REQUIRE( strap_ptr != nullptr );
    item_location pack_loc( you, & **pack_it );
    item_location strap_loc( pack_loc, strap_ptr );

    you.set_wielded_item( item( itype_id( "spear_knife" ) ) );
    REQUIRE( you.get_wielded_item() );

    const ccb::sim::ScopedChoiceSession bind_act(
        g->runtime(), &g->runtime().activity_choices() );

    you.assign_activity( insert_item_activity_actor(
    strap_loc, { { you.get_wielded_item(), 1 } } ) );
    for( int step = 0; step < 30 && you.mind().activity &&
         !g->runtime().activity_choices().has_pending_choice(); ++step ) {
        you.mod_moves( you.get_speed() );
        while( you.get_moves() > 0 && you.mind().activity &&
               !g->runtime().activity_choices().has_pending_choice() ) {
            you.mind().activity.do_turn( you );
        }
    }

    REQUIRE( g->runtime().activity_choices().pending_choice().has_value() );
    const ccb::protocol::ChoiceSpec spec = *g->runtime().activity_choices().take_pending_choice();
    CHECK( spec.choice_id == "activity::wear_or_wield_to_fit" );
    REQUIRE( spec.options.size() == 1 );
    CHECK( spec.options[0].id == "wear" );

    ccb::protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    ans.selected_id = "wear";
    ans.selected_index = 0;
    g->runtime().activity_choices().push_answer( ans );
    process_activity( you );

    CHECK_FALSE( static_cast<bool>( you.mind().activity ) );
    CHECK_FALSE( static_cast<bool>( you.get_wielded_item() ) );
    CHECK( you.amount_worn( itype_id( "spearsling_canvas" ) ) == 1 );
    CHECK( you.has_amount( itype_id( "spear_knife" ), 1 ) );
}
