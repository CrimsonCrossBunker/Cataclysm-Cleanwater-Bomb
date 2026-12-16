#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_CORE_HANDLES_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_CORE_HANDLES_H

#include "scripting/lua_platform/rt_core/rt_core_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstdint>
#include <memory>
#include <string>

namespace cata::lua_platform::rt_core_detail
{

using i64 = std::int64_t;
using cstr = const std::string &;
using ctab = const sol::table &;
using cobj = const sol::object &;
using opt_tab = const sol::optional<sol::table> &;
using opt_str = const sol::optional<std::string> &;
using opt_i64 = const sol::optional<std::int64_t> &;
using opt_bool = const sol::optional<bool> &;

#define RT_ID( K ) std::string id() const { return read_handle_id( token, *definition, K ); }
#define RT_C0( M, FN ) self_t &M() { FN( token, *definition ); return *this; }
#define RT_C1( M, FN, A1 ) self_t &M( A1 a1 ) { FN( token, *definition, a1 ); return *this; }
#define RT_C2( M, FN, A1, A2 ) self_t &M( A1 a1, A2 a2 ) { FN( token, *definition, a1, a2 ); return *this; }
#define RT_C3( M, FN, A1, A2, A3 ) self_t &M( A1 a1, A2 a2, A3 a3 ) { FN( token, *definition, a1, a2, a3 ); return *this; }
#define RT_C4( M, FN, A1, A2, A3, A4 ) self_t &M( A1 a1, A2 a2, A3 a3, A4 a4 ) { FN( token, *definition, a1, a2, a3, a4 ); return *this; }
#define RT_C5( M, FN, A1, A2, A3, A4, A5 ) self_t &M( A1 a1, A2 a2, A3 a3, A4 a4, A5 a5 ) { FN( token, *definition, a1, a2, a3, a4, a5 ); return *this; }
#define RT_C6( M, FN, A1, A2, A3, A4, A5, A6 ) self_t &M( A1 a1, A2 a2, A3 a3, A4 a4, A5 a5, A6 a6 ) { FN( token, *definition, a1, a2, a3, a4, a5, a6 ); return *this; }
#define RT_TT( M, K ) self_t &M( ctab o ) { terrain_transform_rule( token, *definition, K, o ); return *this; }
#define RT_EW( M, OP ) self_t &M( cstr f, i64 v ) { event_transformation_where_ordered( token, *definition, OP, f, v ); return *this; }
#define RT_SELF_ID( H, K ) using self_t = H; std::string id() const { return read_handle_id( token, *definition, K ); }
#define RT_STR( M, F, K ) std::string M() const { require_readable_handle( token, *definition, K ); return definition->F; }
#define RT_RP( M, FN, K ) self_t &M( ctab o ) { FN( token, *definition, K, o ); return *this; }

struct terrain_transform_definition_handle {
    std::shared_ptr<terrain_transform_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( terrain_transform_definition_handle, "terrain transform" )
    RT_TT( terrain, "terrain" )
    RT_TT( furniture, "furniture" )
    RT_TT( field, "field" )
    RT_TT( trap, "trap" )
};
struct post_process_generator_definition_handle {
    std::shared_ptr<post_process_generator_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( post_process_generator_definition_handle, "post-process generator" )
    RT_C2( stage, post_process_generator_stage, cstr, opt_tab )
};
struct scenario_definition_handle {
    std::shared_ptr<scenario_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( scenario_definition_handle, "scenario" )
    RT_C1( location, scenario_location, cstr )
    RT_C1( profession, scenario_profession, cstr )
    RT_C1( allowed_trait, scenario_allowed_trait, cstr )
    RT_C1( forced_trait, scenario_forced_trait, cstr )
    RT_C1( forbidden_trait, scenario_forbidden_trait, cstr )
    RT_C1( flag, scenario_flag, cstr )
    RT_C1( requirement, scenario_requirement, cstr )
    RT_C1( on_start, scenario_on_start, cstr )
};
struct vehicle_color_palette_definition_handle {
    std::shared_ptr<vehicle_color_palette_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( vehicle_color_palette_definition_handle, "vehicle color palette" )
    RT_C2( group, vehicle_color_palette_group, ctab, ctab )
};
struct monster_group_definition_handle {
    std::shared_ptr<monster_group_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( monster_group_definition_handle, "monster group" )
    RT_C6( monster, monster_group_monster, cstr, i64, i64, i64, i64, opt_tab )
    RT_C6( group, monster_group_group, cstr, i64, i64, i64, i64, opt_tab )
};
struct overmap_connection_definition_handle {
    std::shared_ptr<overmap_connection_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( overmap_connection_definition_handle, "overmap connection" )
    RT_C5( subtype, overmap_connection_subtype, cstr, i64, ctab, bool, bool )
};
struct speed_description_definition_handle {
    std::shared_ptr<speed_description_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( speed_description_definition_handle, "speed description" )
    RT_C2( value, speed_description_value, double, ctab )
};
struct harvest_drop_type_definition_handle {
    std::shared_ptr<harvest_drop_type_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( harvest_drop_type_definition_handle, "harvest drop type" )
    RT_C1( skill, harvest_drop_type_skill, cstr )
};
struct harvest_definition_handle {
    std::shared_ptr<harvest_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( harvest_definition_handle, "harvest" )
    RT_C1( drop, harvest_drop, ctab )
    RT_C2( item_flag, harvest_item_flag, cstr, cstr )
    RT_C2( item_fault, harvest_item_fault, cstr, cstr )
};
struct construction_category_definition_handle {
    std::shared_ptr<construction_category_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_ID( "construction category" )
};
struct construction_group_definition_handle {
    std::shared_ptr<construction_group_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_ID( "construction group" )
};
struct vehicle_part_location_definition_handle {
    std::shared_ptr<vehicle_part_location_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_ID( "vehicle part location" )
};
struct mood_face_definition_handle {
    std::shared_ptr<mood_face_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( mood_face_definition_handle, "mood face" )
    RT_C2( value, mood_face_value, i64, cstr )
};
struct damage_info_order_definition_handle {
    std::shared_ptr<damage_info_order_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( damage_info_order_definition_handle, "damage info order" )
    RT_C3( section, damage_info_order_section, cstr, i64, bool )
};
struct vehicle_part_category_definition_handle {
    std::shared_ptr<vehicle_part_category_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_ID( "vehicle part category" )
};
struct named_color_definition_handle {
    std::shared_ptr<named_color_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_STR( name, name, "named color" )
};
struct rotatable_symbol_definition_handle {
    std::shared_ptr<rotatable_symbol_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_STR( key, key, "rotatable symbol" )
};
struct ascii_art_definition_handle {
    std::shared_ptr<ascii_art_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( ascii_art_definition_handle, "ASCII art" )
    RT_C1( line, ascii_art_line, cstr )
};
struct limb_score_definition_handle {
    std::shared_ptr<limb_score_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_ID( "limb score" )
};
struct hit_range_definition_handle {
    std::shared_ptr<hit_range_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_ID( "hit range" )
};
struct bash_damage_profile_definition_handle {
    std::shared_ptr<bash_damage_profile_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( bash_damage_profile_definition_handle, "bash damage profile" )
    RT_C2( factor, bash_damage_profile_factor, cstr, double )
};
struct clothing_mod_definition_handle {
    std::shared_ptr<clothing_mod_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( clothing_mod_definition_handle, "clothing modification" )
    RT_C1( modifier, clothing_mod_modifier, ctab )
};
struct overmap_land_use_code_definition_handle {
    std::shared_ptr<overmap_land_use_code_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_ID( "overmap land-use code" )
};
struct overmap_vision_definition_handle {
    std::shared_ptr<overmap_vision_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( overmap_vision_definition_handle, "overmap vision" )
    RT_C1( appearance, overmap_vision_appearance, ctab )
    RT_C0( blend_adjacent, overmap_vision_blend_adjacent )
};
struct overmap_location_definition_handle {
    std::shared_ptr<overmap_location_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( overmap_location_definition_handle, "overmap location" )
    RT_C1( terrain, overmap_location_terrain, cstr )
    RT_C1( terrain_flag, overmap_location_terrain_flag, cstr )
};
struct map_extra_collection_definition_handle {
    std::shared_ptr<map_extra_collection_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( map_extra_collection_definition_handle, "map-extra collection" )
    RT_C2( extra, map_extra_collection_extra, cstr, i64 )
};
struct vehicle_group_definition_handle {
    std::shared_ptr<vehicle_group_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( vehicle_group_definition_handle, "vehicle group" )
    RT_C2( vehicle, vehicle_group_vehicle, cstr, i64 )
};
struct vehicle_placement_definition_handle {
    std::shared_ptr<vehicle_placement_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( vehicle_placement_definition_handle, "vehicle placement" )
    RT_C1( location, vehicle_placement_location, ctab )
};
struct vehicle_spawn_definition_handle {
    std::shared_ptr<vehicle_spawn_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( vehicle_spawn_definition_handle, "vehicle spawn" )
    RT_C2( builtin, vehicle_spawn_builtin, cstr, double )
    RT_C3( vehicle, vehicle_spawn_vehicle, cstr, double, ctab )
};
struct fault_group_definition_handle {
    std::shared_ptr<fault_group_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( fault_group_definition_handle, "fault group" )
    RT_C2( fault, fault_group_fault, cstr, i64 )
};
struct explosion_light_definition_handle {
    std::shared_ptr<explosion_light_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( explosion_light_definition_handle, "explosion light" )
    RT_C4( stop, explosion_light_stop, i64, i64, i64, i64 )
    RT_C1( waves, explosion_light_waves, ctab )
    RT_C1( duration, explosion_light_duration, ctab )
    RT_C2( screen_shake, explosion_light_screen_shake, double, double )
    RT_C1( shockwave, explosion_light_shockwave, ctab )
};
struct addiction_type_definition_handle {
    std::shared_ptr<addiction_type_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( addiction_type_definition_handle, "addiction type" )
    RT_C1( tick_policy, addiction_type_tick_policy, cstr )
};
struct character_modifier_definition_handle {
    std::shared_ptr<character_modifier_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( character_modifier_definition_handle, "character modifier" )
    RT_C1( evaluate_with, character_modifier_evaluate_with, cstr )
};
struct start_location_definition_handle {
    std::shared_ptr<start_location_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( start_location_definition_handle, "start location" )
    RT_C2( terrain, start_location_terrain, cstr, opt_tab )
    RT_C1( flag, start_location_flag, cstr )
    RT_C2( city_size, start_location_city_size, i64, i64 )
    RT_C2( city_distance, start_location_city_distance, i64, i64 )
    RT_C2( z_levels, start_location_z_levels, i64, i64 )
};
struct climbing_aid_definition_handle {
    std::shared_ptr<climbing_aid_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( climbing_aid_definition_handle, "climbing aid" )
    RT_C1( available_when, climbing_aid_available_when, ctab )
    RT_C1( descent, climbing_aid_descent, ctab )
    RT_C1( cost, climbing_aid_cost, ctab )
    RT_C1( deploy, climbing_aid_deploy, cstr )
};
struct weather_type_definition_handle {
    std::shared_ptr<weather_type_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( weather_type_definition_handle, "weather type" )
    RT_C2( duration, weather_type_duration, i64, i64 )
    RT_C1( animation, weather_type_animation, ctab )
    RT_C1( requires, weather_type_requires, cstr )
    RT_C1( tint, weather_type_tint, ctab )
    RT_C1( passive_effect, weather_type_passive_effect, ctab )
    RT_C1( condition, weather_type_condition, cstr )
    RT_C1( debug_actions, weather_type_debug_actions, ctab )
};
struct event_transformation_definition_handle {
    std::shared_ptr<event_transformation_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( event_transformation_definition_handle, "event transformation" )
    RT_C3( derive, event_transformation_derive, cstr, cstr, cstr )
    RT_C1( drop, event_transformation_drop, cstr )
    RT_C3( where_equals, event_transformation_where_equals, cstr, cstr, cobj )
    RT_C3( where_any, event_transformation_where_any, cstr, cstr, ctab )
    RT_C2( where_statistic, event_transformation_where_statistic, cstr, cstr )
    RT_EW( where_lt, "lt" )
    RT_EW( where_lte, "lteq" )
    RT_EW( where_gte, "gteq" )
    RT_EW( where_gt, "gt" )
};
struct event_statistic_definition_handle {
    std::shared_ptr<event_statistic_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_ID( "event statistic" )
};
struct relic_procgen_definition_handle {
    std::shared_ptr<relic_procgen_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( relic_procgen_definition_handle, "relic procgen" )
    RT_RP( passive_add, relic_procgen_passive, "passive_enchantment_add" )
    RT_RP( passive_multiplier, relic_procgen_passive, "passive_enchantment_mult" )
    RT_RP( activated_spell, relic_procgen_active, "active_enchantment" )
    RT_RP( on_hit_you, relic_procgen_active, "hit_you" )
    RT_RP( on_hit_me, relic_procgen_active, "hit_me" )
    RT_C2( type, relic_procgen_type, cstr, i64 )
    RT_C2( item, relic_procgen_item, cstr, i64 )
    RT_C1( charge, relic_procgen_charge, ctab )
};
struct trap_definition_handle {
    std::shared_ptr<trap_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( trap_definition_handle, "trap" )
    RT_C1( flag, trap_flag, cstr )
    RT_C3( drop, trap_drop, cstr, opt_i64, opt_i64 )
    RT_C1( on_trigger, trap_on_trigger, cstr )
};
struct construction_definition_handle {
    std::shared_ptr<construction_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( construction_definition_handle, "construction" )
    RT_C2( requires_skill, construction_requires_skill, cstr, i64 )
    RT_C2( using_requirement, construction_using_requirement, cstr, i64 )
    RT_C1( precheck, construction_precheck, cstr )
    RT_C1( pre_terrain, construction_pre_terrain, cstr )
    RT_C2( pre_flag, construction_pre_flag, cstr, opt_bool )
    RT_C1( post_flag, construction_post_flag, cstr )
};
struct furniture_definition_handle {
    std::shared_ptr<furniture_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( furniture_definition_handle, "furniture" )
    RT_C1( flag, furniture_flag, cstr )
    RT_C2( on_examine, furniture_on_examine, cstr, opt_str )
};
struct terrain_definition_handle {
    std::shared_ptr<terrain_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( terrain_definition_handle, "terrain" )
    RT_C1( flag, terrain_flag, cstr )
    RT_C2( on_examine, terrain_on_examine, cstr, opt_str )
};
struct gate_definition_handle {
    std::shared_ptr<gate_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( gate_definition_handle, "gate" )
    RT_C1( wall, gate_wall, cstr )
};
struct fault_definition_handle {
    std::shared_ptr<fault_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( fault_definition_handle, "fault" )
    RT_C1( flag, fault_flag, cstr )
    RT_C1( block_fault, fault_block_fault, cstr )
    RT_C1( fix, fault_fix, cstr )
};
struct fault_fix_definition_handle {
    std::shared_ptr<fault_fix_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( fault_fix_definition_handle, "fault fix" )
    RT_C2( requires_skill, fault_fix_requires_skill, cstr, i64 )
    RT_C1( removes_fault, fault_fix_removes_fault, cstr )
    RT_C1( adds_fault, fault_fix_adds_fault, cstr )
};
struct dream_definition_handle {
    std::shared_ptr<dream_definition_data> definition;
    std::shared_ptr<owner_token> token;
    using self_t = dream_definition_handle;
    RT_C1( message, dream_message, cstr )
};
struct blacklist_definition_handle {
    std::shared_ptr<detail::platform_blacklist_data> definition;
    std::shared_ptr<owner_token> token;
    using self_t = blacklist_definition_handle;
    RT_C1( entry, blacklist_entry, cstr )
    RT_C1( category, blacklist_category, cstr )
    RT_C1( species, blacklist_species, cstr )
};
struct map_extra_definition_handle {
    std::shared_ptr<map_extra_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( map_extra_definition_handle, "map extra" )
    RT_C1( flag, map_extra_flag, cstr )
};
struct weather_generator_definition_handle {
    std::shared_ptr<weather_generator_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( weather_generator_definition_handle, "weather generator" )
    RT_C1( blacklisted_weather, weather_gen_blacklist, cstr )
    RT_C1( whitelisted_weather, weather_gen_whitelist, cstr )
    RT_C0( clear_blacklist, weather_gen_clear_blacklist )
    RT_C0( clear_whitelist, weather_gen_clear_whitelist )
};
struct migration_definition_handle {
    std::shared_ptr<detail::platform_migration_data> definition;
    std::shared_ptr<owner_token> token;
};
struct monster_adjustment_definition_handle {
    std::shared_ptr<monster_adjustment_definition_data> definition;
    std::shared_ptr<owner_token> token;
};
struct trait_group_definition_handle {
    std::shared_ptr<trait_group_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( trait_group_definition_handle, "trait group" )
    RT_C3( trait, trait_group_trait, cstr, i64, opt_str )
    RT_C2( group, trait_group_group, cstr, i64 )
};
struct shopkeeper_definition_handle {
    std::shared_ptr<shopkeeper_blacklist_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( shopkeeper_definition_handle, "shopkeeper rule" )
    RT_C6( entry, shopkeeper_entry, cstr, cstr, cstr, cobj, opt_i64, opt_str )
};
struct achievement_definition_handle {
    std::shared_ptr<achievement_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( achievement_definition_handle, "achievement" )
    RT_C1( hidden_by, achievement_hidden_by, cstr )
};
struct attack_vector_definition_handle {
    std::shared_ptr<attack_vector_definition_data> definition;
    std::shared_ptr<owner_token> token;
    RT_SELF_ID( attack_vector_definition_handle, "attack vector" )
    RT_C1( limb, attack_vector_limb, cstr )
    RT_C1( contact, attack_vector_contact, cstr )
    RT_C2( requires_limb, attack_vector_requires_limb, cstr, i64 )
    RT_C1( requires_flag, attack_vector_requires_flag, cstr )
    RT_C1( forbids_flag, attack_vector_forbids_flag, cstr )
};

#undef RT_ID
#undef RT_SELF_ID
#undef RT_STR
#undef RT_C0
#undef RT_C1
#undef RT_C2
#undef RT_C3
#undef RT_C4
#undef RT_C5
#undef RT_C6
#undef RT_TT
#undef RT_EW
#undef RT_RP


} // namespace cata::lua_platform::rt_core_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_CORE_HANDLES_H
