#include <cstddef>
#include "domains/systems/clone_ptr.h"
#include "activities/activity_actor.h"
#include <algorithm>
#include "domains/character/bodypart.h"
#include "domains/systems/coordinates.h"
#include <cstdint>
#include <initializer_list>
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include <memory>
#include "domains/creatures/monster_uid.h"
#include <optional>
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include <sstream>
#include <string>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_martial_arts.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "item.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/character/martialarts.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mounted_charge.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "player_helpers.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vision_ops.h"

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );

static const efftype_id effect_hit_by_player( "hit_by_player" );
static const efftype_id effect_pet( "pet" );

static const itype_id itype_cavalry_sabre_fake( "cavalry_sabre_fake" );
static const itype_id itype_mc_cavalry_sabre( "mc_cavalry_sabre" );
static const itype_id itype_megachette_folded( "megachette_folded" );
static const itype_id itype_morningstar( "morningstar" );
static const itype_id itype_spear_steel( "spear_steel" );

static const matype_id style_taekwondo( "style_taekwondo" );

static const move_mode_id move_mode_run( "run" );
static const move_mode_id move_mode_walk( "walk" );

static const skill_id skill_bashing( "bashing" );
static const skill_id skill_cutting( "cutting" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_stabbing( "stabbing" );

#include <utility>
#include "domains/items/item_factory.h"
#include "domains/combat/melee.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/game/worldfactory.h"

namespace
{

monster &setup_mounted_weapon( avatar &player, const itype_id &weapon_type )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    const std::string runtime_mod = tec_mounted_charge->lua_platform_mod;
    if( !cata::lua_platform::detail::find_active_runtime( runtime_mod ) ) {
        REQUIRE( world_generator != nullptr );
        const mod_manager &manager = world_generator->get_mod_manager();
        const mod_id core( runtime_mod );
        REQUIRE( manager.has_mod( core ) );
        const MOD_INFORMATION *const mod_ptr = manager.find_mod( core );
        REQUIRE( mod_ptr != nullptr );
        const MOD_INFORMATION &mod = *mod_ptr;
        const cata::lua_platform::mod_source source = {
            mod.ident.str(), mod.mod_root_path.get_unrelative_path(),
            mod.lua_platform_entry.get_unrelative_path()
        };
        std::string error;
        INFO( error );
        REQUIRE( cata::lua_platform::prepare_mods( { source }, error ) );
        REQUIRE( cata::lua_platform::apply_prepared_content( error ) );
        REQUIRE( cata::lua_platform::validate_finalized_prepared_content( error ) );
        cata::lua_platform::commit_prepared_mods();
    }
    cata::lua_platform::on_world_ready( true );
#endif
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();

    monster &horse = spawn_test_monster( "mon_horse_police", player.pos_bub() + tripoint::east );
    horse.friendly = -1;
    ccb::domains::character::mount_creature( player,  horse );
    player.set_wielded_item( item( weapon_type ) );
    player.set_moves( 1000 );
    return horse;
}

monster &setup_mounted_lance( avatar &player )
{
    return setup_mounted_weapon( player, itype_spear_steel );
}

void start_mounted_charge( avatar &player, monster &horse )
{
    const item_location lance = player.get_wielded_item();
    REQUIRE( lance );
    player.set_moves( 10000 );
    player.assign_activity( mounted_charge_activity_actor(
                                player.pos_abs() + tripoint( 4, 0, 0 ),
                                horse.uid().get_value(), lance->uid().get_value(),
                                player.pos_abs(), lance->typeId() ) );
}

} // namespace

