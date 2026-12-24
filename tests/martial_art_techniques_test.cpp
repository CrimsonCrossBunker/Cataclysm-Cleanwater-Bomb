#include "domains/character/character_id.h"
#include "domains/items/item_location.h"
#include "domains/npc/npc_opinion.h"
#include "domains/systems/ret_val.h"
#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
// IWYU pragma: no_include <flexbuffer_json.h>
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "item.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "scripting/lua_platform/lua_platform_runtime.h"
    #include "scripting/lua_platform/lua_platform_sol.h"
#endif
#include "domains/systems/magic_enchantment.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_scale_constants.h"
#include "domains/character/martialarts.h"
#include "domains/combat/melee.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/character/pimpl.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"


static const bodypart_str_id body_part_debug_tail( "debug_tail" );

static const efftype_id effect_stunned( "stunned" );

static const enchantment_id enchantment_ENCH_TEST_BIRD_PARTS( "ENCH_TEST_BIRD_PARTS" );

static const faction_id faction_your_followers( "your_followers" );

static const itype_id itype_test_eoc_armor_suit( "test_eoc_armor_suit" );
static const itype_id itype_test_weapon1( "test_weapon1" );
static const itype_id itype_test_weapon2( "test_weapon2" );

static const json_character_flag json_flag_PSEUDOPOD_GRASP( "PSEUDOPOD_GRASP" );

static const matec_id RAPID( "RAPID" );
static const matec_id test_active_accurate_strike( "test_active_accurate_strike" );
static const matec_id test_active_strike( "test_active_strike" );
static const matec_id test_manual_cooldown_strike( "test_manual_cooldown_strike" );
static const matec_id test_technique( "test_technique" );
static const matec_id test_vector_tech_1( "test_vector_tech_1" );
static const matec_id test_vector_tech_2( "test_vector_tech_2" );

static const matype_id test_style_ma1( "test_style_ma1" );

static const mtype_id mon_zombie( "mon_zombie" );

static const trait_id trait_ARM_TENTACLES( "ARM_TENTACLES" );
static const trait_id trait_DEBUG_TAIL( "DEBUG_TAIL" );

static constexpr tripoint_bub_ms dude_pos( HALF_MAPSIZE_X, HALF_MAPSIZE_Y, 0 );

TEST_CASE( "active_technique_definitions_allow_conditional_reach_but_not_critical_only_attacks",
           "[martial_arts][active_technique][json]" )
{
    const JsonObject input = json_loader::from_string( R"({
        "name": "Conditional active reach strike",
        "manual_activation": true,
        "reach_tec": true,
        "weighting": -2,
        "melee_allowed": true,
        "attack_vectors": [ "vector_null" ]
    })" ).get_object();
    ma_technique technique;
    REQUIRE_NOTHROW( technique.load( input, "test" ) );
    CHECK( technique.lua_platform_condition_handler.empty() );
    CHECK( technique.can_activate() );
    const JsonObject retired_condition_input = json_loader::from_string( R"({
        "name": "Conditional active reach strike",
        "manual_activation": true,
        "reach_tec": true,
        "melee_allowed": true,
        "condition": { "not": { "npc_has_effect": "stunned" } },
        "attack_vectors": [ "vector_null" ]
    })" ).get_object();
    CHECK_THROWS( technique.load( retired_condition_input, "test" ) );
    const JsonObject critical_input = json_loader::from_string( R"({
        "name": "Forced critical strike", "manual_activation": true,
        "crit_tec": true, "melee_allowed": true, "attack_vectors": [ "vector_null" ]
    })" ).get_object();
    CHECK_THROWS( technique.load( critical_input, "test" ) );
}

