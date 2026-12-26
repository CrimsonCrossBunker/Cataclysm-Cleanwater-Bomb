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
static const efftype_id effect_martial_grapple( "martial_grapple" );
static const efftype_id effect_stunned( "stunned" );

static const itype_id itype_club_wooden( "club_wooden" );
static const itype_id itype_spear_steel( "spear_steel" );
static const itype_id itype_stick( "stick" );
static const itype_id itype_sword_metal_fencing( "sword_metal_fencing" );
static const itype_id itype_sword_wood( "sword_wood" );
static const itype_id itype_test_weapon1( "test_weapon1" );

static const mabuff_id ma_buff_buff_niten_ondodge( "buff_niten_ondodge" );

static const matec_id PENETRATE( "PENETRATE" );
static const matec_id PRECISE( "PRECISE" );
static const matec_id RAPID( "RAPID" );
static const matec_id WBLOCK_1( "WBLOCK_1" );
static const matec_id WIDE( "WIDE" );
static const matec_id niten_timing_attack( "niten_timing_attack" );
static const matec_id tec_bojutsu_frontstrike( "tec_bojutsu_frontstrike" );
static const matec_id tec_boxing_cross( "tec_boxing_cross" );
static const matec_id tec_brawl_grapple_throw( "tec_brawl_grapple_throw" );
static const matec_id tec_brawl_power( "tec_brawl_power" );
static const matec_id tec_break( "tec_break" );
static const matec_id tec_feint( "tec_feint" );
static const matec_id tec_grapple_drag( "tec_grapple_drag" );
static const matec_id tec_grapple_hold( "tec_grapple_hold" );
static const matec_id tec_judo_hip_throw( "tec_judo_hip_throw" );
static const matec_id tec_sojutsu_jab( "tec_sojutsu_jab" );
static const matec_id test_active_strike( "test_active_strike" );
static const matec_id test_tech_condition_stun( "test_tech_condition_stun" );
static const matec_id test_technique( "test_technique" );

static const matype_id style_boxing( "style_boxing" );
static const matype_id style_brawling( "style_brawling" );
static const matype_id test_style_ma1( "test_style_ma1" );

static const mtype_id mon_zombie( "mon_zombie" );

static const skill_id skill_melee( "melee" );

static constexpr tripoint_bub_ms dude_pos( HALF_MAPSIZE_X, HALF_MAPSIZE_Y, 0 );

static avatar &prepare_grappler( const std::string &style = "style_judo" )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::on_world_ready( true );
#endif
    clear_avatar();
    clear_map();
    avatar &dude = get_avatar();
    dude.setpos( get_map(), dude_pos );
    ccb::domains::character::set_all_skills( dude,  5 );
    dude.remove_weapon();
    const matype_id martial_art( style );
    dude.progression().martial_arts_data->add_martialart( martial_art );
    dude.progression().martial_arts_data->set_style( martial_art );
    dude.set_moves( 1000 );
    return dude;
}


TEST_CASE( "active_grappling_can_hold_drag_and_throw_flying_targets",
           "[martial_arts][active_technique][grappling]" )
{
    avatar &dude = prepare_grappler( "style_brawling" );
    const std::string target_id = GENERATE( "mon_goose", "mon_goose_canadian" );
    monster &target = spawn_test_monster( target_id, dude_pos + tripoint::east );
    const tripoint_abs_ms origin = dude.pos_abs();
    target.set_hp( 1000 );
    const int health = target.get_hp();
    REQUIRE( target.has_flag( mon_flag_FLIES ) );
    REQUIRE( ccb::domains::character::use_active_technique( dude,  target, tec_grapple_hold ) );
    REQUIRE( target.has_effect( effect_martial_grapple ) );
    CHECK( target.get_effect( effect_martial_grapple ).get_source().get_character_id() ==
           dude.getID() );
    CHECK_FALSE( target.move_effects( false ) );
    REQUIRE( ccb::domains::character::use_active_technique( dude,  target, tec_grapple_drag ) );
    CHECK( dude.pos_abs() == origin + tripoint::west );
    CHECK( target.pos_abs() == origin );
    CHECK( target.has_effect( effect_martial_grapple ) );
    CHECK( target.get_hp() == health );
    REQUIRE( ccb::domains::character::use_active_technique( dude,  target, tec_brawl_grapple_throw ) );
    CHECK( target.pos_abs() == origin + tripoint::west * 2 );
    CHECK_FALSE( target.has_effect( effect_martial_grapple ) );
    CHECK( target.has_effect( effect_downed ) );
    CHECK( target.get_hp() < health );
}

