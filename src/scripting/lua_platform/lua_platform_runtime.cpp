#include "lua_platform_runtime.h"
#include "lua_platform_runtime_internal.h"
#include "lua_platform_content_text.h"
#include "scripting/lua_platform/runtime/transaction_impl.h"
#include "scripting/lua_platform/rt_core/rt_core_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <type_traits>
#include <utility>

#include "map_accessories.h"
#include "martialarts.h"
#include "regional_settings.h"

namespace cata::lua_platform
{

namespace
{

using namespace rt_core_detail;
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
    RT_C5( entry, shopkeeper_entry, cstr, cstr, cstr, cobj, opt_i64 )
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

} // namespace

namespace
{

void install_core_content_usertypes_mechanics( sol::table &ccb )
{
    using ovdh = overmap_vision_definition_handle;
    ccb.new_usertype<overmap_vision_definition_handle>( "OvermapVisionDefinition",
            sol::no_constructor, "id", sol::property( &ovdh::id ),
            "appearance", &ovdh::appearance, "blend_adjacent", &ovdh::blend_adjacent );
    using oldh = overmap_location_definition_handle;
    ccb.new_usertype<overmap_location_definition_handle>( "OvermapLocationDefinition",
            sol::no_constructor, "id", sol::property( &oldh::id ),
            "terrain", &oldh::terrain, "terrain_flag", &oldh::terrain_flag );
    ccb.new_usertype<map_extra_collection_definition_handle>( "MapExtraCollectionDefinition",
            sol::no_constructor,
            "id", sol::property( &map_extra_collection_definition_handle::id ),
            "extra", &map_extra_collection_definition_handle::extra );
    ccb.new_usertype<vehicle_group_definition_handle>( "VehicleGroupDefinition",
            sol::no_constructor, "id", sol::property( &vehicle_group_definition_handle::id ),
            "vehicle", &vehicle_group_definition_handle::vehicle );
    ccb.new_usertype<vehicle_placement_definition_handle>( "VehiclePlacementDefinition",
            sol::no_constructor, "id", sol::property( &vehicle_placement_definition_handle::id ),
            "location", &vehicle_placement_definition_handle::location );
    using vsdh = vehicle_spawn_definition_handle;
    ccb.new_usertype<vehicle_spawn_definition_handle>( "VehicleSpawnDefinition",
            sol::no_constructor, "id", sol::property( &vsdh::id ),
            "builtin", &vsdh::builtin, "vehicle", &vsdh::vehicle );
    ccb.new_usertype<fault_group_definition_handle>( "FaultGroupDefinition", sol::no_constructor,
            "id", sol::property( &fault_group_definition_handle::id ),
            "fault", &fault_group_definition_handle::fault );
    using eldh = explosion_light_definition_handle;
    ccb.new_usertype<explosion_light_definition_handle>( "ExplosionLightDefinition",
            sol::no_constructor, "id", sol::property( &eldh::id ), "stop", &eldh::stop,
            "waves", &eldh::waves, "duration", &eldh::duration,
            "screen_shake", &eldh::screen_shake, "shockwave", &eldh::shockwave );
    ccb.new_usertype<addiction_type_definition_handle>( "AddictionTypeDefinition",
            sol::no_constructor, "id", sol::property( &addiction_type_definition_handle::id ),
            "tick_policy", &addiction_type_definition_handle::tick_policy );
    ccb.new_usertype<character_modifier_definition_handle>( "CharacterModifierDefinition",
            sol::no_constructor,
            "id", sol::property( &character_modifier_definition_handle::id ),
            "evaluate_with", &character_modifier_definition_handle::evaluate_with );
    using sldh = start_location_definition_handle;
    ccb.new_usertype<start_location_definition_handle>( "StartLocationDefinition",
            sol::no_constructor, "id", sol::property( &sldh::id ), "terrain", &sldh::terrain,
            "flag", &sldh::flag, "city_size", &sldh::city_size,
            "city_distance", &sldh::city_distance, "z_levels", &sldh::z_levels );
    using cadh = climbing_aid_definition_handle;
    ccb.new_usertype<climbing_aid_definition_handle>( "ClimbingAidDefinition", sol::no_constructor,
            "id", sol::property( &cadh::id ), "available_when", &cadh::available_when,
            "descent", &cadh::descent, "cost", &cadh::cost, "deploy", &cadh::deploy );
    using wtdh = weather_type_definition_handle;
    ccb.new_usertype<weather_type_definition_handle>( "WeatherTypeDefinition", sol::no_constructor,
            "id", sol::property( &wtdh::id ), "duration", &wtdh::duration,
            "animation", &wtdh::animation, "tint", &wtdh::tint, "requires", &wtdh::requires,
            "passive_effect", &wtdh::passive_effect, "condition", &wtdh::condition,
            "debug_actions", &wtdh::debug_actions );
    using etdh = event_transformation_definition_handle;
    ccb.new_usertype<event_transformation_definition_handle>( "EventTransformationDefinition",
            sol::no_constructor, "id", sol::property( &etdh::id ), "derive", &etdh::derive,
            "drop", &etdh::drop, "where_equals", &etdh::where_equals,
            "where_any", &etdh::where_any, "where_statistic", &etdh::where_statistic,
            "where_lt", &etdh::where_lt, "where_lte", &etdh::where_lte,
            "where_gte", &etdh::where_gte, "where_gt", &etdh::where_gt );
    ccb.new_usertype<event_statistic_definition_handle>( "EventStatisticDefinition",
            sol::no_constructor, "id", sol::property( &event_statistic_definition_handle::id ) );
    using rpdh = relic_procgen_definition_handle;
    ccb.new_usertype<relic_procgen_definition_handle>( "RelicProcgenDefinition",
            sol::no_constructor, "id", sol::property( &rpdh::id ),
            "passive_add", &rpdh::passive_add, "passive_multiplier", &rpdh::passive_multiplier,
            "activated_spell", &rpdh::activated_spell, "on_hit_you", &rpdh::on_hit_you,
            "on_hit_me", &rpdh::on_hit_me, "type", &rpdh::type,
            "item", &rpdh::item, "charge", &rpdh::charge );
    using avdh = attack_vector_definition_handle;
    ccb.new_usertype<attack_vector_definition_handle>( "AttackVectorDefinition",
            sol::no_constructor, "id", sol::property( &avdh::id ), "limb", &avdh::limb,
            "contact", &avdh::contact, "requires_limb", &avdh::requires_limb,
            "requires_flag", &avdh::requires_flag, "forbids_flag", &avdh::forbids_flag );
    using trdh = trap_definition_handle;
    ccb.new_usertype<trap_definition_handle>( "TrapDefinition", sol::no_constructor,
            "id", sol::property( &trdh::id ), "flag", &trdh::flag,
            "drop", &trdh::drop, "on_trigger", &trdh::on_trigger );
    using cdh = construction_definition_handle;
    ccb.new_usertype<construction_definition_handle>( "ConstructionDefinition", sol::no_constructor,
            "id", sol::property( &cdh::id ), "requires_skill", &cdh::requires_skill,
            "using_requirement", &cdh::using_requirement, "precheck", &cdh::precheck,
            "pre_terrain", &cdh::pre_terrain, "pre_flag", &cdh::pre_flag,
            "post_flag", &cdh::post_flag );
    using fudh = furniture_definition_handle;
    ccb.new_usertype<furniture_definition_handle>( "FurnitureDefinition", sol::no_constructor,
            "id", sol::property( &fudh::id ), "flag", &fudh::flag,
            "on_examine", &fudh::on_examine );
    using tedh = terrain_definition_handle;
    ccb.new_usertype<terrain_definition_handle>( "TerrainDefinition", sol::no_constructor,
            "id", sol::property( &tedh::id ), "flag", &tedh::flag,
            "on_examine", &tedh::on_examine );
    ccb.new_usertype<gate_definition_handle>( "GateDefinition", sol::no_constructor,
            "id", sol::property( &gate_definition_handle::id ),
            "wall", &gate_definition_handle::wall );
    using fdh = fault_definition_handle;
    ccb.new_usertype<fault_definition_handle>( "FaultDefinition", sol::no_constructor,
            "id", sol::property( &fdh::id ), "flag", &fdh::flag,
            "block_fault", &fdh::block_fault, "fix", &fdh::fix );
    using ffdh = fault_fix_definition_handle;
    ccb.new_usertype<fault_fix_definition_handle>( "FaultFixDefinition", sol::no_constructor,
            "id", sol::property( &ffdh::id ), "requires_skill", &ffdh::requires_skill,
            "removes_fault", &ffdh::removes_fault, "adds_fault", &ffdh::adds_fault );
    ccb.new_usertype<dream_definition_handle>( "DreamDefinition", sol::no_constructor,
            "message", &dream_definition_handle::message );
    ccb.new_usertype<achievement_definition_handle>( "AchievementDefinition", sol::no_constructor,
            "id", sol::property( &achievement_definition_handle::id ),
            "hidden_by", &achievement_definition_handle::hidden_by );
    using bdh = blacklist_definition_handle;
    ccb.new_usertype<blacklist_definition_handle>( "BlacklistDefinition", sol::no_constructor,
            "entry", &bdh::entry, "category", &bdh::category, "species", &bdh::species );
    ccb.new_usertype<map_extra_definition_handle>( "MapExtraDefinition", sol::no_constructor,
            "id", sol::property( &map_extra_definition_handle::id ),
            "flag", &map_extra_definition_handle::flag );
    using wgdh = weather_generator_definition_handle;
    ccb.new_usertype<weather_generator_definition_handle>( "WeatherGeneratorDefinition",
            sol::no_constructor, "id", sol::property( &wgdh::id ),
            "blacklisted_weather", &wgdh::blacklisted_weather,
            "whitelisted_weather", &wgdh::whitelisted_weather,
            "clear_blacklist", &wgdh::clear_blacklist, "clear_whitelist", &wgdh::clear_whitelist );
    ccb.new_usertype<migration_definition_handle>( "MigrationDefinition", sol::no_constructor );
    ccb.new_usertype<shopkeeper_definition_handle>( "ShopkeeperDefinition", sol::no_constructor,
            "id", sol::property( &shopkeeper_definition_handle::id ),
            "entry", &shopkeeper_definition_handle::entry );
    using tgdh = trait_group_definition_handle;
    ccb.new_usertype<trait_group_definition_handle>( "TraitGroupDefinition", sol::no_constructor,
            "id", sol::property( &tgdh::id ), "trait", &tgdh::trait, "group", &tgdh::group );
    ccb.new_usertype<monster_adjustment_definition_handle>(
        "MonsterAdjustmentDefinition", sol::no_constructor );
}

template<typename Impl>
void install_core_content_bindings( Impl *const tr, sol::table &content )
{
    const auto ensure_building = [tr]() {
        if( tr->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
    };
    const auto bind_ctor = [&]( const char *name, auto tag, auto builder ) {
        using handle_t = std::decay_t<decltype( tag )>;
        content.set_function( name, [tr, ensure_building, builder]( ctab options ) {
            ensure_building();
            return handle_t{ builder( options ), tr->token };
        } );
    };
    const auto bind_edit = [&]( const char *fn, auto tag, auto & regs, const char *kind ) {
        using handle_t = std::decay_t<decltype( tag )>;
        content.set_function( fn, [tr, &regs, kind]( cstr id ) {
            return handle_t{ clone_catalog_entry( tr->token, regs, id, kind ), tr->token };
        } );
    };
#define RT_BIND_E( C, E, H, V, EK, RK, B ) bind_ctor( C, H{}, B ); bind_edit( E, H{}, tr->V, EK );
    RT_EDIT_CATS( RT_BIND_E )
#undef RT_BIND_E
#define RT_BIND_S( C, H, V, RK, B ) bind_ctor( C, H{}, B );
    RT_STD_CATS( RT_BIND_S )
#undef RT_BIND_S
    content.set_function( "Construction", [tr, ensure_building]( ctab options ) {
        ensure_building();
        return construction_definition_handle{ build_construction( options, tr->item_content ), tr->token };
    } );
    bind_ctor( "Dream", dream_definition_handle{}, build_dream );
    bind_ctor( "Achievement", achievement_definition_handle{}, build_achievement );
    bind_ctor( "Conduct", achievement_definition_handle{}, build_conduct );
    bind_ctor( "Blacklist", blacklist_definition_handle{}, build_blacklist );
    bind_ctor( "Migration", migration_definition_handle{}, build_migration );
    bind_ctor( "MonsterAdjustment", monster_adjustment_definition_handle{}, build_monster_adjustment );
    for( const auto &[s_name, s_kind] : {
             std::pair{ "ShopkeeperBlacklist", "blacklist" },
             std::pair{ "ShopkeeperWhitelist", "whitelist" },
             std::pair{ "ShopkeeperConsumptionRates", "consumption" }
         } ) {
        content.set_function( s_name, [tr, ensure_building, kind = s_kind]( ctab options ) {
            ensure_building();
            return shopkeeper_definition_handle{ build_shopkeeper( options, kind ), tr->token };
        } );
    }

    auto mt_dispatch = std::make_shared<mt_dispatch_map>();
    auto register_definition = [tr, ensure_building, mt_dispatch]( cobj value,
    definition_operation op ) {
        ensure_building();
        const void *const mt = lua_object_metatable_key( value );
        if( mt != nullptr ) {
            const auto cached = mt_dispatch->find( mt );
            if( cached != mt_dispatch->end() && cached->second( value, op ) ) {
                return;
            }
        }
        const auto cache_sub = [&]( auto & sub ) {
            return try_sub_register( sub, mt, *mt_dispatch, value, op );
        };
        if( cache_sub( tr->item_content ) || cache_sub( tr->presentation ) ||
            cache_sub( tr->creatures ) || cache_sub( tr->character ) ||
            cache_sub( tr->worldgen ) || cache_sub( tr->world ) ) {
            return;
        }
        const auto try_cat = [&]( const auto & tag, auto & regs, const char *kind ) {
            using H = std::decay_t<decltype( tag )>;
            return try_handle_register<H>( mt, *mt_dispatch, value, op,
            [tr, &regs, kind]( const H & h, definition_operation o ) {
                stage_catalog_entry( tr->token, regs, h.definition, h.token, o, kind );
            } );
        };
        const auto try_sp = [&]( const auto & tag, auto fn, auto & regs ) {
            using H = std::decay_t<decltype( tag )>;
            return try_handle_register<H>( mt, *mt_dispatch, value, op,
            [tr, fn, &regs]( const H & h, definition_operation o ) {
                fn( tr->token, regs, h.definition, h.token, o );
            } );
        };
#define RT_TRY_E( C, E, H, V, EK, RK, B ) try_cat( H{}, tr->V, RK ) ||
#define RT_TRY_S( C, H, V, RK, B ) try_cat( H{}, tr->V, RK ) ||
        if( RT_EDIT_CATS( RT_TRY_E ) RT_STD_CATS( RT_TRY_S )
            try_cat( construction_definition_handle{}, tr->constructions, "construction" ) ||
            try_cat( shopkeeper_definition_handle{}, tr->shopkeeper_rules, "shopkeeper rule" ) ||
            try_sp( dream_definition_handle{}, stage_dream_entry, tr->dreams ) ||
            try_sp( achievement_definition_handle{}, stage_achievement_entry, tr->achievements ) ||
            try_sp( blacklist_definition_handle{}, stage_blacklist_entry, tr->blacklists ) ||
            try_sp( monster_adjustment_definition_handle{}, stage_monster_adjustment_entry,
                    tr->monster_adjustments ) ||
            try_sp( migration_definition_handle{}, stage_migration_entry, tr->migrations ) ) {
            return;
        }
#undef RT_TRY_E
#undef RT_TRY_S
        throw std::runtime_error( "content registration requires a native Platform definition" );
    };
#undef RT_EDIT_CATS
#undef RT_STD_CATS

    content.set_function( "extend_monster_group", [tr]( const monster_group_definition_handle & h ) {
        stage_catalog_entry( tr->token, tr->monster_groups, h.definition, h.token,
                             definition_operation::extend, "monster group" );
    } );
    content.set_function( "upsert_construction_group",
    [tr]( const construction_group_definition_handle & h ) {
        stage_catalog_entry( tr->token, tr->construction_groups, h.definition, h.token,
                             definition_operation::upsert, "construction group" );
    } );
    const auto bind_op = [&]( const char *name, definition_operation op ) {
        content.set_function( name, [register_definition, op]( cobj v ) {
            register_definition( v, op );
        } );
    };
    bind_op( "add", definition_operation::add );
    bind_op( "replace", definition_operation::replace );
    bind_op( "edit", definition_operation::edit );
    bind_op( "upsert", definition_operation::upsert );
}

} // namespace

void content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        const std::shared_ptr<runtime> &owner_runtime )
{
    using ttdh = terrain_transform_definition_handle;
    ccb.new_usertype<terrain_transform_definition_handle>( "TerrainTransformDefinition",
            sol::no_constructor, "id", sol::property( &ttdh::id ), "terrain", &ttdh::terrain,
            "furniture", &ttdh::furniture, "field", &ttdh::field, "trap", &ttdh::trap );
    ccb.new_usertype<post_process_generator_definition_handle>( "PostProcessGeneratorDefinition",
            sol::no_constructor, "id", sol::property( &post_process_generator_definition_handle::id ),
            "stage", &post_process_generator_definition_handle::stage );
    using sdh = scenario_definition_handle;
    ccb.new_usertype<scenario_definition_handle>( "ScenarioDefinition", sol::no_constructor,
            "id", sol::property( &sdh::id ), "location", &sdh::location,
            "profession", &sdh::profession, "allowed_trait", &sdh::allowed_trait,
            "forced_trait", &sdh::forced_trait, "forbidden_trait", &sdh::forbidden_trait,
            "flag", &sdh::flag, "requirement", &sdh::requirement, "on_start", &sdh::on_start );
    ccb.new_usertype<vehicle_color_palette_definition_handle>( "VehicleColorPaletteDefinition",
            sol::no_constructor, "id", sol::property( &vehicle_color_palette_definition_handle::id ),
            "group", &vehicle_color_palette_definition_handle::group );
    using mgdh = monster_group_definition_handle;
    ccb.new_usertype<monster_group_definition_handle>( "MonsterGroupDefinition",
            sol::no_constructor, "id", sol::property( &mgdh::id ),
            "monster", &mgdh::monster, "group", &mgdh::group );
    ccb.new_usertype<overmap_connection_definition_handle>( "OvermapConnectionDefinition",
            sol::no_constructor, "id", sol::property( &overmap_connection_definition_handle::id ),
            "subtype", &overmap_connection_definition_handle::subtype );
    ccb.new_usertype<speed_description_definition_handle>( "SpeedDescriptionDefinition",
            sol::no_constructor, "id", sol::property( &speed_description_definition_handle::id ),
            "value", &speed_description_definition_handle::value );
    ccb.new_usertype<harvest_drop_type_definition_handle>( "HarvestDropTypeDefinition",
            sol::no_constructor, "id", sol::property( &harvest_drop_type_definition_handle::id ),
            "skill", &harvest_drop_type_definition_handle::skill );
    using hdh = harvest_definition_handle;
    ccb.new_usertype<harvest_definition_handle>( "HarvestDefinition", sol::no_constructor,
            "id", sol::property( &hdh::id ), "drop", &hdh::drop,
            "item_flag", &hdh::item_flag, "item_fault", &hdh::item_fault );
    ccb.new_usertype<construction_category_definition_handle>( "ConstructionCategoryDefinition",
            sol::no_constructor, "id", sol::property( &construction_category_definition_handle::id ) );
    ccb.new_usertype<construction_group_definition_handle>( "ConstructionGroupDefinition",
            sol::no_constructor, "id", sol::property( &construction_group_definition_handle::id ) );
    ccb.new_usertype<vehicle_part_location_definition_handle>( "VehiclePartLocationDefinition",
            sol::no_constructor, "id", sol::property( &vehicle_part_location_definition_handle::id ) );
    ccb.new_usertype<mood_face_definition_handle>( "MoodFaceDefinition", sol::no_constructor,
            "id", sol::property( &mood_face_definition_handle::id ),
            "value", &mood_face_definition_handle::value );
    ccb.new_usertype<damage_info_order_definition_handle>( "DamageInfoOrderDefinition",
            sol::no_constructor, "id", sol::property( &damage_info_order_definition_handle::id ),
            "section", &damage_info_order_definition_handle::section );
    ccb.new_usertype<vehicle_part_category_definition_handle>( "VehiclePartCategoryDefinition",
            sol::no_constructor, "id", sol::property( &vehicle_part_category_definition_handle::id ) );
    ccb.new_usertype<named_color_definition_handle>( "NamedColorDefinition", sol::no_constructor,
            "name", sol::property( &named_color_definition_handle::name ) );
    ccb.new_usertype<rotatable_symbol_definition_handle>( "RotatableSymbolDefinition",
            sol::no_constructor, "key", sol::property( &rotatable_symbol_definition_handle::key ) );
    ccb.new_usertype<ascii_art_definition_handle>( "AsciiArtDefinition", sol::no_constructor,
            "id", sol::property( &ascii_art_definition_handle::id ),
            "line", &ascii_art_definition_handle::line );
    ccb.new_usertype<limb_score_definition_handle>( "LimbScoreDefinition", sol::no_constructor,
            "id", sol::property( &limb_score_definition_handle::id ) );
    ccb.new_usertype<hit_range_definition_handle>( "HitRangeDefinition", sol::no_constructor,
            "id", sol::property( &hit_range_definition_handle::id ) );
    ccb.new_usertype<bash_damage_profile_definition_handle>( "BashDamageProfileDefinition",
            sol::no_constructor, "id", sol::property( &bash_damage_profile_definition_handle::id ),
            "factor", &bash_damage_profile_definition_handle::factor );
    ccb.new_usertype<clothing_mod_definition_handle>( "ClothingModDefinition", sol::no_constructor,
            "id", sol::property( &clothing_mod_definition_handle::id ),
            "modifier", &clothing_mod_definition_handle::modifier );
    ccb.new_usertype<overmap_land_use_code_definition_handle>( "OvermapLandUseCodeDefinition",
            sol::no_constructor, "id", sol::property( &overmap_land_use_code_definition_handle::id ) );
    install_core_content_usertypes_mechanics( ccb );

    auto *const tr = pimpl_.get();
    sol::table content = lua.create_table();
    install_core_content_bindings( tr, content );
    tr->item_content.install_lua_api( lua, ccb, content );
    tr->creatures.install_lua_api( lua, ccb, content );
    tr->character.install_lua_api( lua, ccb, content );
    tr->presentation.install_lua_api( lua, ccb, content );
    tr->worldgen.install_lua_api( lua, ccb, content );
    tr->world.install_lua_api( lua, ccb, content );
    ccb["content"] = std::move( content );
    static_cast<void>( owner_runtime );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