TEST_CASE( "mounted_charge_cooldown_commits_once_and_does_not_cancel_its_activity",
           "[mounted][charge][active_technique][cooldown]" )
{
    restore_on_out_of_scope restore_time( calendar::turn );
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    start_mounted_charge( player, horse );
    CHECK( player.progression().martial_arts_data->technique_cooldown_remaining( tec_mounted_charge,
            calendar::turn ) == 0_turns );
    player.mind().activity.do_turn( player );
    const time_duration cooldown = player.progression().martial_arts_data->technique_cooldown_remaining(
                                       tec_mounted_charge, calendar::turn );
    REQUIRE( cooldown == tec_mounted_charge->cooldown );
    REQUIRE( cooldown > 0_turns );
    REQUIRE_FALSE( player.mind().activity.is_null() );
    calendar::turn += 1_seconds;
    player.set_moves( 10000 );
    player.mind().activity.do_turn( player );
    CHECK_FALSE( player.mind().activity.is_null() );
    CHECK( player.progression().martial_arts_data->technique_cooldown_remaining( tec_mounted_charge,
            calendar::turn ) ==
           cooldown - 1_seconds );
    std::ostringstream output;
    JsonOut writer( output );
    player.mind().activity.serialize( writer );
    JsonObject activity = json_loader::from_string( output.str() ).get_object();
    activity.allow_omitted_members();
    JsonObject actor = activity.get_object( "actor" );
    actor.allow_omitted_members();
    JsonObject actor_data = actor.get_object( "actor_data" );
    actor_data.allow_omitted_members();
    CHECK( actor_data.get_bool( "cooldown_started" ) );
    player.mind().activity.deserialize( json_loader::from_string( output.str() ).get_object() );
    player.set_moves( 10000 );
    player.mind().activity.do_turn( player );
    CHECK_FALSE( player.mind().activity.is_null() );
    CHECK( player.progression().martial_arts_data->technique_cooldown_remaining( tec_mounted_charge,
            calendar::turn ) ==
           cooldown - 1_seconds );
    player.cancel_activity();
    start_mounted_charge( player, horse );
    CHECK( player.mind().activity.is_null() );
    calendar::turn += cooldown;
    start_mounted_charge( player, horse );
    CHECK_FALSE( player.mind().activity.is_null() );
    player.cancel_activity();
    CHECK( player.progression().martial_arts_data->technique_cooldown_remaining( tec_mounted_charge,
            calendar::turn ) == 0_turns );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_combat_mount_does_not_refuse_hostile_approach",
           "[mounted][charge][regression]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    REQUIRE( horse.has_flag( mon_flag_COMBAT_MOUNT ) );
    REQUIRE( horse.type->has_fear_trigger( mon_trigger::HOSTILE_CLOSE ) );
    map &here = get_map();
    monster &threat = spawn_test_monster( "mon_zombie_hulk",
                                          player.pos_bub() + tripoint::east );
    ccb::domains::maps::build_map_cache( here,  player.pos_bub().z() );
    REQUIRE( player.sees( here, threat ) );
    REQUIRE( threat.attitude_to( player ) == Creature::Attitude::HOSTILE );
    CHECK( ccb::domains::character::mount_move_refusal_chance( player,  threat ) == 0.0 );
    CHECK( ccb::domains::character::check_mount_will_move( player,  threat.pos_bub() ) );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_profile_has_bounded_momentum", "[mounted][charge]" )
{
    mounted_charge_profile profile;
    CHECK_FALSE( profile.valid() );

    profile.max_steps = 15;
    CHECK( profile.valid() );
    CHECK( mounted_charge_stab_multiplier( profile, 0, 300 ) == 1.0f );
    CHECK( mounted_charge_multiplier( profile, 1, 100 ) == Approx( 1.0f + 0.1f / 3 ) );
    CHECK( mounted_charge_multiplier( profile, 1, 200 ) == Approx( 1.0f + 0.2f / 3 ) );
    CHECK( mounted_charge_multiplier( profile, 4, 300 ) == Approx( 1.40f ) );
    CHECK( mounted_charge_multiplier( profile, 4, 40 ) == Approx( 1.0f + 0.4f * 40 / 300 ) );
    CHECK( mounted_charge_multiplier( profile, 15, 100 ) == Approx( 1.0f + 0.5f / 3 ) );
    CHECK( mounted_charge_multiplier( profile, 15, 200 ) == Approx( 1.0f + 1.0f / 3 ) );
    CHECK( mounted_charge_multiplier( profile, 15, 0 ) == 1.0f );
    CHECK( mounted_charge_multiplier( profile, 15, -100 ) == 1.0f );
    CHECK( mounted_charge_multiplier( profile, 15, 10000 ) == Approx( 1.50f ) );

    profile.max_multiplier = 2.1f;
    CHECK_FALSE( profile.valid() );

    profile.max_multiplier = 1.5f;
    profile.max_steps = 16;
    CHECK( profile.valid() );

    JsonObject charge_data = json_loader::from_string( R"({
        "max_steps": 30,
        "damage_type": "stab",
        "multiplier_per_step": 0.1,
        "max_multiplier": 1.5
    })" ).get_object();
    mounted_charge_profile loaded_profile;
    loaded_profile.deserialize( charge_data );
    CHECK( loaded_profile.max_steps == 30 );
    CHECK( loaded_profile.valid() );
}

TEST_CASE( "mounted_charge_weapon_catalog_has_consistent_profiles_and_techniques",
           "[mounted][charge][json]" )
{
    int supported = 0;
    for( const itype *type : item_controller->all() ) {
        const item weapon( type->get_id() );
        const bool has_technique = ccb::domains::items::has_technique( weapon,  tec_mounted_charge );
        if( !has_technique && !type->mounted_charge ) {
            continue;
        }
        CAPTURE( type->get_id().str() );
        CHECK( has_technique );
        REQUIRE( type->mounted_charge.has_value() );
        CHECK( type->mounted_charge->valid() );
        CHECK( ccb::domains::items::damage_melee( weapon,
                damage_type_id( type->mounted_charge->damage_type ) ) > 0 );
        ++supported;
    }
    CHECK( supported >= 200 );
}