TEST_CASE( "martial_art_techniques_do_not_filter_flying_targets", "[martial_arts]" )
{
    avatar &dude = prepare_grappler( "style_brawling" );
    const std::string technique_id = GENERATE( "SWEEP", "tec_brawl_power", "tec_brawl_trip" );
    CAPTURE( technique_id );
    const matec_id technique( technique_id );
    if( technique_id == "SWEEP" ) {
        dude.set_wielded_item( item( itype_club_wooden ) );
    }
    monster &target = spawn_test_monster( "mon_zombie", dude_pos + tripoint::east );
    mtype target_type = *target.type;
    restore_on_out_of_scope restore_type( target.type );
    target.type = &target_type;
    REQUIRE( ccb::domains::character::evaluate_technique( dude,  technique, target, dude.used_weapon(),
             technique->crit_tec,
             false, false ).has_value() );
    target_type.set_flag( mon_flag_FLIES );
    REQUIRE( ccb::domains::character::evaluate_technique( dude,  technique, target, dude.used_weapon(),
             technique->crit_tec,
             false, false ).has_value() );
    damage_instance damage;
    int move_cost = 100;
    item_location weapon;
    ccb::domains::character::perform_technique( dude,  *technique, target, damage, move_cost, weapon );
    if( technique->down_dur > 0 ) {
        CHECK_FALSE( target.is_immune_effect( effect_downed ) );
        CHECK( target.has_effect( effect_downed ) );
    } else {
        CHECK( target.has_effect( effect_stunned ) );
    }
}

TEST_CASE( "brawling_grapple_throw_uses_lua_and_preserves_existing_style",
           "[martial_arts][active_technique][grappling]" )
{
    avatar &dude = prepare_grappler( "style_brawling" );

    CHECK( style_brawling->allow_all_weapons );
    CHECK( style_brawling->techniques.count( tec_brawl_power ) == 1 );
    CHECK_FALSE( style_brawling->static_buffs.empty() );
    CHECK_FALSE( style_brawling->onpause_buffs.empty() );
    monster &target = spawn_test_monster( "mon_zombie", dude_pos + tripoint::east );
    target.friendly = -1;

    REQUIRE( tec_brawl_grapple_throw.is_valid() );
    CHECK( tec_brawl_grapple_throw->lua_platform_mod == "ccb" );
    const int moves = dude.get_moves();
    const int stamina = dude.get_stamina();
    CHECK_FALSE( tec_brawl_grapple_throw->activation_allowed( dude, "target", &target ) );
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target,
                 tec_brawl_grapple_throw ) );
    CHECK( dude.get_moves() == moves );
    CHECK( dude.get_stamina() == stamina );
    REQUIRE( ccb::domains::character::use_active_technique( dude,  target, tec_grapple_hold ) );
    CHECK( tec_brawl_grapple_throw->activation_allowed( dude, "target", &target ) );
    REQUIRE( ccb::domains::character::use_active_technique( dude,  target, tec_brawl_grapple_throw ) );
    CHECK( target.pos_bub() == dude_pos + tripoint::west );
    CHECK( target.has_effect( effect_downed ) );
    CHECK_FALSE( target.has_effect( effect_martial_grapple ) );
}