TEST_CASE( "active_technique_rechecks_target_and_spends_one_melee_attack",
           "[martial_arts][active_technique]" )
{
    clear_avatar();
    clear_map();
    avatar &dude = get_avatar();
    dude.setpos( get_map(), dude_pos );
    dude.set_wielded_item( item( itype_test_weapon1 ) );
    dude.progression().martial_arts_data->add_martialart( test_style_ma1 );
    dude.progression().martial_arts_data->set_style( test_style_ma1 );
    monster &adjacent = spawn_test_monster( "mon_zombie", dude_pos + tripoint_rel_ms( 1, 0, 0 ) );
    monster &distant = spawn_test_monster( "mon_zombie", dude_pos + tripoint_rel_ms( 3, 0, 0 ) );
    dude.set_moves( 1000 );
    dude.set_stamina( dude.get_stamina_max() );
    const int moves_before = dude.get_moves();
    const int stamina_before = dude.get_stamina();
    REQUIRE( dude.is_adjacent( &adjacent, false ) );
    const std::vector<matec_id> granted = ccb::domains::character::active_techniques( dude );
    REQUIRE( std::find( granted.begin(), granted.end(), test_active_strike ) != granted.end() );

    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  adjacent, test_technique ) );
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  distant, test_active_strike ) );
    dude.progression().martial_arts_data->reset_style();
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  adjacent, test_active_strike ) );
    dude.progression().martial_arts_data->set_style( test_style_ma1 );
    CHECK( dude.get_moves() == moves_before );
    CHECK( dude.get_stamina() == stamina_before );

    REQUIRE( ccb::domains::character::use_active_technique( dude,  adjacent, test_active_strike ) );
    CHECK( dude.get_moves() < moves_before );
    CHECK( dude.get_stamina() < stamina_before );
}

TEST_CASE( "martial_arts_requirements_preserve_inherited_flags",
           "[martial_arts][json][inheritance]" )
{
    ma_requirements parent;
    parent.load( json_loader::from_string( R"({
        "unarmed_allowed": true, "melee_allowed": true,
        "strictly_unarmed": true, "wall_adjacent": true
    })" ).get_object(), "test" );

    SECTION( "omitted flags retain their inherited values" ) {
        ma_requirements inherited = parent;
        inherited.load( json_loader::from_string( "{}" ).get_object(), "test" );
        CHECK( inherited.unarmed_allowed );
        CHECK( inherited.melee_allowed );
        CHECK( inherited.strictly_unarmed );
        CHECK( inherited.wall_adjacent );
    }

    SECTION( "explicit false flags override inherited values" ) {
        ma_requirements inherited = parent;
        inherited.load( json_loader::from_string( R"({
            "unarmed_allowed": false, "melee_allowed": false,
            "strictly_unarmed": false, "wall_adjacent": false
        })" ).get_object(), "test" );
        CHECK_FALSE( inherited.unarmed_allowed );
        CHECK_FALSE( inherited.melee_allowed );
        CHECK_FALSE( inherited.strictly_unarmed );
        CHECK_FALSE( inherited.wall_adjacent );
    }

    SECTION( "fresh requirements retain their default values" ) {
        ma_requirements fresh;
        fresh.load( json_loader::from_string( "{}" ).get_object(), "test" );
        CHECK_FALSE( fresh.unarmed_allowed );
        CHECK_FALSE( fresh.melee_allowed );
        CHECK_FALSE( fresh.strictly_unarmed );
        CHECK_FALSE( fresh.wall_adjacent );
    }
}

TEST_CASE( "active_technique_accuracy_bonus_modifies_the_attack_roll",
           "[martial_arts][active_technique]" )
{
    clear_avatar();
    clear_map();
    avatar &dude = get_avatar();
    dude.setpos( get_map(), dude_pos );
    dude.set_wielded_item( item( itype_test_weapon1 ) );
    dude.progression().martial_arts_data->add_martialart( test_style_ma1 );
    dude.progression().martial_arts_data->set_style( test_style_ma1 );
    dude.set_moves( 1000 );

    monster &target = spawn_test_monster( "mon_zombie", dude_pos + tripoint::east );
    target.set_dodge_bonus( 1000 );
    melee::clear_stats();

    REQUIRE( ccb::domains::character::use_active_technique( dude,  target,
             test_active_accurate_strike ) );
    CHECK( melee::combat_stats().attack_count == 1 );
    CHECK( melee::combat_stats().hit_count == 1 );
}

