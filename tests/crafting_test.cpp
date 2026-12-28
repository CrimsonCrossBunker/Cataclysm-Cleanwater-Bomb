#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_result_state.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/npc/npc.h"
#include "options_helpers.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "rng_helpers.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const activity_id ACT_CRAFT( "ACT_CRAFT" );

static const crafting_category_id crafting_category_CC_FOOD( "CC_FOOD" );

static const faction_id faction_free_merchants( "free_merchants" );

static const flag_id json_flag_HIDDEN_POISON( "HIDDEN_POISON" );
static const flag_id json_flag_ITEM_BROKEN( "ITEM_BROKEN" );
static const flag_id json_flag_USE_UPS( "USE_UPS" );

static const furn_str_id furn_f_smoking_rack( "f_smoking_rack" );
static const furn_str_id furn_f_solar_cooker( "f_solar_cooker" );

static const itype_id itype_2x4( "2x4" );
static const itype_id itype_UPS_ON( "UPS_ON" );
static const itype_id itype_UPS_off( "UPS_off" );
static const itype_id itype_amplifier( "amplifier" );
static const itype_id itype_awl_bone( "awl_bone" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_battery_ups( "battery_ups" );
static const itype_id itype_blade( "blade" );
static const itype_id itype_bottle_glass( "bottle_glass" );
static const itype_id itype_bottle_plastic( "bottle_plastic" );
static const itype_id itype_brewing_cookbook( "brewing_cookbook" );
static const itype_id itype_cable( "cable" );
static const itype_id itype_candle( "candle" );
static const itype_id itype_cash_card( "cash_card" );
static const itype_id itype_charcoal( "charcoal" );
static const itype_id itype_cheese( "cheese" );
static const itype_id itype_chisel( "chisel" );
static const itype_id itype_craft( "craft" );
static const itype_id itype_cudgel( "cudgel" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_dehydrator( "dehydrator" );
static const itype_id itype_eink_tablet_pc( "eink_tablet_pc" );
static const itype_id itype_fake_anvil( "fake_anvil" );
static const itype_id itype_fake_solar_cooker( "fake_solar_cooker" );
static const itype_id itype_gasoline( "gasoline" );
static const itype_id itype_hacksaw( "hacksaw" );
static const itype_id itype_hammer( "hammer" );
static const itype_id itype_heavy_atomic_battery_cell( "heavy_atomic_battery_cell" );
static const itype_id itype_hotplate( "hotplate" );
static const itype_id itype_jar_glass_sealed( "jar_glass_sealed" );
static const itype_id itype_kevlar_shears( "kevlar_shears" );
static const itype_id itype_knife_huge( "knife_huge" );
static const itype_id itype_knife_small( "knife_small" );
static const itype_id itype_light_bulb( "light_bulb" );
static const itype_id itype_macaroni_raw( "macaroni_raw" );
static const itype_id itype_manual_electronics( "manual_electronics" );
static const itype_id itype_manual_tailor( "manual_tailor" );
static const itype_id itype_meat( "meat" );
static const itype_id itype_motor_micro( "motor_micro" );
static const itype_id itype_oil_cooker( "oil_cooker" );
static const itype_id itype_plastic_chunk( "plastic_chunk" );
static const itype_id itype_pockknife( "pockknife" );
static const itype_id itype_polycarbonate_sheet( "polycarbonate_sheet" );
static const itype_id itype_popcan_stove( "popcan_stove" );
static const itype_id itype_pot( "pot" );
static const itype_id itype_pot_canning( "pot_canning" );
static const itype_id itype_power_supply( "power_supply" );
static const itype_id itype_razor_blade( "razor_blade" );
static const itype_id itype_razor_shaving( "razor_shaving" );
static const itype_id itype_scissors( "scissors" );
static const itype_id itype_scrap( "scrap" );
static const itype_id itype_screwdriver( "screwdriver" );
static const itype_id itype_sewing_kit( "sewing_kit" );
static const itype_id itype_sheet_cotton( "sheet_cotton" );
static const itype_id itype_solder_wire( "solder_wire" );
static const itype_id itype_soldering_iron( "soldering_iron" );
static const itype_id itype_soldering_iron_portable( "soldering_iron_portable" );
static const itype_id itype_test_cracklins( "test_cracklins" );
static const itype_id itype_test_gum( "test_gum" );
static const itype_id itype_test_rot_a( "test_rot_a" );
static const itype_id itype_test_rot_b( "test_rot_b" );
static const itype_id itype_test_rot_result( "test_rot_result" );
static const itype_id itype_test_storage_battery( "test_storage_battery" );
static const itype_id itype_test_ups( "test_ups" );
static const itype_id itype_thread( "thread" );
static const itype_id itype_vac_mold( "vac_mold" );
static const itype_id itype_water( "water" );
static const itype_id itype_water_clean( "water_clean" );
static const itype_id itype_water_faucet( "water_faucet" );
static const itype_id itype_welder( "welder" );
static const itype_id itype_wrench( "wrench" );

static const morale_type morale_food_good( "morale_food_good" );

static const proficiency_id proficiency_prof_carving( "prof_carving" );

static const quality_id qual_ANVIL( "ANVIL" );
static const quality_id qual_BOIL( "BOIL" );
static const quality_id qual_CHISEL( "CHISEL" );
static const quality_id qual_CUT( "CUT" );
static const quality_id qual_FABRIC_CUT( "FABRIC_CUT" );
static const quality_id qual_HAMMER( "HAMMER" );
static const quality_id qual_LEATHER_AWL( "LEATHER_AWL" );
static const quality_id qual_SAW_M( "SAW_M" );
static const quality_id qual_SEW( "SEW" );
static const quality_id qual_WRENCH( "WRENCH" );

static const recipe_id recipe_2byarm_guard( "2byarm_guard" );
static const recipe_id recipe_armguard_acidchitin( "armguard_acidchitin" );
static const recipe_id recipe_armguard_chitin( "armguard_chitin" );
static const recipe_id recipe_armguard_larmor( "armguard_larmor" );
static const recipe_id recipe_armguard_metal( "armguard_metal" );
static const recipe_id recipe_armor_hc_armguard( "armor_hc_armguard" );
static const recipe_id recipe_balclava( "balclava" );
static const recipe_id recipe_blanket_blanket_makeshift( "blanket_blanket_makeshift" );
static const recipe_id recipe_brew_mead( "brew_mead" );
static const recipe_id recipe_brew_rum( "brew_rum" );
static const recipe_id recipe_carver_off_test( "carver_off_test" );
static const recipe_id recipe_cudgel_simple( "cudgel_simple" );
static const recipe_id recipe_cudgel_slow( "cudgel_slow" );
static const recipe_id recipe_cudgel_test_charged_fast( "cudgel_test_charged_fast" );
static const recipe_id
recipe_cudgel_test_charged_fast_stepless( "cudgel_test_charged_fast_stepless" );
static const recipe_id recipe_cudgel_test_steps_basic( "cudgel_test_steps_basic" );
static const recipe_id recipe_cudgel_test_steps_charged( "cudgel_test_steps_charged" );
static const recipe_id recipe_cudgel_test_steps_dual_charged( "cudgel_test_steps_dual_charged" );
static const recipe_id recipe_cudgel_test_steps_two_tools( "cudgel_test_steps_two_tools" );
static const recipe_id recipe_dry_meat( "dry_meat" );
static const recipe_id recipe_fishing_hook_basic( "fishing_hook_basic" );
static const recipe_id recipe_helmet_kabuto( "helmet_kabuto" );
static const recipe_id recipe_helmet_scavenger_debug( "helmet_scavenger_debug" );
static const recipe_id recipe_leather_belt( "leather_belt" );
static const recipe_id recipe_longbow( "longbow" );
static const recipe_id recipe_macaroni_cooked( "macaroni_cooked" );
static const recipe_id recipe_magazine_battery_light_mod( "magazine_battery_light_mod" );
static const recipe_id recipe_makeshift_funnel( "makeshift_funnel" );
static const recipe_id recipe_sushi_rice( "sushi_rice" );
static const recipe_id
recipe_test_rot_result_raw_rot_auto_raw( "test_rot_result_raw_rot_auto_raw" );
static const recipe_id recipe_test_rot_result_rot_auto_blend( "test_rot_result_rot_auto_blend" );
static const recipe_id recipe_test_rot_result_rot_fresh( "test_rot_result_rot_fresh" );
static const recipe_id recipe_test_rot_result_rot_max( "test_rot_result_rot_max" );
static const recipe_id
recipe_test_rot_result_rot_preserve_blend( "test_rot_result_rot_preserve_blend" );
static const recipe_id recipe_test_rot_result_rot_shortest( "test_rot_result_rot_shortest" );
static const recipe_id recipe_test_rot_result_rot_weighted( "test_rot_result_rot_weighted" );
static const recipe_id
recipe_test_rot_result_short_rot_auto_gate( "test_rot_result_short_rot_auto_gate" );
static const recipe_id recipe_test_tallow( "test_tallow" );
static const recipe_id recipe_test_tallow2( "test_tallow2" );
static const recipe_id recipe_test_waist_apron_long( "test_waist_apron_long" );
static const recipe_id
recipe_test_waist_apron_long_pink_apron_cotton( "test_waist_apron_long_pink_apron_cotton" );
static const recipe_id
recipe_test_xl_waist_apron_long_pink_apron_cotton( "test_xl_waist_apron_long_pink_apron_cotton" );
static const recipe_id recipe_vambrace_larmor( "vambrace_larmor" );
static const recipe_id recipe_water_clean( "water_clean" );

static const skill_id skill_fabrication( "fabrication" );
static const skill_id skill_survival( "survival" );

static const trait_id trait_DEBUG_CNF( "DEBUG_CNF" );

static const vpart_id vpart_ap_test_storage_battery( "ap_test_storage_battery" );
static const vpart_id vpart_water_faucet( "water_faucet" );

static const vproto_id vehicle_prototype_test_rv( "test_rv" );

static const weather_type_id weather_cloudy( "cloudy" );

TEST_CASE( "recipe_subset" )
{
    recipe_subset subset;

    REQUIRE( subset.size() == 0 );
    GIVEN( "a recipe of rum" ) {
        const recipe *r = &recipe_brew_rum.obj();

        WHEN( "the recipe is included" ) {
            subset.include( r );

            THEN( "it's in the subset" ) {
                CHECK( subset.size() == 1 );
                CHECK( subset.contains( r ) );
            }
            THEN( "it has its default difficulty" ) {
                CHECK( subset.get_custom_difficulty( r ) == r->difficulty );
            }
            THEN( "it's in the right category" ) {
                const auto cat_recipes( subset.in_category( crafting_category_CC_FOOD ) );

                CHECK( cat_recipes.size() == 1 );
                CHECK( std::find( cat_recipes.begin(), cat_recipes.end(), r ) != cat_recipes.end() );
            }
            THEN( "it uses clean water" ) {
                const auto &comp_recipes( subset.of_component( itype_water_clean ) );

                CHECK( comp_recipes.size() == 1 );
                CHECK( comp_recipes.find( r ) != comp_recipes.end() );
            }
            AND_WHEN( "the subset is cleared" ) {
                subset.clear();

                THEN( "it's no longer in the subset" ) {
                    CHECK( subset.size() == 0 );
                    CHECK_FALSE( subset.contains( r ) );
                }
            }
        }
        WHEN( "the recipe is included with higher difficulty" ) {
            subset.include( r, r->difficulty + 1 );

            THEN( "it's harder to perform" ) {
                CHECK( subset.get_custom_difficulty( r ) == r->difficulty + 1 );
            }
            AND_WHEN( "it's included again with default difficulty" ) {
                subset.include( r );

                THEN( "it recovers its normal difficulty" ) {
                    CHECK( subset.get_custom_difficulty( r ) == r->difficulty );
                }
            }
            AND_WHEN( "it's included again with lower difficulty" ) {
                subset.include( r, r->difficulty - 1 );

                THEN( "it becomes easier to perform" ) {
                    CHECK( subset.get_custom_difficulty( r ) == r->difficulty - 1 );
                }
            }
        }
        WHEN( "the recipe is included with lower difficulty" ) {
            subset.include( r, r->difficulty - 1 );

            THEN( "it's easier to perform" ) {
                CHECK( subset.get_custom_difficulty( r ) == r->difficulty - 1 );
            }
            AND_WHEN( "it's included again with default difficulty" ) {
                subset.include( r );

                THEN( "it's still easier to perform" ) {
                    CHECK( subset.get_custom_difficulty( r ) == r->difficulty - 1 );
                }
            }
            AND_WHEN( "it's included again with higher difficulty" ) {
                subset.include( r, r->difficulty + 1 );

                THEN( "it's still easier to perform" ) {
                    CHECK( subset.get_custom_difficulty( r ) == r->difficulty - 1 );
                }
            }
        }
    }
}

TEST_CASE( "available_recipes", "[recipes]" )
{
    const recipe *r = &recipe_magazine_battery_light_mod.obj();
    avatar dummy;
    dummy.set_body();

    REQUIRE( static_cast<int>( dummy.get_skill_level( r->skill_used ) ) == 0 );
    REQUIRE_FALSE( dummy.knows_recipe( r ) );
    REQUIRE( r->skill_used );

    GIVEN( "a recipe that can be automatically learned" ) {
        WHEN( "the player has lower skill" ) {
            for( const std::pair<const skill_id, int> &skl : r->required_skills ) {
                dummy.set_skill_level( skl.first, skl.second - 1 );
                dummy.set_knowledge_level( skl.first, skl.second - 1 );
            }

            THEN( "he can't craft it" ) {
                CHECK_FALSE( dummy.knows_recipe( r ) );
            }
        }
        WHEN( "the player has just the skill that's required" ) {
            dummy.set_skill_level( r->skill_used, r->difficulty );
            for( const std::pair<const skill_id, int> &skl : r->required_skills ) {
                dummy.set_skill_level( skl.first, skl.second );
                dummy.set_knowledge_level( skl.first, skl.second );
            }

            THEN( "he can craft it now!" ) {
                CHECK( dummy.knows_recipe( r ) );

                AND_WHEN( "his skill rusts" ) {
                    dummy.set_skill_level( r->skill_used, 0 );
                    for( const std::pair<const skill_id, int> &skl : r->required_skills ) {
                        dummy.set_skill_level( skl.first, 0 );
                    }

                    THEN( "he still remembers how to craft it" ) {
                        CHECK( dummy.knows_recipe( r ) );
                    }
                }
            }
        }
    }

    GIVEN( "an appropriate book" ) {
        dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );
        item_location craftbook = dummy.i_add( item( itype_manual_electronics ) );
        REQUIRE( craftbook->is_book() );
        REQUIRE_FALSE( craftbook->type->book->recipes.empty() );
        REQUIRE_FALSE( dummy.knows_recipe( r ) );

        WHEN( "the player read it and has an appropriate skill" ) {
            dummy.identify( *craftbook );
            dummy.set_knowledge_level( r->skill_used, 2 );
            // Secondary skills are just set to be what the autolearn requires
            // but the primary is not
            for( const std::pair<const skill_id, int> &skl : r->required_skills ) {
                dummy.set_knowledge_level( skl.first, skl.second );
            }

            AND_WHEN( "he searches for the recipe in the book" ) {
                THEN( "he finds it!" ) {
                    dummy.invalidate_crafting_inventory();
                    CHECK( ccb::domains::character::get_recipes_from_books( dummy,
                            dummy.crafting_inventory() ).contains( r ) );
                }
                THEN( "it's easier in the book" ) {
                    dummy.invalidate_crafting_inventory();
                    CHECK( ccb::domains::character::get_recipes_from_books( dummy,
                            dummy.crafting_inventory() ).get_custom_difficulty( r ) == 2 );
                }
                THEN( "he still hasn't the recipe memorized" ) {
                    CHECK_FALSE( dummy.knows_recipe( r ) );
                }
            }
            AND_WHEN( "he gets rid of the book" ) {
                craftbook.remove_item();

                THEN( "he can't brew the recipe anymore" ) {
                    dummy.invalidate_crafting_inventory();
                    CHECK_FALSE( ccb::domains::character::get_recipes_from_books( dummy,
                                 dummy.crafting_inventory() ).contains( r ) );
                }
            }
        }
    }

    GIVEN( "an eink pc with a sushi recipe" ) {
        const recipe *r2 = &recipe_id( recipe_sushi_rice ).obj();
        dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );
        item_location eink = dummy.i_add( item( itype_eink_tablet_pc ) );
        eink->set_var( "EIPC_RECIPES", ",sushi_rice," );
        REQUIRE_FALSE( dummy.knows_recipe( r2 ) );

        WHEN( "the player holds it and has an appropriate skill" ) {
            dummy.set_knowledge_level( r2->skill_used, 2 );

            AND_WHEN( "he searches for the recipe in the tablet" ) {
                THEN( "he finds it!" ) {
                    dummy.invalidate_crafting_inventory();
                    CHECK( ccb::domains::character::get_recipes_from_books( dummy,
                            dummy.crafting_inventory() ).contains( r2 ) );
                }
                THEN( "he still hasn't the recipe memorized" ) {
                    CHECK_FALSE( dummy.knows_recipe( r2 ) );
                }
            }
            AND_WHEN( "he gets rid of the tablet" ) {
                eink.remove_item();

                THEN( "he can't make the recipe anymore" ) {
                    dummy.invalidate_crafting_inventory();
                    CHECK_FALSE( ccb::domains::character::get_recipes_from_books( dummy,
                                 dummy.crafting_inventory() ).contains( r2 ) );
                }
            }
        }
    }
}

// This crashes subsequent testcases for some reason.
TEST_CASE( "crafting_with_a_companion", "[.]" )
{
    const recipe *r = &recipe_brew_mead.obj();
    avatar dummy;

    REQUIRE( static_cast<int>( dummy.get_skill_level( r->skill_used ) ) == 0 );
    REQUIRE_FALSE( dummy.knows_recipe( r ) );
    REQUIRE( r->skill_used );

    GIVEN( "a companion who can help with crafting" ) {
        standard_npc who( &g->runtime(), "helper" );

        who.set_attitude( NPCATT_FOLLOW );
        who.spawn_at_omt( tripoint_abs_omt::zero );

        g->load_npcs();

        CHECK( !dummy.body_state().in_vehicle );
        dummy.setpos( who.pos_abs() );
        const auto helpers( ccb::domains::character::get_crafting_helpers( dummy ) );

        REQUIRE( std::find( helpers.begin(), helpers.end(), &who ) != helpers.end() );
        dummy.invalidate_crafting_inventory();
        REQUIRE_FALSE( ccb::domains::character::get_group_available_recipes( dummy ).contains( r ) );
        REQUIRE_FALSE( who.knows_recipe( r ) );

        WHEN( "you have the required skill" ) {
            dummy.set_skill_level( r->skill_used, r->difficulty );

            AND_WHEN( "he knows the recipe" ) {
                who.learn_recipe( r );

                THEN( "he helps you" ) {
                    dummy.invalidate_crafting_inventory();
                    CHECK( ccb::domains::character::get_group_available_recipes( dummy ).contains( r ) );
                }
            }
            AND_WHEN( "he has the cookbook in his inventory" ) {
                item_location cookbook = who.i_add( item( itype_brewing_cookbook ) );

                REQUIRE( cookbook->is_book() );
                REQUIRE_FALSE( cookbook->type->book->recipes.empty() );

                THEN( "he shows it to you" ) {
                    dummy.invalidate_crafting_inventory();
                    CHECK( ccb::domains::character::get_group_available_recipes( dummy ).contains( r ) );
                }
            }
        }
    }
}

static void give_tools( const std::vector<item> &tools, const bool plug_in )
{
    Character &player_character = get_player_character();
    ccb::domains::character::clear_worn( player_character );
    player_character.calc_encumbrance();
    player_character.inventory_state().inv->clear();
    player_character.remove_weapon();
    const item backpack( itype_debug_backpack );
    player_character.inventory_state().worn.wear_item( player_character, backpack, false, false );

    std::vector<item> boil;
    for( const item &gear : tools ) {
        if( ccb::domains::items::get_quality( gear,  qual_BOIL, false ) == 0 ) {
            item_location added_tool = player_character.i_add( gear );
            REQUIRE( added_tool );
            if( plug_in && added_tool->can_link_up() ) {
                REQUIRE( ccb::domains::items::link_to( *( added_tool ),
                                                       get_map().veh_at( player_character.pos_bub() + tripoint::north ),
                                                       link_state::automatic ).success() );
            }
        } else {
            boil.emplace_back( gear );
        }
    }
    // add BOIL tools later so that they don't contain anything
    for( const item &gear : boil ) {
        REQUIRE( player_character.i_add( gear ) );
    }
    player_character.invalidate_crafting_inventory();
}

static int apply_offset( int skill, int offset )
{
    return clamp( skill + offset, 0, MAX_SKILL );
}

static void grant_skills_to_character( Character &you, const recipe &r, int offset )
{
    // Ensure adequate skill for all "required" skills
    for( const std::pair<const skill_id, int> &skl : r.required_skills ) {
        you.set_skill_level( skl.first, apply_offset( skl.second, offset ) );
        you.set_knowledge_level( skl.first, apply_offset( skl.second, offset ) );
    }
    // and just in case "used" skill difficulty is higher, set that too
    int value = apply_offset( std::max( r.difficulty,
                                        static_cast<int>( you.get_skill_level( r.skill_used ) ) ), offset );
    you.set_skill_level( r.skill_used, value );
    you.set_knowledge_level( r.skill_used, value );
}

static void grant_profs_to_character( Character &you, const recipe &r )
{
    for( const recipe_proficiency &rprof : r.get_proficiencies() ) {
        you.add_proficiency( rprof.id, true );
    }
}

