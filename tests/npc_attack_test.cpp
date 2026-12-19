#include <cstddef>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gun_mode.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_iterator.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_attack.h"
#include "options_helpers.h"
#include "domains/worldgen/overmap_ui.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/npc/npc_class.h"

class Creature;

static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );

static const efftype_id effect_bleed( "bleed" );

static const faction_id faction_free_merchants( "free_merchants" );
static const faction_id faction_your_followers( "your_followers" );

static const gun_mode_id gun_mode_AUTO( "AUTO" );
static const gun_mode_id gun_mode_BURST( "BURST" );
static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );

static const itype_id itype_9mm( "9mm" );
static const itype_id itype_adhesive_bandages( "adhesive_bandages" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_combat_exoskeleton_medium( "combat_exoskeleton_medium" );
static const itype_id itype_combat_exoskeleton_medium_on( "combat_exoskeleton_medium_on" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_glock_19( "glock_19" );
static const itype_id itype_glockmag( "glockmag" );
static const itype_id itype_grenade_act( "grenade_act" );
static const itype_id itype_heavy_battery_cell( "heavy_battery_cell" );
static const itype_id itype_knife_large( "knife_large" );
static const itype_id itype_modular_m16_auto_rifle( "modular_m16_auto_rifle" );
static const itype_id itype_modular_m16a4( "modular_m16a4" );
static const itype_id itype_remington_700( "remington_700" );
static const itype_id itype_rifle_scope( "rifle_scope" );
static const itype_id itype_rock( "rock" );
static const itype_id itype_wearable_light( "wearable_light" );

static const mtype_id mon_zombie( "mon_zombie" );

static const skill_id skill_firstaid( "firstaid" );
static const skill_id skill_gun( "gun" );
static const skill_id skill_rifle( "rifle" );
static const skill_id skill_throw( "throw" );

static const string_id<npc_template> npc_template_test_talker( "test_talker" );

static const ter_str_id ter_t_wall( "t_wall" );

static const weather_type_id weather_sunny( "sunny" );

static constexpr point_bub_ms main_npc_start{ 50, 50 };
static constexpr tripoint_bub_ms main_npc_start_tripoint{ main_npc_start, 0 };

namespace npc_attack_setup
{
static npc &spawn_main_npc()
{
    map &here = get_map();
    creature_tracker &creatures = get_creature_tracker();
    get_player_character().setpos( here, { main_npc_start, -1 } );
    REQUIRE( creatures.creature_at<Creature>( main_npc_start_tripoint ) == nullptr );
    const character_id model_id = here.place_npc( main_npc_start, npc_template_test_talker );

    npc &model_npc = *g->find_npc( model_id );
    clear_character( model_npc );
    model_npc.setpos( here, main_npc_start_tripoint );

    g->load_npcs();

    REQUIRE( creatures.creature_at<npc>( main_npc_start_tripoint ) != nullptr );

    return model_npc;
}

static npc &respawn_main_npc()
{
    npc *guy = get_creature_tracker().creature_at<npc>( main_npc_start_tripoint );
    if( guy ) {
        guy->die( &get_map(), nullptr );
    }
    return spawn_main_npc();
}

static monster *spawn_zombie_at_range( const int range )
{
    return g->place_critter_at( mon_zombie, main_npc_start_tripoint + tripoint( range, 0, 0 ) );
}

static npc &spawn_armed_grenade_npc()
{
    clear_avatar();
    get_player_character().setpos( get_map(), main_npc_start_tripoint );
    clear_map_and_put_player_underground();
    clear_vehicles();
    npc &model = respawn_main_npc();
    // Respawning can leave the previous NPC's corpse and gear on this tile.
    get_map().i_clear( model.pos_bub() );
    model.set_fac( faction_your_followers );
    model.set_attitude( NPCATT_FOLLOW );
    model.set_knowledge_level( skill_throw, 10 );
    model.rules.set_flag( ally_rule::avoid_friendly_fire );
    model.rules.engagement = combat_engagement::NO_MOVE;
    item grenade( itype_grenade_act );
    grenade.active = true;
    model.set_wielded_item( grenade );
    REQUIRE( model.get_wielded_item()->has_flag( flag_NPC_THROW_NOW ) );
    model.set_moves( 1000 );
    model.regen_ai_cache();
    return model;
}
} // namespace npc_attack_setup

TEST_CASE( "armed_grenade_chooses_a_throwable_tile_past_an_obstructed_corner",
           "[npc_attack][npc_explosive]" )
{
    npc &model = npc_attack_setup::spawn_armed_grenade_npc();
    map &here = get_map();
    item &grenade = *model.get_wielded_item();
    const bool best_weapon = GENERATE( false, true );
    CAPTURE( best_weapon );
    const int range = ccb::domains::character::throw_range( model,  grenade );
    REQUIRE( range > 2 );
    for( const tripoint_bub_ms &point : here.points_in_radius( model.pos_bub(), range ) ) {
        if( point.x() == model.pos_bub().x() - 1 ) {
            here.ter_set( point, ter_t_wall.id() );
        }
    }
    npc_attack_throw attack( grenade, best_weapon ? &grenade : nullptr, model.speed_rating() );

    const npc_attack_rating rating = attack.evaluate( model, nullptr );
    REQUIRE( rating.value() );
    REQUIRE( *rating.value() > 0 );
    CHECK( rating.target() != model.pos_bub() );
    attack.use( model, rating.target() );
    CHECK_FALSE( model.get_wielded_item() );
}

TEST_CASE( "npc_discards_armed_grenade_even_without_a_combat_target",
           "[npc_attack][npc_explosive]" )
{
    npc &model = npc_attack_setup::spawn_armed_grenade_npc();
    REQUIRE( model.current_target() == nullptr );
    model.move();
    CHECK_FALSE( model.get_wielded_item() );
    CHECK( get_map().i_at( model.pos_bub() ).empty() );
}

TEST_CASE( "armed_grenade_throw_avoids_a_nearby_friend_in_the_first_direction",
           "[npc_attack][npc_explosive]" )
{
    npc &model = npc_attack_setup::spawn_armed_grenade_npc();
    calendar::turn = calendar::turn_zero + 12_hours;
    map &here = get_map();
    item &grenade = *model.get_wielded_item();
    const int range = ccb::domains::character::throw_range( model,  grenade );
    REQUIRE( range > 1 );
    const tripoint_bub_ms corner = *here.points_in_radius( model.pos_bub(), range ).begin();
    const auto ray = ccb::domains::maps::find_clear_path( here,  model.pos_bub(), corner );
    REQUIRE( ray.size() > 1 );
    const tripoint_bub_ms friend_pos = ray.front();
    get_player_character().setpos( here, friend_pos );
    ccb::domains::maps::build_map_cache( here,  0 );
    model.regen_ai_cache();
    REQUIRE_FALSE( model.get_cached_friends().empty() );
    npc_attack_throw attack( grenade, nullptr, model.speed_rating() );

    const npc_attack_rating rating = attack.evaluate( model, nullptr );
    REQUIRE( rating.value() );
    CHECK( rl_dist( rating.target(), friend_pos ) > 1 );
    attack.use( model, rating.target() );
    CHECK_FALSE( model.get_wielded_item() );
}

TEST_CASE( "npc_drops_armed_grenade_when_surrounded_by_walls",
           "[npc_attack][npc_explosive]" )
{
    npc &model = npc_attack_setup::spawn_armed_grenade_npc();
    map &here = get_map();
    for( const tripoint_bub_ms &point : here.points_in_radius( model.pos_bub(), 1 ) ) {
        if( point != model.pos_bub() ) {
            here.ter_set( point, ter_t_wall.id() );
        }
    }
    model.move();
    CHECK_FALSE( model.get_wielded_item() );
    map_stack at_feet = here.i_at( model.pos_bub() );
    REQUIRE( at_feet.size() == 1 );
    CHECK( at_feet.only_item().typeId() == itype_grenade_act );
    CHECK( at_feet.only_item().active );
}

TEST_CASE( "npc_leaves_armed_grenade_at_its_feet_if_retired_during_disposal",
           "[npc_attack][npc_explosive]" )
{
    npc &model = npc_attack_setup::spawn_armed_grenade_npc();
    map &here = get_map();
    const tripoint_bub_ms origin = model.pos_bub();
    const bool surrounded = GENERATE( false, true );
    CAPTURE( surrounded );
    if( surrounded ) {
        for( const tripoint_bub_ms &point : here.points_in_radius( origin, 1 ) ) {
            if( point != origin ) {
                here.ter_set( point, ter_t_wall.id() );
            }
        }
    }

    class retire_on_unwield : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            explicit retire_on_unwield( character_id id ) : id( id ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( event.type() == event_type::character_wields_item &&
                    event.get<character_id>( "character" ) == id ) {
                    fired = true;
                    g->remove_npc( id );
                }
            }

            const character_id id;
            bool fired = false;
    } callback( model.getID() );

    model.move();
    REQUIRE( callback.fired );
    CHECK( get_creature_tracker().creature_at<npc>( origin ) == nullptr );
    map_stack at_origin = here.i_at( origin );
    REQUIRE( at_origin.size() == 1 );
    CHECK( at_origin.only_item().typeId() == itype_grenade_act );
    CHECK( at_origin.only_item().active );
}

TEST_CASE( "NPC_automatic_fire_respects_distance_and_burst_orders", "[npc_attack][gun_rpm]" )
{
    const auto [skill, distance, order, estimate] = GENERATE(
    table<int, int, burst_rule, int>( {
        { 10, 4, burst_rule::ADAPTIVE, 0 },
        { 10, 5, burst_rule::ADAPTIVE, 7 },
        { 10, 12, burst_rule::ADAPTIVE, 7 },
        { 10, 13, burst_rule::ADAPTIVE, 3 },
        { 0, 5, burst_rule::ADAPTIVE, 3 },
        { 10, 4, burst_rule::SHORT, 3 },
        { 10, 13, burst_rule::LONG, 7 },
        { 10, 13, burst_rule::FULL_AUTO, 0 }
    } ) );
    CAPTURE( skill, distance, static_cast<int>( order ), estimate );
    clear_map_and_put_player_underground();
    scoped_weather_override sunny_weather( weather_sunny );
    npc &shooter = npc_attack_setup::respawn_main_npc();
    arm_shooter( shooter, itype_modular_m16_auto_rifle );
    item &rifle = *shooter.get_wielded_item();
    REQUIRE( ccb::domains::items::gun_set_mode( rifle,  gun_mode_AUTO ) );
    const gun_mode mode = ccb::domains::items::gun_current_mode( rifle );
    REQUIRE( mode.full_auto() );
    const int turn_shots = mode.shots_available( calendar::turn );
    REQUIRE( turn_shots > 7 );
    shooter.rules.burst = order;
    shooter.set_skill_level( ccb::domains::items::gun_skill( rifle ), skill );
    monster *zombie = npc_attack_setup::spawn_zombie_at_range( distance );
    REQUIRE( zombie );
    zombie->set_hp( 10000 );
    const tripoint_bub_ms target = zombie->pos_bub();
    shooter.mind().last_target_pos = get_map().get_abs( target );
    shooter.body_state().recoil = 0;
    const int turn_moves = shooter.get_speed();
    shooter.set_moves( turn_moves );
    const int ammo_before = rifle.ammo_remaining();
    REQUIRE( ammo_before >= turn_shots );

    npc_attack_gun( rifle, gun_mode_AUTO, mode ).use( shooter, target );
    const int fired = ammo_before - rifle.ammo_remaining();
    if( estimate == 0 ) {
        CHECK( fired == turn_shots );
        CHECK( shooter.get_moves() == 0 );
    } else {
        const auto [minimum, maximum] = firearm_burst_round_range( estimate, skill );
        CHECK( fired >= minimum );
        CHECK( fired <= maximum );
        CHECK( shooter.get_moves() == turn_moves -
               firearm_burst_move_cost( fired, mode.rpm, turn_moves ) );
        CHECK( mode.shots_available( calendar::turn ) == turn_shots );
    }
}

TEST_CASE( "NPC_automatic_bursts_use_remaining_moves_and_resume_aim",
           "[npc_attack][gun_rpm]" )
{
    clear_map_and_put_player_underground();
    scoped_weather_override sunny_weather( weather_sunny );
    npc &shooter = npc_attack_setup::respawn_main_npc();
    arm_shooter( shooter, itype_modular_m16_auto_rifle );
    item &rifle = *shooter.get_wielded_item();
    REQUIRE( ccb::domains::items::gun_set_mode( rifle,  gun_mode_AUTO ) );
    const gun_mode mode = ccb::domains::items::gun_current_mode( rifle );
    REQUIRE( mode.full_auto() );
    shooter.rules.burst = burst_rule::SHORT;
    shooter.set_skill_level( ccb::domains::items::gun_skill( rifle ), MAX_SKILL );
    monster *zombie = npc_attack_setup::spawn_zombie_at_range( 4 );
    REQUIRE( zombie );
    zombie->set_hp( 10000 );
    const tripoint_bub_ms target = zombie->pos_bub();
    shooter.mind().last_target_pos = get_map().get_abs( target );
    const int ammo_before = rifle.ammo_remaining();
    const npc_attack_gun burst( rifle, gun_mode_AUTO, mode );

    SECTION( "Aim continues on the next turn when moves run out" ) {
        shooter.body_state().recoil = MAX_RECOIL;
        shooter.set_moves( 1 );
        burst.use( shooter, target );
        CHECK( shooter.get_moves() == 0 );
        CHECK( rifle.ammo_remaining() == ammo_before );
        REQUIRE( shooter.body_state().recoil < MAX_RECOIL );
        restore_on_out_of_scope restore_turn( calendar::turn );
        calendar::turn += 1_seconds;
        shooter.mod_moves( shooter.get_speed() );
        burst.use( shooter, target );
        CHECK( rifle.ammo_remaining() == ammo_before - 3 );
    }

    SECTION( "A second burst spends moves on aim and firing in the same second" ) {
        const int regular_aim = ccb::domains::character::get_aim_types( shooter,  rifle )[1].threshold;
        shooter.body_state().recoil = regular_aim;
        shooter.set_moves( shooter.get_speed() );
        burst.use( shooter, target );
        REQUIRE( rifle.ammo_remaining() == ammo_before - 3 );
        REQUIRE( shooter.body_state().recoil > regular_aim );
        const int moves_after_first = shooter.get_moves();
        REQUIRE( moves_after_first > 0 );
        burst.use( shooter, target );
        CHECK( rifle.ammo_remaining() == ammo_before - 6 );
        CHECK( moves_after_first - shooter.get_moves() >
               firearm_burst_move_cost( 3, mode.rpm, shooter.get_speed() ) );
    }
}

TEST_CASE( "NPC_fixed_bursts_keep_the_configured_count_under_full_auto_orders",
           "[npc_attack][gun_rpm]" )
{
    clear_map_and_put_player_underground();
    scoped_weather_override sunny_weather( weather_sunny );
    npc &shooter = npc_attack_setup::respawn_main_npc();
    arm_shooter( shooter, itype_modular_m16a4 );
    item &rifle = *shooter.get_wielded_item();
    rifle.set_flag( flag_NEVER_JAMS );
    REQUIRE( ccb::domains::items::gun_set_mode( rifle,  gun_mode_BURST ) );
    const gun_mode mode = ccb::domains::items::gun_current_mode( rifle );
    REQUIRE( mode.fixed_burst() );
    REQUIRE( mode.qty == 3 );
    REQUIRE( mode.rpm == 800 );
    shooter.rules.burst = burst_rule::FULL_AUTO;
    shooter.set_skill_level( ccb::domains::items::gun_skill( rifle ), 0 );
    monster *zombie = npc_attack_setup::spawn_zombie_at_range( 4 );
    REQUIRE( zombie );
    const tripoint_bub_ms target = zombie->pos_bub();
    shooter.mind().last_target_pos = get_map().get_abs( target );
    const npc_attack_gun burst( rifle, gun_mode_BURST, mode );
    const int ammo_before = rifle.ammo_remaining();
    REQUIRE( ammo_before >= 3 );

    shooter.body_state().recoil = MAX_RECOIL;
    shooter.set_moves( 1 );
    burst.use( shooter, target );
    CHECK( rifle.ammo_remaining() == ammo_before );
    CHECK( shooter.get_moves() == 0 );
    CHECK( shooter.body_state().recoil < MAX_RECOIL );

    shooter.body_state().recoil = 0;
    shooter.set_moves( shooter.get_speed() );
    const int moves_before = shooter.get_moves();

    burst.use( shooter, target );
    CHECK( rifle.ammo_remaining() == ammo_before - 3 );
    CHECK( shooter.get_moves() == moves_before -
           firearm_burst_move_cost( 3, mode.rpm, shooter.get_speed() ) );
}

TEST_CASE( "NPC_burst_orders_survive_save_load", "[npc_rules][gun_rpm]" )
{
    npc_follower_rules rules;
    CHECK( rules.burst == burst_rule::ADAPTIVE );
    CHECK_FALSE( rules.allow_sweep );
    rules.burst = burst_rule::LONG;
    rules.allow_sweep = true;
    std::ostringstream saved;
    JsonOut json( saved );
    rules.serialize( json );
    npc_follower_rules restored;
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    CHECK( restored.burst == burst_rule::LONG );
    CHECK( restored.allow_sweep );

    restored.deserialize( json_loader::from_string( R"({ "aim": 0 })" ).get_object() );
    CHECK( restored.burst == burst_rule::ADAPTIVE );
    CHECK_FALSE( restored.allow_sweep );
}

TEST_CASE( "NPC_sweep_needs_a_close_group_and_a_clear_sector", "[npc_attack][gun_sweep]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    clear_map_and_put_player_underground();
    scoped_weather_override sunny_weather( weather_sunny );
    map &here = get_map();
    npc &shooter = npc_attack_setup::respawn_main_npc();
    shooter.set_fac( faction_your_followers );
    shooter.set_attitude( NPCATT_FOLLOW );
    set_time_to_day();
    const tripoint_bub_ms origin = shooter.pos_bub();
    const tripoint_bub_ms primary = origin + point( 4, 0 );
    REQUIRE( g->place_critter_at( mon_zombie, primary ) );
    REQUIRE( g->place_critter_at( mon_zombie, origin + point( 4, -2 ) ) );
    CHECK_FALSE( find_firearm_sweep( shooter, here, primary, 20, 750, 12 ) );
    REQUIRE( g->place_critter_at( mon_zombie, origin + point( 4, 2 ) ) );
    const auto sweep = find_firearm_sweep( shooter, here, primary, 20, 750, 12 );
    REQUIRE( sweep );
    CHECK( sweep->contains( origin, primary ) );
    CHECK_FALSE( find_firearm_sweep( shooter, here, primary, 20, 750, 2 ) );
    get_player_character().setpos( here, origin + point( 2, 0 ) );
    CHECK_FALSE( find_firearm_sweep( shooter, here, primary, 20, 750, 12 ) );
}

TEST_CASE( "NPC_treats_bleeding_only_with_time_to_finish_before_the_enemy_reaches_them",
           "[npc_attack][npc_combat_self_care]" )
{
    const int enemy_distance = GENERATE( 1, 12 );
    CAPTURE( enemy_distance );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    clear_avatar();
    clear_map_and_put_player_underground();
    clear_vehicles();
    scoped_weather_override sunny_weather( weather_sunny );
    npc &follower = npc_attack_setup::respawn_main_npc();
    follower.set_fac( faction_your_followers );
    follower.set_attitude( NPCATT_FOLLOW );
    follower.rules.engagement = combat_engagement::ALL;
    follower.rules.clear_flag( ally_rule::follow_close );
    follower.set_skill_level( skill_firstaid, 4 );
    follower.set_wielded_item( item( itype_knife_large ) );
    REQUIRE( follower.wear_item( item( itype_backpack ) ) );
    REQUIRE( follower.i_add( item( itype_adhesive_bandages ) ) );
    const bodypart_id arm = body_part_arm_l.id();
    follower.set_part_hp_cur( arm, follower.get_part_hp_max( arm ) - 10 );
    follower.add_effect( effect_bleed, 1_minutes, arm, false, 1, true );
    const monster *enemy = npc_attack_setup::spawn_zombie_at_range( enemy_distance );
    REQUIRE( enemy );
    get_player_character().setpos( get_map(), enemy->pos_bub() + point::east );
    set_time_to_day();

    follower.set_moves( 100 );
    follower.move();

    CHECK( ( follower.mind().activity.id() == ACT_FIRSTAID ) == ( enemy_distance == 12 ) );
    CHECK( follower.get_moves() < 100 );
}

TEST_CASE( "NPC_reloads_the_empty_gun_in_hand_when_there_is_time_in_combat",
           "[npc_attack][npc_combat_self_care]" )
{
    const int enemy_distance = GENERATE( 1, 12 );
    CAPTURE( enemy_distance );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    clear_avatar();
    clear_map_and_put_player_underground();
    clear_vehicles();
    scoped_weather_override sunny_weather( weather_sunny );
    npc &follower = npc_attack_setup::respawn_main_npc();
    follower.set_fac( faction_your_followers );
    follower.set_attitude( NPCATT_FOLLOW );
    follower.rules.engagement = combat_engagement::ALL;
    follower.rules.clear_flag( ally_rule::follow_close );
    follower.rules.clear_flag( ally_rule::use_silent );
    REQUIRE( follower.wear_item( item( itype_backpack ) ) );
    item gun( itype_modular_m16a4 );
    item magazine( ccb::domains::items::magazine_default( gun ) );
    magazine.ammo_set( gun.ammo_default(), 10 );
    REQUIRE( magazine.ammo_remaining() == 10 );
    const item_location added_magazine = follower.i_add( std::move( magazine ) );
    REQUIRE( added_magazine );
    follower.set_wielded_item( gun );
    REQUIRE( follower.get_wielded_item()->ammo_remaining() == 0 );
    const monster *enemy = npc_attack_setup::spawn_zombie_at_range( enemy_distance );
    REQUIRE( enemy );
    get_player_character().setpos( get_map(), enemy->pos_bub() + point::east );
    set_time_to_day();

    follower.set_moves( 100 );
    follower.move();

    CHECK( follower.get_wielded_item()->ammo_remaining() == ( enemy_distance == 12 ? 10 : 0 ) );
    CHECK( follower.get_moves() < 100 );
}

TEST_CASE( "NPC_faces_zombies", "[npc_attack]" )
{
    map &here = get_map();

    get_player_character().setpos( here, main_npc_start_tripoint );
    clear_map_and_put_player_underground();
    clear_vehicles();
    scoped_weather_override sunny_weather( weather_sunny );
    npc &main_npc = npc_attack_setup::respawn_main_npc();
    // Allied NPC for behavior testing purposes
    main_npc.set_fac( faction_your_followers );

    GIVEN( "There is a zombie 1 tile away" ) {
        monster *zombie = npc_attack_setup::spawn_zombie_at_range( 1 );

        WHEN( "NPC only has a large knife" ) {
            item weapon( itype_knife_large );
            main_npc.set_wielded_item( weapon );
            REQUIRE( main_npc.get_wielded_item()->typeId() == itype_knife_large );

            THEN( "NPC attempts to melee the enemy target" ) {
                main_npc.evaluate_best_attack( zombie );
                const std::shared_ptr<npc_attack> &attack = main_npc.get_current_attack();
                npc_attack_melee *melee_attack = dynamic_cast<npc_attack_melee *>( attack.get() );
                CHECK( melee_attack );
                const npc_attack_rating &rating = main_npc.get_current_attack_evaluation();
                CHECK( rating.value() );
                CHECK( *rating.value() > 0 );
                CHECK( rating.target() == zombie->pos_bub() );
            }
        }
        WHEN( "NPC only has an m16a4" ) {
            arm_shooter( main_npc, itype_modular_m16a4 );

            WHEN( "NPC is allowed to use loud ranged weapons" ) {
                main_npc.rules.set_flag( ally_rule::use_guns );
                REQUIRE( main_npc.rules.has_flag( ally_rule::use_guns ) );
                main_npc.rules.clear_flag( ally_rule::use_silent );
                REQUIRE( !main_npc.rules.has_flag( ally_rule::use_silent ) );

                THEN( "NPC tries to shoot the enemy target" ) {
                    main_npc.evaluate_best_attack( zombie );
                    const std::shared_ptr<npc_attack> &attack = main_npc.get_current_attack();
                    npc_attack_gun *ranged_attack = dynamic_cast<npc_attack_gun *>( attack.get() );
                    CHECK( ranged_attack );
                    const npc_attack_rating &rating = main_npc.get_current_attack_evaluation();
                    CHECK( rating.value() );
                    CHECK( *rating.value() > 0 );
                    CHECK( rating.target() == zombie->pos_bub() );
                }
            }
            WHEN( "NPC isn't allowed to use loud weapons" ) {
                main_npc.rules.set_flag( ally_rule::use_silent );
                REQUIRE( main_npc.rules.has_flag( ally_rule::use_silent ) );

                THEN( "NPC can't fire his weapon" ) {
                    main_npc.evaluate_best_attack( zombie );
                    const std::shared_ptr<npc_attack> &attack = main_npc.get_current_attack();
                    npc_attack_gun *ranged_attack = dynamic_cast<npc_attack_gun *>( attack.get() );
                    CHECK( !ranged_attack );
                }
            }
            WHEN( "NPC isn't allowed to use ranged weapons" ) {
                main_npc.rules.clear_flag( ally_rule::use_guns );
                REQUIRE( !main_npc.rules.has_flag( ally_rule::use_guns ) );

                THEN( "NPC can't fire his weapon" ) {
                    main_npc.evaluate_best_attack( zombie );
                    const std::shared_ptr<npc_attack> &attack = main_npc.get_current_attack();
                    npc_attack_gun *ranged_attack = dynamic_cast<npc_attack_gun *>( attack.get() );
                    CHECK( !ranged_attack );
                }
            }
        }
        WHEN( "NPC only has a bunch of rocks" ) {
            item weapon( itype_rock );
            main_npc.set_wielded_item( weapon );
            REQUIRE( main_npc.get_wielded_item()->typeId() == itype_rock );

            THEN( "NPC doesn't bother throwing the rocks so close" ) {
                main_npc.evaluate_best_attack( zombie );
                const std::shared_ptr<npc_attack> &attack = main_npc.get_current_attack();
                npc_attack_throw *throw_attack = dynamic_cast<npc_attack_throw *>( attack.get() );
                CHECK( !throw_attack );
            }
        }
        WHEN( "NPC has an exoskeleton" ) {
            ccb::domains::character::clear_worn( main_npc );
            item armor( itype_combat_exoskeleton_medium );
            std::optional<std::list<item>::iterator> wear_success = main_npc.wear_item( armor );
            item &worn_armor = **wear_success;

            REQUIRE( wear_success );

            // If the flag gets removed from power armor, some other item with the flag will need to replace it.
            REQUIRE( main_npc.worn_with_flag( flag_COMBAT_TOGGLEABLE ) );

            WHEN( "NPC has a battery for their armor" ) {

                item battery = item( itype_heavy_battery_cell );
                battery.ammo_set( battery.ammo_default() );
                worn_armor.put_in( battery, pocket_type::MAGAZINE_WELL );

                REQUIRE( worn_armor.ammo_remaining( ) > 0 );

                THEN( "NPC activates their exoskeleton successfully" ) {

                    // target is not exposed, so regen_ai_cache is used to have the npc re-assess threat and store the target.
                    main_npc.regen_ai_cache();
                    main_npc.method_of_attack();
                    CHECK( main_npc.is_wearing( itype_combat_exoskeleton_medium_on ) );
                    CHECK( !main_npc.is_wearing( itype_combat_exoskeleton_medium ) );
                }
            }

            WHEN( "NPC has no power supply for their exoskeleton" ) {
                THEN( "NPC fails to activate their exoskeleton" ) {
                    main_npc.regen_ai_cache();
                    main_npc.method_of_attack();
                    CHECK( main_npc.is_wearing( itype_combat_exoskeleton_medium ) );
                    CHECK( !main_npc.is_wearing( itype_combat_exoskeleton_medium_on ) );
                }
            }
        }
        WHEN( "NPC has a headlamp" ) {
            ccb::domains::character::clear_worn( main_npc );

            item headlamp( itype_wearable_light );
            std::optional<std::list<item>::iterator> wear_success = main_npc.wear_item( headlamp );
            REQUIRE( wear_success );

            // If the flag gets added, some other item without the flag will need to replace it.
            REQUIRE( !main_npc.worn_with_flag( flag_COMBAT_TOGGLEABLE ) );

            // This test is to ensure NPCs do not randomly activate items in their inventory.
            THEN( "NPC does not activate their headlamp" ) {
                main_npc.regen_ai_cache();
                main_npc.method_of_attack();
                CHECK( main_npc.is_wearing( itype_wearable_light ) );
            }
        }
    }
    GIVEN( "There is a zombie 5 tiles away" ) {
        monster *zombie = npc_attack_setup::spawn_zombie_at_range( 5 );

        WHEN( "NPC only has a large knife" ) {
            item weapon( itype_knife_large );
            main_npc.set_wielded_item( weapon );
            REQUIRE( main_npc.get_wielded_item()->typeId() == itype_knife_large );

            THEN( "NPC attempts to melee the enemy target" ) {
                main_npc.evaluate_best_attack( zombie );
                const std::shared_ptr<npc_attack> &attack = main_npc.get_current_attack();
                npc_attack_melee *melee_attack = dynamic_cast<npc_attack_melee *>( attack.get() );
                CHECK( melee_attack );
                const npc_attack_rating &rating = main_npc.get_current_attack_evaluation();
                CHECK( rating.value() );
                CHECK( *rating.value() > 0 );
                CHECK( rating.target() == zombie->pos_bub() );
            }
        }

        WHEN( "NPC only has a bunch of rocks" ) {
            // Make the intended ranged attack useful and explicitly allowed.
            main_npc.set_skill_level( skill_throw, 10 );
            main_npc.rules.set_flag( ally_rule::use_guns );
            REQUIRE( main_npc.wear_item( item( itype_backpack ) ) );
            for( int n = 0; n < 4; ++n ) {
                REQUIRE( main_npc.i_add( item( itype_rock ) ) );
            }
            item weapon( itype_rock );
            main_npc.set_wielded_item( weapon );
            REQUIRE( main_npc.get_wielded_item()->typeId() == itype_rock );

            THEN( "NPC throws rocks at the zombie" ) {
                main_npc.regen_ai_cache();
                REQUIRE( ( main_npc.amount_of( itype_rock ) > 1 ||
                           main_npc.charges_of( itype_rock ) > 1 ) );
                main_npc.evaluate_best_attack( zombie );
                const std::shared_ptr<npc_attack> &attack = main_npc.get_current_attack();
                npc_attack_throw *throw_attack = dynamic_cast<npc_attack_throw *>( attack.get() );
                CHECK( throw_attack );
            }
        }
    }
    GIVEN( "There is a zombie 1 tile away and another 8 tiles away" ) {
        monster *zombie = npc_attack_setup::spawn_zombie_at_range( 1 );
        monster *zombie_far = npc_attack_setup::spawn_zombie_at_range( 8 );

        WHEN( "NPC only has a large knife" ) {
            item weapon( itype_knife_large );
            main_npc.set_wielded_item( weapon );
            REQUIRE( main_npc.get_wielded_item()->typeId() == itype_knife_large );

            WHEN( "NPC is targetting closest zombie" ) {
                main_npc.evaluate_best_attack( zombie );

                THEN( "NPC tries to attack closest zombie" ) {
                    const std::shared_ptr<npc_attack> &attack = main_npc.get_current_attack();
                    npc_attack_melee *melee_attack = dynamic_cast<npc_attack_melee *>( attack.get() );
                    CHECK( melee_attack );
                    const npc_attack_rating &rating = main_npc.get_current_attack_evaluation();
                    CHECK( rating.value() );
                    CHECK( *rating.value() > 0 );
                    CHECK( rating.target() == zombie->pos_bub() );
                }
            }
            WHEN( "NPC is targetting farthest zombie" ) {
                WHEN( "Furthest zombie is at full HP" ) {
                    main_npc.evaluate_best_attack( zombie_far );

                    THEN( "NPC tries to attack closest zombie" ) {
                        const std::shared_ptr<npc_attack> &attack = main_npc.get_current_attack();
                        npc_attack_melee *melee_attack = dynamic_cast<npc_attack_melee *>( attack.get() );
                        CHECK( melee_attack );
                        const npc_attack_rating &rating = main_npc.get_current_attack_evaluation();
                        CHECK( rating.value() );
                        CHECK( *rating.value() > 0 );
                        CHECK( rating.target() == zombie->pos_bub() );
                    }
                }
                WHEN( "Furthest zombie is at low HP" ) {
                    zombie_far->set_hp( 1 );
                    main_npc.evaluate_best_attack( zombie_far );

                    THEN( "NPC handles the adjacent threat before pursuing a weakened enemy" ) {
                        const std::shared_ptr<npc_attack> &attack = main_npc.get_current_attack();
                        npc_attack_melee *melee_attack = dynamic_cast<npc_attack_melee *>( attack.get() );
                        CHECK( melee_attack );
                        const npc_attack_rating &rating = main_npc.get_current_attack_evaluation();
                        CHECK( rating.value() );
                        CHECK( *rating.value() > 0 );
                        CHECK( rating.target() == zombie->pos_bub() );
                    }
                }
            }
        }
    }
    GIVEN( "There is no zombie nearby. " ) {
        WHEN( "NPC is wearing active exoskeleton. " ) {
            item armor( itype_combat_exoskeleton_medium_on );
            armor.activate();
            std::optional<std::list<item>::iterator> wear_success = main_npc.wear_item( armor );
            REQUIRE( wear_success );

            THEN( "NPC deactivates their exoskeleton. " ) {
                // This is somewhat cheating, but going up one level is testing all of npc::move.
                main_npc.cleanup_on_no_danger();

                CHECK( !main_npc.is_wearing( itype_combat_exoskeleton_medium_on ) );
                CHECK( main_npc.is_wearing( itype_combat_exoskeleton_medium ) );
            }
        }
    }
}

// TODO: Add scenarios for:
// - NPCs carrying a mix of weapons
// - NPCs trying to shoot through allies


TEST_CASE( "NPC_sniper_acquires_a_visible_distant_enemy_without_advancing",
           "[npc_attack][ranged][autonomy]" )
{
    clear_map_and_put_player_underground();
    clear_vehicles();
    scoped_weather_override sunny_weather( weather_sunny );
    npc &shooter = npc_attack_setup::respawn_main_npc();
    shooter.set_fac( faction_your_followers );
    shooter.set_attitude( NPCATT_FOLLOW );
    shooter.rules = npc_follower_rules();
    shooter.set_skill_level( skill_gun, 10 );
    shooter.set_skill_level( skill_rifle, 10 );
    arm_shooter( shooter, itype_remington_700, { itype_rifle_scope } );
    get_player_character().setpos( get_map(), main_npc_start_tripoint + tripoint( 0, 2, 0 ) );
    monster *enemy = npc_attack_setup::spawn_zombie_at_range( 24 );
    REQUIRE( enemy != nullptr );
    set_time_to_day();
    REQUIRE( shooter.rules.engagement == combat_engagement::CLOSE );
    REQUIRE( shooter.sees( get_map(), *enemy ) );
    const item_location gun = shooter.get_wielded_item();
    REQUIRE( gun );
    REQUIRE( shooter.confident_shoot_range( *gun,
                                            ccb::domains::character::most_accurate_aiming_method_limit( shooter,  *gun ) ) >= 24 );
    shooter.invalidate_range_cache();
    shooter.regen_ai_cache();
    CHECK( shooter.current_target() == enemy );
    shooter.evaluate_best_attack( enemy );
    CHECK( dynamic_cast<npc_attack_gun *>( shooter.get_current_attack().get() ) != nullptr );
    const tripoint_bub_ms position = shooter.pos_bub();
    shooter.set_moves( 100 );
    CHECK_FALSE( shooter.autonomous_tactical_step() );
    CHECK( shooter.pos_bub() == position );
}

TEST_CASE( "NPC_prepares_an_empty_firearm_with_a_loaded_spare_magazine",
           "[npc_attack][ranged][reload]" )
{
    clear_map_and_put_player_underground();
    scoped_weather_override sunny_weather( weather_sunny );
    npc &shooter = npc_attack_setup::respawn_main_npc();
    shooter.set_fac( faction_your_followers );
    shooter.set_attitude( NPCATT_FOLLOW );
    shooter.rules = npc_follower_rules();
    REQUIRE( shooter.wear_item( item( itype_debug_backpack ), false ).has_value() );
    shooter.set_wielded_item( item( itype_glock_19 ) );
    item magazine( itype_glockmag );
    magazine.ammo_set( itype_9mm, 15 );
    const item_location spare = shooter.i_add( magazine );
    REQUIRE( spare );
    monster *enemy = npc_attack_setup::spawn_zombie_at_range( 9 );
    REQUIRE( enemy != nullptr );
    set_time_to_day();
    REQUIRE( shooter.sees( get_map(), *enemy ) );
    item_location gun = shooter.get_wielded_item();
    REQUIRE( gun );
    REQUIRE( gun->ammo_remaining() == 0 );
    CHECK( spare->ammo_remaining() == 15 );
    shooter.set_moves( 100 );
    shooter.move();
    CHECK( gun->ammo_remaining() == 15 );
    CHECK( shooter.get_moves() < 100 );
    shooter.evaluate_best_attack( enemy );
    CHECK( dynamic_cast<npc_attack_gun *>( shooter.get_current_attack().get() ) != nullptr );
}

TEST_CASE( "NPC_reload_prefers_a_ready_magazine_over_loose_rounds_and_inferior_magazines",
           "[npc_attack][reload]" )
{
    clear_map_and_put_player_underground();
    npc &shooter = npc_attack_setup::respawn_main_npc();
    shooter.set_fac( faction_your_followers );
    REQUIRE( shooter.wear_item( item( itype_debug_backpack ), false ).has_value() );
    item weapon( itype_glock_19 );
    weapon.ammo_set( itype_9mm, 5 );
    shooter.set_wielded_item( weapon );
    item magazine( itype_glockmag );
    magazine.ammo_set( itype_9mm, 2 );
    REQUIRE( shooter.i_add( magazine ) );
    magazine.ammo_set( itype_9mm, 15 );
    item_location full_magazine = shooter.i_add( magazine );
    REQUIRE( full_magazine );
    REQUIRE( shooter.i_add( item( itype_9mm, calendar::turn, 100 ) ) );
    const item_location gun = shooter.get_wielded_item();
    REQUIRE( gun );
    SECTION( "a full magazine wins over filling the inserted one" ) {
        const item::reload_option reload = shooter.select_ammo( gun );
        REQUIRE( reload );
        CHECK( reload.ammo == full_magazine );
        CHECK( shooter.find_usable_ammo( gun ) == full_magazine );
        shooter.set_moves( 100 );
        const int cost = reload.moves();
        shooter.do_reload( gun );
        CHECK( gun->ammo_remaining() == 15 );
        CHECK( shooter.get_moves() == 100 - cost );
    }
    SECTION( "private magazines are not used" ) {
        full_magazine->set_owner( faction_free_merchants );
        const item::reload_option reload = shooter.select_ammo( gun );
        REQUIRE( reload );
        CHECK( reload.ammo != full_magazine );
        CHECK( reload.ammo->is_ammo() );
    }
}


TEST_CASE( "NPC_can_load_a_first_shot_without_filling_a_magazine_during_combat",
           "[npc_attack][reload]" )
{
    clear_map_and_put_player_underground();
    scoped_weather_override sunny_weather( weather_sunny );
    npc &shooter = npc_attack_setup::respawn_main_npc();
    shooter.set_fac( faction_your_followers );
    shooter.set_attitude( NPCATT_FOLLOW );
    REQUIRE( shooter.wear_item( item( itype_debug_backpack ), false ).has_value() );
    item weapon( itype_glock_19 );
    weapon.ammo_set( itype_9mm, 15 );
    REQUIRE( ccb::domains::items::magazine_current( weapon ) != nullptr );
    ccb::domains::items::ammo_unset( *(ccb::domains::items::magazine_current( weapon )) );
    shooter.set_wielded_item( weapon );
    REQUIRE( shooter.i_add( item( itype_9mm, calendar::turn, 100 ) ) );
    const item_location gun = shooter.get_wielded_item();
    REQUIRE( gun );
    REQUIRE( shooter.select_ammo( gun ).qty() == 15 );
    REQUIRE( npc_attack_setup::spawn_zombie_at_range( 3 ) );
    set_time_to_day();
    shooter.regen_ai_cache();
    REQUIRE_FALSE( shooter.is_safe() );
    const item::reload_option reload = shooter.select_ammo( gun );
    REQUIRE( reload );
    CHECK( reload.qty() == 1 );
    shooter.set_moves( 100 );
    shooter.do_reload( gun );
    CHECK( gun->ammo_remaining() == 1 );
}


TEST_CASE( "NPC_fires_the_evaluated_burst_instead_of_the_previous_single_shot_mode",
           "[npc_attack][ranged]" )
{
    clear_map_and_put_player_underground();
    npc &shooter = npc_attack_setup::respawn_main_npc();
    shooter.set_fac( faction_your_followers );
    arm_shooter( shooter, itype_modular_m16a4 );
    item_location gun = shooter.get_wielded_item();
    REQUIRE( gun );
    gun->set_flag( flag_NEVER_JAMS );
    REQUIRE( ccb::domains::items::gun_set_mode( *(gun),  gun_mode_DEFAULT ) );
    const gun_mode burst = ccb::domains::items::gun_all_modes( *(gun) ).at( gun_mode_BURST );
    REQUIRE( burst.qty == 3 );
    const int rounds = gun->ammo_remaining();
    REQUIRE( rounds >= burst.qty );
    shooter.body_state().recoil = 0;
    shooter.set_moves( 1000 );
    npc_attack_gun attack( *gun, gun_mode_BURST, burst );
    attack.use( shooter, shooter.pos_bub() + tripoint::east );
    CHECK( ccb::domains::items::gun_current_mode( *(gun) ).qty == burst.qty );
    CHECK( gun->ammo_remaining() == rounds - burst.qty );
}

TEST_CASE( "NPC_sparse_gun_candidates_preserve_occupied_tile_order_and_best_attack",
           "[npc_attack][ranged][autonomy][candidates]" )
{
    clear_map_and_put_player_underground();
    scoped_weather_override sunny_weather( weather_sunny );
    npc &shooter = npc_attack_setup::respawn_main_npc();
    shooter.set_fac( faction_your_followers );
    shooter.rules = npc_follower_rules();
    item weapon( itype_glock_19 );
    weapon.ammo_set( itype_9mm, 15 );
    shooter.set_wielded_item( weapon );
    get_player_character().setpos( get_map(), main_npc_start_tripoint + tripoint( 0, 2, 0 ) );
    monster *enemy = npc_attack_setup::spawn_zombie_at_range( 5 );
    REQUIRE( enemy != nullptr );
    REQUIRE( g->place_critter_at( mon_zombie, main_npc_start_tripoint + tripoint( 2, -3, 0 ) ) );
    set_time_to_day();
    item_location gun = shooter.get_wielded_item();
    REQUIRE( gun );
    npc_attack_gun attack( *gun, ccb::domains::items::gun_get_mode_id( *(gun) ), ccb::domains::items::gun_current_mode( *(gun) ) );
    std::vector<tripoint_bub_ms> expected;
    for( const tripoint_bub_ms &p : get_map().points_in_radius( shooter.pos_bub(),
            ccb::domains::items::gun_range( *(gun),  &shooter ) ) ) {
        if( get_creature_tracker().creature_at( p ) ) {
            expected.push_back( p );
        }
    }
    const auto evaluations = attack.all_evaluations( shooter, enemy );
    REQUIRE( evaluations.size() == expected.size() );
    npc_attack_rating best( std::nullopt, shooter.pos_bub() );
    for( std::size_t i = 0; i < evaluations.size(); ++i ) {
        if( evaluations[i].value() ) {
            CHECK( evaluations[i].target() == expected[i] );
        }
        if( evaluations[i] > best ) {
            best = evaluations[i];
        }
    }
    const npc_attack_rating selected = attack.evaluate( shooter, enemy );
    CHECK( selected.value() == best.value() );
    CHECK( selected.target() == best.target() );
    CHECK( gun->ammo_remaining() == 15 );
}

TEST_CASE( "npc_attack_activate_item_wields_before_activating", "[npc_attack][npc_explosive]" )
{
    clear_map_without_vision();
    clear_avatar();
    const on_out_of_scope cleanup( []() {
        clear_map_without_vision();
        clear_avatar();
    } );

    map &here = get_map();
    for( const tripoint_bub_ms &p : here.points_on_zlevel( 6 ) ) {
        here.ter_set( p, ter_id( "t_open_air" ) );
    }
    for( int x = 57; x <= 64; ++x ) {
        for( int y = 57; y <= 62; ++y ) {
            const bool edge = x == 57 || x == 64 || y == 57 || y == 62;
            here.ter_set( tripoint_bub_ms( x, y, 6 ),
                          ter_id( edge ? "t_railing" : "t_metal_floor_no_roof" ) );
        }
    }
    get_avatar().setpos( here, tripoint_bub_ms( 58, 60, 6 ) );
    here.set_abs_sub( tripoint_abs_sm( 0, 0, 6 ) );

    const character_id merc_id = here.place_npc( point_bub_ms( 58, 61 ),
                                 npc_template_id( "robofac_merc_1" ) );
    npc *spawned = g->find_npc( merc_id );
    REQUIRE( spawned != nullptr );
    npc &merc = *spawned;
    merc.setpos( here, tripoint_bub_ms( 58, 61, 6 ) );
    merc.set_attitude( NPCATT_FOLLOW );
    REQUIRE( merc.get_wielded_item() );
    REQUIRE( merc.get_wielded_item()->typeId() != itype_id( "grenade_emp" ) );

    std::vector<item *> emps = merc.items_with( []( const item & it ) {
        return it.typeId() == itype_id( "grenade_emp" );
    } );
    REQUIRE_FALSE( emps.empty() );
    REQUIRE( g->place_critter_at( mtype_id( "mon_leech_radio" ), tripoint_bub_ms( 62, 58, 6 ) ) != nullptr );
    ccb::domains::maps::build_map_cache( here, 6 );
    merc.regen_ai_cache();

    // First use from inventory must only wield the grenade, leaving activation to a fresh turn.
    merc.set_moves( 5 );
    npc_attack_activate_item( *emps.front() ).use( merc, merc.pos_bub() );
    item_location held = merc.get_wielded_item();
    REQUIRE( held );
    CHECK( held->typeId() == itype_id( "grenade_emp" ) );
    CHECK_FALSE( held->active );

    // Once already wielding, activating even with low starting moves still leaves time to throw.
    merc.set_moves( 5 );
    npc_attack_activate_item( *held ).use( merc, merc.pos_bub() );
    held = merc.get_wielded_item();
    REQUIRE( held );
    CHECK( held->typeId() == itype_id( "grenade_emp_act" ) );
    CHECK( held->active );

    calendar::turn += 1_seconds;
    merc.mod_moves( merc.get_speed() );
    merc.regen_ai_cache();
    int steps = 0;
    while( merc.get_moves() > 0 && steps++ < 5 ) {
        merc.move();
    }
    held = merc.get_wielded_item();
    CHECK_FALSE( ( held && held->typeId() == itype_id( "grenade_emp_act" ) ) );
}