TEST_CASE( "mounted_charge_supports_existing_weapon_families_and_material_variants",
           "[mounted][charge][json][active_technique]" )
{
    const std::string weapon_type = GENERATE( "spear_wood", "spear_steel", "lc_spear_steel",
                                    "qt_spear_steel", "qiang", "pike", "javelin_iron", "pitchfork",
                                    "cavalry_sabre", "mc_cavalry_sabre", "qt_cavalry_sabre",
                                    "mc_scimitar", "mc_talwar", "mc_kilij", "mc_arming_sword",
                                    "mc_longsword", "mc_katana", "mc_estoc", "rapier", "machete",
                                    "mc_battleaxe", "ax", "mace", "qt_mace", "morningstar",
                                    "warhammer", "bo", "i_staff", "bat", "stick", "stick_common",
                                    "aztec_spear_scrap", "aztec_spear_glass", "sword_nail",
                                    "brush_pole", "bronze_brush_pole", "jade_nagamaki", "art_trident" );
    CAPTURE( weapon_type );
    avatar &player = get_avatar();
    setup_mounted_weapon( player, itype_id( weapon_type ) );
    const item &weapon = *player.get_wielded_item();
    REQUIRE( ccb::domains::items::has_technique( weapon,  tec_mounted_charge ) );
    REQUIRE( weapon.type->mounted_charge );
    CHECK( avatar_action::mounted_charge_available( player ) );
    const std::vector<matec_id> available = ccb::domains::character::active_techniques( player );
    CHECK( std::find( available.begin(), available.end(), tec_mounted_charge ) != available.end() );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_bundled_mod_variants_remain_usable",
           "[mounted][charge][json][active_technique][mods]" )
{
    using mod_weapon = std::pair<std::string, std::string>;
    const auto [mod_name, weapon_type] = GENERATE(
            mod_weapon{ "xedra_evolved", "dreamdross_bo" },
            mod_weapon{ "xedra_evolved_innawoods", "q_staff_of_the_wise" },
            mod_weapon{ "magiclysm", "rune_biomancer_weapon" },
            mod_weapon{ "magiclysm", "rune_biomancer_weapon_adept" },
            mod_weapon{ "magiclysm", "rune_magus_weapon" },
            mod_weapon{ "magiclysm", "rune_magus_weapon_adept" },
            mod_weapon{ "magiclysm", "rune_druid_nature_staff" },
            mod_weapon{ "magiclysm", "rune_kelvinist_weapon" },
            mod_weapon{ "magiclysm", "rune_kelvinist_ice_adept_weapon" },
            mod_weapon{ "magiclysm", "stormhammer" },
            mod_weapon{ "magiclysm", "mjolnir" },
            mod_weapon{ "magiclysm", "gungnir" },
            mod_weapon{ "magiclysm", "gram" },
            mod_weapon{ "magiclysm", "laevateinn" },
            mod_weapon{ "magiclysm", "wolfsbane" },
            mod_weapon{ "magiclysm", "lizardfolk_trident" },
            mod_weapon{ "Isolation_Protocol", "iso_sorcerers_staff" } );
    CAPTURE( mod_name, weapon_type );
    REQUIRE( world_generator->current_world );
    const std::vector<mod_id> &mods = world_generator->current_world->active_mod_order;
    if( std::find( mods.begin(), mods.end(), mod_id( mod_name ) ) == mods.end() ) {
        SUCCEED( "The optional mod is not loaded" );
        return;
    }
    const itype_id weapon_id( weapon_type );
    REQUIRE( item::type_is_defined( weapon_id ) );
    avatar &player = get_avatar();
    setup_mounted_weapon( player, weapon_id );
    const item &weapon = *player.get_wielded_item();
    REQUIRE( ccb::domains::items::has_technique( weapon,  tec_mounted_charge ) );
    REQUIRE( weapon.type->mounted_charge );
    const mounted_charge_profile &profile = *weapon.type->mounted_charge;
    CHECK( profile.valid() );
    CHECK( ccb::domains::items::damage_melee( weapon,  damage_type_id( profile.damage_type ) ) > 0 );
    CHECK( avatar_action::mounted_charge_available( player ) );
    const std::vector<matec_id> available = ccb::domains::character::active_techniques( player );
    CHECK( std::find( available.begin(), available.end(), tec_mounted_charge ) != available.end() );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_folded_mod_weapons_do_not_inherit_profiles",
           "[mounted][charge][json][mods]" )
{

    if( !item::type_is_defined( itype_megachette_folded ) ) {
        SUCCEED( "The optional mod providing this weapon is not loaded" );
        return;
    }
    const item folded( itype_megachette_folded );
    CHECK_FALSE( ccb::domains::items::has_technique( folded,  tec_mounted_charge ) );
    CHECK_FALSE( folded.type->mounted_charge );
}

TEST_CASE( "mounted_charge_excludes_replicas_short_blades_and_unwieldy_weapons",
           "[mounted][charge][json]" )
{
    const std::string weapon_type = GENERATE( "cavalry_sabre_fake", "katana_fake", "mace_fake",
                                    "pike_fake", "halberd_fake", "warhammer_fake", "fencing_foil",
                                    "fencing_epee", "fencing_sabre", "kukri", "knife_combat_marine",
                                    "hatchet", "hammer", "hammer_sledge", "mc_zweihander",
                                    "simple_pike_pipe", "pool_cue", "hollow_cane", "makeshift_crowbar" );
    CAPTURE( weapon_type );
    const item weapon{ itype_id( weapon_type ) };
    CHECK_FALSE( ccb::domains::items::has_technique( weapon,  tec_mounted_charge ) );
    CHECK_FALSE( weapon.type->mounted_charge );
}

TEST_CASE( "retired_mounted_weapons_migrate_without_losing_item_state",
           "[mounted][charge][migration][save]" )
{
    const bool saber = GENERATE( false, true );
    const itype_id current( saber ? "mc_cavalry_sabre" : "spear_steel" );
    const itype_id retired( saber ? "mounted_saber" : "mounted_lance" );
    CHECK_FALSE( item::type_is_defined( retired ) );
    CHECK( item_controller->migrate_id( retired ) == current );
    item original( current );
    original.set_var( "item_label", "saved charge weapon" );
    ccb::domains::items::set_favorite( original,  true );
    std::ostringstream serialized;
    JsonOut output( serialized );
    original.serialize( output );
    std::string saved = serialized.str();
    const size_t position = saved.find( current.str() );
    REQUIRE( position != std::string::npos );
    saved.replace( position, current.str().size(), retired.str() );
    item loaded;
    loaded.deserialize( json_loader::from_string( saved ).get_object() );
    CHECK( loaded.typeId() == current );
    CHECK( loaded.uid() == original.uid() );
    CHECK( loaded.get_var( "item_label" ) == "saved charge weapon" );
    CHECK( loaded.is_favorite );
    CHECK( ccb::domains::items::has_technique( loaded,  tec_mounted_charge ) );
    REQUIRE( loaded.type->mounted_charge );
    CHECK( loaded.type->mounted_charge->valid() );
}