static void prep_craft( const recipe_id &rid, const std::vector<item> &tools,
                        bool expect_craftable, int offset = 0, bool grant_profs = false, bool plug_in_tools = true )
{
    map &here = get_map();
    clear_avatar();
    clear_map_without_vision();

    const tripoint_bub_ms test_origin( 60, 60, 0 );
    Character &player_character = get_player_character();
    player_character.toggle_trait( trait_DEBUG_CNF );
    player_character.setpos( here, test_origin );
    const recipe &r = rid.obj();
    grant_skills_to_character( player_character, r, offset );
    if( grant_profs ) {
        grant_profs_to_character( player_character, r );
    }

    const tripoint_bub_ms battery_pos = test_origin + tripoint::north;
    std::optional<item> battery_item( itype_test_storage_battery );
    place_appliance( here, battery_pos, vpart_ap_test_storage_battery, player_character, battery_item );

    give_tools( tools, plug_in_tools );
    const temp_crafting_inventory &crafting_inv = player_character.crafting_inventory();

    bool can_craft_with_crafting_inv = r.deduped_requirements()
                                       .can_make_with_inventory( &player_character, crafting_inv, r.get_component_filter() );
    const std::string missing_alt_reqs = enumerate_as_string( r.deduped_requirements().alternatives(),
    []( const requirement_data & rd ) {
        return string_format( "req id: '%s' missing: %s", rd.id().str(), rd.list_missing() );
    } );
    CAPTURE( missing_alt_reqs );
    REQUIRE( can_craft_with_crafting_inv == expect_craftable );
    bool can_craft_with_temp_inv = r.deduped_requirements()
                                   .can_make_with_inventory( &player_character, temp_crafting_inventory( crafting_inv ),
                                           r.get_component_filter() );
    REQUIRE( can_craft_with_temp_inv == expect_craftable );
}

static time_point midnight = calendar::turn_zero + 0_hours;
static time_point midday = calendar::turn_zero + 12_hours;

static void setup_test_craft( const recipe_id &rid )
{
    set_time( midday ); // Ensure light for crafting
    avatar &player_character = get_avatar();
    const recipe &rec = rid.obj();
    REQUIRE( ccb::domains::character::morale_crafting_speed_multiplier( player_character,
             rec ) == 1.0 );
    REQUIRE( ccb::domains::character::lighting_craft_speed_multiplier( player_character,
             rec ) == 1.0 );
    REQUIRE( !player_character.mind().activity );

    // This really shouldn't be needed, but for some reason the tests fail for mingw builds without it
    player_character.learn_recipe( &rec );
    REQUIRE( player_character.has_recipe( &rec ) );
    player_character.remove_weapon();
    REQUIRE( !player_character.is_armed() );
    ccb::domains::character::make_craft( player_character,  rid, 1 );
    REQUIRE( player_character.mind().activity );
    REQUIRE( player_character.mind().activity.id() == ACT_CRAFT );
    // Extra safety
    item_location wielded = player_character.get_wielded_item();
    REQUIRE( wielded );
}

// This tries to actually run the whole craft activity, which is more thorough,
// but slow
static int actually_test_craft( const recipe_id &rid, int interrupt_after_turns,
                                int skill_level = -1, const std::function<void( item & )> &after_start = {} )
{
    setup_test_craft( rid );
    avatar &player_character = get_avatar();
    if( after_start ) {
        after_start( *player_character.get_wielded_item() );
    }

    int turns = 0;
    while( player_character.mind().activity.id() == ACT_CRAFT ) {
        if( turns >= interrupt_after_turns ||
            ( skill_level >= 0 &&
              static_cast<int>( player_character.get_skill_level( rid->skill_used ) ) > skill_level ) ) {
            set_time( midnight ); // Kill light to interrupt crafting
        }
        ++turns;
        player_character.set_moves( 100 );
        player_character.mind().activity.do_turn( player_character );
        if( turns % 60 == 0 ) {
            ccb::domains::character::update_mental_focus( player_character );
        }
    }
    return turns;
}

// Drive an active craft turn-by-turn until its current step reaches target_step
// (or the activity ends).  Returns the current step when it stops (-1 if gone).
static int craft_until_step( const recipe_id &rid, int target_step )
{
    setup_test_craft( rid );
    avatar &player_character = get_avatar();

    int guard = 0;
    while( player_character.mind().activity.id() == ACT_CRAFT ) {
        item_location craft = player_character.get_wielded_item();
        if( craft && craft->is_craft() &&
            ccb::domains::items::get_current_step( *( craft ) ) >= target_step ) {
            break;
        }
        REQUIRE( ++guard < 100000 );
        player_character.set_moves( 100 );
        player_character.mind().activity.do_turn( player_character );
    }
    item_location craft = player_character.get_wielded_item();
    return ( craft && craft->is_craft() ) ? ccb::domains::items::get_current_step( *( craft ) ) : -1;
}

static int test_craft_for_prof( const recipe_id &rid, const proficiency_id &prof,
                                float target_progress )
{
    setup_test_craft( rid );
    avatar &player_character = get_avatar();

    int turns = 0;
    while( player_character.mind().activity.id() == ACT_CRAFT ) {
        if( player_character.get_proficiency_practice( prof ) >= target_progress ) {
            set_time( midnight );
        }

        player_character.set_moves( 100 );
        ccb::domains::character::set_focus( player_character,  100 );
        player_character.mind().activity.do_turn( player_character );
        ++turns;
    }

    return turns;
}

// Test gaining proficiency by repeatedly crafting short recipe
TEST_CASE( "proficiency_gain_short_crafts", "[crafting][proficiency]" )
{
    std::vector<item> tools = { item( itype_2x4 ) };

    const recipe_id &rec = recipe_cudgel_simple;
    prep_craft( rec, tools, true );
    avatar &ch = get_avatar();
    // Set skill above requirement so that skill training doesn't steal any focus
    ch.set_skill_level( skill_fabrication, 1 );
    REQUIRE( rec->get_skill_cap() < static_cast<int>( ch.get_skill_level( rec->skill_used ) ) );

    REQUIRE( ch.get_proficiency_practice( proficiency_prof_carving ) == 0.0f );

    int turns_taken = 0;
    const int max_turns = 100000;

    float time_malus = rec->proficiency_time_maluses( ch,
                       ccb::domains::character::book_bonuses_nearby( ch ) );

    // Proficiency progress is checked every 5% of craft progress, so up to 5% of one craft worth can be wasted depending on timing
    // Rounding effects account for another tiny bit
    time_duration overrun = time_duration::from_turns( 466 );

    do {
        turns_taken += test_craft_for_prof( rec, proficiency_prof_carving, 1.0f );
        give_tools( tools, true );

        // Escape door to avoid infinite loop if there is no progress
        REQUIRE( turns_taken < max_turns );
    } while( !ch.has_proficiency( proficiency_prof_carving ) );

    time_duration expected_time = proficiency_prof_carving->time_to_learn() * time_malus + overrun;
    CHECK( time_duration::from_turns( turns_taken ) == expected_time );
}

// Test gaining proficiency all at once after finishing 5% of a very long recipe
TEST_CASE( "proficiency_gain_long_craft", "[crafting][proficiency]" )
{
    std::vector<item> tools = { item( itype_2x4 ) };
    const recipe_id &rec = recipe_cudgel_slow;
    prep_craft( rec, tools, true );
    avatar &ch = get_avatar();
    // Set skill above requirement so that skill training doesn't steal any focus
    ch.set_skill_level( skill_fabrication, 1 );
    REQUIRE( rec->get_skill_cap() < static_cast<int>( ch.get_skill_level( rec->skill_used ) ) );
    REQUIRE( ch.get_proficiency_practice( proficiency_prof_carving ) == 0.0f );

    test_craft_for_prof( rec, proficiency_prof_carving, 1.0f );

    const item_location &craft = ch.get_wielded_item();

    // Check exactly one 5% tick has passed
    // 500k counter = 5% progress
    // If counter is 0, this means the craft finished before we gained the proficiency
    CHECK( craft->item_counter >= 500000 );
    CHECK( craft->item_counter < 501000 );
}

static float craft_aggregate_fail_chance( const recipe_id &rid )
{
    Character &player_character = get_player_character();
    int fails = 0;
    const int iterations = 100000;
    for( int i = 0; i < iterations; ++i ) {
        fails += ccb::domains::character::crafting_success_roll( player_character,  *rid ) < 1.f;
    }
    return 100.f * ( static_cast<float>( fails ) / iterations );
}

static std::pair<float, float> scen_fail_chance( const recipe_id &rid, int offset, bool has_profs )
{
    clear_avatar();
    avatar &player_character = get_avatar();
    const recipe &rec = *rid;
    grant_skills_to_character( player_character, rec, offset );
    if( has_profs ) {
        grant_profs_to_character( player_character, rec );
    }
    REQUIRE_FALSE( player_character.has_trait( trait_DEBUG_CNF ) );
    return std::pair<float, float>( ( 1.f - ccb::domains::character::recipe_success_chance(
                                          player_character,  *rid ) ) * 100.f,
                                    ccb::domains::character::item_destruction_chance( player_character,  *rid ) * 100.f );
}

TEST_CASE( "synthetic_recipe_fail_chances", "[.]" )
{
    std::vector<std::pair<int, bool>> scens = {
        { -MAX_SKILL, false },
        { -2, false },
        { -1, false },
        { -1, true },
        { 0, false },
        { 0, true },
        { 1, false },
        { 1, true },
        { 2, false },
        { 2, true }
    };
    for( const std::pair<int, bool> &scen : scens ) {
        std::ofstream output;
        std::string filename = string_format( "recipe_fails_skill%d_%s.csv", scen.first,
                                              scen.second ? "has_profs" : "no_profs" );
        output.open( filename );
        REQUIRE( output.is_open() );
        output << "Recipe,Minor Fail Chance,Catastrophic Fail Chance\n";
        for( const std::pair<const recipe_id, recipe> &rec : recipe_dict ) {
            std::pair<float, float> ret = scen_fail_chance( rec.first, scen.first, scen.second );
            output << string_format( "%s,%g,%g\n", rec.first.str(), ret.first, ret.second );
        }
        std::cout << "Output written to " << filename << std::endl;
    }
}

static void test_fail_scenario( const std::string &scen, const recipe_id &rid, int offset,
                                bool has_profs, float expected )
{
    // In each of these, we modify the avatar, so make sure they start in a known state.
    clear_avatar();

    const recipe &rec = *rid;
    Character &player_character = get_player_character();
    // Grant the character skills and proficiencies as appropriate to the scenario
    grant_skills_to_character( player_character, rec, offset );
    if( has_profs ) {
        grant_profs_to_character( player_character, rec );
    }

    INFO( rid.str() );
    INFO( scen );

    // If they have the trait that prevents crafting failures, this test would be a little pointless
    REQUIRE_FALSE( player_character.has_trait( trait_DEBUG_CNF ) );
    // Ensure that they either have the profs we gave them, or no profs.
    if( has_profs ) {
        for( const recipe_proficiency &prof : rec.get_proficiencies() ) {
            REQUIRE( player_character.has_proficiency( prof.id ) );
        }
    } else {
        REQUIRE( ccb::domains::character::known_proficiencies( player_character ).empty() );
    }
    // The skills that the character is expected to have are the skills the recipes uses + the offset
    std::map<skill_id, int> expected_skills = rec.required_skills;
    INFO( string_format( "primary_skill: %s",
                         remove_color_tags( rec.primary_skill_string( player_character ) ) ) );
    INFO( string_format( "required skills: %s",
                         remove_color_tags( rec.required_skills_string( player_character ) ) ) );
    // In case the difficulty and required skills for the primary skill mismatch
    expected_skills[rec.skill_used] = std::max( rec.difficulty, expected_skills[rec.skill_used] );
    for( const std::pair<const skill_id, SkillLevel> &skill : ccb::domains::character::get_all_skills(
             player_character ) ) {
        INFO( string_format( "skill %s: prac %d know %d", skill.first.str(), skill.second.level(),
                             skill.second.knowledgeLevel() ) );
        // Only apply to skills that we expect to have a value
        if( expected_skills.count( skill.first ) != 0 ) {
            expected_skills[skill.first] = clamp( expected_skills[skill.first] + offset, 0, MAX_SKILL );
        } else {
            expected_skills[skill.first] = 0;
        }

        REQUIRE( skill.second.level() == expected_skills[skill.first] );
        REQUIRE( skill.second.knowledgeLevel() == expected_skills[skill.first] );
    }

    // The chance of failing the craft based on doing the craft roll many times
    float chance = craft_aggregate_fail_chance( rid );
    // The chance of failing the craft as calculated by math
    float calculated = ( 1.f - ccb::domains::character::recipe_success_chance( player_character,
                         rec ) ) * 100;
    CHECK( chance == Approx( calculated ).margin( 1 ) );
    CHECK( chance == Approx( expected ).margin( 1 ) );
}

static void test_chances_for( const recipe_id &rid, float none, float underskill, float matched,
                              float matched_profs, float overskill, float overskill_profs, float extra_overskill )
{
    test_fail_scenario( "The character has no skills or proficiencies", rid, -MAX_SKILL, false, none );
    test_fail_scenario( "The character is one level underskilled and lacks proficiencies", rid, -1,
                        false, underskill );
    test_fail_scenario( "The character has appropriate skills but lacks proficiencies", rid, 0, false,
                        matched );
    test_fail_scenario( "The character has appropriate skills and proficiencies", rid, 0, true,
                        matched_profs );
    test_fail_scenario( "The character is one level overskilled and lacks proficiencies", rid, 1, false,
                        overskill );
    test_fail_scenario( "The character is one level overskilled and has proficiencies", rid, 1, true,
                        overskill_profs );
    test_fail_scenario( "The character is two levels overskilled and has proficiencies", rid, 2, true,
                        extra_overskill );
}

TEST_CASE( "crafting_failure_rates_match_calculated", "[crafting][random]" )
{
    // NOLINTs to avoid very long variable names, and this test is meant for game (src) code more than tests
    // NOLINTNEXTLINE(cata-static-string_id-constants
    const recipe_id makeshift_crowbar( "makeshift_crowbar_test_no_tools" );
    // NOLINTNEXTLINE(cata-static-string_id-constants
    const recipe_id meat_cooked( "meat_cooked_test_no_tools" );
    // NOLINTNEXTLINE(cata-static-string_id-constants
    const recipe_id club_wooden_large( "club_wooden_large_test_no_tools" );
    // NOLINTNEXTLINE(cata-static-string_id-constants
    const recipe_id nailboard( "nailboard_test_no_tools" );
    // NOLINTNEXTLINE(cata-static-string_id-constants
    const recipe_id cudgel( "cudgel_test_no_tools" );
    // NOLINTNEXTLINE(cata-static-string_id-constants
    const recipe_id pumpkin_muffins( "pumpkin_muffins_test_no_tools" );
    // NOLINTNEXTLINE(cata-static-string_id-constants
    const recipe_id bp_40fmj( "bp_40fmj_test_no_tools" );
    // NOLINTNEXTLINE(cata-static-string_id-constants
    const recipe_id armor_qt_lightplate( "armor_qt_lightplate_test_no_tools" );

    // Skill zero recipes
    test_chances_for( makeshift_crowbar, 50.f, 50.f, 50.f, 50.f, 21.19f, 21.19f, 2.28f );
    test_chances_for( meat_cooked, 50.f, 50.f, 50.f, 50.f, 21.19f, 21.19f, 2.28f );
    test_chances_for( club_wooden_large, 50.f, 50.f, 50.f, 50.f, 21.19f, 21.19f, 2.28f );
    test_chances_for( nailboard, 50.f, 50.f, 50.f, 50.f, 21.19f, 21.19f, 2.28f );
    // Recipes requring various degrees of skill and proficiencies
    test_chances_for( cudgel, 82.5, 72.f, 50.f, 50.f, 21.f, 21.f, 2.25 );
    test_chances_for( pumpkin_muffins, 92.5, 82.f, 67.f, 50.f, 43.f, 21.f, 2.25 );
    test_chances_for( bp_40fmj, 94.5, 79.f, 62.f, 50.f, 36.f, 21.f, 2.25 );
    test_chances_for( armor_qt_lightplate, 98.f, 92.5, 89.f, 50.f, 81.f, 21.f, 2.25 );
}

TEST_CASE( "UPS_shows_as_a_crafting_component", "[crafting][ups]" )
{
    avatar dummy;
    clear_character( dummy );
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );
    item_location ups = dummy.i_add( item( itype_UPS_ON ) );
    item ups_mag( ccb::domains::items::magazine_default( *( ups ) ) );
    ups_mag.ammo_set( ups_mag.ammo_default(), 259 );
    ret_val<void> result = ups->put_in( ups_mag, pocket_type::MAGAZINE_WELL );
    INFO( result.c_str() );
    REQUIRE( result.success() );
    REQUIRE( dummy.has_item( *ups ) );
    REQUIRE( ups->ammo_remaining( ) == 259 );
    REQUIRE( units::to_kilojoule( ccb::domains::character::available_ups( dummy ) ) == 259 );
}

TEST_CASE( "UPS_modded_tools", "[crafting][ups]" )
{
    map &here = get_map();

    constexpr int ammo_count = 259;
    bool const ups_on_ground = GENERATE( true, false );
    CAPTURE( ups_on_ground );
    avatar dummy;
    clear_map_without_vision();
    clear_character( dummy );
    tripoint_bub_ms const test_loc = dummy.pos_bub();
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    item ups = GENERATE( item( itype_UPS_ON ), item( itype_test_ups ) );
    CAPTURE( ups.typeId() );
    item_location ups_loc;
    if( ups_on_ground ) {
        item &ups_on_map = here.add_item( test_loc, ups );
        REQUIRE( !ups_on_map.is_null() );
        ups_loc = item_location( map_cursor( here, tripoint_bub_ms( test_loc ) ), &ups_on_map );
    } else {
        ups_loc = dummy.i_add( ups );
        REQUIRE( dummy.has_item( *ups_loc ) );
    }

    item ups_mag( ccb::domains::items::magazine_default( *( ups_loc ) ) );
    ups_mag.ammo_set( ups_mag.ammo_default(), ammo_count );
    ret_val<void> result = ups_loc->put_in( ups_mag, pocket_type::MAGAZINE_WELL );
    REQUIRE( result.success() );

    item_location soldering_iron = dummy.i_add( item( itype_soldering_iron ) );
    item battery_ups( itype_battery_ups );
    ret_val<void> ret_solder = soldering_iron->put_in( battery_ups, pocket_type::MOD );
    REQUIRE( ret_solder.success() );
    REQUIRE( soldering_iron->has_flag( json_flag_USE_UPS ) );

    REQUIRE( ups_loc->ammo_remaining( ) == ammo_count );
    if( !ups_on_ground ) {
        REQUIRE( dummy.charges_of( soldering_iron->typeId() ) == ammo_count );
    }
    REQUIRE( dummy.crafting_inventory().charges_of( soldering_iron->typeId() ) == ammo_count );
    temp_crafting_inventory tinv;
    tinv.add_all_ref( dummy );
    if( ups_on_ground ) {
        tinv.add_item_ref( *ups_loc );
    }
    REQUIRE( tinv.charges_of( soldering_iron->typeId() ) == ammo_count );
}

TEST_CASE( "UPS_modded_tools_dedup_one_pool_across_two_tools", "[crafting][ups]" )
{
    // Legacy USE_UPS dedup: two UPS-modded tools sharing one UPS must not
    // double-count the UPS pool. inventory::charges_of is a feasibility query,
    // not a reservation API, so the shared external pool counts once.
    avatar dummy;
    clear_character( dummy );
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    // One UPS with N charges, carried.
    constexpr int ups_charges = 259;
    item_location ups_loc = dummy.i_add( item( itype_UPS_ON ) );
    item ups_mag( ccb::domains::items::magazine_default( *( ups_loc ) ) );
    ups_mag.ammo_set( ups_mag.ammo_default(), ups_charges );
    REQUIRE( ups_loc->put_in( ups_mag, pocket_type::MAGAZINE_WELL ).success() );
    REQUIRE( units::to_kilojoule( ccb::domains::character::available_ups( dummy ) ) == ups_charges );

    GIVEN( "two UPS-modded soldering irons (charges_per_use 1) sharing one UPS" ) {
        for( int i = 0; i < 2; ++i ) {
            item_location s = dummy.i_add( item( itype_soldering_iron ) );
            REQUIRE( s->put_in( item( itype_battery_ups ), pocket_type::MOD ).success() );
            REQUIRE( s->has_flag( json_flag_USE_UPS ) );
        }
        WHEN( "querying charges_of via crafting_inventory" ) {
            const int reported = dummy.crafting_inventory().charges_of( itype_soldering_iron );
            THEN( "result is the shared UPS pool, not double" ) {
                CHECK( reported == ups_charges );
                CHECK( reported != ups_charges * 2 );
            }
        }
    }

    GIVEN( "two UPS-modded arc welders (charges_per_use 20) sharing one UPS" ) {
        for( int i = 0; i < 2; ++i ) {
            item_location w = dummy.i_add( item( itype_welder ) );
            REQUIRE( w->put_in( item( itype_battery_ups ), pocket_type::MOD ).success() );
            REQUIRE( w->has_flag( json_flag_USE_UPS ) );
        }
        WHEN( "querying charges_of via crafting_inventory" ) {
            const int reported = dummy.crafting_inventory().charges_of( itype_welder );
            THEN( "legacy returns raw charge count once, not per-tool sum" ) {
                // Legacy must NOT divide by charges_per_use, must NOT add UPS per tool.
                CHECK( reported == ups_charges );
                CHECK( reported != ups_charges * 2 );
            }
        }
    }
}