TEST_CASE( "active_grappling_controls_and_releases_npc_targets",
           "[martial_arts][active_technique][grappling][npc]" )
{
    avatar &dude = prepare_grappler();
    npc &target = spawn_npc( ( dude_pos + tripoint::east ).xy(), "test_talker" );
    clear_character( target, true );
    faction *const group = target.get_faction();
    REQUIRE( group );
    restore_on_out_of_scope restore_likes( group->likes_u );
    restore_on_out_of_scope restore_respect( group->respects_u );
    restore_on_out_of_scope restore_trust( group->trusts_u );
    group->likes_u = 0;
    target.set_attitude( NPCATT_NULL );
    target.setpos( get_map(), dude_pos + tripoint::east );
    const tripoint_abs_ms origin = dude.pos_abs();

    REQUIRE_FALSE( target.is_enemy() );
    REQUIRE( ccb::domains::character::use_active_technique( dude,  target, tec_grapple_hold ) );
    CHECK( target.hit_by_player );
    CHECK( ( target.get_attitude() == NPCATT_KILL || target.get_attitude() == NPCATT_FLEE_TEMP ) );
    CHECK_FALSE( target.move_effects( false ) );
    CHECK( target.move_effects( true ) );
    SECTION( "drag and throw" ) {
        REQUIRE( ccb::domains::character::use_active_technique( dude,  target, tec_grapple_drag ) );
        CHECK( target.pos_abs() == origin );
        CHECK( dude.pos_abs() == origin + tripoint::west );
        REQUIRE( ccb::domains::character::use_active_technique( dude,  target, tec_judo_hip_throw ) );
        CHECK( target.pos_abs() == origin + tripoint_rel_ms( -2, 0, 0 ) );
        CHECK( target.has_effect( effect_downed ) );
        CHECK_FALSE( target.has_effect( effect_martial_grapple ) );
    }
    SECTION( "invalid holder" ) {
        dude.set_wielded_item( item( itype_stick ) );
        CHECK( target.move_effects( false ) );
        CHECK_FALSE( target.has_effect( effect_martial_grapple ) );
    }
    SECTION( "lethal finish still records the attack" ) {
        target.set_attitude( NPCATT_NULL );
        group->likes_u = 0;
        target.hit_by_player = false;
        ccb::domains::character::clear_worn( target );
        target.set_part_hp_cur( body_part_torso, 1 );
        REQUIRE( ccb::domains::character::use_active_technique( dude,  target, tec_judo_hip_throw ) );
        CHECK( target.is_dead_state() );
        CHECK( target.hit_by_player );
    }
    SECTION( "one grip across creature categories" ) {
        monster &other = spawn_test_monster( "mon_zombie", dude_pos + tripoint::north );
        dude.remove_effect( tec_grapple_hold->grapple_cooldown_effect() );
        REQUIRE( ccb::domains::character::use_active_technique( dude,  other, tec_grapple_hold ) );
        CHECK_FALSE( target.has_effect( effect_martial_grapple ) );
        CHECK( other.has_effect( effect_martial_grapple ) );
    }
}

TEST_CASE( "critical_only_techniques_are_automatic_not_manually_forced",
           "[martial_arts][active_technique]" )
{
    avatar &dude = prepare_grappler();
    dude.progression().martial_arts_data->reset_style();
    dude.set_wielded_item( item( itype_sword_metal_fencing ) );

    monster &target = spawn_test_monster( "mon_feral_human_pipe", dude_pos + tripoint::east );
    const int moves = dude.get_moves();
    const int stamina = dude.get_stamina();
    CHECK_FALSE( PRECISE->can_activate() );
    CHECK_FALSE( ccb::domains::character::evaluate_technique( dude,  PRECISE, target,
                 dude.used_weapon(), false, false,
                 false, true ) );
    CHECK_FALSE( ccb::domains::character::evaluate_technique( dude,  PRECISE, target,
                 dude.used_weapon(), false, false,
                 false, false ) );
    CHECK( ccb::domains::character::evaluate_technique( dude,  PRECISE, target, dude.used_weapon(),
            true, false, false, false ) );
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target, PRECISE ) );
    CHECK( dude.get_moves() == moves );
    CHECK( dude.get_stamina() == stamina );
}