TEST_CASE( "active_technique_notifies_allied_npc_once_on_hit_or_miss",
           "[martial_arts][active_technique][npc]" )
{
    clear_avatar();
    clear_map();
    avatar &dude = get_avatar();
    dude.setpos( get_map(), dude_pos );
    dude.set_wielded_item( item( itype_test_weapon1 ) );
    dude.progression().martial_arts_data->add_martialart( test_style_ma1 );
    dude.progression().martial_arts_data->set_style( test_style_ma1 );
    dude.set_moves( 1000 );

    npc &target = spawn_npc( ( dude_pos + tripoint::east ).xy(), "test_talker" );
    clear_character( target, true );
    target.setpos( get_map(), dude_pos + tripoint::east );
    target.set_attitude( NPCATT_FOLLOW );
    target.set_fac( faction_your_followers );
    target.op_of_u.trust = 20;
    target.op_of_u.anger = 0;
    REQUIRE( target.is_player_ally() );

    const bool should_hit = GENERATE( false, true );
    target.set_dodge_bonus( should_hit ? -10000 : 10000 );
    dude.set_dex_base( should_hit ? 200 : 1 );
    dude.set_skill_level( skill_id( "melee" ), should_hit ? 50 : 0 );
    melee::clear_stats();

    REQUIRE( ccb::domains::character::use_active_technique( dude,  target, test_active_strike ) );
    CHECK( melee::combat_stats().attack_count == 1 );
    CHECK( melee::combat_stats().hit_count == ( should_hit ? 1 : 0 ) );
    CHECK( target.hit_by_player );
    CHECK( target.op_of_u.trust == 15 );
    CHECK( target.op_of_u.anger == 5 );
    CHECK( target.is_player_ally() );
}

TEST_CASE( "active_technique_cooldown_tracks_execution_and_game_time",
           "[martial_arts][active_technique][cooldown]" )
{
    restore_on_out_of_scope restore_time( calendar::turn );
    clear_avatar();
    clear_map();
    avatar &dude = get_avatar();
    dude.setpos( get_map(), dude_pos );
    dude.set_wielded_item( item( itype_test_weapon1 ) );
    dude.progression().martial_arts_data->add_martialart( test_style_ma1 );
    dude.progression().martial_arts_data->set_style( test_style_ma1 );

    monster &target = spawn_test_monster( "mon_zombie", dude_pos + tripoint::east );
    target.set_dodge_bonus( 10000 );
    dude.set_moves( 1000 );
    const int moves_before = dude.get_moves();
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  dude,
                 test_manual_cooldown_strike ) );
    target.setpos( get_map(), dude_pos + tripoint( 3, 0, 0 ) );
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target,
                 test_manual_cooldown_strike ) );
    target.setpos( get_map(), dude_pos + tripoint::east );
    dude.progression().martial_arts_data->reset_style();
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target,
                 test_manual_cooldown_strike ) );
    dude.progression().martial_arts_data->set_style( test_style_ma1 );
    CHECK( ccb::domains::character::technique_cooldown_remaining( dude,
            test_manual_cooldown_strike ) == 0_turns );
    CHECK( dude.get_moves() == moves_before );
    ccb::domains::character::start_technique_cooldown( dude,  RAPID );
    CHECK( ccb::domains::character::active_technique_cooldowns( dude ).empty() );

    melee::clear_stats();
    REQUIRE( ccb::domains::character::use_active_technique( dude,  target,
             test_manual_cooldown_strike ) );
    CHECK( melee::combat_stats().attack_count == 1 );
    CHECK( melee::combat_stats().hit_count == 0 );
    CHECK( ccb::domains::character::technique_cooldown_remaining( dude,
            test_manual_cooldown_strike ) == 10_seconds );
    const int moves_after = dude.get_moves();
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target,
                 test_manual_cooldown_strike ) );
    CHECK( dude.get_moves() == moves_after );
    const std::vector<matec_id> available = ccb::domains::character::active_techniques( dude );
    CHECK( std::find( available.begin(), available.end(),
                      test_manual_cooldown_strike ) == available.end() );
    const std::vector<matec_id> menu = ccb::domains::character::active_techniques( dude,  true );
    CHECK( std::find( menu.begin(), menu.end(), test_manual_cooldown_strike ) != menu.end() );
    CHECK( test_manual_cooldown_strike->activation_allowed( dude, "menu" ) );
    CHECK_FALSE( test_manual_cooldown_strike->activation_allowed( dude, "start" ) );

    calendar::turn += 4_seconds;
    CHECK( ccb::domains::character::technique_cooldown_remaining( dude,
            test_manual_cooldown_strike ) == 6_seconds );
    dude.progression().martial_arts_data->reset_style();
    dude.remove_weapon();
    CHECK( ccb::domains::character::technique_cooldown_remaining( dude,
            test_manual_cooldown_strike ) == 6_seconds );
    dude.set_wielded_item( item( itype_test_weapon1 ) );
    dude.progression().martial_arts_data->set_style( test_style_ma1 );
    calendar::turn += 6_seconds;
    CHECK( ccb::domains::character::technique_cooldown_remaining( dude,
            test_manual_cooldown_strike ) == 0_turns );
    CHECK( ccb::domains::character::active_technique_cooldowns( dude ).empty() );
    CHECK( ccb::domains::character::use_active_technique( dude,  target,
            test_manual_cooldown_strike ) );
    CHECK( ccb::domains::character::technique_cooldown_remaining( dude,
            test_manual_cooldown_strike ) == 10_seconds );
    CHECK( RAPID->cooldown == 0_turns );
}