TEST_CASE( "tools_use_charge_to_craft", "[crafting][charge]" )
{
    std::vector<item> tools;

    GIVEN( "recipe and required tools/materials" ) {
        recipe_id carver( "carver_off_test" );
        // Uses fabrication skill
        // Requires electronics 3
        // Difficulty 4
        // Learned from advanced_electronics or textbook_electronics

        // Tools needed:
        tools.emplace_back( itype_screwdriver );
        tools.emplace_back( itype_vac_mold );

        // Materials needed
        tools.insert( tools.end(), 10, item( itype_solder_wire ) );
        tools.insert( tools.end(), 6, item( itype_plastic_chunk ) );
        tools.insert( tools.end(), 2, item( itype_blade ) );
        tools.insert( tools.end(), 5, item( itype_cable ) );
        tools.insert( tools.end(), 4, item( itype_polycarbonate_sheet ) );
        tools.insert( tools.end(), 1, item( itype_knife_small ) );
        tools.emplace_back( itype_motor_micro );
        tools.emplace_back( itype_power_supply );
        tools.emplace_back( itype_scrap );

        // Charges needed to craft:
        // - 10 charges of soldering iron
        // - 20 charges of surface heat

        WHEN( "each tool has enough charges" ) {
            item popcan_stove = tool_with_ammo( itype_popcan_stove, 60 );
            REQUIRE( popcan_stove.ammo_remaining( ) == 60 );
            tools.push_back( popcan_stove );
            item soldering = tool_with_ammo( itype_soldering_iron_portable, 16 );
            REQUIRE( soldering.ammo_remaining( ) == 16 );
            tools.push_back( soldering );

            THEN( "crafting succeeds, and uses charges from each tool" ) {
                prep_craft( recipe_carver_off_test, tools, true, 0, false, true );
                int turns = actually_test_craft( recipe_carver_off_test, INT_MAX );
                CAPTURE( turns );
                CHECK( get_remaining_charges( itype_popcan_stove ) == 0 );
                CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 6 );
            }
        }

        WHEN( "multiple tools have enough combined charges" ) {
            tools.insert( tools.end(), 2, tool_with_ammo( itype_popcan_stove, 30 ) );
            tools.insert( tools.end(), 2, tool_with_ammo( itype_soldering_iron_portable, 5 ) );

            THEN( "crafting succeeds, and uses charges from multiple tools" ) {
                prep_craft( recipe_carver_off_test, tools, true, 0, false, true );
                actually_test_craft( recipe_carver_off_test, INT_MAX );
                CHECK( get_remaining_charges( itype_popcan_stove ) == 0 );
                CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 0 );
            }
        }

        WHEN( "UPS-modded tools have enough charges" ) {
            item hotplate( itype_hotplate );
            hotplate.put_in( item( itype_battery_ups ), pocket_type::MOD );
            tools.push_back( hotplate );
            item soldering_iron_portable( itype_soldering_iron_portable );
            soldering_iron_portable.put_in( item( itype_battery_ups ), pocket_type::MOD );
            tools.push_back( soldering_iron_portable );
            item plastic_molding = item( itype_vac_mold );
            plastic_molding.put_in( item( itype_battery_ups ), pocket_type::MOD );
            tools.push_back( plastic_molding );

            item UPS( itype_UPS_off );
            item UPS_mag( itype_heavy_atomic_battery_cell );
            UPS_mag.ammo_set( UPS_mag.ammo_default(), 1000 );
            UPS.put_in( UPS_mag, pocket_type::MAGAZINE_WELL );
            tools.emplace_back( UPS );

            THEN( "crafting succeeds, and uses charges from the UPS" ) {
                prep_craft( recipe_carver_off_test, tools, true, 0, false, false );
                // this recipe should be replaced with a test recipe that isn't impacted by changes in game recipes
                actually_test_craft( recipe_carver_off_test, INT_MAX );
                CHECK( get_remaining_charges( itype_hotplate ) == 0 );
                CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 0 );
                // vacuum molding takes 4 charges
                CHECK( get_remaining_charges( itype_UPS_off ) == 282 );
            }
        }

        WHEN( "UPS-modded tools do not have enough charges" ) {
            item hotplate( itype_hotplate );
            hotplate.put_in( item( itype_battery_ups ), pocket_type::MOD );
            tools.push_back( hotplate );
            item soldering_iron_portable( itype_soldering_iron_portable );
            soldering_iron_portable.put_in( item( itype_battery_ups ), pocket_type::MOD );
            tools.push_back( soldering_iron_portable );
            item plastic_molding = item( itype_vac_mold );
            plastic_molding.put_in( item( itype_battery_ups ), pocket_type::MOD );
            tools.push_back( plastic_molding );

            item ups( itype_UPS_off );
            item ups_mag( ccb::domains::items::magazine_default( ups ) );
            ups_mag.ammo_set( ups_mag.ammo_default(), 10 );
            ups.put_in( ups_mag, pocket_type::MAGAZINE_WELL );
            tools.push_back( ups );

            THEN( "crafting fails, and no charges are used" ) {
                prep_craft( recipe_carver_off_test, tools, false, 0, false, false );
                CHECK( get_remaining_charges( itype_UPS_off ) == 10 );
            }
        }
    }
}

TEST_CASE( "craft_per_step_tool_consumption", "[crafting][charge][steps]" )
{
    GIVEN( "a 3-step recipe with a charged tool (40 charges) only on the middle step" ) {
        std::vector<item> tools;
        tools.emplace_back( itype_2x4 );
        tools.push_back( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
        prep_craft( recipe_cudgel_test_steps_charged, tools, true );

        WHEN( "the craft is created but no work has been done yet" ) {
            setup_test_craft( recipe_cudgel_test_steps_charged );

            THEN( "the middle step's charged tool is untouched" ) {
                CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 50 );
            }
        }

        WHEN( "the craft has only just entered the Solder step" ) {
            const int step = craft_until_step( recipe_cudgel_test_steps_charged, 1 );

            // Entering a step debits its first 5% bucket (40 / 20 = 2 charges);
            // the rest drains across the step.
            THEN( "only the step's entry bucket has been debited" ) {
                CHECK( step == 1 );
                CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 48 );
            }
        }

        WHEN( "the craft has finished the Solder step" ) {
            craft_until_step( recipe_cudgel_test_steps_charged, 2 );

            THEN( "the step's full 40 charges have been consumed" ) {
                CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 10 );
            }
        }

        WHEN( "the craft runs to completion" ) {
            THEN( "total charge consumption matches the single step's 40" ) {
                actually_test_craft( recipe_cudgel_test_steps_charged, INT_MAX );
                CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 10 );
            }
        }
    }
}

TEST_CASE( "craft_charged_step_caps_fast_turn_consumption", "[crafting][charge][steps]" )
{
    // A remainder-heavy charge count (30) crafted in one fast turn consumes
    // exactly its total, with no per-bucket rounding overdraw.  This holds for
    // both a per-step recipe and a stepless recipe metered as one implicit step.
    std::vector<item> tools;
    tools.emplace_back( itype_2x4 );
    tools.push_back( tool_with_ammo( itype_soldering_iron_portable, 50 ) );

    SECTION( "step recipe" ) {
        prep_craft( recipe_cudgel_test_charged_fast, tools, true );
        actually_test_craft( recipe_cudgel_test_charged_fast, INT_MAX );
        CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 20 );
    }

    SECTION( "stepless recipe" ) {
        prep_craft( recipe_cudgel_test_charged_fast_stepless, tools, true );
        actually_test_craft( recipe_cudgel_test_charged_fast_stepless, INT_MAX );
        CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 20 );
    }
}