TEST_CASE( "mounted_charge_activity_resumes_with_a_migrated_weapon_type",
           "[mounted][charge][migration][save][activity]" )
{
    const bool saber = GENERATE( false, true );
    const itype_id current( saber ? "mc_cavalry_sabre" : "spear_steel" );
    const std::string retired = saber ? "mounted_saber" : "mounted_lance";
    avatar &player = get_avatar();
    monster &horse = setup_mounted_weapon( player, current );
    const tripoint_abs_ms origin = player.pos_abs();
    get_map().ter_set( player.pos_bub() + tripoint::east, ter_id( "t_floor" ) );
    const mounted_charge_activity_actor original( origin + tripoint( 4, 0, 0 ),
            horse.uid().get_value(), player.get_wielded_item()->uid().get_value(), origin, current );
    std::ostringstream serialized;
    JsonOut output( serialized );
    original.serialize( output );
    std::string saved = serialized.str();
    const size_t position = saved.find( current.str() );
    REQUIRE( position != std::string::npos );
    saved.replace( position, current.str().size(), retired );
    JsonValue actor_data = json_loader::from_string( saved );
    const std::unique_ptr<activity_actor> restored = mounted_charge_activity_actor::deserialize(
                actor_data );
    REQUIRE( restored );
    player.assign_activity( *restored );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );
    CHECK( player.pos_abs() == origin + tripoint::east );
    CHECK( horse.pos_abs() == player.pos_abs() );
    CHECK( ccb::domains::character::technique_cooldown_remaining( player,
            tec_mounted_charge ) == 10_seconds );
    player.cancel_activity();
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "steel_spear_loads_an_explicit_charge_profile", "[mounted][charge][json]" )
{
    const item lance( itype_spear_steel );
    REQUIRE( lance.type != nullptr );
    REQUIRE( lance.type->mounted_charge.has_value() );
    CHECK( lance.type->mounted_charge->max_steps == 15 );
    CHECK( lance.type->mounted_charge->damage_type == "stab" );
    CHECK( lance.type->mounted_charge->multiplier_per_step == Approx( 0.10f ) );
    CHECK( lance.type->mounted_charge->max_multiplier == Approx( 1.50f ) );
    CHECK( lance.has_flag( flag_REACH_ATTACK ) );
    CHECK( !lance.has_flag( flag_POLEARM ) );
}

TEST_CASE( "cavalry_saber_loads_a_cut_profile", "[mounted][charge][json]" )
{
    const item saber( itype_mc_cavalry_sabre );
    REQUIRE( saber.type != nullptr );
    REQUIRE( saber.type->mounted_charge.has_value() );
    CHECK( saber.type->mounted_charge->max_steps == 15 );
    CHECK( saber.type->mounted_charge->damage_type == "cut" );
    CHECK( saber.type->mounted_charge->multiplier_per_step == Approx( 0.08f ) );
    CHECK( saber.type->mounted_charge->max_multiplier == Approx( 1.30f ) );
    CHECK( !saber.has_flag( flag_POLEARM ) );
}

TEST_CASE( "mounted_charge_is_available_only_as_a_usable_weapon_technique",
           "[mounted][charge][active_technique]" )
{
    avatar &player = get_avatar();
    setup_mounted_weapon( player, itype_mc_cavalry_sabre );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    REQUIRE( tec_mounted_charge.is_valid() );
    CHECK( tec_mounted_charge->lua_platform_mod == "ccb" );
    CHECK( tec_mounted_charge->lua_platform_condition_handler ==
           "ccb_mounted_charge_available" );
#endif
    CHECK( avatar_action::mounted_charge_available( player ) );

    player.set_moves( 0 );
    CHECK_FALSE( avatar_action::mounted_charge_available( player ) );
    player.set_moves( 1000 );

    player.set_wielded_item( item( itype_cavalry_sabre_fake ) );
    CHECK_FALSE( avatar_action::mounted_charge_available( player ) );

    player.set_wielded_item( item( itype_spear_steel ) );
    CHECK( avatar_action::mounted_charge_available( player ) );
    ccb::domains::character::forced_dismount( player );
    CHECK_FALSE( avatar_action::mounted_charge_available( player ) );
}

TEST_CASE( "cavalry_saber_charge_scales_cut_damage_only", "[mounted][charge][damage]" )
{
    avatar &player = get_avatar();
    setup_mounted_weapon( player, itype_mc_cavalry_sabre );
    const item &saber = *player.get_wielded_item();
    REQUIRE( saber.type->mounted_charge.has_value() );

    const auto roll = [&]() {
        damage_instance result;
        ccb::domains::character::roll_all_damage( player,  false, result, true, saber,
                attack_vector_id::NULL_ID(),
                sub_bodypart_str_id::NULL_ID(), nullptr, body_part_torso );
        return result;
    };
    const damage_instance ordinary = roll();
    REQUIRE( ordinary.type_damage( damage_cut ) > 0.0f );
    ccb::domains::character::set_mounted_charge_damage_multiplier( player,  damage_cut,
            mounted_charge_multiplier( *saber.type->mounted_charge, 1, 300 ) );
    const damage_instance charged = roll();
    ccb::domains::character::clear_mounted_charge_stab_multiplier( player );
    const damage_instance restored = roll();

    CHECK( charged.type_damage( damage_cut ) ==
           Approx( ordinary.type_damage( damage_cut ) * 1.08f ) );
    CHECK( charged.type_damage( damage_bash ) ==
           Approx( ordinary.type_damage( damage_bash ) ) );
    CHECK( charged.type_damage( damage_stab ) ==
           Approx( ordinary.type_damage( damage_stab ) ) );
    CHECK( restored.type_damage( damage_cut ) ==
           Approx( ordinary.type_damage( damage_cut ) ) );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_is_provided_by_the_weapon_technique_list",
           "[mounted][charge][martial_arts]" )
{
    avatar &player = get_avatar();
    setup_mounted_weapon( player, itype_mc_cavalry_sabre );

    const item_location weapon = player.get_wielded_item();
    REQUIRE( weapon );
    CHECK( ccb::domains::items::has_technique( *( weapon ),  tec_mounted_charge ) );

    const std::vector<matec_id> mounted_techniques = ccb::domains::character::active_techniques(
                player );
    CHECK( std::find( mounted_techniques.begin(), mounted_techniques.end(), tec_mounted_charge ) !=
           mounted_techniques.end() );

    ccb::domains::character::forced_dismount( player );
    const std::vector<matec_id> unmounted_techniques = ccb::domains::character::active_techniques(
                player );
    CHECK( std::find( unmounted_techniques.begin(), unmounted_techniques.end(), tec_mounted_charge ) ==
           unmounted_techniques.end() );
    const std::vector<matec_id> visible = ccb::domains::character::active_techniques( player,  true );
    CHECK( std::find( visible.begin(), visible.end(), tec_mounted_charge ) != visible.end() );
    CHECK_FALSE( ccb::domains::character::active_technique_availability( player,
                 tec_mounted_charge ).success() );
}