TEST_CASE( "active_techniques_include_current_style_and_weapon_attacks",
           "[martial_arts][active_technique]" )
{
    standard_npc dude( &g->runtime(), "TestCharacter", dude_pos, {}, 0, 8, 8, 8, 8 );
    clear_character( dude, true );
    dude.set_wielded_item( item( itype_test_weapon1 ) );
    dude.progression().martial_arts_data->add_martialart( test_style_ma1 );
    dude.progression().martial_arts_data->set_style( test_style_ma1 );

    const std::vector<matec_id> available = ccb::domains::character::active_techniques( dude );
    CHECK( std::find( available.begin(), available.end(), test_active_strike ) != available.end() );
    CHECK( std::find( available.begin(), available.end(), test_technique ) == available.end() );

    dude.progression().martial_arts_data->reset_style();
    const std::vector<matec_id> without_style = ccb::domains::character::active_techniques( dude );
    CHECK( std::find( without_style.begin(), without_style.end(), test_active_strike ) ==
           without_style.end() );

    dude.set_wielded_item( item( itype_sword_metal_fencing ) );
    const std::vector<matec_id> below_requirement = ccb::domains::character::active_techniques( dude );
    CHECK( std::find( below_requirement.begin(), below_requirement.end(), RAPID ) ==
           below_requirement.end() );
    dude.set_skill_level( skill_melee, 2 );
    const std::vector<matec_id> weapon_techniques = ccb::domains::character::active_techniques( dude );
    CHECK( std::find( weapon_techniques.begin(), weapon_techniques.end(), RAPID ) !=
           weapon_techniques.end() );
    dude.set_skill_level( skill_melee, 3 );
    const std::vector<matec_id> critical_techniques = ccb::domains::character::active_techniques(
                dude );
    const matec_id precise( PRECISE );
    REQUIRE_FALSE( precise->manual_activation );
    REQUIRE( precise->crit_tec );
    CHECK_FALSE( precise->can_activate() );
    CHECK( std::find( critical_techniques.begin(), critical_techniques.end(), precise ) ==
           critical_techniques.end() );
    const std::vector<matec_id> automatic_techniques =
        dude.progression().martial_arts_data->get_all_techniques( dude.used_weapon(), dude );
    CHECK( std::find( automatic_techniques.begin(), automatic_techniques.end(), precise ) !=
           automatic_techniques.end() );

    dude.remove_weapon();
    const matype_id boxing( style_boxing );
    const matec_id cross( tec_boxing_cross );
    dude.progression().martial_arts_data->add_martialart( boxing );
    dude.progression().martial_arts_data->set_style( boxing );
    REQUIRE_FALSE( cross->manual_activation );
    const std::vector<matec_id> boxing_techniques = ccb::domains::character::active_techniques( dude );
    CHECK( std::find( boxing_techniques.begin(), boxing_techniques.end(), cross ) !=
           boxing_techniques.end() );
    dude.progression().martial_arts_data->reset_style();
    const std::vector<matec_id> reset_techniques = ccb::domains::character::active_techniques( dude );
    CHECK( std::find( reset_techniques.begin(), reset_techniques.end(), cross ) ==
           reset_techniques.end() );
}

TEST_CASE( "active_techniques_exclude_counters_and_passive_abilities",
           "[martial_arts][active_technique]" )
{
    clear_map();
    standard_npc dude( &g->runtime(), "TestCharacter", dude_pos, {}, 0, 8, 8, 8, 8 );
    clear_character( dude, true );
    ccb::domains::character::set_all_skills( dude,  10 );
    item weapon( itype_sword_metal_fencing );
    const std::vector<matec_id> excluded = {
        PRECISE, PENETRATE,
        tec_bojutsu_frontstrike, WBLOCK_1,
        tec_feint, tec_break
    };
    for( const matec_id &id : excluded ) {
        ccb::domains::items::add_technique( weapon,  id );
    }
    dude.set_wielded_item( weapon );
    monster &target = spawn_test_monster( "mon_zombie", dude_pos + tripoint::east );
    const std::vector<matec_id> available = ccb::domains::character::active_techniques( dude );
    dude.set_moves( 1000 );
    const int stamina_before = dude.get_stamina();
    for( const matec_id &id : excluded ) {
        CAPTURE( id );
        CHECK_FALSE( id->can_activate() );
        CHECK( std::find( available.begin(), available.end(), id ) == available.end() );
        CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target, id ) );
    }
    CHECK( dude.get_moves() == 1000 );
    CHECK( dude.get_stamina() == stamina_before );
}

TEST_CASE( "active_techniques_preserve_target_conditions_and_attack_costs",
           "[martial_arts][active_technique]" )
{
    clear_avatar();
    clear_map();
    avatar &dude = get_avatar();
    dude.setpos( get_map(), dude_pos );
    ccb::domains::character::set_all_skills( dude,  5 );
    item weapon( itype_sword_wood );
    ccb::domains::items::add_technique( weapon,  test_tech_condition_stun );
    dude.set_wielded_item( weapon );
    monster &target = spawn_test_monster( "mon_feral_human_pipe", dude_pos + tripoint::east );
    dude.set_moves( 1000 );
    const int stamina_before = dude.get_stamina();
    target.add_effect( effect_stunned, 1_minutes );
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target,
                 test_tech_condition_stun ) );
    CHECK( dude.get_moves() == 1000 );
    CHECK( dude.get_stamina() == stamina_before );

    target.remove_effect( effect_stunned );
    REQUIRE( ccb::domains::character::evaluate_technique( dude,  test_tech_condition_stun, target,
             dude.used_weapon(), false,
             false,
             false, true ) );
    melee::clear_stats();
    REQUIRE( ccb::domains::character::use_active_technique( dude,  target, test_tech_condition_stun ) );
    CHECK( melee::combat_stats().attack_count == 1 );
    CHECK( dude.get_moves() < 1000 );
    CHECK( dude.get_stamina() < stamina_before );
}