TEST_CASE( "craft_continue_preserves_per_step_tool_buckets", "[crafting][charge][steps]" )
{
    std::vector<item> tools;
    tools.emplace_back( itype_2x4 );
    tools.push_back( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
    avatar &u = get_avatar();

    SECTION( "step recipe" ) {
        prep_craft( recipe_cudgel_test_steps_charged, tools, true );
        setup_test_craft( recipe_cudgel_test_steps_charged );

        item_location craft_loc = u.get_wielded_item();
        REQUIRE( craft_loc );
        item &craft = *craft_loc;
        REQUIRE( craft.is_craft() );

        // Mark the Solder step partly debited, then force a continuation rebuild.
        ccb::domains::items::set_current_step( craft,  1 );
        std::vector<std::vector<step_tool_alloc>> allocs = ccb::domains::items::get_step_tool_allocs(
                craft );
        REQUIRE( allocs.size() == 3 );
        REQUIRE_FALSE( allocs[1].empty() );
        allocs[1][0].consumed_buckets = 7;
        ccb::domains::items::set_step_tool_allocs( craft,  allocs );
        ccb::domains::items::set_tools_to_continue( craft,  false );

        REQUIRE( ccb::domains::character::can_continue_craft( u,  craft ) );

        const std::vector<std::vector<step_tool_alloc>> &rebuilt =
                    ccb::domains::items::get_step_tool_allocs( craft );
        CHECK( rebuilt.size() == 3 );
        REQUIRE_FALSE( rebuilt[1].empty() );
        CHECK( rebuilt[1][0].consumed_buckets == 7 );
        CHECK( ccb::domains::items::has_tools_to_continue( craft ) );
    }

    SECTION( "cleared prior allocations rebuild every step" ) {
        prep_craft( recipe_cudgel_test_steps_charged, tools, true );
        setup_test_craft( recipe_cudgel_test_steps_charged );

        item_location craft_loc = u.get_wielded_item();
        REQUIRE( craft_loc );
        item &craft = *craft_loc;
        REQUIRE( craft.is_craft() );

        // Simulate a save whose allocations were scrubbed by load validation:
        // resume must rebuild all steps, not just the current one.
        ccb::domains::items::set_current_step( craft,  0 );
        ccb::domains::items::set_step_tool_allocs( craft,  {} );
        ccb::domains::items::set_tools_to_continue( craft,  false );

        REQUIRE( ccb::domains::character::can_continue_craft( u,  craft ) );

        const std::vector<std::vector<step_tool_alloc>> &rebuilt =
                    ccb::domains::items::get_step_tool_allocs( craft );
        REQUIRE( rebuilt.size() == 3 );
        // The charged Solder step (1) is reallocated even though step 0 is current.
        CHECK_FALSE( rebuilt[1].empty() );
        CHECK( ccb::domains::items::has_tools_to_continue( craft ) );
    }

    SECTION( "stepless recipe keeps its implicit-step buckets" ) {
        prep_craft( recipe_cudgel_test_charged_fast_stepless, tools, true );
        setup_test_craft( recipe_cudgel_test_charged_fast_stepless );

        item_location craft_loc = u.get_wielded_item();
        REQUIRE( craft_loc );
        item &craft = *craft_loc;
        REQUIRE( craft.is_craft() );

        std::vector<std::vector<step_tool_alloc>> allocs = ccb::domains::items::get_step_tool_allocs(
                craft );
        REQUIRE( allocs.size() == 1 );
        REQUIRE_FALSE( allocs[0].empty() );
        allocs[0][0].consumed_buckets = 7;
        ccb::domains::items::set_step_tool_allocs( craft,  allocs );
        ccb::domains::items::set_tools_to_continue( craft,  false );

        REQUIRE( ccb::domains::character::can_continue_craft( u,  craft ) );

        const std::vector<std::vector<step_tool_alloc>> &rebuilt =
                    ccb::domains::items::get_step_tool_allocs( craft );
        REQUIRE( rebuilt.size() == 1 );
        REQUIRE_FALSE( rebuilt[0].empty() );
        // Without carrying buckets, a stepless resume would re-debit from zero.
        CHECK( rebuilt[0][0].consumed_buckets == 7 );
        CHECK( ccb::domains::items::has_tools_to_continue( craft ) );
    }
}

TEST_CASE( "craft_continue_matches_duplicate_step_tool_allocs_positionally",
           "[crafting][charge][steps]" )
{
    std::vector<item> tools;
    tools.emplace_back( itype_2x4 );
    tools.push_back( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
    prep_craft( recipe_cudgel_test_steps_dual_charged, tools, true );
    setup_test_craft( recipe_cudgel_test_steps_dual_charged );

    avatar &u = get_avatar();
    item_location craft_loc = u.get_wielded_item();
    REQUIRE( craft_loc );
    item &craft = *craft_loc;
    REQUIRE( craft.is_craft() );

    std::vector<std::vector<step_tool_alloc>> allocs = ccb::domains::items::get_step_tool_allocs(
            craft );
    REQUIRE( allocs.size() == 1 );
    REQUIRE( allocs[0].size() == 2 );

    SECTION( "same-type allocations keep their own depth" ) {
        // Two same-type allocations debited to different depths.
        allocs[0][0].consumed_buckets = 5;
        allocs[0][1].consumed_buckets = 12;
        ccb::domains::items::set_step_tool_allocs( craft,  allocs );
        ccb::domains::items::set_tools_to_continue( craft,  false );

        REQUIRE( ccb::domains::character::can_continue_craft( u,  craft ) );

        const std::vector<std::vector<step_tool_alloc>> &rebuilt =
                    ccb::domains::items::get_step_tool_allocs( craft );
        REQUIRE( rebuilt.size() == 1 );
        REQUIRE( rebuilt[0].size() == 2 );
        // Each allocation keeps its own depth instead of both inheriting the first's.
        CHECK( rebuilt[0][0].consumed_buckets == 5 );
        CHECK( rebuilt[0][1].consumed_buckets == 12 );
    }

    SECTION( "a drifted option carries its prior depth as a fail-safe" ) {
        // Prior allocation at this position references a tool the recipe no
        // longer selects, so positional pairing finds a type mismatch.
        allocs[0][0].sel.comp.type = itype_2x4;
        allocs[0][0].consumed_buckets = 5;
        allocs[0][1].consumed_buckets = 12;
        ccb::domains::items::set_step_tool_allocs( craft,  allocs );
        ccb::domains::items::set_tools_to_continue( craft,  false );

        REQUIRE( ccb::domains::character::can_continue_craft( u,  craft ) );

        const std::vector<std::vector<step_tool_alloc>> &rebuilt =
                    ccb::domains::items::get_step_tool_allocs( craft );
        REQUIRE( rebuilt.size() == 1 );
        REQUIRE( rebuilt[0].size() == 2 );
        // The depth carries forward instead of resetting to zero, so the resume
        // does not re-debit charges already paid at that position.
        CHECK( rebuilt[0][0].consumed_buckets == 5 );
        CHECK( rebuilt[0][1].consumed_buckets == 12 );
    }
}

TEST_CASE( "select_step_tool_allocs_resume_reselects_only_current_step",
           "[crafting][charge][steps]" )
{
    // recipe_cudgel_test_steps_charged has its charged tool on step 1 (Solder);
    // steps 0 and 2 have no tools.
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    u.set_skill_level( skill_fabrication, 10 );
    const recipe &r = recipe_cudgel_test_steps_charged.obj();
    REQUIRE( r.steps().size() == 3 );
    temp_crafting_inventory map_inv;
    bool cancelled = false;

    SECTION( "a full build selects the charged step's tool" ) {
        u.i_add( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
        u.invalidate_crafting_inventory();
        const std::vector<std::vector<step_tool_alloc>> allocs =
                    select_step_tool_allocs( u, r, 1, map_inv, cancelled, -1 );
        CHECK_FALSE( cancelled );
        REQUIRE( allocs.size() == 3 );
        CHECK_FALSE( allocs[1].empty() );
    }

    SECTION( "resuming step 0 reselects only step 0, skipping the charged step" ) {
        u.i_add( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
        u.invalidate_crafting_inventory();
        const std::vector<std::vector<step_tool_alloc>> allocs =
                    select_step_tool_allocs( u, r, 1, map_inv, cancelled, 0 );
        CHECK_FALSE( cancelled );
        REQUIRE( allocs.size() == 3 );
        CHECK( allocs[1].empty() );
    }

    SECTION( "resuming step 0 ignores an absent future-step tool" ) {
        // No soldering tool present; resuming step 0 must not cancel on step 1's
        // missing tool.
        u.invalidate_crafting_inventory();
        const std::vector<std::vector<step_tool_alloc>> allocs =
                    select_step_tool_allocs( u, r, 1, map_inv, cancelled, 0 );
        CHECK_FALSE( cancelled );
        REQUIRE( allocs.size() == 3 );
        CHECK( allocs[1].empty() );
    }
}

TEST_CASE( "craft_step_charge_shortfall_rewinds_turn_progress",
           "[crafting][charge][steps]" )
{
    std::vector<item> tools;
    tools.emplace_back( itype_2x4 );
    tools.push_back( tool_with_ammo( itype_soldering_iron_portable, 50 ) );
    prep_craft( recipe_cudgel_test_steps_charged, tools, true );
    setup_test_craft( recipe_cudgel_test_steps_charged );

    avatar &u = get_avatar();

    // Drive into the charged Solder step.
    int guard = 0;
    while( u.mind().activity.id() == ACT_CRAFT ) {
        item_location craft = u.get_wielded_item();
        if( craft && craft->is_craft() && ccb::domains::items::get_current_step( *( craft ) ) >= 1 ) {
            break;
        }
        REQUIRE( ++guard < 100000 );
        u.set_moves( 100 );
        u.mind().activity.do_turn( u );
    }
    REQUIRE( u.mind().activity.id() == ACT_CRAFT );

    // Empty the tool mid-step so the next turn cannot cover its charge debit.
    for( item *it : u.items_with( []( const item & i ) {
    return i.typeId() == itype_soldering_iron_portable;
    } ) ) {
        ccb::domains::items::ammo_consume( *( it ), it->ammo_remaining(), get_map(), u.pos_bub(), &u );
    }
    u.invalidate_crafting_inventory();

    // Drive on until a step bucket crossing tries to debit the now-empty tool.
    int counter_before_fail = -1;
    while( u.mind().activity.id() == ACT_CRAFT ) {
        item_location craft = u.get_wielded_item();
        REQUIRE( craft );
        REQUIRE( craft->is_craft() );
        counter_before_fail = craft->item_counter;
        REQUIRE( ++guard < 100000 );
        u.set_moves( 100 );
        u.mind().activity.do_turn( u );
    }

    // The shortfall cancels the craft but leaves it resumable: progress is
    // rewound to exactly where the failed turn began, not backed to a 5% mark.
    item_location craft = u.get_wielded_item();
    REQUIRE( craft );
    REQUIRE( craft->is_craft() );
    CHECK( craft->item_counter == counter_before_fail );
    // The failed turn's moves are returned rather than spent, so the cancelled
    // craft leaves the crafter free to act.
    CHECK( u.get_moves() == 100 );
}

TEST_CASE( "craft_terminal_verifier_cancels_on_missing_noncharged_tool",
           "[crafting][charge][steps]" )
{
    std::vector<item> tools;
    tools.emplace_back( itype_2x4 );
    tools.emplace_back( itype_soldering_iron_portable );
    tools.emplace_back( itype_hammer );
    prep_craft( recipe_cudgel_test_steps_two_tools, tools, true );
    setup_test_craft( recipe_cudgel_test_steps_two_tools );

    avatar &u = get_avatar();

    // Drive into the final 5% drift window so every bucket has already been
    // credited with both tools present.
    int guard = 0;
    while( u.mind().activity.id() == ACT_CRAFT ) {
        item_location craft = u.get_wielded_item();
        REQUIRE( craft );
        REQUIRE( craft->is_craft() );
        if( craft->item_counter >= 9500000 ) {
            break;
        }
        REQUIRE( ++guard < 100000 );
        u.set_moves( 100 );
        u.mind().activity.do_turn( u );
    }
    REQUIRE( u.mind().activity.id() == ACT_CRAFT );
    {
        item_location craft = u.get_wielded_item();
        REQUIRE( craft );
        REQUIRE( craft->is_craft() );
        const std::vector<std::vector<step_tool_alloc>> &allocs = ccb::domains::items::get_step_tool_allocs(
                    *( craft ) );
        REQUIRE( allocs.size() == 1 );
        REQUIRE( allocs[0].size() == 2 );
        for( const step_tool_alloc &a : allocs[0] ) {
            REQUIRE( a.consumed_buckets == 20 );
        }
        ccb::domains::items::set_tools_to_continue( *( craft ),  true );
    }

    // Remove the hammer in the drift window; the terminal sweep at completion
    // must reject the craft even though every bucket has already been credited.
    for( item *it : u.items_with( []( const item & i ) {
    return i.typeId() == itype_hammer;
    } ) ) {
        u.i_rem( it );
    }
    u.invalidate_crafting_inventory();

    while( u.mind().activity.id() == ACT_CRAFT ) {
        REQUIRE( ++guard < 100000 );
        u.set_moves( 100 );
        u.mind().activity.do_turn( u );
    }

    item_location after = u.get_wielded_item();
    REQUIRE( after );
    REQUIRE( after->is_craft() );
    CHECK( after->item_counter < 10000000 );
    CHECK_FALSE( ccb::domains::items::has_tools_to_continue( *( after ) ) );
}

TEST_CASE( "craft_step_consume_requires_selected_noncharged_tool",
           "[crafting][charge][steps]" )
{
    avatar &u = get_avatar();
    clear_avatar();
    clear_map();
    u.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );

    item ingredient( itype_2x4, calendar::turn );
    item craft( &recipe_cudgel_test_steps_basic.obj(), 1, ingredient );
    REQUIRE( craft.is_craft() );
    // Treat the craft as complete so every step trues up to its full target.
    craft.item_counter = 10000000;

    // A pinned non-charged tool selection (count -1) on the first step.
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::player;
    alloc.sel.comp.type = itype_soldering_iron_portable;
    alloc.sel.comp.count = -1;
    alloc.step_count_units = 0;
    std::vector<std::vector<step_tool_alloc>> allocs( ccb::domains::items::get_making(
            craft ).steps().size() );
    REQUIRE_FALSE( allocs.empty() );
    allocs[0].push_back( alloc );
    ccb::domains::items::set_step_tool_allocs( craft,  allocs );

    GIVEN( "the pinned non-charged tool is absent" ) {
        u.invalidate_crafting_inventory();

        THEN( "consuming the step's tools fails instead of running free" ) {
            CHECK_FALSE( ccb::domains::character::craft_consume_step_tools( u,  craft ) );
            CHECK( ccb::domains::items::get_step_tool_allocs( craft )[0][0].consumed_buckets == 0 );
        }
    }

    GIVEN( "the pinned non-charged tool is present" ) {
        u.i_add( item( itype_soldering_iron_portable, calendar::turn ) );
        u.invalidate_crafting_inventory();

        THEN( "the step trues up with no charge drain" ) {
            CHECK( ccb::domains::character::craft_consume_step_tools( u,  craft ) );
            CHECK( ccb::domains::items::get_step_tool_allocs( craft )[0][0].consumed_buckets == 20 );
        }
    }

    GIVEN( "the tool's buckets are full but the craft is not done" ) {
        // Buckets filled earlier with the tool present, then it was removed
        // before completion; the step-completion verifier must catch the
        // absence so the step does not finish on a missing tool.
        allocs[0][0].consumed_buckets = 20;
        ccb::domains::items::set_step_tool_allocs( craft,  allocs );
        craft.item_counter = 0;
        ccb::domains::items::set_tools_to_continue( craft,  true );
        u.invalidate_crafting_inventory();

        THEN( "the verifier fails and clears tools_to_continue" ) {
            CHECK_FALSE( ccb::domains::character::verify_step_tools( u,  craft, 0, u.pos_bub(), pickup_range,
                         /*pin_to_map=*/false ) );
            CHECK_FALSE( ccb::domains::items::has_tools_to_continue( craft ) );
        }
    }

    GIVEN( "the tool is removed within a bucket that has already been credited" ) {
        // Presence is sampled on bucket boundaries (matching charge-debit
        // semantics), so a tool removed mid-bucket is tolerated until the
        // next bucket boundary aborts the step.
        const recipe &rec = ccb::domains::items::get_making( craft );
        const double budget = rec.step_budget_moves( u, 0, 1, {} );
        REQUIRE( budget > 0.0 );
        allocs[0][0].consumed_buckets = 5;
        ccb::domains::items::set_step_tool_allocs( craft,  allocs );
        ccb::domains::items::set_current_step( craft,  0 );
        // Place progress comfortably inside bucket 5 (fraction ~0.22) so the
        // step's target is also 5: no boundary to cross this turn.
        ccb::domains::items::set_step_progress( craft,  budget * 0.22 );
        craft.item_counter = 2200000;
        u.invalidate_crafting_inventory();

        THEN( "the mid-bucket call does not abort" ) {
            CHECK( ccb::domains::character::craft_consume_step_tools( u,  craft ) );
            CHECK( ccb::domains::items::get_step_tool_allocs( craft )[0][0].consumed_buckets == 5 );
        }
    }

    GIVEN( "the tool is gone when progress crosses into the next bucket" ) {
        const recipe &rec = ccb::domains::items::get_making( craft );
        const double budget = rec.step_budget_moves( u, 0, 1, {} );
        REQUIRE( budget > 0.0 );
        allocs[0][0].consumed_buckets = 5;
        ccb::domains::items::set_step_tool_allocs( craft,  allocs );
        ccb::domains::items::set_current_step( craft,  0 );
        // Fraction ~0.30 puts the target at bucket 6, one past consumed_buckets.
        ccb::domains::items::set_step_progress( craft,  budget * 0.30 );
        craft.item_counter = 3000000;
        u.invalidate_crafting_inventory();

        THEN( "the boundary crossing re-checks presence and aborts" ) {
            CHECK_FALSE( ccb::domains::character::craft_consume_step_tools( u,  craft ) );
            CHECK( ccb::domains::items::get_step_tool_allocs( craft )[0][0].consumed_buckets == 5 );
        }
    }
}

TEST_CASE( "tool_use", "[crafting][tool]" )
{
    SECTION( "clean_water" ) {
        std::vector<item> tools;
        tools.push_back( tool_with_ammo( itype_popcan_stove, 500 ) );
        item plastic_bottle( itype_bottle_plastic );
        plastic_bottle.put_in(
            item( itype_water, calendar::turn_zero, 2 ), pocket_type::CONTAINER );
        tools.push_back( plastic_bottle );
        tools.emplace_back( itype_pot );

        // Can't actually test crafting here since crafting a liquid currently causes a ui prompt
        prep_craft( recipe_water_clean, tools, true );
    }
    SECTION( "clean_water_in_loaded_oil_cooker" ) {
        std::vector<item> tools;
        tools.push_back( tool_with_ammo( itype_popcan_stove, 500 ) );
        item plastic_bottle( itype_bottle_plastic );
        plastic_bottle.put_in(
            item( itype_water, calendar::turn_zero, 2 ), pocket_type::CONTAINER );
        tools.push_back( plastic_bottle );
        tools.emplace_back( itype_pot );
        tools.push_back( tool_with_ammo( itype_oil_cooker, 500 ) );

        // Can't actually test crafting here since crafting a liquid currently causes a ui prompt
        prep_craft( recipe_water_clean, tools, true );
    }
    SECTION( "clean_water_in_occupied_cooking_vessel" ) {
        std::vector<item> tools;
        tools.push_back( tool_with_ammo( itype_popcan_stove, 500 ) );
        item plastic_bottle( itype_bottle_plastic );
        plastic_bottle.put_in(
            item( itype_water, calendar::turn_zero, 2 ), pocket_type::CONTAINER );
        tools.push_back( plastic_bottle );
        item jar( itype_jar_glass_sealed );
        // If it's not watertight the water will spill.
        REQUIRE( ccb::domains::items::is_watertight_container( jar ) );
        jar.put_in( item( itype_water, calendar::turn_zero, 2 ), pocket_type::CONTAINER );
        tools.push_back( jar );

        prep_craft( recipe_water_clean, tools, false );
    }
    SECTION( "clean_water with broken tool" ) {
        std::vector<item> tools;
        tools.push_back( tool_with_ammo( itype_popcan_stove, 500 ) );
        item plastic_bottle( itype_bottle_plastic );
        plastic_bottle.put_in(
            item( itype_water, calendar::turn_zero, 2 ), pocket_type::CONTAINER );
        tools.push_back( plastic_bottle );
        tools.emplace_back( itype_pot );

        tools.front().set_flag( json_flag_ITEM_BROKEN );
        REQUIRE( tools.front().is_broken() );

        prep_craft( recipe_water_clean, tools, false );
    }
}

TEST_CASE( "broken_component", "[crafting][component]" )
{
    GIVEN( "a recipe with its required components" ) {
        recipe_id test_recipe( "flashlight" );

        std::vector<item> tools;
        tools.emplace_back( itype_amplifier );
        tools.emplace_back( itype_bottle_glass );
        tools.emplace_back( itype_light_bulb );
        tools.insert( tools.end(), 10, item( itype_cable ) );

        WHEN( "one of its components is broken" ) {
            tools.front().set_flag( json_flag_ITEM_BROKEN );
            REQUIRE( tools.front().is_broken() );

            THEN( "it should not be able to craft it" ) {
                prep_craft( test_recipe, tools, false );
            }
        }
    }
}

TEST_CASE( "crafting_does_not_consume_map_components_owned_by_another_faction",
           "[crafting][component][ownership]" )
{
    clear_avatar();
    clear_map();

    avatar &player = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms player_pos( 60, 60, 0 );
    const tripoint_bub_ms available_pos = player_pos + tripoint_rel_ms::east;
    player.setpos( here, player_pos );

    g->sim_world().faction_manager_ptr->create_if_needed();
    REQUIRE( g->sim_world().faction_manager_ptr->get( faction_free_merchants, false ) != nullptr );

    item owned_component( itype_2x4, calendar::turn );
    owned_component.set_owner( faction_free_merchants );
    here.add_item_or_charges( player_pos, owned_component );
    here.add_item_or_charges( available_pos, item( itype_2x4, calendar::turn ) );

    comp_selection<item_comp> selection;
    selection.use_from = usage_from::map;
    selection.comp = item_comp( itype_2x4, 1 );
    const std::list<item> consumed = player.consume_items(
                                         selection, 1, return_true<item> );

    REQUIRE( consumed.size() == 1 );
    CHECK( consumed.front().get_owner().is_null() );
    const map_stack owned_stack = here.i_at( player_pos );
    REQUIRE( owned_stack.size() == 1 );
    CHECK( owned_stack.begin()->get_owner() == faction_free_merchants );
    CHECK( here.i_at( available_pos ).empty() );
}

// Resume the first in progress craft found in the player's inventory
static int resume_craft()
{
    avatar &player_character = get_avatar();
    std::vector<item *> crafts = player_character.items_with( []( const item & itm ) {
        return itm.is_craft();
    } );
    REQUIRE( crafts.size() == 1 );
    item *craft = crafts.front();
    set_time( midday ); // Ensure light for crafting
    REQUIRE( ccb::domains::character::crafting_speed_multiplier( player_character,  *craft,
             std::optional<tripoint_bub_ms>( std::nullopt ) ) == 1.0 );
    REQUIRE( !player_character.mind().activity );
    player_character.use( ccb::domains::character::get_item_position( player_character,  craft ) );
    REQUIRE( player_character.mind().activity );
    REQUIRE( player_character.mind().activity.id() == ACT_CRAFT );
    int turns = 0;
    while( player_character.mind().activity.id() == ACT_CRAFT ) {
        ++turns;
        player_character.set_moves( 100 );
        player_character.mind().activity.do_turn( player_character );
        if( turns % 60 == 0 ) {
            ccb::domains::character::update_mental_focus( player_character );
        }
    }
    return turns;
}

static void verify_inventory( const std::vector<itype_id> &has,
                              const std::vector<itype_id> &hasnt )
{
    std::ostringstream os;
    os << "Inventory:\n";
    Character &player_character = get_player_character();
    for( const item *i : player_character.inv_dump() ) {
        os << "  " << i->typeId().str() << " (" << i->charges << ")\n";
    }
    os << "Wielded:\n" << player_character.get_wielded_item()->tname() << "\n";
    INFO( os.str() );
    for( const itype_id &i : has ) {
        INFO( "expecting " << i.c_str() );
        const bool has_item =
            player_has_item_of_type( i ) ||
            player_character.get_wielded_item()->typeId() == i;
        REQUIRE( has_item );
    }
    for( const itype_id &i : hasnt ) {
        INFO( "not expecting " << i.c_str() );
        const bool hasnt_item =
            !player_has_item_of_type( i ) &&
            !( player_character.get_wielded_item()->typeId() == i );
        REQUIRE( hasnt_item );
    }
}

TEST_CASE( "total_crafting_time_with_or_without_interruption", "[crafting][time][resume]" )
{
    GIVEN( "a recipe and all the required tools and materials to craft it" ) {
        recipe_id test_recipe( "razor_shaving" );
        int expected_time_taken = test_recipe->batch_time( get_player_character(), 1, 1, 0, {} );
        int expected_turns_taken = divide_round_up( expected_time_taken, 100 );

        std::vector<item> tools;
        tools.emplace_back( itype_pockknife );

        // Will interrupt after 2 turns, so craft needs to take at least that long
        REQUIRE( expected_turns_taken > 2 );
        int actual_turns_taken;

        WHEN( "crafting begins, and continues until the craft is completed" ) {
            tools.emplace_back( itype_razor_blade, calendar::turn_zero, 1 );
            tools.emplace_back( itype_plastic_chunk, calendar::turn_zero, 1 );
            prep_craft( test_recipe, tools, true );
            actual_turns_taken = actually_test_craft( test_recipe, INT_MAX );

            THEN( "it should take the expected number of turns" ) {
                CHECK( actual_turns_taken == expected_turns_taken );

                AND_THEN( "the finished item should be in the inventory" ) {
                    verify_inventory( { itype_razor_shaving }, { itype_razor_blade } );
                }
            }
        }

        WHEN( "crafting begins, but is interrupted after 2 turns" ) {
            tools.emplace_back( itype_razor_blade, calendar::turn_zero, 1 );
            tools.emplace_back( itype_plastic_chunk, calendar::turn_zero, 1 );
            prep_craft( test_recipe, tools, true );
            actual_turns_taken = actually_test_craft( test_recipe, 2 );
            REQUIRE( actual_turns_taken == 3 );

            THEN( "the in-progress craft should be in the inventory" ) {
                verify_inventory( { itype_craft }, { itype_razor_shaving } );

                AND_WHEN( "crafting resumes until the craft is finished" ) {
                    actual_turns_taken = resume_craft();

                    THEN( "it should take the remaining number of turns" ) {
                        CHECK( actual_turns_taken == expected_turns_taken - 2 );

                        AND_THEN( "the finished item should be in the inventory" ) {
                            verify_inventory( { itype_razor_shaving }, { itype_craft } );
                        }
                    }
                }
            }
        }
    }
}

static std::map<quality_id, itype_id> quality_to_tool = {{
        { qual_CUT, itype_pockknife }, { qual_SEW, itype_sewing_kit }, { qual_LEATHER_AWL, itype_awl_bone }, { qual_ANVIL, itype_fake_anvil }, { qual_HAMMER, itype_hammer }, { qual_SAW_M, itype_hacksaw }, { qual_CHISEL, itype_chisel }, { qual_FABRIC_CUT, itype_kevlar_shears }, { qual_WRENCH, itype_wrench }
    }
};

static void grant_proficiencies_to_character( Character &you, const recipe &r,
        bool grant_optional_proficiencies )
{
    if( grant_optional_proficiencies ) {
        for( const proficiency_id &prof : r.used_proficiencies() ) {
            you.add_proficiency( prof, true );
        }
    } else {
        REQUIRE( ccb::domains::character::known_proficiencies( you ).empty() );
    }
    for( const proficiency_id &prof : r.required_proficiencies() ) {
        you.add_proficiency( prof, true );
    }
}

static void test_skill_progression( const recipe_id &test_recipe, int expected_turns_taken,
                                    int morale_level, bool grant_optional_proficiencies )
{
    Character &you = get_player_character();
    int actual_turns_taken = 0;
    const recipe &r = *test_recipe;
    const skill_id skill_used = r.skill_used;
    // Do we need to check required skills too?
    const int starting_skill_level = r.difficulty;
    std::vector<item> tools;
    const requirement_data &req = r.simple_requirements();
    for( const std::vector<tool_comp> &tool_list : req.get_tools() ) {
        for( const tool_comp &tool : tool_list ) {
            tools.push_back( tool_with_ammo( tool.type, tool.count ) );
            break;
        }
    }
    for( const std::vector<quality_requirement> &qualities : req.get_qualities() ) {
        for( const quality_requirement &quality : qualities ) {
            const auto &tool_id = quality_to_tool.find( quality.type );
            CAPTURE( quality.type.str() );
            REQUIRE( tool_id != quality_to_tool.end() );
            tools.emplace_back( tool_id->second );
            break;
        }
    }
    for( const std::vector<item_comp> &components : req.get_components() ) {
        for( const item_comp &component : components ) {
            for( int i = 0; i < component.count * 2; ++i ) {
                tools.emplace_back( component.type );
            }
            break;
        }
    }

    prep_craft( test_recipe, tools, true );
    grant_proficiencies_to_character( you, r, grant_optional_proficiencies );
    ccb::domains::character::set_focus( you,  100 );
    if( morale_level != 0 ) {
        you.add_morale( morale_food_good, morale_level );
        REQUIRE( you.get_morale_level() == morale_level );
    }
    SkillLevel &level = you.get_skill_level_object( skill_used );
    int previous_exercise = level.exercise( true );
    int previous_knowledge = level.knowledgeExperience( true );
    do {
        actual_turns_taken += actually_test_craft( test_recipe, INT_MAX, starting_skill_level );
        if( static_cast<int>( you.get_skill_level( skill_used ) ) == starting_skill_level ) {
            int new_exercise = level.exercise( true );
            REQUIRE( previous_exercise < new_exercise );
            previous_exercise = new_exercise;
        }
        if( you.get_knowledge_level( skill_used ) == starting_skill_level ) {
            int new_knowledge = level.knowledgeExperience( true );
            REQUIRE( previous_knowledge < new_knowledge );
            previous_knowledge = new_knowledge;
        }
        give_tools( tools, true );
    } while( static_cast<int>( you.get_skill_level( skill_used ) ) == starting_skill_level );
    CAPTURE( test_recipe.str() );
    CAPTURE( expected_turns_taken );
    CAPTURE( grant_optional_proficiencies );
    CHECK( static_cast<int>( you.get_skill_level( skill_used ) ) == starting_skill_level + 1 );
    // since your knowledge and skill were the same to start, your theory should come out the same as skill in the end.
    CHECK( you.get_knowledge_level( skill_used ) == static_cast<int>( you.get_skill_level(
                skill_used ) ) );
    CHECK( actual_turns_taken == expected_turns_taken );
}

TEST_CASE( "crafting_skill_gain", "[skill] [crafting] [slow]" )
{
    SECTION( "lvl 0 -> 1" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_blanket_blanket_makeshift, 174, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_blanket_blanket_makeshift, 173, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_blanket_blanket_makeshift, 172, 100, true );
        }
    }
    SECTION( "lvl 1 -> 2" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_2byarm_guard, 2140, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_2byarm_guard, 1843, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_2byarm_guard, 1737, 100, true );
        }
    }
    SECTION( "lvl 2 -> lvl 3" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_vambrace_larmor, 6299, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_vambrace_larmor, 5237, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_vambrace_larmor, 4841, 100, true );
        }
    }
    SECTION( "lvl 3 -> lvl 4" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_armguard_larmor, 12112, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_armguard_larmor, 9982, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_armguard_larmor, 9184, 100, true );
        }
    }
    SECTION( "lvl 4 -> 5" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_armguard_metal, 19638, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_armguard_metal, 16126, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_armguard_metal, 14805, 100, true );
        }
    }
    SECTION( "lvl 5 -> 6" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_armguard_chitin, 28794, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_armguard_chitin, 23606, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_armguard_chitin, 21650, 100, true );
        }
    }
    SECTION( "lvl 6 -> 7" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_armguard_acidchitin, 39651, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_armguard_acidchitin, 32471, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_armguard_acidchitin, 29755, 100, true );
        }
    }
    SECTION( "lvl 7 -> 8" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_armor_hc_armguard, 52138, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_armor_hc_armguard, 42657, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_armor_hc_armguard, 39079, 100, true );
        }
    }
    SECTION( "lvl 8 -> 9" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_helmet_scavenger_debug, 66244, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_helmet_scavenger_debug, 54171, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_helmet_scavenger_debug, 49610, 100, true );
        }
    }
    SECTION( "lvl 9 -> 10" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_helmet_kabuto, 82490, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_helmet_kabuto, 67365, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_helmet_kabuto, 61584, 100, true );
        }
    }
    SECTION( "long craft with proficiency delays" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_longbow, 71192, 0, false );
            test_skill_progression( recipe_longbow, 28805, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_longbow, 56945, 50, false );
            test_skill_progression( recipe_longbow, 23609, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_longbow, 52211, 100, false );
            test_skill_progression( recipe_longbow, 21651, 100, true );
        }
    }
    SECTION( "extremely short craft" ) {
        GIVEN( "nominal morale" ) {
            test_skill_progression( recipe_fishing_hook_basic, 174, 0, true );
        }
        GIVEN( "high morale" ) {
            test_skill_progression( recipe_fishing_hook_basic, 173, 50, true );
        }
        GIVEN( "very high morale" ) {
            test_skill_progression( recipe_fishing_hook_basic, 172, 100, true );
        }
    }
}

TEST_CASE( "book_proficiency_mitigation", "[crafting][proficiency]" )
{
    GIVEN( "a recipe with required proficiencies" ) {
        clear_avatar();
        clear_map_without_vision();
        const recipe &test_recipe = *recipe_leather_belt;

        grant_skills_to_character( get_player_character(), test_recipe, 0 );
        const Character &ch = get_player_character();
        crafting_cost_context ctx_no_book{ ccb::domains::character::book_bonuses_nearby( ch ), {} };
        int unmitigated_time_taken = test_recipe.batch_time( ch, 1, 1, 0, ctx_no_book );

        WHEN( "player has a book mitigating lack of proficiency" ) {
            std::vector<item> books;
            books.emplace_back( itype_manual_tailor );
            give_tools( books, true );
            get_player_character().invalidate_crafting_inventory();
            crafting_cost_context ctx_with_book{ ccb::domains::character::book_bonuses_nearby( ch ), {} };
            int mitigated_time_taken = test_recipe.batch_time( ch, 1, 1, 0, ctx_with_book );
            THEN( "it takes less time to craft the recipe" ) {
                CHECK( mitigated_time_taken < unmitigated_time_taken );
            }
            AND_WHEN( "player acquires missing proficiencies" ) {
                grant_proficiencies_to_character( get_player_character(), test_recipe, true );
                crafting_cost_context ctx_proficient{ ccb::domains::character::book_bonuses_nearby( ch ), {} };
                int proficient_time_taken = test_recipe.batch_time( ch, 1, 1, 0, ctx_proficient );
                THEN( "it takes even less time to craft the recipe" ) {
                    CHECK( proficient_time_taken < mitigated_time_taken );
                }
            }
        }
    }
}