TEST_CASE( "active_technique_cooldown_survives_save_load",
           "[martial_arts][active_technique][cooldown][save]" )
{
    restore_on_out_of_scope restore_time( calendar::turn );
    clear_avatar();
    avatar &dude = get_avatar();

    ccb::domains::character::start_technique_cooldown( dude,  test_manual_cooldown_strike );
    calendar::turn += 3_seconds;
    std::ostringstream serialized;
    JsonOut output( serialized );
    dude.serialize( output );
    std::string saved = serialized.str();
    SECTION( "saved deadline is preserved" ) {
        avatar restored;
        restored.bind_world( dude.world() );
        restored.deserialize( json_loader::from_string( saved ).get_object() );
        CHECK( ccb::domains::character::technique_cooldown_remaining( restored,
                test_manual_cooldown_strike ) == 7_seconds );
        calendar::turn += 7_seconds;
        avatar expired;
        expired.bind_world( dude.world() );
        expired.deserialize( json_loader::from_string( saved ).get_object() );
        CHECK( ccb::domains::character::technique_cooldown_remaining( expired,
                test_manual_cooldown_strike ) == 0_turns );
        CHECK( ccb::domains::character::active_technique_cooldowns( expired ).empty() );
    }
    SECTION( "older saves start with no cooldowns" ) {
        const size_t start = saved.find( "\"technique_cooldowns\"" );
        REQUIRE( start != std::string::npos );
        const size_t end = saved.find( ']', start );
        REQUIRE( end != std::string::npos );
        const size_t comma = saved.rfind( ',', start );
        REQUIRE( comma != std::string::npos );
        saved.erase( comma, end + 1 - comma );
        avatar restored;
        restored.bind_world( dude.world() );
        ccb::domains::character::start_technique_cooldown( restored,  test_manual_cooldown_strike );
        restored.deserialize( json_loader::from_string( saved ).get_object() );
        CHECK( ccb::domains::character::technique_cooldown_remaining( restored,
                test_manual_cooldown_strike ) == 0_turns );
        CHECK( ccb::domains::character::active_technique_cooldowns( restored ).empty() );
    }
}

TEST_CASE( "martial_arts", "[martial_arts]" )
{
    SECTION( "martial art valid weapon" ) {
        GIVEN( "a weapon that fits the martial art" ) {
            CHECK( test_style_ma1->has_weapon( itype_test_weapon1 ) );
        }

        GIVEN( "a weapon that fits the martial art weapon category" ) {
            CHECK( test_style_ma1->has_weapon( itype_test_weapon2 ) );
        }
    }
}