TEST_CASE( "mounted_charge_blunt_weapons_scale_only_their_bash_damage",
           "[mounted][charge][damage]" )
{
    avatar &player = get_avatar();
    setup_mounted_weapon( player, itype_morningstar );
    player.set_str_base( 30 );
    player.set_skill_level( skill_bashing, 10 );
    const item &weapon = *player.get_wielded_item();
    REQUIRE( weapon.type->mounted_charge );
    const mounted_charge_profile &profile = *weapon.type->mounted_charge;
    REQUIRE( profile.damage_type == "bash" );
    const auto roll = [&]() {
        damage_instance result;
        ccb::domains::character::roll_all_damage( player,  false, result, true, weapon,
                attack_vector_id::NULL_ID(),
                sub_bodypart_str_id::NULL_ID(), nullptr, body_part_torso );
        return result;
    };
    const damage_instance ordinary = roll();
    REQUIRE( ordinary.type_damage( damage_bash ) > 0 );
    REQUIRE( ordinary.type_damage( damage_stab ) > 0 );
    const float multiplier = mounted_charge_multiplier( profile, 3, 300 );
    ccb::domains::character::set_mounted_charge_damage_multiplier( player,  damage_bash, multiplier );
    const damage_instance charged = roll();
    ccb::domains::character::clear_mounted_charge_stab_multiplier( player );
    const damage_instance restored = roll();
    const float weapon_bash = ccb::domains::items::damage_melee( weapon,  damage_bash );
    const float strength_bonus = ccb::domains::character::bonus_damage( player,  false );
    const float expected_ratio = ( weapon_bash * multiplier + strength_bonus ) /
                                 ( weapon_bash + strength_bonus );
    CHECK( charged.type_damage( damage_bash ) ==
           Approx( ordinary.type_damage( damage_bash ) * expected_ratio ) );
    CHECK( charged.type_damage( damage_stab ) ==
           Approx( ordinary.type_damage( damage_stab ) ) );
    CHECK( restored.type_damage( damage_bash ) ==
           Approx( ordinary.type_damage( damage_bash ) ) );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_stops_at_heavy_monster", "[mounted][charge][activity]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_weapon( player, itype_mc_cavalry_sabre );
    player.set_skill_level( skill_melee, 10 );
    player.set_skill_level( skill_cutting, 10 );
    map &here = get_map();
    const tripoint_bub_ms start = player.pos_bub();
    here.ter_set( start + tripoint::east, ter_id( "t_floor" ) );
    here.ter_set( start + tripoint( 2, 0, 0 ), ter_id( "t_floor" ) );
    monster &target = spawn_test_monster( "mon_zombie_hulk", start + tripoint( 2, 0, 0 ) );
    melee::clear_stats();

    start_mounted_charge( player, horse );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );
    REQUIRE( player.pos_bub() == start + tripoint::east );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );

    CHECK_FALSE( player.mind().activity );
    CHECK( player.pos_bub() == start + tripoint::east );
    CHECK( melee::combat_stats().attack_count == 1 );
    CHECK( target.has_effect( effect_hit_by_player ) );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_uses_the_weapon_with_a_force_unarmed_style",
           "[mounted][charge][activity][damage]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    player.set_dex_base( 30 );
    player.set_skill_level( skill_melee, 10 );
    player.set_skill_level( skill_stabbing, 10 );
    player.progression().martial_arts_data->add_martialart( style_taekwondo );
    player.progression().martial_arts_data->set_style( style_taekwondo );
    REQUIRE_FALSE( player.used_weapon() );
    REQUIRE( player.get_wielded_item()->typeId() == itype_spear_steel );
    map &here = get_map();
    const tripoint_bub_ms start = player.pos_bub();
    for( int distance = 1; distance <= 3; ++distance ) {
        here.ter_set( start + tripoint( distance, 0, 0 ), ter_id( "t_floor" ) );
    }
    monster &target = spawn_test_monster( "mon_zombie", start + tripoint( 2, 0, 0 ) );
    target.set_hp( 500 );
    melee::clear_stats();

    start_mounted_charge( player, horse );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );

    CHECK( melee::combat_stats().attack_count == 1 );
    CHECK( melee::combat_stats().damage_amount > 20 );
    CHECK( target.get_hp() < 480 );
    CHECK_FALSE( player.used_weapon() );
    player.cancel_activity();
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_knocks_light_survivor_aside_and_continues",
           "[mounted][charge][activity]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    player.set_dex_base( 30 );
    player.set_skill_level( skill_melee, 10 );
    player.set_skill_level( skill_stabbing, 10 );
    map &here = get_map();
    const tripoint_bub_ms start = player.pos_bub();
    for( int x = 1; x <= 4; ++x ) {
        here.ter_set( start + tripoint( x, 0, 0 ), ter_id( "t_floor" ) );
    }
    here.ter_set( start + tripoint( 2, 1, 0 ), ter_id( "t_floor" ) );
    here.ter_set( start + tripoint( 2, -1, 0 ), ter_id( "t_floor" ) );
    monster &target = spawn_test_monster( "mon_zombie", start + tripoint( 2, 0, 0 ) );
    target.set_hp( 500 );

    start_mounted_charge( player, horse );
    player.mind().activity.do_turn( player );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );

    CHECK( target.get_hp() < 500 );
    CHECK_FALSE( target.is_dead() );
    CHECK( ( target.pos_bub( here ) == start + tripoint( 2, 1, 0 ) ||
             target.pos_bub( here ) == start + tripoint( 2, -1, 0 ) ) );
    CHECK( player.pos_bub() == start + tripoint( 2, 0, 0 ) );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );
    CHECK( player.pos_bub() == start + tripoint( 3, 0, 0 ) );
    player.cancel_activity();
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_does_not_fling_heavy_corpse", "[mounted][charge][activity]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    player.set_dex_base( 30 );
    player.set_skill_level( skill_melee, 10 );
    player.set_skill_level( skill_stabbing, 10 );
    map &here = get_map();
    const tripoint_bub_ms start = player.pos_bub();
    monster &target = spawn_test_monster( "mon_moose", start + tripoint::east );
    target.set_hp( 1 );

    start_mounted_charge( player, horse );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );

    CHECK( target.is_dead() );
    CHECK( player.pos_bub() == start );
    CHECK_FALSE( player.mind().activity );
    bool corpse_at_impact = false;
    for( const item &ground_item : here.i_at( start + tripoint::east ) ) {
        corpse_at_impact |= ground_item.is_corpse() &&
                            ccb::domains::items::get_corpse_mon( ground_item ) == target.type;
    }
    CHECK( corpse_at_impact );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_fling_light_corpse_and_hits_next_monster",
           "[mounted][charge][activity]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    player.set_dex_base( 30 );
    player.set_skill_level( skill_melee, 10 );
    player.set_skill_level( skill_stabbing, 10 );
    map &here = get_map();
    const tripoint_bub_ms start = player.pos_bub();
    for( int x = 1; x <= 4; ++x ) {
        here.ter_set( start + tripoint( x, 0, 0 ), ter_id( "t_floor" ) );
    }
    here.ter_set( start + tripoint( 2, 1, 0 ), ter_id( "t_floor" ) );
    here.ter_set( start + tripoint( 2, -1, 0 ), ter_id( "t_floor" ) );
    monster &first = spawn_test_monster( "mon_zombie", start + tripoint( 2, 0, 0 ) );
    first.set_hp( 1 );
    monster &second = spawn_test_monster( "mon_zombie_hulk", start + tripoint( 3, 0, 0 ) );
    const int second_hp = second.get_hp();

    start_mounted_charge( player, horse );
    player.mind().activity.do_turn( player );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );
    REQUIRE( first.is_dead() );
    CHECK( player.pos_bub() == start + tripoint( 2, 0, 0 ) );
    bool corpse_aside = false;
    for( const int dy : {
             -1, 1
             } ) {
        for( const item &ground_item : here.i_at( start + tripoint( 2, dy, 0 ) ) ) {
            corpse_aside |= ground_item.is_corpse() &&
                            ccb::domains::items::get_corpse_mon( ground_item ) == first.type;
        }
    }
    CHECK( corpse_aside );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );
    CHECK( second.get_hp() < second_hp );
    CHECK_FALSE( player.mind().activity );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_moves_one_tile_and_stops_at_wall", "[mounted][charge][activity]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    map &here = get_map();
    const tripoint_bub_ms start = player.pos_bub();
    here.ter_set( start + tripoint::east, ter_id( "t_floor" ) );
    here.ter_set( start + tripoint( 2, 0, 0 ), ter_id( "t_wall" ) );

    start_mounted_charge( player, horse );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );
    CHECK( player.pos_bub() == start + tripoint::east );
    CHECK( horse.pos_bub( here ) == player.pos_bub() );
    REQUIRE( player.mind().activity );

    player.mind().activity.do_turn( player );
    CHECK( player.pos_bub() == start + tripoint::east );
    CHECK_FALSE( player.mind().activity );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_reaches_selected_endpoint", "[mounted][charge][activity]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    map &here = get_map();
    const tripoint_bub_ms start = player.pos_bub();
    const tripoint_bub_ms endpoint = start + tripoint( 15, 0, 0 );
    for( const tripoint_bub_ms &point : line_to( start, endpoint ) ) {
        here.ter_set( point, ter_id( "t_floor" ) );
    }
    const tripoint_abs_ms endpoint_abs = here.get_abs( endpoint );

    const item_location lance = player.get_wielded_item();
    REQUIRE( lance );
    player.set_moves( 100000 );
    player.assign_activity( mounted_charge_activity_actor(
                                here.get_abs( endpoint ), horse.uid().get_value(), lance->uid().get_value(),
                                player.pos_abs(), lance->typeId() ) );
    REQUIRE( player.mind().activity );

    for( int step = 0; step < 15 && player.mind().activity; ++step ) {
        player.mind().activity.do_turn( player );
    }

    CHECK_FALSE( player.mind().activity );
    CHECK( player.pos_abs() == endpoint_abs );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_attacks_friendly_creature", "[mounted][charge][activity]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    player.set_dex_base( 30 );
    player.set_skill_level( skill_melee, 10 );
    player.set_skill_level( skill_stabbing, 10 );
    const tripoint_bub_ms start = player.pos_bub();
    monster &pet = spawn_test_monster( "mon_dog", start + tripoint::east );
    pet.friendly = 1;
    pet.add_effect( effect_pet, 1_turns, true );
    melee::clear_stats();

    start_mounted_charge( player, horse );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );

    CHECK( player.pos_bub() == start + tripoint::east );
    CHECK( melee::combat_stats().attack_count == 1 );
    CHECK( pet.has_effect( effect_hit_by_player ) );
    CHECK( player.mind().activity );
    player.cancel_activity();
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_attacks_non_hostile_npc", "[mounted][charge][activity]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    player.set_skill_level( skill_melee, 10 );
    player.set_skill_level( skill_stabbing, 10 );
    const tripoint_bub_ms start = player.pos_bub();
    npc &target = spawn_npc( ( start + tripoint::east ).xy(), "test_talker" );
    REQUIRE_FALSE( target.is_enemy() );
    melee::clear_stats();

    start_mounted_charge( player, horse );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );

    CHECK( player.pos_bub() == start );
    CHECK( melee::combat_stats().attack_count == 1 );
    CHECK( target.is_enemy() );
    CHECK_FALSE( player.mind().activity );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_cooldown_starts_only_after_execution", "[mounted][charge][cooldown]" )
{
    restore_on_out_of_scope restore_time( calendar::turn );
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    map &here = get_map();
    const tripoint_bub_ms origin = player.pos_bub();
    for( int step = 1; step <= 4; ++step ) {
        here.ter_set( origin + tripoint( step, 0, 0 ), ter_id( "t_floor" ) );
    }
    REQUIRE( tec_mounted_charge->cooldown == 10_seconds );
    start_mounted_charge( player, horse );
    REQUIRE( player.mind().activity );
    CHECK( ccb::domains::character::technique_cooldown_remaining( player,
            tec_mounted_charge ) == 0_turns );

    SECTION( "canceling before movement does not start cooldown" ) {
        player.cancel_activity();
        CHECK( ccb::domains::character::technique_cooldown_remaining( player,
                tec_mounted_charge ) == 0_turns );
    }
    SECTION( "blocked first step does not start cooldown" ) {
        here.ter_set( origin + tripoint::east, ter_id( "t_wall" ) );
        player.mind().activity.do_turn( player );
        CHECK_FALSE( player.mind().activity );
        CHECK( ccb::domains::character::technique_cooldown_remaining( player,
                tec_mounted_charge ) == 0_turns );
    }
    SECTION( "movement starts one cooldown without interrupting the charge" ) {
        player.mind().activity.do_turn( player );
        REQUIRE( player.mind().activity );
        CHECK( player.pos_bub() == origin + tripoint::east );
        CHECK( ccb::domains::character::technique_cooldown_remaining( player,
                tec_mounted_charge ) == 10_seconds );
        CHECK_FALSE( avatar_action::mounted_charge_available( player ) );
        calendar::turn += 2_seconds;

        std::ostringstream serialized;
        JsonOut output( serialized );
        player.mind().activity.serialize( output );
        player.mind().activity.deserialize( json_loader::from_string( serialized.str() ).get_object() );
        REQUIRE( player.mind().activity );
        player.mind().activity.actor->start( player.mind().activity, player );
        REQUIRE( player.mind().activity );
        player.mind().activity.do_turn( player );
        CHECK( player.pos_bub() == origin + tripoint( 2, 0, 0 ) );
        CHECK( ccb::domains::character::technique_cooldown_remaining( player,
                tec_mounted_charge ) == 8_seconds );
        player.cancel_activity();
        CHECK( ccb::domains::character::technique_cooldown_remaining( player,
                tec_mounted_charge ) == 8_seconds );
        start_mounted_charge( player, horse );
        CHECK_FALSE( player.mind().activity );
        calendar::turn += 8_seconds;
        CHECK( avatar_action::mounted_charge_available( player ) );
    }
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_attack_starts_cooldown_without_a_movement_step",
           "[mounted][charge][cooldown]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    const tripoint_bub_ms origin = player.pos_bub();
    get_map().ter_set( origin + tripoint::east, ter_id( "t_floor" ) );
    spawn_test_monster( "mon_zombie_hulk", origin + tripoint::east );
    start_mounted_charge( player, horse );
    REQUIRE( player.mind().activity );
    player.mind().activity.do_turn( player );
    CHECK_FALSE( player.mind().activity );
    CHECK( player.pos_bub() == origin );
    CHECK( ccb::domains::character::technique_cooldown_remaining( player,
            tec_mounted_charge ) == 10_seconds );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "mounted_charge_activity_serializes_route_identity", "[mounted][charge][save]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    start_mounted_charge( player, horse );
    REQUIRE( player.mind().activity );

    std::ostringstream serialized;
    JsonOut output( serialized );
    player.mind().activity.serialize( output );
    JsonObject activity = json_loader::from_string( serialized.str() ).get_object();
    activity.allow_omitted_members();
    CHECK( activity.get_string( "type" ) == "ACT_MOUNTED_CHARGE" );

    JsonObject actor = activity.get_object( "actor" );
    actor.allow_omitted_members();
    CHECK( actor.get_string( "actor_type" ) == "ACT_MOUNTED_CHARGE" );
    JsonObject actor_data = actor.get_object( "actor_data" );
    actor_data.allow_omitted_members();
    tripoint_abs_ms destination;
    int completed_steps = -1;
    int64_t mount_uid = 0;
    int64_t weapon_uid = 0;
    itype_id item_type;
    actor_data.read( "destination", destination );
    actor_data.read( "completed_steps", completed_steps );
    actor_data.read( "mount_uid", mount_uid );
    actor_data.read( "weapon_uid", weapon_uid );
    actor_data.read( "charge_item_type", item_type );

    CHECK( destination == player.pos_abs() + tripoint( 4, 0, 0 ) );
    CHECK( completed_steps == 0 );
    CHECK( mount_uid == horse.uid().get_value() );
    CHECK( weapon_uid == player.get_wielded_item()->uid().get_value() );
    CHECK( item_type == itype_spear_steel );
    player.cancel_activity();
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "charge_spear_retains_reach_with_an_explicit_charge_profile", "[mounted][charge][json]" )
{
    const item spear( itype_spear_steel );
    REQUIRE( spear.type != nullptr );
    REQUIRE( spear.type->mounted_charge.has_value() );
    CHECK( spear.type->mounted_charge->max_steps == 15 );
    CHECK( spear.type->mounted_charge->damage_type == "stab" );
    CHECK( spear.type->mounted_charge->multiplier_per_step == Approx( 0.10f ) );
    CHECK( spear.type->mounted_charge->max_multiplier == Approx( 1.50f ) );
    CHECK( spear.has_flag( flag_REACH_ATTACK ) );
    CHECK( !spear.has_flag( flag_POLEARM ) );
}

