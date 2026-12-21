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


static const efftype_id effect_downed( "downed" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_grabbing( "grabbing" );
static const efftype_id effect_stunned( "stunned" );

static const itype_id itype_club_wooden( "club_wooden" );
static const itype_id itype_sword_crude( "sword_crude" );
static const itype_id itype_sword_metal_fencing( "sword_metal_fencing" );
static const itype_id itype_test_weapon1( "test_weapon1" );
static const itype_id itype_test_weapon2( "test_weapon2" );

static const matec_id RAPID( "RAPID" );
static const matec_id test_active_cooldown_strike( "test_active_cooldown_strike" );
static const matec_id test_manual_cooldown_strike( "test_manual_cooldown_strike" );
static const matec_id test_tech_condition_knockback( "test_tech_condition_knockback" );
static const matec_id test_tech_condition_stun( "test_tech_condition_stun" );
static const matec_id test_tech_condition_sweep( "test_tech_condition_sweep" );

static const matype_id style_none( "style_none" );
static const matype_id test_style_cooldown( "test_style_cooldown" );
static const matype_id test_style_ma1( "test_style_ma1" );

static const mtype_id mon_zombie( "mon_zombie" );

static const species_id species_SLIME( "SLIME" );
static const species_id species_ZOMBIE( "ZOMBIE" );

static constexpr tripoint_bub_ms dude_pos( HALF_MAPSIZE_X, HALF_MAPSIZE_Y, 0 );

TEST_CASE( "Martial_art_technique_conditionals", "[martial_arts]" )
{
    clear_map_without_vision();
    standard_npc dude( &g->runtime(), "TestCharacter", dude_pos, {}, 0, 8, 8, 8, 8 );
    const tripoint_bub_ms target_1_pos = dude_pos + tripoint::east;
    const tripoint_bub_ms target_2_pos = dude_pos + tripoint::north;
    const tripoint_bub_ms target_3_pos = dude_pos + tripoint::west;
    clear_character( dude, true );
    dude.progression().martial_arts_data->add_martialart( test_style_ma1 );
    dude.progression().martial_arts_data->set_style( test_style_ma1, false );
    REQUIRE( dude.get_size() == 3 );
    SECTION( "Test sweep" ) {
        const matec_id &tec = *test_style_ma1->techniques.find( test_tech_condition_sweep );
        monster &target_1 = spawn_test_monster( "mon_zombie_fat", target_1_pos );
        monster &target_2 = spawn_test_monster( "mon_zombie_hulk", target_2_pos );
        monster &target_3 = spawn_test_monster( "mon_blob", target_3_pos );

        // test sweeping a zombie (succeed)
        REQUIRE( target_1.get_size() == 3 );
        CHECK( ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(), false, false,
                                        false ).has_value() );
        // Being downed disables the attack
        target_1.add_effect( effect_downed, 1_days );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(), false, false,
                                         false ).has_value() );
        // test sweeping a big zomb (fail)
        REQUIRE( target_2.get_size() == 5 );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_2, dude.used_weapon(), false, false,
                                         false ).has_value() );
        // test sweeping a slime (fail)
        REQUIRE( target_3.get_size() == 3 );
        REQUIRE( target_3.type->bodytype == "blob" );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_3, dude.used_weapon(), false, false,
                                         false ).has_value() );
    }

    SECTION( "Test stun" ) {
        const matec_id &tec = *test_style_ma1->techniques.find( test_tech_condition_stun );
        monster &target_1 = spawn_test_monster( "mon_feral_human_pipe", target_1_pos );
        monster &target_2 = spawn_test_monster( "mon_zombie_fat", target_2_pos );
        monster &target_3 = spawn_test_monster( "mon_blob", target_3_pos );
        item weap( itype_sword_crude );
        dude.wield( weap );

        // test stunning a feral (succeed)
        REQUIRE( target_1.get_size() == 3 );
        REQUIRE( !target_1.type->in_species( species_ZOMBIE ) );
        CHECK( ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(), false, false,
                                        false ).has_value() );
        // Being stunned disables the attack
        target_1.add_effect( effect_stunned, 1_days );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(), false, false,
                                         false ).has_value() );
        // test stunning a zombie (fail)
        REQUIRE( target_2.get_size() == 3 );
        REQUIRE( target_2.type->in_species( species_ZOMBIE ) );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_2, dude.used_weapon(), false, false,
                                         false ).has_value() );
        // test stunning a slime (fail)
        REQUIRE( target_3.get_size() == 3 );
        REQUIRE( target_3.type->in_species( species_SLIME ) );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_3, dude.used_weapon(), false, false,
                                         false ).has_value() );
    }
    SECTION( "Test knockback" ) {
        const matec_id &tec = *test_style_ma1->techniques.find( test_tech_condition_knockback );
        monster &target_1 = spawn_test_monster( "mon_feral_human_pipe", target_1_pos );
        monster &target_2 = spawn_test_monster( "mon_zombie_hulk", target_2_pos );
        monster &target_3 = spawn_test_monster( "mon_test_tech_grabber", target_3_pos );
        item weap( itype_club_wooden );
        dude.wield( weap );

        // test throwing a feral (succeed)
        REQUIRE( target_1.get_size() == 3 );
        CHECK( ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(), false, false,
                                        false ).has_value() );
        // Being downed disables the attack
        target_1.add_effect( effect_downed, 1_days );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_1, dude.used_weapon(), false, false,
                                         false ).has_value() );
        // test throwing a large target (fail)
        REQUIRE( target_2.get_size() == 5 );
        CHECK( !ccb::domains::character::evaluate_technique( dude,  tec, target_2, dude.used_weapon(), false, false,
                                         false ).has_value() );
        // test throwing a monster grabbing you (succeed)
        dude.add_effect( effect_grabbed, 1_days );
        target_3.add_effect( effect_grabbing, 1_days );
        REQUIRE( target_3.get_size() == 3 );
        REQUIRE( target_3.get_grab_strength() == 0 );
        CHECK( ccb::domains::character::evaluate_technique( dude,  tec, target_3, dude.used_weapon(), false, false,
                                        false ).has_value() );
    }
}