TEST_CASE( "martial_art_tech_effect_conditions", "[martial_arts][tech_effect]" )
{
    standard_npc dude( &g->runtime(), "TestCharacter", dude_pos, {}, 0, 8, 8, 8, 8 );
    monster target( mon_zombie );

    const auto load_effect = []( const std::string & data ) {
        JsonObject jo = json_loader::from_string( data ).get_object();
        return load_tech_effect_data( jo );
    };
    const auto apply_effect = [&]( tech_effect_data effect ) {
        ma_technique technique;
        technique.tech_effects.emplace_back( std::move( effect ) );
        damage_instance damage;
        int move_cost = 100;
        item_location weapon;
        ccb::domains::character::perform_technique( dude,  technique, target, damage, move_cost, weapon );
    };

    SECTION( "an effect without a condition still applies" ) {
        tech_effect_data effect = load_effect(
                                      R"({ "id": "stunned", "duration": 10, "on_damage": false })" );
        REQUIRE_FALSE( effect.has_condition );
        apply_effect( std::move( effect ) );
        CHECK( target.has_effect( effect_stunned ) );
    }

    SECTION( "a true combat condition applies the effect" ) {
        tech_effect_data effect = load_effect(
                                      R"({ "id": "stunned", "duration": 10, "on_damage": false })" );
        effect.condition = dialogue_data::actor_state( "is_npc", false );
        effect.has_condition = true;
        apply_effect( std::move( effect ) );
        CHECK( target.has_effect( effect_stunned ) );
    }

    SECTION( "a false combat condition blocks the effect" ) {
        tech_effect_data effect = load_effect(
                                      R"({ "id": "stunned", "duration": 10, "on_damage": false })" );
        const auto is_npc = dialogue_data::actor_state( "is_npc", false );
        effect.condition = [is_npc]( const const_dialogue & d ) {
            return !is_npc( d );
        };
        effect.has_condition = true;
        apply_effect( std::move( effect ) );
        CHECK_FALSE( target.has_effect( effect_stunned ) );
    }

    SECTION( "retired json condition inside tech_effect throws" ) {
        CHECK_THROWS( load_effect(
                          R"({ "id": "stunned", "duration": 10, "on_damage": false, "condition": "u_is_npc" })" ) );
    }

    SECTION( "the legacy req_flag field remains supported" ) {
        tech_effect_data effect = load_effect(
                                      R"({ "id": "stunned", "duration": 10, "on_damage": false, "req_flag": "PSEUDOPOD_GRASP" })" );
        REQUIRE( effect.req_flag == json_flag_PSEUDOPOD_GRASP );
        REQUIRE_FALSE( dude.has_flag( json_flag_PSEUDOPOD_GRASP ) );
        apply_effect( effect );
        CHECK_FALSE( target.has_effect( effect_stunned ) );

        dude.set_mutation( trait_ARM_TENTACLES );
        REQUIRE( dude.has_flag( json_flag_PSEUDOPOD_GRASP ) );
        apply_effect( std::move( effect ) );
        CHECK( target.has_effect( effect_stunned ) );
    }
}