TEST_CASE( "partial_proficiency_mitigation", "[crafting][proficiency]" )
{
    GIVEN( "a recipe with required proficiencies" ) {
        clear_avatar();
        clear_map_without_vision();
        Character &tester = get_player_character();
        const recipe &test_recipe = *recipe_leather_belt;

        grant_skills_to_character( tester, test_recipe, 0 );
        int unmitigated_time_taken = test_recipe.batch_time( tester, 1, 1, 0, {} );

        WHEN( "player acquires partial proficiency" ) {
            for( const proficiency_id &prof : test_recipe.used_proficiencies() ) {
                ccb::domains::character::set_proficiency_practice( tester,  prof,
                        ccb::domains::character::proficiency_training_needed( tester,  prof ) / 2 );
            }
            int mitigated_time_taken = test_recipe.batch_time( tester, 1, 1, 0, {} );
            THEN( "it takes less time to craft the recipe" ) {
                CHECK( mitigated_time_taken < unmitigated_time_taken );
            }
            AND_WHEN( "player acquires missing proficiencies" ) {
                grant_proficiencies_to_character( tester, test_recipe, true );
                int proficient_time_taken = test_recipe.batch_time( tester, 1, 1, 0, {} );
                THEN( "it takes even less time to craft the recipe" ) {
                    CHECK( proficient_time_taken < mitigated_time_taken );
                }
            }
        }
    }
}

static void clear_and_setup( Character &c, map &m, item &tool )
{
    clear_character( c );
    ccb::domains::character::get_learned_recipes( c ); // cache auto-learned recipes
    c.set_skill_level( skill_fabrication, 10 );
    c.wield( tool );
    m.i_clear( c.pos_bub() );
}