TEST_CASE( "automatic_martial_style_weapon_preferences", "[martial_arts]" )
{
    standard_npc dude( &g->runtime(), "TestCharacter", dude_pos, {}, 0, 8, 8, 8, 8 );
    clear_character( dude, true );
    character_martial_arts &arts = *dude.progression().martial_arts_data;
    const matype_id none( style_none );
    arts.add_martialart( test_style_ma1 );
    dude.set_wielded_item( item( itype_test_weapon1 ) );
    REQUIRE( test_style_ma1->weapon_valid( dude.get_wielded_item() ) );
    CHECK( arts.selected_style() == none );

    arts.auto_style = true;
    arts.auto_select_style( dude );
    CHECK( arts.selected_style() == test_style_ma1 );

    // Explicitly choosing no style is a valid preference, not a missing value.
    arts.set_style( none );
    arts.remember_weapon_style( dude );
    dude.set_wielded_item( item( itype_test_weapon2 ) );
    CHECK( arts.selected_style() == test_style_ma1 );
    dude.set_wielded_item( item( itype_test_weapon1 ) );
    CHECK( arts.selected_style() == none );

    std::ostringstream saved;
    JsonOut out( saved );
    arts.serialize( out );
    character_martial_arts restored;
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    REQUIRE( restored.auto_style );
    restored.set_style( test_style_ma1 );
    restored.auto_select_style( dude );
    CHECK( restored.selected_style() == none );

    dude.set_wielded_item( item() );
    arts.set_style( none );
    arts.remember_weapon_style( dude );
    dude.set_wielded_item( item( itype_test_weapon2 ) );
    CHECK( arts.selected_style() == test_style_ma1 );
    dude.remove_weapon();
    CHECK( arts.selected_style() == none );

    arts.auto_style = false;
    dude.set_wielded_item( item( itype_test_weapon2 ) );
    CHECK( arts.selected_style() == none );
}