TEST_CASE( "mounted_charge_damage_tracks_mount_speed_and_gait_after_full_runup",
           "[mounted][charge][damage][lua]" )
{
    avatar &player = get_avatar();
    monster &horse = setup_mounted_lance( player );
    const mounted_charge_profile &profile = *player.get_wielded_item()->type->mounted_charge;
    REQUIRE( tec_mounted_charge.is_valid() );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    CHECK( tec_mounted_charge->lua_platform_charge_damage_handler == "ccb_mounted_charge_damage" );
#endif
    player.set_movement_mode( move_mode_walk );
    const float walking = tec_mounted_charge->charge_damage_multiplier( player, profile, 15 );
    CHECK( walking == Approx( mounted_charge_multiplier( profile, 15,
                              ccb::domains::character::mount_speed( player ) ) ) );

    player.set_movement_mode( move_mode_run );
    const float trotting = tec_mounted_charge->charge_damage_multiplier( player, profile, 15 );
    CHECK( trotting > walking );
    CHECK( trotting < profile.max_multiplier );
    CHECK( trotting == Approx( mounted_charge_multiplier( profile, 15,
                               ccb::domains::character::mount_speed( player ) ) ) );
    CHECK( tec_mounted_charge->charge_damage_multiplier( player, profile, 0 ) == 1.0f );

    horse.set_speed_base( horse.get_speed_base() / 2 );
    CHECK( tec_mounted_charge->charge_damage_multiplier( player, profile, 15 ) < walking );
    CHECK( tec_mounted_charge->charge_damage_multiplier( player, profile, 15 ) ==
           Approx( mounted_charge_multiplier( profile, 15,
                   ccb::domains::character::mount_speed( player ) ) ) );

    ma_technique fallback_technique = *tec_mounted_charge;
    fallback_technique.lua_platform_mod = "missing-charge-damage-owner";
    fallback_technique.lua_platform_charge_damage_handler = "missing";
    CHECK( fallback_technique.charge_damage_multiplier( player, profile, 15 ) ==
           Approx( mounted_charge_multiplier( profile, 15,
                   ccb::domains::character::mount_speed( player ) ) ) );
}

