#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/items/fault.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_source.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/iuse/iuse_actor_combat_medical.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/iuse/iuse.h"
#include "domains/map/point.h"
#include "domains/systems/value_ptr.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "activities/repair_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_vision_ops.h"

static const activity_id ACT_MEND_ITEM( "ACT_MEND_ITEM" );
static const activity_id ACT_REPAIR_ITEM( "ACT_REPAIR_ITEM" );
static const fault_fix_id fault_fix_mend_blade_grind( "mend_blade_grind" );
static const fault_fix_id
fault_fix_mend_fault_fail_to_feed_manual_feed( "mend_fault_fail_to_feed_manual_feed" );
static const fault_fix_id fault_fix_mend_spearhead_grind( "mend_spearhead_grind" );
static const fault_fix_id fault_fix_mend_spearhead_straighten( "mend_spearhead_straighten" );
static const fault_id fault_blade_cracked( "fault_blade_cracked" );
static const fault_id fault_blade_rolled_edge( "fault_blade_rolled_edge" );
static const fault_id fault_fail_to_feed( "fault_fail_to_feed" );
static const fault_id fault_spearhead_bent_socket( "fault_spearhead_bent_socket" );
static const fault_id fault_spearhead_chipping( "fault_spearhead_chipping" );
static const fault_id fault_spearhead_warped( "fault_spearhead_warped" );
static const flag_id json_flag_FILTHY( "FILTHY" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_esbit_stove( "esbit_stove" );
static const itype_id itype_glock_19( "glock_19" );
static const itype_id itype_integrated_welder( "integrated_welder" );
static const itype_id itype_knife_combat( "knife_combat" );
static const itype_id itype_magazine_battery_mod( "magazine_battery_mod" );
static const itype_id itype_mc_steel_chunk( "mc_steel_chunk" );
static const itype_id itype_metal_honing_rod( "metal_honing_rod" );
static const itype_id itype_motor( "motor" );
static const itype_id itype_qt_spear_steel( "qt_spear_steel" );
static const itype_id itype_small_storage_battery( "small_storage_battery" );
static const itype_id itype_welding_kit( "welding_kit" );
static const ter_str_id ter_t_wall( "t_wall" );

static item welding_kit( int charges = 1000 )
{
    item tool( itype_welding_kit );
    REQUIRE( tool.put_in( item( itype_magazine_battery_mod ), pocket_type::MOD ).success() );
    item battery( itype_small_storage_battery );
    battery.ammo_set( battery.ammo_default(), charges );
    REQUIRE( tool.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    return tool;
}

static item_location damaged_spear( Character &you )
{
    // Relevant fields from the reported save: ordinary damage, no degradation or faults.
    item spear;
    spear.deserialize( json_loader::from_string(
                           R"({"typeid":"qt_spear_steel","damaged":2000})" ).get_object() );
    REQUIRE( you.wield( spear ) );
    return you.get_wielded_item();
}

static void supply_repair_materials( Character &you )
{
    const repair_item_actor *actor = dynamic_cast<const repair_item_actor *>(
                                         itype_welding_kit->get_use( "repair_metal" )->get_actor_ptr() );
    REQUIRE( actor );
    you.set_skill_level( actor->used_skill, 10 );
    for( int n = 0; n < 30; ++n ) {
        get_map().add_item_or_charges( you.pos_bub(), item( itype_mc_steel_chunk ) );
    }
    you.invalidate_crafting_inventory();
}

TEST_CASE( "item_repair_menu_starts_ordinary_damage_repair", "[item][repair][repair_menu]" )
{
    clear_avatar();
    clear_map_without_vision();
    set_time_to_day();
    Character &you = get_player_character();
    item_location target = damaged_spear( you );
    supply_repair_materials( you );
    const item_location tool = you.i_add( welding_kit() );

    REQUIRE( target->typeId() == itype_qt_spear_steel );
    REQUIRE( target->damage() == 2000 );
    REQUIRE( target->degradation() == 0 );
    REQUIRE( target->faults.empty() );
    ccb::domains::character::mend_item( you,  item_location( target ), false );
    REQUIRE( you.mind().activity.id() == ACT_REPAIR_ITEM );
    const auto *repair = dynamic_cast<const repair_activity_actor *>( you.mind().activity.actor.get() );
    REQUIRE( repair );
    REQUIRE( repair->preferred_target );
    CHECK( resolve_item_source( you, get_map(), repair->source.portable ) == tool );
    CHECK( item_repair::resolve_target( you, get_map(), *repair->preferred_target ) == target );
    CHECK( repair->source.method == "repair_metal" );
    CHECK( repair->waiting );
    CHECK_FALSE( repair->choice );
}

TEST_CASE( "item_repair_tools_preserve_tool_and_material_requirements",
           "[item][repair][repair_menu]" )
{
    clear_avatar();
    clear_map_without_vision();
    set_time_to_day();
    Character &you = get_player_character();
    item_location target = damaged_spear( you );
    item tool = welding_kit();
    bool available = true;
    bool discoverable = true;

    SECTION( "carried_tool" ) {
        supply_repair_materials( you );
        you.i_add( tool );
    }
    SECTION( "tool_inside_a_worn_pocket" ) {
        supply_repair_materials( you );
        REQUIRE( you.wear_item( item( itype_debug_backpack ), false ) );
        const item_location stored = you.i_add( tool, true, nullptr, nullptr, false, false );
        REQUIRE( stored.has_parent() );
    }
    SECTION( "ground_tool" ) {
        supply_repair_materials( you );
        get_map().add_item_or_charges( you.pos_bub(), tool );
    }
    SECTION( "missing_components" ) {
        you.i_add( tool );
        available = false;
    }
    SECTION( "no_power" ) {
        supply_repair_materials( you );
        you.i_add( welding_kit( 0 ) );
        available = false;
    }
    SECTION( "integrated_welder_does_not_repair_tempered_steel" ) {
        supply_repair_materials( you );
        you.i_add( item( itype_integrated_welder ) );
        discoverable = false;
    }
    SECTION( "out_of_reach" ) {
        supply_repair_materials( you );
        get_map().add_item_or_charges( you.pos_bub() + point( 2, 0 ), tool );
        discoverable = false;
    }
    SECTION( "behind_a_wall" ) {
        supply_repair_materials( you );
        const tripoint_bub_ms pos = you.pos_bub() + point::east;
        get_map().ter_set( pos, ter_t_wall );
        get_map().add_item_or_charges( pos, tool );
        discoverable = false;
    }
    you.invalidate_crafting_inventory();
    const std::vector<item_repair::tool_option> options = item_repair::tools_for( you, target );
    if( !discoverable ) {
        CHECK( options.empty() );
    } else {
        REQUIRE( options.size() == 1 );
        CHECK( options[0].available == available );
        if( available ) {
            REQUIRE( item_repair::start( you, target, options[0] ) );
            const auto *repair = dynamic_cast<const repair_activity_actor *>( you.mind().activity.actor.get() );
            REQUIRE( repair );
            REQUIRE( repair->preferred_target );
            CHECK( resolve_item_source( you, get_map(), repair->source.portable ) == options[0].tool );
            CHECK( item_repair::resolve_target( you, get_map(), *repair->preferred_target ) == target );
        }
    }
    if( !discoverable || !available ) {
        ccb::domains::character::mend_item( you,  item_location( target ), false );
        CHECK( you.mind().activity.is_null() );
        CHECK( target->damage() == 2000 );
    }
}

TEST_CASE( "item_repair_fault_mending_remains_available", "[item][repair][repair_menu]" )
{
    clear_avatar();
    clear_map_without_vision();
    set_time_to_day();
    Character &you = get_player_character();
    item_location target = damaged_spear( you );
    supply_repair_materials( you );
    you.i_add( welding_kit() );
    ccb::domains::items::set_fault( *(target),  fault_spearhead_bent_socket, true, nullptr, true );
    REQUIRE( ccb::domains::items::has_fault( *(target),  fault_spearhead_bent_socket ) );
    ccb::domains::character::mend_item( you,  item_location( target ), false );
    CHECK( you.mind().activity.id() == ACT_MEND_ITEM );
}

TEST_CASE( "item_repair_restores_faultless_combat_wear_to_full", "[item][repair][repair_menu]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_npcs();
    const on_out_of_scope cleanup( []() {
        clear_npcs();
    } );
    set_time_to_day();
    npc &you = spawn_npc( point_bub_ms( 60, 60 ), "test_talker" );
    clear_character( you, true );
    ccb::domains::maps::build_map_cache( get_map(),  you.posz() );
    REQUIRE( you.fine_detail_vision_mod() <= 4 );
    REQUIRE( you.wear_item( item( itype_debug_backpack ), false ) );
    item_location target = damaged_spear( you );
    supply_repair_materials( you );
    item_location tool = you.i_add( welding_kit(), true, nullptr, nullptr, false, false );
    REQUIRE( tool );
    REQUIRE( target );
    const repair_item_actor *actor = dynamic_cast<const repair_item_actor *>(
                                         tool->get_use( "repair_metal" )->get_actor_ptr() );
    REQUIRE( actor );
    restore_on_out_of_scope<cata_default_random_engine> restore_engine( rng_get_engine() );
    const unsigned seed = 20261012;
    CAPTURE( seed );
    rng_set_engine_seed( seed );

    // The saved state and two later wear/repair cycles use the normal repair activity.
    for( int cycle = 0; cycle < 3; ++cycle ) {
        if( cycle > 0 ) {
            // Accelerate wear attempts, without changing the actual fault selection rules.
            for( int attempt = 0; attempt < 30 && target->damage() == 0; ++attempt ) {
                ccb::domains::character::handle_melee_wear( you,  target, 100000.0f );
                REQUIRE( target );
                if( !target->faults.empty() ) {
                    // Discard faulted samples to exercise ordinary damage specifically.
                    you.remove_weapon();
                    item fresh( itype_qt_spear_steel );
                    REQUIRE( you.wield( fresh ) );
                    target = you.get_wielded_item();
                }
            }
        }
        REQUIRE( target->damage() > 0 );
        REQUIRE( target->degradation() == 0 );
        REQUIRE( target->faults.empty() );
        REQUIRE( actor->repair_chance( you, *target, repair_item_actor::RT_REPAIR ).second == 0.0f );
        const int charge_before = tool->ammo_remaining();
        you.set_moves( 100 );
        REQUIRE( actor->can_use_tool( you, *tool, false ) );
        REQUIRE( actor->can_repair_target( you, *target, false, true ) );
        ccb::domains::character::mend_item( you,  item_location( target ), false );
        REQUIRE( you.mind().activity.id() == ACT_REPAIR_ITEM );
        auto *repair = dynamic_cast<repair_activity_actor *>( you.mind().activity.actor.get() );
        REQUIRE( repair );
        REQUIRE( repair->preferred_target );
        repair_activity_choice choice;
        choice.target = repair->preferred_target->source;
        choice.repeat = static_cast<int>( repair_repeat::FULL );
        choice.material = { usage_from::map, item_comp( itype_mc_steel_chunk, 1 ) };
        REQUIRE( repair->apply_choice( you, choice ) );
        for( int attempt = 0; attempt < 100 && you.mind().activity && !repair->waiting; ++attempt ) {
            repair->finish( you.mind().activity, you );
            if( you.mind().activity && !repair->waiting ) {
                CHECK( you.mind().activity.moves_left == actor->move_cost );
            }
        }
        CHECK( ( !you.mind().activity || repair->waiting ) );
        you.cancel_activity();
        CHECK( target->damage() == 0 );
        CHECK( target->degradation() == 0 );
        CHECK( target->faults.empty() );
        CHECK( tool->ammo_remaining() < charge_before );
    }
}

// Complete the real activity so requirements, fault removal and durability changes run.
static void finish_mending( Character &you, const item_location &target,
                            const fault_id &fault, const fault_fix_id &fix )
{
    REQUIRE( ccb::domains::items::has_fault( *(target),  fault ) );
    you.assign_activity( mend_item_activity_actor( fix->time, target, fault, fix ) );
    you.mind().activity.actor->finish( you.mind().activity, you );
    REQUIRE( you.mind().activity.is_null() );
}

TEST_CASE( "item_mending_restores_residual_wear_after_the_last_fault",
           "[item][repair][repair_menu][mending]" )
{
    clear_avatar();
    clear_map_without_vision();
    set_time_to_day();
    Character &you = get_player_character();
    item_location target = damaged_spear( you );

    for( const int damage : {
             1000, 1250, 2000, 3250
         } ) {
        CAPTURE( damage );
        // Reduced fault rates and blocked faults leave more wear than faults.
        // Reuse one weapon through repeated cycles, without a separate repair kit.
        ccb::domains::items::force_set_damage( *(target),  damage );
        REQUIRE( ccb::domains::items::set_fault( *(target),  fault_spearhead_bent_socket, false, nullptr, true ) );
        finish_mending( you, target, fault_spearhead_bent_socket,
                        fault_fix_mend_spearhead_straighten );
        CHECK( target->faults.empty() );
        CHECK( target->degradation() == 0 );
        CHECK( target->damage() == 0 );
    }
}

TEST_CASE( "item_mending_restores_residual_wear_only_after_all_mechanical_faults",
           "[item][repair][repair_menu][mending]" )
{
    clear_avatar();
    clear_map_without_vision();
    set_time_to_day();
    Character &you = get_player_character();
    item_location target = damaged_spear( you );
    ccb::domains::items::force_set_damage( *(target),  3250 );
    REQUIRE( ccb::domains::items::set_fault( *(target),  fault_spearhead_bent_socket, false, nullptr, true ) );
    REQUIRE( ccb::domains::items::set_fault( *(target),  fault_spearhead_chipping, false, nullptr, true ) );
    REQUIRE( ccb::domains::items::set_fault( *(target),  fault_spearhead_warped, false, nullptr, true ) );
    get_map().add_item_or_charges( you.pos_bub(), item( itype_metal_honing_rod ) );
    you.invalidate_crafting_inventory();

    finish_mending( you, target, fault_spearhead_bent_socket,
                    fault_fix_mend_spearhead_straighten );
    CHECK( target->damage() == 2250 );
    CHECK( ccb::domains::items::has_fault( *(target),  fault_spearhead_chipping ) );
    CHECK( ccb::domains::items::has_fault( *(target),  fault_spearhead_warped ) );
    finish_mending( you, target, fault_spearhead_chipping, fault_fix_mend_spearhead_grind );
    CHECK( target->faults.empty() );
    CHECK( target->damage() == 0 );
}

TEST_CASE( "item_mending_preserves_requirements_for_full_repair",
           "[item][repair][repair_menu][mending]" )
{
    clear_avatar();
    clear_map_without_vision();
    set_time_to_day();
    Character &you = get_player_character();
    item_location target = damaged_spear( you );
    REQUIRE( ccb::domains::items::set_fault( *(target),  fault_spearhead_chipping, false, nullptr, true ) );

    finish_mending( you, target, fault_spearhead_chipping, fault_fix_mend_spearhead_grind );
    CHECK( target->damage() == 2000 );
    CHECK( ccb::domains::items::has_fault( *(target),  fault_spearhead_chipping ) );
    get_map().add_item_or_charges( you.pos_bub(), item( itype_metal_honing_rod ) );
    you.invalidate_crafting_inventory();
    finish_mending( you, target, fault_spearhead_chipping, fault_fix_mend_spearhead_grind );
    CHECK( target->faults.empty() );
    CHECK( target->damage() == 0 );
}

TEST_CASE( "item_mending_does_not_bypass_irreparable_faults",
           "[item][repair][repair_menu][mending]" )
{
    clear_avatar();
    clear_map_without_vision();
    set_time_to_day();
    Character &you = get_player_character();
    item knife( itype_knife_combat );
    REQUIRE( you.wield( knife ) );
    item_location target = you.get_wielded_item();
    ccb::domains::items::force_set_damage( *(target),  3250 );
    REQUIRE( ccb::domains::items::set_fault( *(target),  fault_blade_cracked, false, nullptr, true ) );
    REQUIRE( fault_blade_cracked->get_fixes().empty() );
    REQUIRE( ccb::domains::items::set_fault( *(target),  fault_blade_rolled_edge, false, nullptr, true ) );
    get_map().add_item_or_charges( you.pos_bub(), item( itype_metal_honing_rod ) );
    you.invalidate_crafting_inventory();

    finish_mending( you, target, fault_blade_rolled_edge, fault_fix_mend_blade_grind );
    CHECK_FALSE( ccb::domains::items::has_fault( *(target),  fault_blade_rolled_edge ) );
    CHECK( ccb::domains::items::has_fault( *(target),  fault_blade_cracked ) );
    CHECK( target->degradation() == fault_blade_cracked->degradation_mod() );
    CHECK( target->damage() == 2250 );
}

TEST_CASE( "item_mending_a_gun_malfunction_does_not_restore_durability",
           "[item][repair][repair_menu][mending]" )
{
    clear_avatar();
    clear_map_without_vision();
    set_time_to_day();
    Character &you = get_player_character();
    item gun( itype_glock_19 );
    REQUIRE( you.wield( gun ) );
    item_location target = you.get_wielded_item();
    ccb::domains::items::force_set_damage( *(target),  2000 );
    REQUIRE( ccb::domains::items::set_fault( *(target),  fault_fail_to_feed, true, nullptr, true ) );

    finish_mending( you, target, fault_fail_to_feed,
                    fault_fix_mend_fault_fail_to_feed_manual_feed );
    CHECK( target->faults.empty() );
    CHECK( target->damage() == 2000 );
}

TEST_CASE( "motor_repair_material_check_reports_shortages", "[item][repair][repair_materials]" )
{
    const bool filthy_target = GENERATE( false, true );
    const bool filthy_material = GENERATE( false, true );
    CAPTURE( filthy_target, filthy_material );
    for( const int shortage : {
             12, 1, 0
         } ) {
        DYNAMIC_SECTION( "shortage=" << shortage ) {
            clear_avatar();
            clear_map_without_vision();
            Character &you = get_player_character();
            item motor( itype_motor );
            ccb::domains::items::force_set_damage( motor, 2000 );
            if( filthy_target ) {
                motor.set_flag( json_flag_FILTHY );
            }
            const auto *actor = dynamic_cast<const repair_item_actor *>(
                                    itype_welding_kit->get_use( "repair_metal" )->get_actor_ptr() );
            REQUIRE( actor );
            const int count = std::max<int>( 1, std::ceil( ccb::domains::items::base_volume( motor ) *
                                             actor->cost_scaling / 250_ml ) );
            REQUIRE( count == 12 );
            const auto materials = actor->get_valid_repair_materials( motor );
            REQUIRE_FALSE( materials.empty() );
            for( int index = 0; index < count - shortage; ++index ) {
                item material( *materials.begin() );
                if( filthy_material ) {
                    material.set_flag( json_flag_FILTHY );
                }
                get_map().add_item_or_charges( you.pos_bub(), material );
            }
            you.invalidate_crafting_inventory();
            CHECK( actor->can_repair_target( you, motor, false, false ) );
            Messages::clear_messages();
            const bool available = shortage == 0 && ( filthy_target || !filthy_material );
            CHECK( actor->can_repair_target( you, motor, true, true ) == available );
            if( !available ) {
                const int available_count = filthy_target || !filthy_material ? count - shortage : 0;
                const std::string expected_counts = "Have: " + std::to_string( available_count ) +
                                                    ", need: " + std::to_string( count );
                bool shortage_message = false;
                for( const auto &message : Messages::recent_messages( 10 ) ) {
                    shortage_message |= message.second.find( "don't have enough clean" ) != std::string::npos &&
                                        message.second.find( expected_counts ) != std::string::npos;
                }
                CHECK( shortage_message );
            }
            CHECK( motor.damage() == 2000 );
        }
    }
}

TEST_CASE( "charge_counted_repair_materials_respect_cleanliness",
           "[item][repair][repair_materials]" )
{
    const bool filthy_target = GENERATE( false, true );
    const bool filthy_material = GENERATE( false, true );
    const bool sufficient = GENERATE( false, true );
    CAPTURE( filthy_target, filthy_material, sufficient );
    clear_avatar();
    clear_map_without_vision();
    Character &you = get_player_character();
    item target( itype_esbit_stove );
    ccb::domains::items::force_set_damage( target, 2000 );
    if( filthy_target ) {
        target.set_flag( json_flag_FILTHY );
    }
    const auto *actor = dynamic_cast<const repair_item_actor *>(
                            itype_welding_kit->get_use( "repair_metal" )->get_actor_ptr() );
    REQUIRE( actor );
    const std::set<itype_id> materials = actor->get_valid_repair_materials( target );
    REQUIRE( materials.size() == 1 );
    REQUIRE( item::count_by_charges( *materials.begin() ) );
    const int count = std::max<int>( 1, std::ceil( ccb::domains::items::base_volume( target ) *
                                     actor->cost_scaling / 250_ml ) );
    if( sufficient ) {
        item material( *materials.begin(), calendar::turn, count );
        if( filthy_material ) {
            material.set_flag( json_flag_FILTHY );
        }
        get_map().add_item_or_charges( you.pos_bub(), material );
    }
    you.invalidate_crafting_inventory();
    CHECK( actor->can_repair_target( you, target, false, false ) );
    Messages::clear_messages();
    const bool available = sufficient && ( filthy_target || !filthy_material );
    CHECK( actor->can_repair_target( you, target, true, true ) == available );
    if( !available ) {
        const std::string expected_counts = "Have: 0, need: " + std::to_string( count );
        bool shortage_message = false;
        for( const auto &message : Messages::recent_messages( 10 ) ) {
            shortage_message |= message.second.find( "don't have enough clean" ) != std::string::npos &&
                                message.second.find( expected_counts ) != std::string::npos;
        }
        CHECK( shortage_message );
    }
    CHECK( target.damage() == 2000 );
}