TEST_CASE( "Martial_art_required_weapon_categories", "[martial_arts]" )
{
    SECTION( "Weapon categories required for buff" ) {
        REQUIRE( !test_style_ma1->onmiss_buffs.empty() );
        const mabuff_id &buff1 = test_style_ma1->onmiss_buffs[0];
        const mabuff_id &buff2 = test_style_ma1->onmiss_buffs[1];

        REQUIRE( buff1->reqs.weapon_categories_allowed[0] == *test_style_ma1->weapon_category.begin() );
        standard_npc dude( &g->runtime(), "TestCharacter", dude_pos, {}, 0, 8, 8, 8, 8 );
        item weap2( itype_test_weapon2 );
        clear_character( dude, true );
        CHECK( !buff1->is_valid_character( dude ) );
        CHECK( !buff2->is_valid_character( dude ) );
        dude.wield( weap2 );
        dude.progression().martial_arts_data->add_martialart( test_style_ma1 );
        dude.progression().martial_arts_data->set_style( test_style_ma1, false );
        CHECK( buff1->is_valid_character( dude ) );
        CHECK( !buff2->is_valid_character( dude ) );
    }

    SECTION( "Weapon categories required for technique" ) {
        REQUIRE( !test_style_ma1->techniques.empty() );
        const matec_id &tec = *test_style_ma1->techniques.find( test_technique );

        REQUIRE( tec->reqs.weapon_categories_allowed[0] == *test_style_ma1->weapon_category.begin() );
        standard_npc dude( &g->runtime(), "TestCharacter", dude_pos, {}, 0, 8, 8, 8, 8 );
        item weap2( itype_test_weapon2 );
        clear_character( dude, true );
        CHECK( !tec->is_valid_character( dude ) );
        dude.wield( weap2 );
        dude.progression().martial_arts_data->add_martialart( test_style_ma1 );
        dude.progression().martial_arts_data->set_style( test_style_ma1, false );
        CHECK( tec->is_valid_character( dude ) );
    }
}

TEST_CASE( "Attack_vector_test", "[martial_arts][limb]" )
{
    clear_map_without_vision();
    standard_npc dude( &g->runtime(), "TestCharacter", dude_pos, {}, 0, 8, 8, 8, 8 );
    clear_character( dude );
    dude.progression().martial_arts_data->add_martialart( test_style_ma1 );
    dude.progression().martial_arts_data->set_style( test_style_ma1, false );
    monster &target_1 = spawn_test_monster( "mon_zombie_fat", dude_pos + tripoint::east );
    const matec_id &tec = *test_style_ma1->techniques.find( test_vector_tech_1 );
    const matec_id &tec2 = *test_style_ma1->techniques.find( test_vector_tech_2 );
    REQUIRE( !ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(),
             false, false,
             false ) );
    REQUIRE( ccb::domains::character::evaluate_technique( dude,  tec2, target_1, dude.used_weapon(),
             false, false,
             false ) );
    REQUIRE( dude.get_all_body_parts_of_type( bp_type::tail ).empty() );

    SECTION( "Limb requirements" ) {
        // Grow a tail, suddenly we can use it
        dude.toggle_trait( trait_DEBUG_TAIL );
        CHECK( ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(), false,
                false,
                false ) );
        // Unless our tail breaks
        REQUIRE( body_part_debug_tail->health_limit == 5 );
        dude.set_part_hp_cur( body_part_debug_tail, 1 );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(),
                false, false,
                false ) );
    }
    SECTION( "Missing contact" ) {
        // Lose our vector limb
        dude.toggle_trait( trait_DEBUG_TAIL );
        CHECK( ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(), false,
                false,
                false ) );
        dude.enchantment_cache->force_add( *enchantment_ENCH_TEST_BIRD_PARTS, dude );
        dude.recalculate_bodyparts();
        REQUIRE( !dude.has_part( body_part_hand_l ) );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(),
                false, false,
                false ) );
    }
    SECTION( "Limb HP" ) {
        dude.toggle_trait( trait_DEBUG_TAIL );
        CHECK( ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(), false,
                false,
                false ) );
        // Check bp hp limit (hands don't have HP so we check arms)
        dude.set_part_hp_cur( body_part_arm_l, 1 );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(),
                false, false,
                false ) );
    }
    SECTION( "Encumbrance" ) {
        REQUIRE( dude.get_all_body_parts_of_type( bp_type::tail ).empty() );
        item test_eoc_armor_suit( itype_test_eoc_armor_suit );
        REQUIRE( dude.wear_item( test_eoc_armor_suit, false ) );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(),
                false, false,
                false ) );
    }
    SECTION( "Limb substitution" ) {
        dude.enchantment_cache->force_add( *enchantment_ENCH_TEST_BIRD_PARTS, dude );
        dude.recalculate_bodyparts();
        CHECK( ccb::domains::character::evaluate_technique( dude,  tec2, target_1, dude.used_weapon(),
                false, false,
                false ) );
    }
}