TEST_CASE( "active_technique_cooldowns_follow_calendar_and_survive_style_changes_and_saves",
           "[martial_arts][active_technique][cooldown][save]" )
{
    restore_on_out_of_scope restore_time( calendar::turn );
    calendar::turn = calendar::turn_zero + 1_hours;
    character_martial_arts arts;
    const matec_id &technique = test_active_cooldown_strike;
    REQUIRE( technique.is_valid() );
    CHECK( arts.technique_cooldown_remaining( technique, calendar::turn ) == 0_turns );
    arts.start_technique_cooldown( technique, 8_seconds, calendar::turn );
    CHECK( arts.technique_cooldown_remaining( technique, calendar::turn ) == 8_seconds );
    arts.reset_style();
    arts.clear_styles();
    arts.start_technique_cooldown( technique, 0_turns, calendar::turn );
    arts.start_technique_cooldown( technique, 1_seconds, calendar::turn );
    CHECK( arts.technique_cooldown_remaining( technique, calendar::turn ) == 8_seconds );

    calendar::turn += 3_seconds;
    CHECK( arts.technique_cooldown_remaining( technique, calendar::turn ) == 5_seconds );
    std::ostringstream output;
    JsonOut writer( output );
    arts.serialize( writer );
    character_martial_arts restored;
    restored.deserialize( json_loader::from_string( output.str() ).get_object() );
    CHECK( restored.technique_cooldown_remaining( technique, calendar::turn ) == 5_seconds );
    calendar::turn += 5_seconds;
    CHECK( restored.technique_cooldown_remaining( technique, calendar::turn ) == 0_turns );
    calendar::turn += 1_days;
    CHECK( restored.technique_cooldown_remaining( technique, calendar::turn ) == 0_turns );
    restored.deserialize( json_loader::from_string( "{}" ).get_object() );
    CHECK( restored.technique_cooldown_remaining( technique, calendar::turn ) == 0_turns );
}

TEST_CASE( "active_technique_cooldowns_commit_on_misses_but_not_rejected_attacks",
           "[martial_arts][active_technique][cooldown]" )
{
    restore_on_out_of_scope restore_time( calendar::turn );
    clear_avatar();
    clear_map();
    avatar &dude = get_avatar();
    dude.setpos( get_map(), dude_pos );
    dude.set_wielded_item( item( itype_test_weapon1 ) );
    const matype_id &style = test_style_cooldown;
    const matec_id &technique = test_active_cooldown_strike;
    dude.progression().martial_arts_data->add_martialart( style );
    dude.progression().martial_arts_data->set_style( style );
    monster &target = spawn_test_monster( "mon_zombie", dude_pos + tripoint::east );
    dude.set_moves( 1000 );
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  dude, technique ) );
    CHECK( dude.get_moves() == 1000 );
    CHECK( dude.progression().martial_arts_data->technique_cooldown_remaining( technique,
            calendar::turn ) == 0_turns );

    target.set_dodge_bonus( 1000 );
    REQUIRE( ccb::domains::character::active_technique_availability( dude,  technique ).success() );
    REQUIRE( ccb::domains::character::evaluate_technique( dude,  technique, target, dude.used_weapon(),
             false, false,
             false, true ) );
    melee::clear_stats();
    const int hp_before = target.get_hp();
    REQUIRE( ccb::domains::character::use_active_technique( dude,  target, technique ) );
    CHECK( melee::combat_stats().attack_count == 1 );
    CHECK( melee::combat_stats().hit_count == 0 );
    CHECK( target.get_hp() == hp_before );
    CHECK( dude.get_moves() < 1000 );
    CHECK( dude.progression().martial_arts_data->technique_cooldown_remaining( technique,
            calendar::turn ) == 8_seconds );
    CHECK_FALSE( ccb::domains::character::active_technique_availability( dude,  technique ).success() );
    const std::vector<matec_id> visible = ccb::domains::character::active_techniques( dude,  true );
    CHECK( std::find( visible.begin(), visible.end(), technique ) != visible.end() );
    const std::vector<matec_id> usable = ccb::domains::character::active_techniques( dude );
    CHECK( std::find( usable.begin(), usable.end(), technique ) == usable.end() );
    const int moves_after = dude.get_moves();
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target, technique ) );
    CHECK( dude.get_moves() == moves_after );
    dude.remove_weapon();
    dude.set_wielded_item( item( itype_test_weapon1 ) );
    CHECK( dude.progression().martial_arts_data->technique_cooldown_remaining( technique,
            calendar::turn ) == 8_seconds );
    calendar::turn += 8_seconds;
    CHECK( ccb::domains::character::active_technique_availability( dude,  technique ).success() );
    REQUIRE( ccb::domains::character::use_active_technique( dude,  target, technique ) );
    CHECK( dude.progression().martial_arts_data->technique_cooldown_remaining( technique,
            calendar::turn ) == 8_seconds );
}