TEST_CASE( "active_techniques_preserve_buffs_and_area_requirements",
           "[martial_arts][active_technique]" )
{
    clear_avatar();
    clear_map();
    avatar &dude = get_avatar();
    dude.setpos( get_map(), dude_pos );
    ccb::domains::character::set_all_skills( dude,  5 );
    item weapon( itype_sword_metal_fencing );
    const matec_id timing( niten_timing_attack );
    const matec_id wide( WIDE );
    ccb::domains::items::add_technique( weapon,  timing );
    ccb::domains::items::add_technique( weapon,  wide );
    dude.set_wielded_item( weapon );
    const std::vector<matec_id> before_buff = ccb::domains::character::active_techniques( dude );
    CHECK( std::find( before_buff.begin(), before_buff.end(), timing ) == before_buff.end() );
    ma_buff_buff_niten_ondodge->apply_buff( dude );
    const std::vector<matec_id> after_buff = ccb::domains::character::active_techniques( dude );
    CHECK( std::find( after_buff.begin(), after_buff.end(), timing ) != after_buff.end() );

    monster &target = spawn_test_monster( "mon_zombie", dude_pos + tripoint::east );
    dude.set_moves( 1000 );
    CHECK_FALSE( ccb::domains::character::evaluate_technique( dude,  wide, target, dude.used_weapon(),
                 true, false, false ) );
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target, wide ) );
    CHECK( dude.get_moves() == 1000 );
    spawn_test_monster( "mon_zombie", dude_pos + tripoint_rel_ms( 1, 1, 0 ) );
    REQUIRE( ccb::domains::character::evaluate_technique( dude,  wide, target, dude.used_weapon(), true,
             false, false ) );
    CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target, wide ) );
    CHECK( dude.get_moves() == 1000 );
}

TEST_CASE( "active_reach_techniques_validate_range_and_obstructions",
           "[martial_arts][active_technique][reach]" )
{
    clear_avatar();
    clear_map();
    avatar &dude = get_avatar();
    map &here = get_map();
    dude.setpos( here, dude_pos );
    ccb::domains::character::set_all_skills( dude,  5 );
    item spear( itype_spear_steel );
    const matec_id jab( tec_sojutsu_jab );
    ccb::domains::items::add_technique( spear,  jab );
    dude.set_wielded_item( spear );
    monster &target = spawn_test_monster( "mon_zombie", dude_pos + tripoint_rel_ms( 2, 0, 0 ) );
    dude.set_moves( 1000 );
    REQUIRE( ccb::domains::character::active_technique_range( dude,  jab ) == 2 );
    SECTION( "solid_obstacle" ) {
        here.ter_set( dude_pos + tripoint::east, ter_id( "t_wall" ) );
        CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target, jab ) );
        CHECK( dude.get_moves() == 1000 );
    }
    SECTION( "intervening_creature" ) {
        spawn_test_monster( "mon_dog", dude_pos + tripoint::east );
        CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target, jab ) );
        CHECK( dude.get_moves() == 1000 );
    }
    SECTION( "out_of_range" ) {
        target.setpos( here, dude_pos + tripoint_rel_ms( 3, 0, 0 ) );
        CHECK_FALSE( ccb::domains::character::use_active_technique( dude,  target, jab ) );
        CHECK( dude.get_moves() == 1000 );
    }
    SECTION( "clear_path" ) {
        melee::clear_stats();
        REQUIRE( ccb::domains::character::use_active_technique( dude,  target, jab ) );
        CHECK( melee::combat_stats().attack_count == 1 );
        CHECK( dude.get_moves() < 1000 );
    }
    CHECK_FALSE( dude.body_state().reach_attacking );
}