TEST_CASE( "prompt_for_liquid_containers_-_crafting_1_makeshift_funnel", "[crafting]" )
{
    map &m = get_map();
    item pocketknife( itype_pockknife );
    const item backpack( itype_debug_backpack );

    GIVEN( "crafting 1 makeshift funnel" ) {
        WHEN( "3 empty plastic bottles on the ground" ) {
            item plastic_bottle( itype_bottle_plastic );
            REQUIRE( ccb::domains::items::is_watertight_container( plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( plastic_bottle, 3 );
            THEN( "no prompt" ) {
                craft_command cmd( &*recipe_makeshift_funnel, 1, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == true );
                const map_stack &items = m.i_at( c.pos_bub() );
                CHECK( items.size() == 3 );
                auto iter = items.begin();
                CHECK( iter->typeId() == plastic_bottle.typeId() );
                iter++;
                CHECK( iter->typeId() == plastic_bottle.typeId() );
                iter++;
                CHECK( iter->typeId() == plastic_bottle.typeId() );
            }
        }

        WHEN( "3 empty plastic bottles in inventory" ) {
            item plastic_bottle( itype_bottle_plastic );
            REQUIRE( ccb::domains::items::is_watertight_container( plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.inventory_state().worn.wear_item( c, backpack, false, false );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            THEN( "no prompt" ) {
                craft_command cmd( &*recipe_makeshift_funnel, 1, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == true );
                CHECK( m.i_at( c.pos_bub() ).empty() );
                CHECK( c.crafting_inventory().count_item( plastic_bottle.typeId() ) == 3 );
            }
        }

        WHEN( "3 full plastic bottles on the ground" ) {
            item plastic_bottle( itype_bottle_plastic );
            plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                   pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( plastic_bottle, 3 );
            REQUIRE( !ccb::domains::items::empty_container( *( m.i_at( c.pos_bub() ).begin() ) ) );
            THEN( "player is prompted" ) {
                REQUIRE( c.crafting_inventory().count_item( plastic_bottle.typeId() ) == 3 );
                craft_command cmd( &*recipe_makeshift_funnel, 1, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == false );
                const map_stack &items = m.i_at( c.pos_bub() );
                CHECK( items.size() == 3 );
                auto iter = items.begin();
                CHECK( iter->typeId() == plastic_bottle.typeId() );
                iter++;
                CHECK( iter->typeId() == plastic_bottle.typeId() );
                iter++;
                CHECK( iter->typeId() == plastic_bottle.typeId() );
            }
        }

        WHEN( "3 full plastic bottles in inventory" ) {
            item plastic_bottle( itype_bottle_plastic );
            plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                   pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.inventory_state().worn.wear_item( c, backpack, false, false );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            REQUIRE( !ccb::domains::items::empty_container( *( (
                         *c.inventory_state().worn.front().all_items_top().begin() ) ) ) );
            THEN( "player is prompted" ) {
                craft_command cmd( &*recipe_makeshift_funnel, 1, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == false );
                CHECK( m.i_at( c.pos_bub() ).empty() );
                CHECK( c.crafting_inventory().count_item( plastic_bottle.typeId() ) == 3 );
            }
        }

        WHEN( "3 empty and 3 full plastic bottles on the ground" ) {
            item empty_plastic_bottle( itype_bottle_plastic );
            item full_plastic_bottle( itype_bottle_plastic );
            full_plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                        pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( empty_plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( empty_plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( full_plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( empty_plastic_bottle, 3 );
            c.i_add_or_drop( full_plastic_bottle, 3 );
            REQUIRE( m.i_at( c.pos_bub() ).size() == 6 );
            THEN( "no prompt" ) {
                REQUIRE( c.crafting_inventory().count_item( empty_plastic_bottle.typeId() ) == 6 );
                craft_command cmd( &*recipe_makeshift_funnel, 1, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == true );
                CHECK( m.i_at( c.pos_bub() ).size() == 6 );
            }
        }

        WHEN( "3 empty and 3 full plastic bottles in inventory" ) {
            item empty_plastic_bottle( itype_bottle_plastic );
            item full_plastic_bottle( itype_bottle_plastic );
            full_plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                        pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( empty_plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( empty_plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( full_plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.inventory_state().worn.wear_item( c, backpack, false, false );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( full_plastic_bottle );
            c.i_add( full_plastic_bottle );
            c.i_add( full_plastic_bottle );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            REQUIRE( c.inventory_state().worn.front().all_items_top().size() == 6 );
            THEN( "no prompt" ) {
                REQUIRE( c.crafting_inventory().count_item( empty_plastic_bottle.typeId() ) == 6 );
                craft_command cmd( &*recipe_makeshift_funnel, 1, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == true );
                CHECK( m.i_at( c.pos_bub() ).empty() );
                CHECK( c.inventory_state().worn.front().all_items_top().size() == 6 );
            }
        }

        WHEN( "2 empty and 3 full plastic bottles on the ground" ) {
            item empty_plastic_bottle( itype_bottle_plastic );
            item full_plastic_bottle( itype_bottle_plastic );
            full_plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                        pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( empty_plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( empty_plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( full_plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( empty_plastic_bottle, 2 );
            c.i_add_or_drop( full_plastic_bottle, 3 );
            REQUIRE( m.i_at( c.pos_bub() ).size() == 5 );
            THEN( "player is prompted" ) {
                REQUIRE( c.crafting_inventory().count_item( empty_plastic_bottle.typeId() ) == 5 );
                craft_command cmd( &*recipe_makeshift_funnel, 1, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == false );
                CHECK( m.i_at( c.pos_bub() ).size() == 5 );
            }
        }

        WHEN( "2 empty and 3 full plastic bottles in inventory" ) {
            item empty_plastic_bottle( itype_bottle_plastic );
            item full_plastic_bottle( itype_bottle_plastic );
            full_plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                        pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( empty_plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( empty_plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( full_plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.inventory_state().worn.wear_item( c, backpack, false, false );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( full_plastic_bottle );
            c.i_add( full_plastic_bottle );
            c.i_add( full_plastic_bottle );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            REQUIRE( c.inventory_state().worn.front().all_items_top().size() == 5 );
            THEN( "player is prompted" ) {
                REQUIRE( c.crafting_inventory().count_item( empty_plastic_bottle.typeId() ) == 5 );
                craft_command cmd( &*recipe_makeshift_funnel, 1, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == false );
                CHECK( m.i_at( c.pos_bub() ).empty() );
                CHECK( c.inventory_state().worn.front().all_items_top().size() == 5 );
            }
        }
    }
}

TEST_CASE( "prompt_for_liquid_containers_-_batch_crafting_3_makeshift_funnels", "[crafting]" )
{
    map &m = get_map();
    item pocketknife( itype_pockknife );
    const item backpack( itype_debug_backpack );

    GIVEN( "crafting batch of 3 makeshift funnels" ) {
        WHEN( "10 empty plastic bottles on the ground" ) {
            item plastic_bottle( itype_bottle_plastic );
            REQUIRE( ccb::domains::items::is_watertight_container( plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( plastic_bottle, 10 );
            THEN( "no prompt" ) {
                craft_command cmd( &*recipe_makeshift_funnel, 3, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == true );
                CHECK( m.i_at( c.pos_bub() ).size() == 10 );
            }
        }

        WHEN( "10 empty plastic bottles in inventory" ) {
            item plastic_bottle( itype_bottle_plastic );
            REQUIRE( ccb::domains::items::is_watertight_container( plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.inventory_state().worn.wear_item( c, backpack, false, false );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            THEN( "no prompt" ) {
                craft_command cmd( &*recipe_makeshift_funnel, 3, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == true );
                CHECK( m.i_at( c.pos_bub() ).empty() );
                CHECK( c.crafting_inventory().count_item( plastic_bottle.typeId() ) == 10 );
            }
        }

        WHEN( "10 full plastic bottles on the ground" ) {
            item plastic_bottle( itype_bottle_plastic );
            plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                   pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( plastic_bottle, 10 );
            REQUIRE( !ccb::domains::items::empty_container( *( m.i_at( c.pos_bub() ).begin() ) ) );
            THEN( "player is prompted" ) {
                REQUIRE( c.crafting_inventory().count_item( plastic_bottle.typeId() ) == 10 );
                craft_command cmd( &*recipe_makeshift_funnel, 3, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == false );
                CHECK( m.i_at( c.pos_bub() ).size() == 10 );
            }
        }

        WHEN( "10 full plastic bottles in inventory" ) {
            item plastic_bottle( itype_bottle_plastic );
            plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                   pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.inventory_state().worn.wear_item( c, backpack, false, false );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            c.i_add( plastic_bottle );
            REQUIRE( !ccb::domains::items::empty_container( *( (
                         *c.inventory_state().worn.front().all_items_top().begin() ) ) ) );
            THEN( "player is prompted" ) {
                craft_command cmd( &*recipe_makeshift_funnel, 3, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == false );
                CHECK( m.i_at( c.pos_bub() ).empty() );
                CHECK( c.crafting_inventory().count_item( plastic_bottle.typeId() ) == 10 );
            }
        }

        WHEN( "10 empty and 3 full plastic bottles on the ground" ) {
            item empty_plastic_bottle( itype_bottle_plastic );
            item full_plastic_bottle( itype_bottle_plastic );
            full_plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                        pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( empty_plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( empty_plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( full_plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( empty_plastic_bottle, 10 );
            c.i_add_or_drop( full_plastic_bottle, 3 );
            REQUIRE( m.i_at( c.pos_bub() ).size() == 13 );
            THEN( "no prompt" ) {
                REQUIRE( c.crafting_inventory().count_item( empty_plastic_bottle.typeId() ) == 13 );
                craft_command cmd( &*recipe_makeshift_funnel, 3, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == true );
                CHECK( m.i_at( c.pos_bub() ).size() == 13 );
            }
        }

        WHEN( "10 empty and 3 full plastic bottles in inventory" ) {
            item empty_plastic_bottle( itype_bottle_plastic );
            item full_plastic_bottle( itype_bottle_plastic );
            full_plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                        pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( empty_plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( empty_plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( full_plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.inventory_state().worn.wear_item( c, backpack, false, false );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( full_plastic_bottle );
            c.i_add( full_plastic_bottle );
            c.i_add( full_plastic_bottle );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            REQUIRE( c.inventory_state().worn.front().all_items_top().size() == 13 );
            THEN( "no prompt" ) {
                REQUIRE( c.crafting_inventory().count_item( empty_plastic_bottle.typeId() ) == 13 );
                craft_command cmd( &*recipe_makeshift_funnel, 3, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == true );
                CHECK( m.i_at( c.pos_bub() ).empty() );
                CHECK( c.inventory_state().worn.front().all_items_top().size() == 13 );
            }
        }

        WHEN( "7 empty and 3 full plastic bottles on the ground" ) {
            item empty_plastic_bottle( itype_bottle_plastic );
            item full_plastic_bottle( itype_bottle_plastic );
            full_plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                        pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( empty_plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( empty_plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( full_plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( empty_plastic_bottle, 7 );
            c.i_add_or_drop( full_plastic_bottle, 3 );
            REQUIRE( m.i_at( c.pos_bub() ).size() == 10 );
            THEN( "player is prompted" ) {
                REQUIRE( c.crafting_inventory().count_item( empty_plastic_bottle.typeId() ) == 10 );
                craft_command cmd( &*recipe_makeshift_funnel, 3, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == false );
                CHECK( m.i_at( c.pos_bub() ).size() == 10 );
            }
        }

        WHEN( "7 empty and 3 full plastic bottles in inventory" ) {
            item empty_plastic_bottle( itype_bottle_plastic );
            item full_plastic_bottle( itype_bottle_plastic );
            full_plastic_bottle.put_in( item( itype_water, calendar::turn_zero, 2 ),
                                        pocket_type::CONTAINER );
            REQUIRE( ccb::domains::items::is_watertight_container( empty_plastic_bottle ) );
            REQUIRE( ccb::domains::items::empty_container( empty_plastic_bottle ) );
            REQUIRE( !ccb::domains::items::empty_container( full_plastic_bottle ) );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.inventory_state().worn.wear_item( c, backpack, false, false );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( empty_plastic_bottle );
            c.i_add( full_plastic_bottle );
            c.i_add( full_plastic_bottle );
            c.i_add( full_plastic_bottle );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            REQUIRE( c.inventory_state().worn.front().all_items_top().size() == 10 );
            THEN( "player is prompted" ) {
                REQUIRE( c.crafting_inventory().count_item( empty_plastic_bottle.typeId() ) == 10 );
                craft_command cmd( &*recipe_makeshift_funnel, 3, false, &c, c.pos_bub() );
                cmd.execute( true );
                item_filter filter = recipe_makeshift_funnel->get_component_filter();
                CHECK( cmd.continue_prompt_liquids( filter, true ) == false );
                CHECK( m.i_at( c.pos_bub() ).empty() );
                CHECK( c.inventory_state().worn.front().all_items_top().size() == 10 );
            }
        }
    }
}

TEST_CASE( "Unloading_non-empty_components", "[crafting]" )
{
    item candle( itype_candle );
    item cash_card( itype_cash_card );
    item sewing_kit( itype_sewing_kit );
    candle.ammo_set( candle.ammo_default(), -1 );
    cash_card.ammo_set( cash_card.ammo_default(), -1 );
    sewing_kit.ammo_set( sewing_kit.ammo_default(), -1 );
    REQUIRE( !ccb::domains::items::is_container_empty( candle ) );
    REQUIRE( !ccb::domains::items::is_container_empty( cash_card ) );
    REQUIRE( !ccb::domains::items::is_container_empty( sewing_kit ) );

    // candle -> candle wax: not ok
    CHECK( craft_command::safe_to_unload_comp( candle ) == false );
    // cash card -> cents: not ok
    CHECK( craft_command::safe_to_unload_comp( cash_card ) == false );
    // sewing kit -> thread: ok
    CHECK( craft_command::safe_to_unload_comp( sewing_kit ) == true );
}

TEST_CASE( "Warn_when_using_favorited_component", "[crafting]" )
{
    map &m = get_map();
    clear_map_without_vision();
    item pocketknife( itype_pockknife );

    GIVEN( "crafting 1 makeshift funnel" ) {
        WHEN( "no favorited components" ) {
            item plastic_bottle( itype_bottle_plastic );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( plastic_bottle, 3 );
            map_stack items = m.i_at( c.pos_bub() );
            REQUIRE( !items.empty() );
            REQUIRE( !items.begin()->is_favorite );
            THEN( "no warning" ) {
                CHECK( ccb::domains::character::can_start_craft( c,  &*recipe_makeshift_funnel,
                        recipe_filter_flags::none ) );
                CHECK( ccb::domains::character::can_start_craft( c,  &*recipe_makeshift_funnel,
                        recipe_filter_flags::no_favorite ) );
            }
        }
        WHEN( "all favorited components" ) {
            item plastic_bottle( itype_bottle_plastic );
            plastic_bottle.is_favorite = true;
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( plastic_bottle, 3 );
            map_stack items = m.i_at( c.pos_bub() );
            REQUIRE( !items.empty() );
            REQUIRE( items.begin()->is_favorite );
            THEN( "warning" ) {
                CHECK( ccb::domains::character::can_start_craft( c,  &*recipe_makeshift_funnel,
                        recipe_filter_flags::none ) );
                CHECK( !ccb::domains::character::can_start_craft( c,  &*recipe_makeshift_funnel,
                        recipe_filter_flags::no_favorite ) );
            }
        }
        WHEN( "1 favorited component" ) {
            item plastic_bottle( itype_bottle_plastic );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( plastic_bottle, 3 );
            map_stack items = m.i_at( c.pos_bub() );
            REQUIRE( !items.empty() );
            items.begin()->is_favorite = true;
            REQUIRE( items.begin()->is_favorite );
            THEN( "warning" ) {
                CHECK( ccb::domains::character::can_start_craft( c,  &*recipe_makeshift_funnel,
                        recipe_filter_flags::none ) );
                CHECK( !ccb::domains::character::can_start_craft( c,  &*recipe_makeshift_funnel,
                        recipe_filter_flags::no_favorite ) );
            }
        }
        WHEN( "1 favorited component, extra non-favorited components" ) {
            item plastic_bottle( itype_bottle_plastic );
            Character &c = get_player_character();
            clear_and_setup( c, m, pocketknife );
            REQUIRE( m.i_at( c.pos_bub() ).empty() );
            c.i_add_or_drop( plastic_bottle, 4 );
            map_stack items = m.i_at( c.pos_bub() );
            REQUIRE( !items.empty() );
            items.begin()->is_favorite = true;
            REQUIRE( items.begin()->is_favorite );
            THEN( "no warning" ) {
                CHECK( ccb::domains::character::can_start_craft( c,  &*recipe_makeshift_funnel,
                        recipe_filter_flags::none ) );
                CHECK( ccb::domains::character::can_start_craft( c,  &*recipe_makeshift_funnel,
                        recipe_filter_flags::no_favorite ) );
            }
        }
    }
}

static bool found_all_in_list( const std::vector<item> &items,
                               std::map<const itype_id, std::pair<std::pair<const int, const int>, int>> &expected )
{
    bool ret = true;
    for( const item &i : items ) {
        bool expected_item = false;
        for( auto &found : expected ) {
            if( i.typeId() == found.first ) {
                expected_item = true;
                found.second.second += i.count_by_charges() ? i.charges : 1;
            }
        }
        if( !expected_item ) {
            ret = false;
        }
    }
    for( const auto &found : expected ) {
        CAPTURE( found.first.c_str() );
        CHECK( found.second.second >= found.second.first.first );
        CHECK( found.second.second <= found.second.first.second );
    }
    return ret;
}

TEST_CASE( "recipe_byproducts_and_byproduct_groups", "[recipes][crafting]" )
{
    GIVEN( "recipe with byproducts, normal definition" ) {
        const recipe *r = &recipe_test_tallow.obj();
        REQUIRE( r->has_byproducts() );
        const int count_cracklins = 4;
        const int count_gum = 10;

        WHEN( "crafting in batch of 1" ) {
            const int batch = 1;
            std::vector<item> bps = r->create_byproducts( batch );
            std::map<const itype_id, std::pair<std::pair<const int, const int>, int>> found_itype_count = {
                { itype_test_cracklins, { { count_cracklins * batch, count_cracklins * batch }, 0 } },
                { itype_test_gum, { { count_gum * batch, count_gum * batch }, 0 } }
            };
            CHECK( found_all_in_list( bps, found_itype_count ) );
        }

        WHEN( "crafting in batch of 2" ) {
            const int batch = 2;
            std::vector<item> bps = r->create_byproducts( batch );
            std::map<const itype_id, std::pair<std::pair<const int, const int>, int>> found_itype_count = {
                { itype_test_cracklins, { { count_cracklins * batch, count_cracklins * batch }, 0 } },
                { itype_test_gum, { { count_gum * batch, count_gum * batch }, 0 } }
            };
            CHECK( found_all_in_list( bps, found_itype_count ) );
        }

        WHEN( "crafting in batch of 10" ) {
            const int batch = 10;
            std::vector<item> bps = r->create_byproducts( batch );
            std::map<const itype_id, std::pair<std::pair<const int, const int>, int>> found_itype_count = {
                { itype_test_cracklins, { { count_cracklins * batch, count_cracklins * batch }, 0 } },
                { itype_test_gum, { { count_gum * batch, count_gum * batch }, 0 } }
            };
            CHECK( found_all_in_list( bps, found_itype_count ) );
        }
    }

    GIVEN( "recipe with byproducts, item group definition" ) {
        const recipe *r = &recipe_test_tallow2.obj();
        REQUIRE( r->has_byproducts() );
        const int count_cracklins = 1; // defined "charges" doesn't produce full stack
        const int count_gum = 10;
        const int lo = 2;
        const int hi = 3;

        WHEN( "crafting in batch of 1" ) {
            const int batch = 1;
            std::vector<item> bps = r->create_byproducts( batch );
            std::map<const itype_id, std::pair<std::pair<const int, const int>, int>> found_itype_count = {
                { itype_test_cracklins, { { count_cracklins *batch * lo, count_cracklins *batch * hi }, 0 } },
                { itype_test_gum, { { count_gum *batch * lo, count_gum *batch * hi }, 0 } }
            };
            CHECK( found_all_in_list( bps, found_itype_count ) );
        }

        WHEN( "crafting in batch of 2" ) {
            const int batch = 2;
            std::vector<item> bps = r->create_byproducts( batch );
            std::map<const itype_id, std::pair<std::pair<const int, const int>, int>> found_itype_count = {
                { itype_test_cracklins, { { count_cracklins *batch * lo, count_cracklins *batch * hi }, 0 } },
                { itype_test_gum, { { count_gum *batch * lo, count_gum *batch * hi }, 0 } }
            };
            CHECK( found_all_in_list( bps, found_itype_count ) );
        }

        WHEN( "crafting in batch of 10" ) {
            const int batch = 10;
            std::vector<item> bps = r->create_byproducts( batch );
            std::map<const itype_id, std::pair<std::pair<const int, const int>, int>> found_itype_count = {
                { itype_test_cracklins, { { count_cracklins *batch * lo, count_cracklins *batch * hi }, 0 } },
                { itype_test_gum, { { count_gum *batch * lo, count_gum *batch * hi }, 0 } }
            };
            CHECK( found_all_in_list( bps, found_itype_count ) );
        }
    }
}

TEST_CASE( "tools_with_charges_as_components", "[crafting]" )
{
    const int cotton_sheets_in_recipe = 2;
    const int threads_in_recipe = 10;
    map &m = get_map();
    Character &c = get_player_character();
    item pocketknife( itype_pockknife );
    item sew_kit( itype_sewing_kit );
    item thread( itype_thread );
    item sheet_cotton( itype_sheet_cotton );
    thread.charges = 100;
    sew_kit.put_in( thread, pocket_type::MAGAZINE );
    REQUIRE( sew_kit.ammo_remaining( ) == 100 );
    clear_and_setup( c, m, pocketknife );
    c.learn_recipe( &*recipe_balclava );
    c.set_skill_level( skill_survival, 10 );

    GIVEN( "sewing kit with thread on the ground" ) {
        REQUIRE( m.i_at( c.pos_bub() ).empty() );
        c.i_add_or_drop( sew_kit );
        c.i_add_or_drop( thread );
        c.i_add_or_drop( sheet_cotton, cotton_sheets_in_recipe );
        WHEN( "crafting a balaclava" ) {
            craft_command cmd( &*recipe_balclava, 1, false, &c, c.pos_bub() );
            cmd.execute( true );
            item res = cmd.create_in_progress_craft();
            THEN( "craft uses the free thread instead of tool ammo as component" ) {
                CHECK( !res.is_null() );
                CHECK( res.is_craft() );
                CHECK( res.components[itype_sheet_cotton].front().count() == cotton_sheets_in_recipe );
                // when threads aren't count by charges anymore, see line above
                CHECK( res.components[itype_thread].front().count() == threads_in_recipe );
                int cotton_sheets = 0;
                int threads = 0;
                int threads_in_tool = 0;
                for( const item &i : m.i_at( c.pos_bub() ) ) {
                    if( i.typeId() == itype_sheet_cotton ) {
                        cotton_sheets += i.count_by_charges() ? i.charges : 1;
                    } else if( i.typeId() == itype_thread ) {
                        threads += i.count_by_charges() ? i.charges : 1;
                    } else if( i.typeId() == itype_sewing_kit ) {
                        threads_in_tool += i.ammo_remaining( );
                    }
                }
                CHECK( cotton_sheets == 0 );
                CHECK( threads == 100 - threads_in_recipe );
                CHECK( threads_in_tool == 100 );
            }
        }
    }

    GIVEN( "sewing kit with thread in inventory" ) {
        const item backpack( itype_debug_backpack );
        item_location pack_loc( c, & **c.wear_item( backpack, false ) );
        REQUIRE( !!pack_loc.get_item() );
        REQUIRE( ccb::domains::items::is_container_empty( *( pack_loc ) ) );
        c.i_add_or_drop( sew_kit );
        c.i_add_or_drop( thread );
        c.i_add_or_drop( sheet_cotton, cotton_sheets_in_recipe );
        WHEN( "crafting a balaclava" ) {
            craft_command cmd( &*recipe_balclava, 1, false, &c, c.pos_bub() );
            cmd.execute( true );
            item res = cmd.create_in_progress_craft();
            THEN( "craft uses the free thread instead of tool ammo as component" ) {
                CHECK( !res.is_null() );
                CHECK( res.is_craft() );
                CHECK( res.components[itype_sheet_cotton].front().count() == cotton_sheets_in_recipe );
                // when threads aren't count by charges anymore, see line above
                CHECK( res.components[itype_thread].front().count() == threads_in_recipe );
                int cotton_sheets = 0;
                int threads = 0;
                int threads_in_tool = 0;
                for( const item *i : pack_loc->all_items_top() ) {
                    if( i->typeId() == itype_sheet_cotton ) {
                        cotton_sheets += i->count_by_charges() ? i->charges : 1;
                    } else if( i->typeId() == itype_thread ) {
                        threads += i->count_by_charges() ? i->charges : 1;
                    } else if( i->typeId() == itype_sewing_kit ) {
                        threads_in_tool += i->ammo_remaining( );
                    }
                }
                CHECK( cotton_sheets == 0 );
                CHECK( threads == 100 - threads_in_recipe );
                CHECK( threads_in_tool == 100 );
            }
        }
    }
}

// This test makes sure that rot is inherited properly when crafting. See the comments on
// inherit_rot_from_components for a description of what "inheritied properly" means
// using a default hotplate the macaroni uses 35x7 = 245 charges of hotplate, meat uses 35x20 = 700 charges of hotplate and 80x30 = 2400 charges of dehydrator
// looks like tool_with_ammo cannot spawn a hotplate/dehydrator with more than 500 charges, so until the default battery is changed I'm giving player 10 of each
// replaced hotplate with popcan_stove since hotplate got it's battery slot removed
TEST_CASE( "recipes_inherit_rot_of_components_properly", "[crafting][rot]" )
{
    Character &player_character = get_player_character();
    std::vector<item> tools;
    tools.insert( tools.end(), 10, tool_with_ammo( itype_popcan_stove, 500 ) );
    tools.insert( tools.end(), 10, tool_with_ammo( itype_dehydrator, 500 ) );
    tools.emplace_back( itype_pot_canning );
    tools.emplace_back( itype_knife_huge );

    GIVEN( "4 hours until rotten macaroni and fresh cheese" ) {

        item macaroni( itype_macaroni_raw, calendar::turn, 1 );
        item cheese( itype_cheese, calendar::turn, 1 );

        // Stay just outside the interactive three-hour spoilage warning while
        // still exercising inheritance from a nearly rotten component.
        ccb::domains::items::set_rot( macaroni,
                                      ccb::domains::items::get_shelf_life( macaroni ) - 4_hours );
        REQUIRE( ccb::domains::items::get_shelf_life( cheese ) - ccb::domains::items::get_rot(
                     cheese ) > 4_hours );

        tools.insert( tools.end(), 1, macaroni );
        tools.insert( tools.end(), 1, cheese );
        item &bottle = tools.emplace_back( itype_bottle_plastic ); // water container
        bottle.get_contents().insert_item( item( itype_water_clean, calendar::turn, 1 ),
                                           pocket_type::CONTAINER );

        WHEN( "crafting the mac and cheese" ) {
            prep_craft( recipe_macaroni_cooked, tools, true );
            actually_test_craft( recipe_macaroni_cooked, INT_MAX, 10 );

            THEN( "it should have exactly 4 hours until it spoils" ) {
                item_location mac_and_cheese = player_character.get_wielded_item();

                REQUIRE( mac_and_cheese->type->get_id() == recipe_macaroni_cooked->result() );

                CHECK( ccb::domains::items::get_shelf_life( *( mac_and_cheese ) ) - ccb::domains::items::get_rot( *
                        ( mac_and_cheese ) ) == 4_hours );
            }
        }
    }

    GIVEN( "fresh macaroni and fresh cheese" ) {
        item macaroni( itype_macaroni_raw, calendar::turn, 1 );
        item cheese( itype_cheese, calendar::turn, 1 );

        REQUIRE( ccb::domains::items::get_rot( macaroni ) == 0_turns );
        REQUIRE( ccb::domains::items::get_rot( cheese ) == 0_turns );

        tools.insert( tools.end(), 1, macaroni );
        tools.insert( tools.end(), 1, cheese );
        item &bottle = tools.emplace_back( itype_bottle_plastic ); // water container
        bottle.get_contents().insert_item( item( itype_water_clean, calendar::turn, 1 ),
                                           pocket_type::CONTAINER );

        WHEN( "crafting the mac and cheese" ) {
            prep_craft( recipe_macaroni_cooked, tools, true );
            actually_test_craft( recipe_macaroni_cooked, INT_MAX, 10 );

            THEN( "it should have no rot" ) {
                item_location mac_and_cheese = player_character.get_wielded_item();

                REQUIRE( mac_and_cheese->type->get_id() == recipe_macaroni_cooked->result() );

                CHECK( ccb::domains::items::get_rot( *( mac_and_cheese ) ) == 0_turns );
            }
        }
    }

    GIVEN( "meat with 1 percent of its shelf life left" ) {
        item meat( itype_meat, calendar::turn, 1 );

        ccb::domains::items::set_relative_rot( meat,  0.01, calendar::turn );

        tools.insert( tools.end(), 1, meat );

        WHEN( "crafting dehydrated meat" ) {
            prep_craft( recipe_dry_meat, tools, true );
            actually_test_craft( recipe_dry_meat, INT_MAX, 10 );

            THEN( "it should have 1 percent of its shelf life left" ) {
                item_location dehydrated_meat = player_character.get_wielded_item();

                // Dehydrating runs unattended, so the active loop parks the craft
                // on wall-clock; resolve it past its deadline to finish it.
                if( dehydrated_meat && dehydrated_meat->is_craft() ) {
                    const time_point ready = ccb::domains::items::get_ready_at( *( dehydrated_meat ) );
                    REQUIRE( ready != calendar::before_time_starts );
                    craft_resolve_overdue_passive( *dehydrated_meat, ready, dehydrated_meat );
                    dehydrated_meat = player_character.get_wielded_item();
                }

                REQUIRE( dehydrated_meat->type->get_id() == recipe_dry_meat->result() );

                CHECK( ccb::domains::items::get_relative_rot( *( dehydrated_meat ) ) == 0.01 );
            }
        }
    }
}

// Unit-level checks of component rot inheritance math.  Constructing an in-progress
// craft runs inherit_rot_from_components directly, so no crafting setup is needed.
// TEST_DATA weights are fixed: test_rot_a 250 g, test_rot_b 500 g, test_rot_result
// 30 days, test_rot_result_short 6 hours.  The seed multiplier must match
// ROT_SEED_MASS_MULT in item_degrade.cpp.  set_relative_rot truncates its result
// to whole turns, so components are given exact rot via set_rot instead and the
// craft side checks use a tolerance that covers the same truncation.
TEST_CASE( "craft_rot_inherit_modes", "[crafting][rot]" )
{
    static constexpr double mg_per_a = 250000;
    static constexpr double mg_per_b = 500000;
    static constexpr double seed_mult = 10.0;
    // Largest truncation error of set_relative_rot on the 30 day result shelf life.
    const auto approx_rot = []( double v ) {
        return Approx( v ).epsilon( 1e-5 );
    };

    GIVEN( "weighted mode with a going-bad and a fresh component" ) {
        item comp_a( itype_test_rot_a, calendar::turn, 1 );
        item comp_b( itype_test_rot_b, calendar::turn, 1 );
        ccb::domains::items::set_rot( comp_a,  ccb::domains::items::get_shelf_life( comp_a ) - 72_minutes );
        item_components comps;
        comps.add( comp_a );
        comps.add( comp_b );
        item craft( &*recipe_test_rot_result_rot_weighted, 1, comps,
                    std::vector<item_comp> {}, false );

        THEN( "the bad piece dominates the small batch" ) {
            const double expected = 0.95 * seed_mult * mg_per_a /
                                    ( seed_mult * mg_per_a + mg_per_b );
            CHECK( ccb::domains::items::get_relative_rot( craft ) == approx_rot( expected ) );
            CHECK( ccb::domains::items::get_relative_rot( craft ) > 0.5 );
        }
    }

    GIVEN( "weighted mode with one going-bad piece among many fresh ones" ) {
        item_components comps;
        for( int i = 0; i < 99; ++i ) {
            item comp( itype_test_rot_a, calendar::turn, 1 );
            ccb::domains::items::set_relative_rot( comp,  0.05, calendar::turn );
            comps.add( comp );
        }
        item comp_bad( itype_test_rot_a, calendar::turn, 1 );
        ccb::domains::items::set_rot( comp_bad,
                                      ccb::domains::items::get_shelf_life( comp_bad ) - 72_minutes );
        comps.add( comp_bad );
        item craft( &*recipe_test_rot_result_rot_weighted, 1, comps,
                    std::vector<item_comp> {}, false );

        THEN( "the large batch dilutes the bad piece" ) {
            const double expected = ( 99 * 0.05 * mg_per_a + 0.95 * seed_mult * mg_per_a ) /
                                    ( ( 99 + seed_mult ) * mg_per_a );
            CHECK( ccb::domains::items::get_relative_rot( craft ) == approx_rot( expected ) );
            CHECK( ccb::domains::items::get_relative_rot( craft ) < 0.2 );
        }
    }

    GIVEN( "preserve blend mode with a going-bad and a stale component" ) {
        item comp_a( itype_test_rot_a, calendar::turn, 1 );
        item comp_b( itype_test_rot_b, calendar::turn, 1 );
        ccb::domains::items::set_rot( comp_a,  ccb::domains::items::get_shelf_life( comp_a ) - 72_minutes );
        ccb::domains::items::set_relative_rot( comp_b,  0.4, calendar::turn );
        item_components comps;
        comps.add( comp_a );
        comps.add( comp_b );
        item craft( &*recipe_test_rot_result_rot_preserve_blend, 1, comps,
                    std::vector<item_comp> {}, false );

        THEN( "the weighted blend with the bad-mass-fraction floor is inherited" ) {
            const double expected = ( 0.95 * seed_mult * mg_per_a + 0.4 * mg_per_b ) /
                                    ( seed_mult * mg_per_a + mg_per_b );
            CHECK( ccb::domains::items::get_relative_rot( craft ) == approx_rot( expected ) );
        }
    }

    GIVEN( "max mode with a going-bad and a stale component" ) {
        item comp_a( itype_test_rot_a, calendar::turn, 1 );
        item comp_b( itype_test_rot_b, calendar::turn, 1 );
        ccb::domains::items::set_rot( comp_a,  ccb::domains::items::get_shelf_life( comp_a ) - 72_minutes );
        ccb::domains::items::set_relative_rot( comp_b,  0.5, calendar::turn );
        item_components comps;
        comps.add( comp_a );
        comps.add( comp_b );
        item craft( &*recipe_test_rot_result_rot_max, 1, comps,
                    std::vector<item_comp> {}, false );

        THEN( "the most rotten component wins regardless of mass" ) {
            CHECK( ccb::domains::items::get_relative_rot( craft ) == approx_rot( 0.95 ) );
        }
    }

    GIVEN( "shortest mode with a going-bad and a stale component" ) {
        item comp_a( itype_test_rot_a, calendar::turn, 1 );
        item comp_b( itype_test_rot_b, calendar::turn, 1 );
        ccb::domains::items::set_rot( comp_a,  ccb::domains::items::get_shelf_life( comp_a ) - 72_minutes );
        ccb::domains::items::set_relative_rot( comp_b,  0.5, calendar::turn );
        item_components comps;
        comps.add( comp_a );
        comps.add( comp_b );
        item craft( &*recipe_test_rot_result_rot_shortest, 1, comps,
                    std::vector<item_comp> {}, false );

        THEN( "the shortest remaining lifespan is inherited" ) {
            CHECK( ccb::domains::items::get_relative_rot( craft ) == Approx( 1.0 - 72_minutes / 30_days ) );
        }
    }

    GIVEN( "fresh mode with a rotten component" ) {
        item comp_a( itype_test_rot_a, calendar::turn, 1 );
        item comp_b( itype_test_rot_b, calendar::turn, 1 );
        ccb::domains::items::set_rot( comp_a,  ccb::domains::items::get_shelf_life( comp_a ) - 72_minutes );
        item_components comps;
        comps.add( comp_a );
        comps.add( comp_b );
        item craft( &*recipe_test_rot_result_rot_fresh, 1, comps,
                    std::vector<item_comp> {}, false );

        THEN( "the craft stays fresh" ) {
            CHECK( ccb::domains::items::get_rot( craft ) == 0_turns );
        }
    }

    GIVEN( "automatic mode with a raw result" ) {
        item comp_a( itype_test_rot_a, calendar::turn, 1 );
        item comp_b( itype_test_rot_b, calendar::turn, 1 );
        ccb::domains::items::set_rot( comp_a,  ccb::domains::items::get_shelf_life( comp_a ) - 72_minutes );
        ccb::domains::items::set_relative_rot( comp_b,  0.5, calendar::turn );
        item_components comps;
        comps.add( comp_a );
        comps.add( comp_b );
        item craft( &*recipe_test_rot_result_raw_rot_auto_raw, 1, comps,
                    std::vector<item_comp> {}, false );

        THEN( "the most rotten component wins without dilution" ) {
            CHECK( ccb::domains::items::get_relative_rot( craft ) == approx_rot( 0.95 ) );
        }
    }

    GIVEN( "automatic mode with a non-raw result" ) {
        item comp_a( itype_test_rot_a, calendar::turn, 1 );
        item comp_b( itype_test_rot_b, calendar::turn, 1 );
        ccb::domains::items::set_rot( comp_a,  ccb::domains::items::get_shelf_life( comp_a ) - 72_minutes );
        ccb::domains::items::set_relative_rot( comp_b,  0.4, calendar::turn );
        item_components comps;
        comps.add( comp_a );
        comps.add( comp_b );
        item craft( &*recipe_test_rot_result_rot_auto_blend, 1, comps,
                    std::vector<item_comp> {}, false );

        THEN( "the weighted blend with the bad-mass-fraction floor is inherited" ) {
            const double expected = ( 0.95 * seed_mult * mg_per_a + 0.4 * mg_per_b ) /
                                    ( seed_mult * mg_per_a + mg_per_b );
            CHECK( ccb::domains::items::get_relative_rot( craft ) == approx_rot( expected ) );
        }
    }

    GIVEN( "automatic mode with a short shelf life result and a nearly rotten component" ) {
        item comp_a( itype_test_rot_a, calendar::turn, 1 );
        item comp_b( itype_test_rot_b, calendar::turn, 1 );
        ccb::domains::items::set_rot( comp_a,  ccb::domains::items::get_shelf_life( comp_a ) - 72_minutes );
        ccb::domains::items::set_relative_rot( comp_b,  0.2, calendar::turn );
        item_components comps;
        comps.add( comp_a );
        comps.add( comp_b );
        item craft( &*recipe_test_rot_result_short_rot_auto_gate, 1, comps,
                    std::vector<item_comp> {}, false );

        THEN( "the shortest remaining lifespan is inherited" ) {
            // The component holds exactly 1.2 hours of remaining shelf life, the
            // result shelf life is 6 hours.
            CHECK( ccb::domains::items::get_relative_rot( craft ) == Approx( 1.0 - 72_minutes / 6_hours ) );
        }
    }

    GIVEN( "preserve blend mode with a near fully rotten component among barely bad ones" ) {
        item_components comps;
        for( int i = 0; i < 20; ++i ) {
            item comp( itype_test_rot_b, calendar::turn, 1 );
            ccb::domains::items::set_relative_rot( comp,  0.91, calendar::turn );
            comps.add( comp );
        }
        item comp_rotten( itype_test_rot_a, calendar::turn, 1 );
        ccb::domains::items::set_relative_rot( comp_rotten,  2.0, calendar::turn );
        comps.add( comp_rotten );
        item craft( &*recipe_test_rot_result_rot_preserve_blend, 1, comps,
                    std::vector<item_comp> {}, false );

        THEN( "the bad-mass-fraction floor overtakes the weighted blend" ) {
            // 20 x 500 g at 0.91 plus 250 g at 2.0: the weighted blend is 0.9366,
            // the floor is 5 x 2.0 x ( 10250 g / 102500 g ) = 1.0.
            CHECK( ccb::domains::items::get_relative_rot( craft ) == approx_rot( 1.0 ) );
        }
    }

    GIVEN( "preserve blend mode with going-bad components half near fully rotten" ) {
        item_components comps;
        for( int i = 0; i < 10; ++i ) {
            item comp( itype_test_rot_b, calendar::turn, 1 );
            ccb::domains::items::set_relative_rot( comp,  0.91, calendar::turn );
            comps.add( comp );
        }
        for( int i = 0; i < 10; ++i ) {
            item comp( itype_test_rot_a, calendar::turn, 1 );
            ccb::domains::items::set_relative_rot( comp,  2.0, calendar::turn );
            comps.add( comp );
        }
        item craft( &*recipe_test_rot_result_rot_preserve_blend, 1, comps,
                    std::vector<item_comp> {}, false );

        THEN( "the floor stays below the weighted blend once the batch is mostly rotten" ) {
            const double expected = ( 10 * 0.91 * mg_per_b + 10 * 2.0 * mg_per_a ) /
                                    ( 10 * mg_per_b + 10 * mg_per_a );
            CHECK( ccb::domains::items::get_relative_rot( craft ) == approx_rot( expected ) );
        }
    }
}

// Cooking rescues marginally old components: heated results get a rot reduction while
// every component stays below the salvage threshold, and none once any component
// reaches it.
TEST_CASE( "cooking_mitigates_salvageable_component_rot", "[crafting][rot]" )
{
    Character &player_character = get_player_character();
    std::vector<item> tools;
    tools.insert( tools.end(), 10, tool_with_ammo( itype_popcan_stove, 500 ) );
    tools.emplace_back( itype_pot_canning );
    tools.emplace_back( itype_knife_huge );

    GIVEN( "macaroni and cheese below the salvage threshold" ) {
        item macaroni( itype_macaroni_raw, calendar::turn, 1 );
        item cheese( itype_cheese, calendar::turn, 1 );
        ccb::domains::items::set_relative_rot( macaroni,  0.2, calendar::turn );
        ccb::domains::items::set_relative_rot( cheese,  0.2, calendar::turn );
        tools.insert( tools.end(), 1, macaroni );
        tools.insert( tools.end(), 1, cheese );
        item &bottle = tools.emplace_back( itype_bottle_plastic );
        bottle.get_contents().insert_item( item( itype_water_clean, calendar::turn, 1 ),
                                           pocket_type::CONTAINER );

        WHEN( "crafting the mac and cheese" ) {
            prep_craft( recipe_macaroni_cooked, tools, true );
            actually_test_craft( recipe_macaroni_cooked, INT_MAX, 10 );

            THEN( "the inherited rot is reduced" ) {
                item_location mac_and_cheese = player_character.get_wielded_item();
                REQUIRE( mac_and_cheese->type->get_id() == recipe_macaroni_cooked->result() );
                CHECK( ccb::domains::items::get_relative_rot( *( mac_and_cheese ) ) == Approx( 0.2 * 0.85 ) );
            }
        }
    }

    GIVEN( "components at the salvage threshold" ) {
        item macaroni( itype_macaroni_raw, calendar::turn, 1 );
        item cheese( itype_cheese, calendar::turn, 1 );
        ccb::domains::items::set_relative_rot( macaroni,  0.5, calendar::turn );
        ccb::domains::items::set_relative_rot( cheese,  0.5, calendar::turn );
        tools.insert( tools.end(), 1, macaroni );
        tools.insert( tools.end(), 1, cheese );
        item &bottle = tools.emplace_back( itype_bottle_plastic );
        bottle.get_contents().insert_item( item( itype_water_clean, calendar::turn, 1 ),
                                           pocket_type::CONTAINER );

        WHEN( "crafting the mac and cheese" ) {
            prep_craft( recipe_macaroni_cooked, tools, true );
            actually_test_craft( recipe_macaroni_cooked, INT_MAX, 10 );

            THEN( "the inherited rot is not reduced" ) {
                item_location mac_and_cheese = player_character.get_wielded_item();
                REQUIRE( mac_and_cheese->type->get_id() == recipe_macaroni_cooked->result() );
                CHECK( ccb::domains::items::get_relative_rot( *( mac_and_cheese ) ) == Approx( 0.5 ) );
            }
        }
    }
}

// Full crafting flow checks for the new inheritance modes.
TEST_CASE( "craft_rot_inherit_end_to_end", "[crafting][rot]" )
{
    Character &player_character = get_player_character();
    std::vector<item> tools;
    tools.emplace_back( itype_knife_huge );

    GIVEN( "a weighted mode recipe with a going-bad component" ) {
        item comp_a( itype_test_rot_a, calendar::turn, 1 );
        item comp_b( itype_test_rot_b, calendar::turn, 1 );
        ccb::domains::items::set_rot( comp_a,  ccb::domains::items::get_shelf_life( comp_a ) - 72_minutes );
        tools.insert( tools.end(), 1, comp_a );
        tools.insert( tools.end(), 1, comp_b );

        WHEN( "crafting the test recipe" ) {
            prep_craft( recipe_test_rot_result_rot_weighted, tools, true );
            actually_test_craft( recipe_test_rot_result_rot_weighted, INT_MAX, 10 );

            THEN( "the result carries the weighted rot" ) {
                item_location result = player_character.get_wielded_item();
                REQUIRE( result->type->get_id() == itype_test_rot_result );
                constexpr double mg_per_a = 250000;
                constexpr double mg_per_b = 500000;
                constexpr double seed_mult = 10.0;
                CHECK( ccb::domains::items::get_relative_rot( *( result ) ) == Approx( 0.95 * seed_mult * mg_per_a /
                        ( seed_mult * mg_per_a + mg_per_b ) ).epsilon( 1e-5 ) );
            }
        }
    }

    GIVEN( "a fresh mode recipe whose component rots while crafting" ) {
        item comp_a( itype_test_rot_a, calendar::turn, 1 );
        item comp_b( itype_test_rot_b, calendar::turn, 1 );
        tools.insert( tools.end(), 1, comp_a );
        tools.insert( tools.end(), 1, comp_b );

        WHEN( "crafting the test recipe" ) {
            prep_craft( recipe_test_rot_result_rot_fresh, tools, true );
            actually_test_craft( recipe_test_rot_result_rot_fresh, INT_MAX, 10, []( item & craft ) {
                bool component_rotted = false;
                for( auto &component_group : craft.components ) {
                    if( component_group.first == itype_test_rot_a ) {
                        for( item &component : component_group.second ) {
                            ccb::domains::items::set_relative_rot( component,  1.5, calendar::turn );
                            REQUIRE( ccb::domains::items::rotten( component ) );
                            component_rotted = true;
                        }
                    }
                }
                REQUIRE( component_rotted );
            } );

            THEN( "the result stays fresh" ) {
                item_location result = player_character.get_wielded_item();
                REQUIRE( result->type->get_id() == itype_test_rot_result );
                CHECK( ccb::domains::items::get_rot( *( result ) ) == 0_turns );
            }
        }
    }
}

TEST_CASE( "variant_crafting_recipes", "[crafting][slow]" )
{
    constexpr int max_iters = 50;
    Character &player_character = get_player_character();

    SECTION( "crafting non-variant recipe" ) {
        std::map<std::string, int> variant_counts;
        for( int i = 0; i < max_iters; i++ ) {
            std::vector<item> tools;
            tools.emplace_back( itype_sewing_kit );
            tools.emplace_back( itype_scissors );
            tools.insert( tools.end(), 10, item( itype_sheet_cotton ) );
            tools.insert( tools.end(), 10, item( itype_thread ) );
            const recipe_id apron_recipe = recipe_test_waist_apron_long;
            prep_craft( apron_recipe, tools, true );
            actually_test_craft( apron_recipe, INT_MAX, 10 );
            item_location apron = player_character.get_wielded_item();

            REQUIRE( apron->type->get_id() == apron_recipe->result() );
            REQUIRE( ccb::domains::items::has_itype_variant( *( apron ) ) );

            if( variant_counts.count( ccb::domains::items::itype_variant( *( apron ) ).id ) == 0 ) {
                variant_counts[ccb::domains::items::itype_variant( *( apron ) ).id] = 0;
            }
            variant_counts[ccb::domains::items::itype_variant( *( apron ) ).id]++;
        }
        int variants_captured = 0;
        for( const std::pair<std::string, int> var_count : variant_counts ) {
            CHECK( var_count.second < max_iters );
            variants_captured++;
        }
        CHECK( variants_captured > 1 );
    }

    SECTION( "crafting variant recipe" ) {
        int specific_variant_count = 0;
        for( int i = 0; i < max_iters; i++ ) {
            std::vector<item> tools;
            tools.emplace_back( itype_sewing_kit );
            tools.emplace_back( itype_scissors );
            tools.insert( tools.end(), 10, item( itype_sheet_cotton ) );
            tools.insert( tools.end(), 10, item( itype_thread ) );
            const recipe_id apron_recipe = recipe_test_xl_waist_apron_long_pink_apron_cotton;
            prep_craft( apron_recipe, tools, true );
            actually_test_craft( apron_recipe, INT_MAX, 10 );
            item_location apron = player_character.get_wielded_item();

            REQUIRE( apron->type->get_id() == apron_recipe->result() );
            REQUIRE( ccb::domains::items::has_itype_variant( *( apron ) ) );

            if( ccb::domains::items::itype_variant( *( apron ) ).id == "pink_apron_cotton" ) {
                specific_variant_count++;
            }
        }
        CHECK( specific_variant_count == max_iters );
    }
    SECTION( "recipe names" ) {
        const recipe_id basic_recipe = recipe_test_waist_apron_long;
        CHECK( basic_recipe.obj().result_name() == "long waist apron" );
        const recipe_id variant_recipe = recipe_test_waist_apron_long_pink_apron_cotton;
        CHECK( variant_recipe.obj().result_name() == "pink long waist apron" );
        const recipe_id sized_variant_recipe = recipe_test_xl_waist_apron_long_pink_apron_cotton;
        CHECK( sized_variant_recipe.obj().result_name() == "pink long waist apron XL" );
    }
}

static item *get_pseudo_item_by_type( const temp_crafting_inventory &crafting_inv,
                                      const itype_id &id )
{
    item *ret = nullptr;
    crafting_inv.visit_items(
    [&id, &ret]( item * node, item * ) {
        if( node->typeId() == id ) {
            ret = node;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    }
    );
    return ret;
}

TEST_CASE( "pseudo_tools_in_crafting_inventory", "[crafting][tools]" )
{
    clear_map_without_vision();
    map &here = get_map();

    clear_vehicles();
    clear_avatar();
    avatar &player = get_avatar();
    player.setpos( here, tripoint_bub_ms( 60, 58, 0 ) );
    const tripoint_bub_ms veh_pos( 60, 60, 0 );
    const tripoint_bub_ms furn1_pos( 60, 57, 0 );
    const tripoint_bub_ms furn2_pos( 60, 56, 0 );

    const itype_id pseudo_tool = furn_f_smoking_rack.obj().crafting_pseudo_item;

    GIVEN( "a vehicle with a liquid tank" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_test_rv, veh_pos, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        for( const vpart_reference &door : veh->get_avail_parts( VPFLAG_OPENABLE ) ) {
            door.part().open = true;
        }

        WHEN( "the tank contains liquid" ) {
            REQUIRE( veh->fuel_left( here, itype_water ) == 0 );
            int charges = 50;
            for( const vpart_reference &tank : veh->get_avail_parts( vpart_bitflags::VPFLAG_FLUIDTANK ) ) {
                tank.part().ammo_set( itype_water, charges );
                charges = 0;
            }
            REQUIRE( veh->fuel_left( here, itype_water ) == 50 );

            THEN( "crafting inventory does not contain the liquid" ) {
                player.invalidate_crafting_inventory();
                CHECK( player.crafting_inventory().count_item( itype_water_faucet ) == 0 );
                CHECK( player.crafting_inventory().charges_of( itype_water ) == 0 );
            }
            WHEN( "the vehicle has a water faucet part" ) {
                REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
                         vpart_water_faucet ) >= 0 );
                THEN( "crafting inventory contains the liquid" ) {
                    player.invalidate_crafting_inventory();
                    CHECK( player.crafting_inventory().count_item( itype_water_faucet ) == 1 );
                    CHECK( player.crafting_inventory().charges_of( itype_water ) == 50 );
                }
            }
            WHEN( "the vehicle has two water faucets" ) {
                REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::south,
                         vpart_water_faucet ) >= 0 );
                THEN( "crafting inventory contains the liquid" ) {
                    player.invalidate_crafting_inventory();
                    CHECK( player.crafting_inventory().count_item( itype_water_faucet ) == 1 );
                    CHECK( player.crafting_inventory().charges_of( itype_water ) == 50 );
                }
            }
        }
        clear_vehicles();
    }
    GIVEN( "a smoking rack" ) {
        REQUIRE( here.furn_set( furn1_pos, furn_f_smoking_rack ) );
        WHEN( "the smoking rack does not contain any charcoal" ) {
            REQUIRE( here.i_at( furn1_pos ).empty() );
            THEN( "crafting inventory contains pseudo tool for the smoker, but without any ammo" ) {
                player.invalidate_crafting_inventory();
                CHECK( player.crafting_inventory().count_item( pseudo_tool ) == 1 );
                const item *rack = get_pseudo_item_by_type( player.crafting_inventory(), pseudo_tool );
                REQUIRE( rack != nullptr );
                CHECK( rack->ammo_remaining( ) == 0 );
            }
        }
        WHEN( "the smoking rack contains charcoal" ) {
            here.add_item( furn1_pos, item( itype_charcoal, calendar::turn_zero, 200 ) );
            THEN( "crafting inventory contains pseudo tool for the smoker, with ammo" ) {
                player.invalidate_crafting_inventory();
                CHECK( player.crafting_inventory().count_item( pseudo_tool ) == 1 );
                const item *rack = get_pseudo_item_by_type( player.crafting_inventory(), pseudo_tool );
                REQUIRE( rack != nullptr );
                CHECK( rack->ammo_remaining() == 200 );
            }
            GIVEN( "an additional smoking rack" ) {
                REQUIRE( here.furn_set( furn2_pos, furn_f_smoking_rack ) );
                WHEN( "the second smoking rack does not contain any charcoal" ) {
                    REQUIRE( here.i_at( furn2_pos ).empty() );
                    THEN( "crafting inventory contains pseudo tool for smoking rack, with ammo" ) {
                        player.invalidate_crafting_inventory();
                        CHECK( player.crafting_inventory().count_item( pseudo_tool ) == 1 );
                        const item *rack = get_pseudo_item_by_type( player.crafting_inventory(), pseudo_tool );
                        REQUIRE( rack != nullptr );
                        CHECK( rack->ammo_remaining() == 200 );
                    }
                }
                WHEN( "the second smoking rack also contains charcoal" ) {
                    here.add_item( furn2_pos, item( itype_charcoal, calendar::turn_zero, 100 ) );
                    THEN( "crafting inventory contains pseudo tool for smoking rack, with ammo" ) {
                        player.invalidate_crafting_inventory();
                        CHECK( player.crafting_inventory().count_item( pseudo_tool ) == 1 );
                        const item *rack = get_pseudo_item_by_type( player.crafting_inventory(), pseudo_tool );
                        REQUIRE( rack != nullptr );
                        CHECK( rack->ammo_remaining() == 300 );
                    }
                }
            }
        }
        clear_map_without_vision();
    }
    GIVEN( "a deployed solar cooker" ) {
        REQUIRE( here.furn_set( furn1_pos, furn_f_solar_cooker ) );

        WHEN( "it is a clear day with sufficient sunlight" ) {
            scoped_weather_override weather_clear( WEATHER_CLEAR );
            set_time( calendar::turn_zero + 12_hours );
            REQUIRE( here.is_outside( furn1_pos ) );

            THEN( "crafting inventory contains the solar cooker pseudo-tool" ) {
                player.invalidate_crafting_inventory();
                CHECK( player.crafting_inventory().count_item( itype_fake_solar_cooker ) == 1 );
            }
        }

        WHEN( "it is nighttime" ) {
            scoped_weather_override weather_clear( WEATHER_CLEAR );
            set_time( calendar::turn_zero );

            THEN( "crafting inventory does NOT contain the solar cooker pseudo-tool" ) {
                player.invalidate_crafting_inventory();
                CHECK( player.crafting_inventory().count_item( itype_fake_solar_cooker ) == 0 );
            }
        }

        WHEN( "it is cloudy" ) {
            scoped_weather_override weather_overcast( weather_cloudy );
            set_time( calendar::turn_zero + 12_hours );
            REQUIRE( here.is_outside( furn1_pos ) );

            THEN( "crafting inventory does NOT contain the solar cooker pseudo-tool" ) {
                player.invalidate_crafting_inventory();
                CHECK( player.crafting_inventory().count_item( itype_fake_solar_cooker ) == 0 );
            }
        }

        WHEN( "the tile is indoors" ) {
            const ter_id ter_concrete_wall( "t_concrete_wall" );
            const ter_id ter_concrete_floor( "t_thconc_floor" );
            const ter_id ter_flat_roof( "t_flat_roof" );
            // Build a 5x5 walled room with floor inside and roof above
            for( const tripoint_bub_ms &pt : points_in_radius( furn1_pos, 2 ) ) {
                if( square_dist( pt, furn1_pos ) == 2 ) {
                    REQUIRE( here.ter_set( pt, ter_concrete_wall ) );
                }
            }
            for( const tripoint_bub_ms &pt : points_in_radius( furn1_pos, 1 ) ) {
                if( pt != furn1_pos ) {
                    REQUIRE( here.ter_set( pt, ter_concrete_wall ) );
                } else {
                    REQUIRE( here.ter_set( pt, ter_concrete_floor ) );
                }
            }
            for( const tripoint_bub_ms &pt : points_in_radius( furn1_pos + tripoint::above, 2 ) ) {
                REQUIRE( here.ter_set( pt, ter_flat_roof ) );
            }
            // Re-place the furniture on the floor
            REQUIRE( here.furn_set( furn1_pos, furn_f_solar_cooker ) );
            here.set_outside_cache_dirty( furn1_pos.z() );
            ccb::domains::maps::build_outside_cache( here,  furn1_pos.z() );
            REQUIRE_FALSE( here.is_outside( furn1_pos ) );

            scoped_weather_override weather_clear( WEATHER_CLEAR );
            set_time( calendar::turn_zero + 12_hours );

            THEN( "crafting inventory does NOT contain the solar cooker pseudo-tool" ) {
                player.invalidate_crafting_inventory();
                CHECK( player.crafting_inventory().count_item( itype_fake_solar_cooker ) == 0 );
            }
        }
        clear_map_without_vision();
    }
}


TEST_CASE( "prepared_craft_choices_roundtrip_without_consuming_materials",
           "[crafting][craft_selection]" )
{
    for( const recipe_id &id : {
             recipe_cudgel_test_steps_charged,
             recipe_cudgel_test_charged_fast_stepless
         } ) {
        DYNAMIC_SECTION( id.str() ) {
            prep_craft( id, { item( itype_2x4 ), tool_with_ammo( itype_soldering_iron_portable, 50 ) },
                        true );
            set_time( midday );
            avatar &crafter = get_avatar();
            crafter.learn_recipe( &*id );
            const auto materials = crafter.items_with( []( const item & it ) {
                return it.typeId() == itype_2x4;
            } );
            REQUIRE( materials.size() == 1 );
            item_location material( crafter, materials.front() );
            const int64_t uid = material->uid().get_value();
            craft_command selected( &*id, 1, false, &crafter, crafter.pos_bub() );
            // Old component-only callers must still collect step tools later.
            selected.execute( true );
            REQUIRE( selected.prepare() );
            CHECK_FALSE( crafter.mind().activity );
            REQUIRE( material );
            CHECK( material->uid().get_value() == uid );
            CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 50 );
            std::ostringstream encoded;
            JsonOut out( encoded );
            selected.serialize_selection( out );
            const JsonValue value = json_loader::from_string( encoded.str() );
            const JsonObject data = value.get_object();
            data.allow_omitted_members();
            std::optional<craft_command> accepted = craft_command::from_selection( crafter, data );
            REQUIRE( accepted );
            CHECK_FALSE( crafter.mind().activity );
            REQUIRE( material );
            CHECK( material->uid().get_value() == uid );
            CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 50 );
            accepted->execute_prepared();
            CHECK( crafter.mind().activity.id() == ACT_CRAFT );
            CHECK_FALSE( material );
            CHECK_FALSE( craft_command::from_selection( crafter, data ) );
        }
    }
}

TEST_CASE( "craft_choices_reject_missing_extra_and_reduced_requirements",
           "[crafting][craft_selection]" )
{
    const recipe_id id = recipe_cudgel_test_steps_charged;
    prep_craft( id, { item( itype_2x4 ), tool_with_ammo( itype_soldering_iron_portable, 50 ) }, true );
    set_time( midday );
    avatar &crafter = get_avatar();
    crafter.learn_recipe( &*id );
    std::vector<comp_selection<item_comp>> components{ { usage_from::player, item_comp( itype_2x4, 1 ) } };
    std::vector<comp_selection<tool_comp>> tools;
    std::vector<comp_selection<tool_comp>> step_tools{
        { usage_from::player, tool_comp( itype_soldering_iron_portable, 40 ) }
    };
    int batch = 1;
    std::optional<tripoint_abs_ms> target;
    SECTION( "missing component" ) {
        components.clear();
    }
    SECTION( "extra component" ) {
        components.push_back( components.front() );
    }
    SECTION( "zero component count" ) {
        components.front().comp.count = 0;
    }
    SECTION( "no component source" ) {
        components.front().use_from = usage_from::none;
    }
    SECTION( "missing step tool" ) {
        step_tools.clear();
    }
    SECTION( "reduced step tool charges" ) {
        step_tools.front().comp.count = 1;
    }
    SECTION( "wrong step tool" ) {
        step_tools.front().comp.type = itype_pockknife;
    }
    SECTION( "extra step tool" ) {
        step_tools.push_back( step_tools.front() );
    }
    SECTION( "charged tool without source" ) {
        step_tools.front().use_from = usage_from::none;
    }
    SECTION( "tool exists only in another source" ) {
        step_tools.front().use_from = usage_from::map;
    }
    SECTION( "unexpected flat tool" ) {
        tools = step_tools;
    }
    SECTION( "invalid batch" ) {
        batch = 0;
    }
    SECTION( "batch above supported input" ) {
        batch = crafting_batch_input_max + 1;
    }
    SECTION( "distant destination" ) {
        target = crafter.pos_abs() + tripoint( 5, 0, 0 );
    }
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_object();
    out.member( "recipe", id );
    out.member( "batch", batch );
    out.member( "long", false );
    out.member( "flags", 0 );
    out.member( "components", components );
    out.member( "tools", tools );
    out.member( "step_tools", step_tools );
    out.member( "plans", std::vector<int> {} );
    if( target ) {
        out.member( "location", *target );
    }
    out.end_object();
    const JsonValue value = json_loader::from_string( encoded.str() );
    const JsonObject data = value.get_object();
    data.allow_omitted_members();
    CHECK_FALSE( craft_command::from_selection( crafter, data ) );
    CHECK_FALSE( crafter.mind().activity );
    CHECK( crafter.amount_of( itype_2x4 ) == 1 );
    CHECK( get_remaining_charges( itype_soldering_iron_portable ) == 50 );
}

TEST_CASE( "craft_liquid_warning_keeps_original_container_identity",
           "[crafting][craft_selection]" )
{
    for( const bool filled : {
             false, true
         } ) {
        DYNAMIC_SECTION( "filled=" << filled ) {
            clear_avatar();
            clear_map();
            map &here = get_map();
            avatar &crafter = get_avatar();
            item knife( itype_pockknife );
            clear_and_setup( crafter, here, knife );
            std::vector<item_location> containers;
            std::vector<int64_t> ids;
            for( int i = 0; i < 3; ++i ) {
                item bottle( itype_bottle_plastic );
                if( filled ) {
                    REQUIRE( bottle.put_in( item( itype_water_clean, calendar::turn, 1 ),
                                            pocket_type::CONTAINER ).success() );
                }
                item_location source = here.add_item_or_charges_ret_loc( crafter.pos_bub(), bottle );
                REQUIRE( source );
                containers.push_back( source );
                ids.push_back( source->uid().get_value() );
            }
            craft_command selected( &*recipe_makeshift_funnel, 1, false, &crafter, crafter.pos_bub() );
            selected.execute( true );
            CHECK( selected.continue_prompt_liquids( recipe_makeshift_funnel->get_component_filter(),
                    true ) == !filled );
            for( size_t i = 0; i < containers.size(); ++i ) {
                REQUIRE( containers[i] );
                CHECK( containers[i]->uid().get_value() == ids[i] );
                CHECK( ccb::domains::items::empty_container( *( containers[i] ) ) == !filled );
            }
        }
    }
}

TEST_CASE( "craft_preview_cannot_count_one_noncharge_item_twice",
           "[crafting][craft_selection]" )
{
    clear_avatar();
    clear_map();
    avatar &crafter = get_avatar();
    crafter.set_wielded_item( item( itype_bottle_plastic ) );
    const item_location source = crafter.get_wielded_item();
    const comp_selection<item_comp> selection{ usage_from::player, item_comp( itype_bottle_plastic, 1 ) };
    CHECK_FALSE( ccb::domains::character::preview_crafting_components( crafter,  { selection, selection },
                 1,
    []( const item & ) {
        return true;
    } ) );
    CHECK( source );
}

TEST_CASE( "craft_component_preference_uses_the_crafters_survival_skill",
           "[crafting][craft_selection]" )
{
    clear_avatar();
    npc remote;
    clear_character( remote );
    item material( itype_meat );
    material.set_flag( json_flag_HIDDEN_POISON );
    get_avatar().set_skill_level( skill_survival, 0 );
    remote.set_skill_level( skill_survival, 6 );
    CHECK_FALSE( is_preferred_component( material, remote ) );
    CHECK( is_preferred_component( material, get_avatar() ) );
    get_avatar().set_skill_level( skill_survival, 6 );
    remote.set_skill_level( skill_survival, 0 );
    remote.set_knowledge_level( skill_survival, 0 );
    CHECK( is_preferred_component( material, remote ) );
    CHECK_FALSE( is_preferred_component( material, get_avatar() ) );
}


TEST_CASE( "craft_resume_choices_preserve_paid_tool_buckets", "[crafting][craft_selection]" )
{
    const recipe_id id = recipe_cudgel_test_charged_fast_stepless;
    prep_craft( id, { item( itype_2x4 ), tool_with_ammo( itype_soldering_iron_portable, 50 ) }, true );
    setup_test_craft( id );
    avatar &crafter = get_avatar();
    item &craft = *crafter.get_wielded_item();
    const int charges = get_remaining_charges( itype_soldering_iron_portable );
    const int paid = ccb::domains::items::get_step_tool_allocs(
                         craft ).front().front().consumed_buckets;
    REQUIRE( paid > 0 );
    ccb::domains::items::set_tools_to_continue( craft,  false );
    auto selected = craft_resume_selection::prepare( crafter, craft );
    REQUIRE( selected );
    CHECK_FALSE( ccb::domains::items::has_tools_to_continue( craft ) );
    CHECK( get_remaining_charges( itype_soldering_iron_portable ) == charges );
    std::ostringstream encoded;
    JsonOut out( encoded );
    selected->serialize( out );
    const JsonValue value = json_loader::from_string( encoded.str() );
    const JsonObject data = value.get_object();
    data.allow_omitted_members();
    SECTION( "apply once without charging paid work" ) {
        auto accepted = craft_resume_selection::from_selection( crafter, craft, data );
        REQUIRE( accepted );
        REQUIRE( accepted->apply( crafter, craft ) );
        CHECK( ccb::domains::items::has_tools_to_continue( craft ) );
        CHECK( ccb::domains::items::get_step_tool_allocs( craft ).front().front().consumed_buckets ==
               paid );
        CHECK( get_remaining_charges( itype_soldering_iron_portable ) == charges );
        CHECK_FALSE( accepted->apply( crafter, craft ) );
        CHECK_FALSE( craft_resume_selection::from_selection( crafter, craft, data ) );
    }
    SECTION( "reject selection made before progress changed" ) {
        ++craft.item_counter;
        CHECK_FALSE( craft_resume_selection::from_selection( crafter, craft, data ) );
        CHECK_FALSE( selected->apply( crafter, craft ) );
        CHECK_FALSE( ccb::domains::items::has_tools_to_continue( craft ) );
        CHECK( get_remaining_charges( itype_soldering_iron_portable ) == charges );
    }
}

TEST_CASE( "craft_resume_keeps_future_tool_choices_when_the_tool_is_absent",
           "[crafting][craft_selection]" )
{
    const recipe_id id = recipe_cudgel_test_steps_charged;
    prep_craft( id, { item( itype_2x4 ), tool_with_ammo( itype_soldering_iron_portable, 50 ) }, true );
    setup_test_craft( id );
    avatar &crafter = get_avatar();
    item &craft = *crafter.get_wielded_item();
    REQUIRE( ccb::domains::items::get_current_step( craft ) == 0 );
    REQUIRE( ccb::domains::items::get_step_tool_allocs( craft )[1].size() == 1 );
    const step_tool_alloc future = ccb::domains::items::get_step_tool_allocs( craft )[1].front();
    const auto tools = crafter.items_with( []( const item & it ) {
        return it.typeId() == itype_soldering_iron_portable;
    } );
    REQUIRE( tools.size() == 1 );
    item_location( crafter, tools.front() ).remove_item();
    ccb::domains::items::set_tools_to_continue( craft,  false );
    auto selected = craft_resume_selection::prepare( crafter, craft );
    REQUIRE( selected );
    std::ostringstream encoded;
    JsonOut out( encoded );
    selected->serialize( out );
    const JsonValue value = json_loader::from_string( encoded.str() );
    const JsonObject data = value.get_object();
    data.allow_omitted_members();
    auto accepted = craft_resume_selection::from_selection( crafter, craft, data );
    REQUIRE( accepted );
    REQUIRE( accepted->apply( crafter, craft ) );
    REQUIRE( ccb::domains::items::get_step_tool_allocs( craft )[1].size() == 1 );
    const step_tool_alloc &retained = ccb::domains::items::get_step_tool_allocs( craft )[1].front();
    CHECK( retained.sel.comp == future.sel.comp );
    CHECK( retained.sel.use_from == future.sel.use_from );
    CHECK( retained.consumed_buckets == future.consumed_buckets );
}

TEST_CASE( "craft_completion_waits_for_delivery_and_survives_save_reload_once",
           "[crafting][craft_selection]" )
{
    const recipe_id id = recipe_cudgel_test_charged_fast_stepless;
    prep_craft( id, { item( itype_2x4 ), tool_with_ammo( itype_soldering_iron_portable, 50 ) }, true );
    setup_test_craft( id );
    avatar &crafter = get_avatar();
    item &craft = *crafter.get_wielded_item();
    craft.item_counter = 10000000;
    const auto wait_for_destination = []( std::vector<item> &, bool ) {
        return false;
    };
    CHECK_FALSE( ccb::domains::character::advance_craft_completion( crafter,  craft,
                 wait_for_destination ) );
    REQUIRE( ccb::domains::items::get_craft_results( craft ).pending.size() == 1 );
    CHECK( ccb::domains::items::get_craft_results( craft ).stage ==
           craft_completion_stage::primary_results );
    const int64_t result_id = ccb::domains::items::get_craft_results(
                                  craft ).pending.front().uid().get_value();
    const std::string before_retry = capture_rng_state();
    CHECK_FALSE( ccb::domains::character::advance_craft_completion( crafter,  craft,
                 wait_for_destination ) );
    CHECK( capture_rng_state() == before_retry );
    CHECK( ccb::domains::items::get_craft_results( craft ).pending.front().uid().get_value() ==
           result_id );
    std::ostringstream encoded;
    JsonOut out( encoded );
    craft.serialize( out );
    const JsonValue value = json_loader::from_string( encoded.str() );
    item restored;
    restored.deserialize( value.get_object() );
    REQUIRE( restored.is_craft() );
    REQUIRE( ccb::domains::items::get_craft_results( restored ).pending.size() == 1 );
    CHECK( ccb::domains::items::get_craft_results( restored ).pending.front().typeId() ==
           itype_cudgel );
    int received = 0;
    const auto receive = [&]( std::vector<item> &items, bool ) {
        received += items.size();
        items.clear();
        return true;
    };
    REQUIRE( ccb::domains::character::advance_craft_completion( crafter,  restored, receive ) );
    CHECK( received == 1 );
    CHECK( ccb::domains::items::get_craft_results( restored ).stage == craft_completion_stage::done );
    const std::string completed_rng = capture_rng_state();
    REQUIRE( ccb::domains::character::advance_craft_completion( crafter,  restored, receive ) );
    CHECK( received == 1 );
    CHECK( capture_rng_state() == completed_rng );
}


TEST_CASE( "craft_activity_rejects_a_missing_workpiece_before_using_its_recipe",
           "[crafting][craft_owned]" )
{
    clear_avatar();
    avatar &crafter = get_avatar();
    item_location missing;
    crafter.assign_activity( craft_activity_actor( missing, false ) );
    CHECK_FALSE( crafter.mind().activity );
}

TEST_CASE( "owned_craft_completion_keeps_native_single_result_wielding",
           "[crafting][craft_owned]" )
{
    const recipe_id id = recipe_cudgel_test_charged_fast_stepless;
    prep_craft( id, { item( itype_2x4 ), tool_with_ammo( itype_soldering_iron_portable, 50 ) }, true );
    setup_test_craft( id );
    avatar &crafter = get_avatar();
    item_location workpiece = crafter.get_wielded_item();
    crafter.cancel_activity();
    workpiece->item_counter = 10000000;
    crafter.assign_activity( craft_activity_actor( workpiece, false, &crafter ) );
    REQUIRE( crafter.mind().activity );
    crafter.set_moves( 100 );
    crafter.mind().activity.do_turn( crafter );
    CHECK_FALSE( crafter.mind().activity );
    REQUIRE( crafter.get_wielded_item() );
    CHECK( crafter.get_wielded_item()->typeId() == itype_cudgel );
    CHECK_FALSE( workpiece );
    const std::string after_completion = capture_rng_state();
    CHECK_FALSE( deliver_owned_craft( crafter, workpiece, {} ) );
    CHECK( capture_rng_state() == after_completion );
}

TEST_CASE( "owned_craft_consumes_a_wielded_ingredient_before_freeing_the_hand",
           "[crafting][craft_owned]" )
{
    const recipe_id id = recipe_cudgel_test_charged_fast_stepless;
    prep_craft( id, { item( itype_2x4 ), tool_with_ammo( itype_soldering_iron_portable, 50 ) }, true );
    set_time( midday );
    avatar &crafter = get_avatar();
    crafter.learn_recipe( &id.obj() );
    const auto materials = crafter.items_with( []( const item & it ) {
        return it.typeId() == itype_2x4;
    } );
    REQUIRE( materials.size() == 1 );
    REQUIRE( crafter.wield( item_location( crafter, materials.front() ) ) );
    craft_command selected( &id.obj(), 1, false, &crafter, std::nullopt );
    REQUIRE( selected.prepare() );
    std::ostringstream encoded;
    JsonOut out( encoded );
    selected.serialize_selection( out );
    std::ostringstream placement;
    JsonOut start( placement );
    start.start_object();
    start.member( "placement", static_cast<int>( craft_placement::wield ) );
    start.member( "weapon", capture_item_source( crafter, crafter.get_wielded_item() ) );
    start.member( "disposition" );
    start.start_object();
    start.member( "action", "drop" );
    start.member( "container", 0 );
    start.member( "pocket", 0 );
    start.end_object();
    start.end_object();
    std::string wire = encoded.str();
    REQUIRE( wire.back() == '}' );
    wire.pop_back();
    wire += ",\"start\":" + placement.str() + "}";
    const JsonValue value = json_loader::from_string( wire );
    const JsonObject input = value.get_object();
    input.allow_omitted_members();
    auto accepted = craft_command::from_selection( crafter, input );
    REQUIRE( accepted );
    accepted->execute_prepared();
    REQUIRE( crafter.mind().activity.id() == ACT_CRAFT );
    REQUIRE( crafter.get_wielded_item() );
    CHECK( crafter.get_wielded_item()->is_craft() );
    CHECK( crafter.get_wielded_item()->components.size() == 1 );
    CHECK( get_map().i_at( crafter.pos_bub() ).empty() );
    crafter.cancel_activity();
}

TEST_CASE( "owned_craft_repairs_only_after_the_owners_choice",
           "[crafting][craft_owned]" )
{
    const recipe_id id = recipe_cudgel_test_charged_fast_stepless;
    prep_craft( id, { item( itype_2x4 ), tool_with_ammo( itype_soldering_iron_portable, 50 ) }, true );
    setup_test_craft( id );
    avatar &crafter = get_avatar();
    item_location workpiece = crafter.get_wielded_item();
    crafter.cancel_activity();
    ccb::domains::items::set_tools_to_continue( *( workpiece ),  false );
    const int paid = ccb::domains::items::get_step_tool_allocs( *
                     ( workpiece ) ).front().front().consumed_buckets;
    const int charges = get_remaining_charges( itype_soldering_iron_portable );
    crafter.assign_activity( craft_activity_actor( workpiece, false, &crafter ) );
    auto *actor = dynamic_cast<craft_activity_actor *>( crafter.mind().activity.actor.get() );
    REQUIRE( actor );
    CHECK( actor->waiting_for() == "repair" );
    crafter.set_moves( 100 );
    crafter.mind().activity.do_turn( crafter );
    CHECK( crafter.get_moves() == 100 );
    CHECK_FALSE( ccb::domains::items::has_tools_to_continue( *( workpiece ) ) );
    const auto selection = craft_resume_selection::prepare( crafter, *workpiece );
    REQUIRE( selection );
    std::ostringstream wire;
    JsonOut out( wire );
    out.start_object();
    out.member( "decision", "repair" );
    out.member( "selection", *selection );
    out.end_object();
    const JsonValue request = json_loader::from_string( wire.str() );
    const JsonObject choice = request.get_object();
    choice.allow_omitted_members();
    REQUIRE( actor->apply_owned_choice( crafter, choice ) );
    CHECK( actor->waiting_for().empty() );
    CHECK( ccb::domains::items::has_tools_to_continue( *( workpiece ) ) );
    CHECK( ccb::domains::items::get_step_tool_allocs( *( workpiece ) ).front().front().consumed_buckets
           == paid );
    CHECK( get_remaining_charges( itype_soldering_iron_portable ) == charges );
    CHECK_FALSE( actor->apply_owned_choice( crafter, choice ) );
    crafter.cancel_activity();
}

TEST_CASE( "owned_craft_retains_partially_delivered_liquid_without_regenerating_it",
           "[crafting][craft_owned][liquid]" )
{
    const recipe_id id = recipe_cudgel_test_charged_fast_stepless;
    prep_craft( id, { item( itype_2x4 ), tool_with_ammo( itype_soldering_iron_portable, 50 ) }, true );
    setup_test_craft( id );
    avatar &crafter = get_avatar();
    item_location workpiece = crafter.get_wielded_item();
    crafter.cancel_activity();
    workpiece->item_counter = 10000000;
    craft_result_state &completion = ccb::domains::items::get_craft_results( *( workpiece ) );
    completion.stage = craft_completion_stage::primary_results;
    completion.primary_had_results = true;
    completion.pending.emplace_back( itype_gasoline, calendar::turn, 20 );
    const int64_t liquid_id = completion.pending.front().uid().get_value();
    item &bottle = get_map().add_item_or_charges( crafter.pos_bub(), item( itype_bottle_plastic ) );
    item supply( itype_gasoline, calendar::turn, 10000 );
    const int capacity = ccb::domains::items::get_remaining_capacity_for_liquid( bottle,  supply,
                         true );
    REQUIRE( capacity > 5 );
    REQUIRE( ccb::domains::items::fill_with( bottle,  supply, capacity - 5 ) == capacity - 5 );
    const std::string before = capture_rng_state();
    REQUIRE_FALSE( deliver_owned_craft( crafter, workpiece, {} ) );
    CHECK( capture_rng_state() == before );
    REQUIRE( workpiece );
    CHECK( ccb::domains::items::get_craft_results( *( workpiece ) ).pending.front().uid().get_value() ==
           liquid_id );
    unload_liquid_choice choice;
    choice.source = liquid_id;
    choice.kind = LD_ITEM;
    choice.container = capture_item_source( crafter, item_location( map_cursor( get_map(),
                                            crafter.pos_bub() ),
                                            &bottle ) );
    REQUIRE_FALSE( deliver_owned_craft( crafter, workpiece, { choice } ) );
    REQUIRE( workpiece );
    CHECK( ccb::domains::items::legacy_front( bottle ).charges == capacity );
    CHECK( ccb::domains::items::get_craft_results( *( workpiece ) ).pending.front().charges == 15 );
    const std::string after_partial = capture_rng_state();
    REQUIRE_FALSE( deliver_owned_craft( crafter, workpiece, { choice } ) );
    CHECK( ccb::domains::items::get_craft_results( *( workpiece ) ).pending.front().charges == 15 );
    CHECK( capture_rng_state() == after_partial );
    item &second = get_map().add_item_or_charges( crafter.pos_bub(), item( itype_bottle_plastic ) );
    choice.container = capture_item_source( crafter, item_location( map_cursor( get_map(),
                                            crafter.pos_bub() ),
                                            &second ) );
    REQUIRE( deliver_owned_craft( crafter, workpiece, { choice } ) );
    CHECK_FALSE( workpiece );
    CHECK( ccb::domains::items::legacy_front( second ).charges == 15 );
    CHECK( ccb::domains::items::legacy_front( bottle ).charges == capacity );
}

TEST_CASE( "completed_practice_craft_removed_on_cancel_and_abort", "[crafting][practice]" )
{
    const recipe_id practice_rec_id( "prac_health_care_beg" );

    SECTION( "cancel_activity removes completed practice workpiece" ) {
        prep_craft( practice_rec_id, { item( itype_id( "bandages" ) ) }, true );
        setup_test_craft( practice_rec_id );
        avatar &crafter = get_avatar();
        item_location loc = crafter.get_wielded_item();
        REQUIRE( loc );
        loc->item_counter = 10000000;
        ccb::domains::items::get_craft_results( *loc ).stage = craft_completion_stage::done;
        REQUIRE( crafter.mind().activity );
        crafter.cancel_activity();
        CHECK_FALSE( loc );
    }

    SECTION( "do_turn removes completed practice workpiece when craft check fails" ) {
        prep_craft( practice_rec_id, { item( itype_id( "bandages" ) ) }, true );
        setup_test_craft( practice_rec_id );
        avatar &crafter = get_avatar();
        item_location wielded = crafter.get_wielded_item();
        REQUIRE( wielded );
        item dropped_copy = *wielded;
        crafter.cancel_activity();
        dropped_copy.item_counter = 10000000;
        ccb::domains::items::get_craft_results( dropped_copy ).stage = craft_completion_stage::done;
        const tripoint_bub_ms drop_pos = crafter.pos_bub();
        item &dropped = get_map().add_item( drop_pos, std::move( dropped_copy ) );
        item_location map_loc( map_cursor( get_map(), drop_pos ), &dropped );
        REQUIRE( map_loc );
        crafter.assign_activity( craft_activity_actor( map_loc, true ) );
        REQUIRE( crafter.mind().activity );
        crafter.setpos( get_map(), drop_pos + tripoint( 3, 0, 0 ) );
        crafter.mind().activity.do_turn( crafter );
        CHECK_FALSE( map_loc );
        CHECK_FALSE( crafter.mind().activity );
    }
}