TEST_CASE( "active_technique_cooldown_definitions_validate_durations",
           "[martial_arts][active_technique][cooldown][json]" )
{
    const auto load = []( const std::string & duration ) {
        ma_technique technique;
        technique.load( json_loader::from_string(
                            R"({"name":"Cooldown test","cooldown":")" + duration + R"("})" ).get_object(), "test" );
        return technique.cooldown;
    };
    CHECK( load( "0 s" ) == 0_turns );
    CHECK( load( "8 s" ) == 8_seconds );
    CHECK( load( "1 d" ) == 1_days );
    CHECK_THROWS( load( "-1 s" ) );
    CHECK_THROWS( load( "2 d" ) );
}

TEST_CASE( "active_technique_cooldowns_do_not_disable_automatic_techniques",
           "[martial_arts][active_technique][cooldown]" )
{
    clear_avatar();
    clear_map();
    avatar &dude = get_avatar();
    dude.setpos( get_map(), dude_pos );
    ccb::domains::character::set_all_skills( dude,  5 );
    dude.set_wielded_item( item( itype_sword_metal_fencing ) );
    const matec_id technique( RAPID );
    monster &target = spawn_test_monster( "mon_zombie", dude_pos + tripoint::east );
    dude.progression().martial_arts_data->start_technique_cooldown( technique, 8_seconds,
            calendar::turn );
    CHECK_FALSE( ccb::domains::character::active_technique_availability( dude,  technique ).success() );
    CHECK( ccb::domains::character::evaluate_technique( dude,  technique, target, dude.used_weapon(),
            false, false, false ) );
}

TEST_CASE( "legacy_active_technique_cooldowns_migrate_to_martial_arts",
           "[martial_arts][active_technique][cooldown][save]" )
{
    restore_on_out_of_scope restore_time( calendar::turn );
    calendar::turn = calendar::turn_zero + 1_hours;
    clear_avatar();
    avatar &dude = get_avatar();
    const time_duration current_duration = GENERATE( 0_seconds, 12_seconds );
    const time_duration legacy_duration = GENERATE( -2_seconds, 8_seconds );
    REQUIRE( test_manual_cooldown_strike.is_valid() );
    dude.progression().martial_arts_data->start_technique_cooldown( test_manual_cooldown_strike,
            current_duration, calendar::turn );
    std::ostringstream serialized;
    JsonOut output( serialized );
    dude.serialize( output );
    std::string saved = serialized.str();
    const std::map<matec_id, time_point> legacy_deadlines = {
        { test_manual_cooldown_strike, calendar::turn + legacy_duration }
    };
    std::ostringstream legacy;
    JsonOut legacy_output( legacy );
    legacy_output.start_object();
    legacy_output.member( "technique_cooldowns", legacy_deadlines );
    legacy_output.end_object();
    const std::string legacy_data = legacy.str();
    REQUIRE( !saved.empty() );
    REQUIRE( saved.front() == '{' );
    saved.insert( 1, legacy_data.substr( 1, legacy_data.size() - 2 ) + ',' );
    calendar::turn += 3_seconds;
    const time_duration expected = std::max( 0_seconds,
                                   std::max( current_duration, legacy_duration ) - 3_seconds );
    avatar restored;
    restored.bind_world( &g->runtime() );
    restored.deserialize( json_loader::from_string( saved ).get_object() );
    CHECK( ccb::domains::character::technique_cooldown_remaining( restored,
            test_manual_cooldown_strike ) == expected );
    std::ostringstream upgraded;
    JsonOut upgraded_output( upgraded );
    restored.serialize( upgraded_output );
    const JsonObject upgraded_data = json_loader::from_string( upgraded.str() ).get_object();
    CHECK_FALSE( upgraded_data.has_member( "technique_cooldowns" ) );
    avatar round_tripped;
    round_tripped.bind_world( &g->runtime() );
    round_tripped.deserialize( upgraded_data );
    CHECK( ccb::domains::character::technique_cooldown_remaining( round_tripped,
            test_manual_cooldown_strike ) == expected );
}