TEST_CASE( "mounted_saber_loads_a_short_cut_profile", "[mounted][charge][json]" )
{
    const item saber( itype_mc_cavalry_sabre );
    REQUIRE( saber.type != nullptr );
    REQUIRE( saber.type->mounted_charge.has_value() );
    CHECK( saber.type->mounted_charge->max_steps == 15 );
    CHECK( saber.type->mounted_charge->damage_type == "cut" );
    CHECK( saber.type->mounted_charge->multiplier_per_step == Approx( 0.08f ) );
    CHECK( saber.type->mounted_charge->max_multiplier == Approx( 1.30f ) );
    CHECK( !saber.has_flag( flag_POLEARM ) );
}

TEST_CASE( "mounted_saber_charge_scales_cut_damage_only", "[mounted][charge][damage]" )
{
    avatar &player = get_avatar();
    setup_mounted_weapon( player, itype_mc_cavalry_sabre );
    const item &saber = *player.get_wielded_item();
    REQUIRE( saber.type->mounted_charge.has_value() );

    const auto roll = [&]() {
        damage_instance result;
        ccb::domains::character::roll_all_damage( player,  false, result, true, saber,
                attack_vector_id::NULL_ID(),
                sub_bodypart_str_id::NULL_ID(), nullptr, body_part_torso );
        return result;
    };
    const damage_instance ordinary = roll();
    REQUIRE( ordinary.type_damage( damage_cut ) > 0.0f );
    ccb::domains::character::set_mounted_charge_damage_multiplier( player,  damage_cut,
            mounted_charge_multiplier( *saber.type->mounted_charge, 1, 300 ) );
    const damage_instance charged = roll();
    ccb::domains::character::clear_mounted_charge_stab_multiplier( player );
    const damage_instance restored = roll();

    CHECK( charged.type_damage( damage_cut ) ==
           Approx( ordinary.type_damage( damage_cut ) * 1.08f ) );
    CHECK( charged.type_damage( damage_bash ) ==
           Approx( ordinary.type_damage( damage_bash ) ) );
    CHECK( charged.type_damage( damage_stab ) ==
           Approx( ordinary.type_damage( damage_stab ) ) );
    CHECK( restored.type_damage( damage_cut ) ==
           Approx( ordinary.type_damage( damage_cut ) ) );
    ccb::domains::character::forced_dismount( player );
}
