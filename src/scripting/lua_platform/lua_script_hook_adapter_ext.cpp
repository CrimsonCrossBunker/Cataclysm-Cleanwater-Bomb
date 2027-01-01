#include "scripting/lua_platform/lua_script_hook_adapter.h"

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue.h"
#include "scripting/lua_platform/hook_cli.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_mapgen_dispatch.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "domains/systems/translation.h"

namespace cata::lua_platform
{

namespace
{

mod_source_type to_native_mod_source_type( const ccb::sim::scripting::ModSourceType type )
{
    switch( type ) {
        case ccb::sim::scripting::ModSourceType::mod:
            return mod_source_type::mod;
        case ccb::sim::scripting::ModSourceType::core_content:
            return mod_source_type::core_content;
        case ccb::sim::scripting::ModSourceType::interaction_content:
            return mod_source_type::interaction_content;
    }
    return mod_source_type::mod;
}

mod_source to_native_mod_source( const ccb::sim::scripting::ModSource &src )
{
    return mod_source{
        src.id, src.root, src.entry, to_native_mod_source_type( src.type )
    };
}

std::vector<mod_source> to_native_mod_sources(
    const std::vector<ccb::sim::scripting::ModSource> &sources )
{
    std::vector<mod_source> out;
    out.reserve( sources.size() );
    for( const ccb::sim::scripting::ModSource &src : sources ) {
        out.push_back( to_native_mod_source( src ) );
    }
    return out;
}

class LuaOrderedDataSession final : public ccb::sim::scripting::IOrderedDataSession
{
    public:
        LuaOrderedDataSession( const std::string &mod_id,
                               const std::filesystem::path &root,
                               const std::set<std::string> &selected_mod_ids,
                               const mod_source_type type )
            : session_( mod_id, root, selected_mod_ids, type ) {}

        void load_file( const std::string &source_id,
                        const std::filesystem::path &entry ) override {
            session_.load_file( source_id, entry );
        }

    private:
        ordered_data_session session_;
};

} // namespace

int LuaDomainScriptPortAdapter::platform_version() const noexcept
{
    return cata::lua_platform::platform_version;
}

void LuaDomainScriptPortAdapter::load_core_content( const std::filesystem::path &root )
{
    cata::lua_platform::load_core_content( root );
}

void LuaDomainScriptPortAdapter::load_mod_content_with_data(
    const ccb::sim::scripting::ModSource &source,
    const std::set<std::string> &selected_mod_ids )
{
    cata::lua_platform::load_mod_content_with_data(
        to_native_mod_source( source ), selected_mod_ids );
}

void LuaDomainScriptPortAdapter::flush_bytecode_cache()
{
    cata::lua_platform::flush_bytecode_cache();
}

void LuaDomainScriptPortAdapter::flush_static_fb_cache()
{
    cata::lua_platform::flush_static_fb_cache();
}

std::unique_ptr<ccb::sim::scripting::IOrderedDataSession>
LuaDomainScriptPortAdapter::create_ordered_data_session(
    const std::string &mod_id, const std::filesystem::path &root,
    const std::set<std::string> &selected_mod_ids,
    const ccb::sim::scripting::ModSourceType type )
{
    return std::make_unique<LuaOrderedDataSession>(
               mod_id, root, selected_mod_ids, to_native_mod_source_type( type ) );
}

void LuaDomainScriptPortAdapter::bind_ordered_mutation_lifecycle(
    mutation_branch &definition, const JsonObject &object, const std::string_view source )
{
    cata::lua_platform::bind_ordered_mutation_lifecycle( definition, object, source );
}

bool LuaDomainScriptPortAdapter::read_mod_definition(
    const std::filesystem::path &root,
    ccb::sim::scripting::ModDefinition &result, std::string &error )
{
    mod_definition native;
    if( !cata::lua_platform::read_mod_definition( root, native, error ) ) {
        return false;
    }
    result.id = std::move( native.id );
    result.name = std::move( native.name );
    result.version = std::move( native.version );
    result.entry = std::move( native.entry );
    result.data_path = std::move( native.data_path );
    result.dependencies = std::move( native.dependencies );
    result.authors = std::move( native.authors );
    result.description = std::move( native.description );
    result.localized_name = native.localized_name
                            ? std::make_shared<translation>( *native.localized_name )
                            : nullptr;
    result.localized_description = native.localized_description
                                   ? std::make_shared<translation>( *native.localized_description )
                                   : nullptr;
    result.category = std::move( native.category );
    result.conflicts = std::move( native.conflicts );
    result.maintainers = std::move( native.maintainers );
    result.loading_images = std::move( native.loading_images );
    result.disable_other_loading_screens = native.disable_other_loading_screens;
    result.obsolete = native.obsolete;
    result.world_options = std::move( native.world_options );
    result.interaction_world_options = std::move( native.interaction_world_options );
    result.core = native.core;
    result.load_with_data = native.load_with_data;
    result.ordered_data_files = native.ordered_data_files;
    result.id_set = native.id_set;
    result.name_set = native.name_set;
    result.version_set = native.version_set;
    result.entry_set = native.entry_set;
    result.dependencies_set = native.dependencies_set;
    result.authors_set = native.authors_set;
    result.description_set = native.description_set;
    result.category_set = native.category_set;
    result.core_set = native.core_set;
    return true;
}

bool LuaDomainScriptPortAdapter::prepare_mods(
    const std::vector<ccb::sim::scripting::ModSource> &sources,
    std::string &error, const std::set<std::string> &selected_mod_ids )
{
    return cata::lua_platform::prepare_mods(
               to_native_mod_sources( sources ), error, selected_mod_ids );
}

bool LuaDomainScriptPortAdapter::apply_prepared_content(
    std::string &error, ccb::sim::WorldRuntime *const world )
{
    return cata::lua_platform::apply_prepared_content( error, world );
}

bool LuaDomainScriptPortAdapter::validate_finalized_prepared_content( std::string &error )
{
    return cata::lua_platform::validate_finalized_prepared_content( error );
}

void LuaDomainScriptPortAdapter::commit_prepared_mods( ccb::sim::WorldRuntime *const world )
{
    cata::lua_platform::commit_prepared_mods( world );
}

void LuaDomainScriptPortAdapter::discard_prepared_mods()
{
    cata::lua_platform::discard_prepared_mods();
}

bool LuaDomainScriptPortAdapter::validate_mods(
    const std::vector<ccb::sim::scripting::ModSource> &sources, std::string &error )
{
    return cata::lua_platform::validate_mods( to_native_mod_sources( sources ), error );
}

bool LuaDomainScriptPortAdapter::list_registered_hooks(
    const std::vector<std::string> &filter_mods,
    const bool json_output, std::ostream &out, std::string &error )
{
    return cata::lua_platform::execute_list_hooks_cli( filter_mods, json_output, out, error );
}

std::vector<std::string> LuaDomainScriptPortAdapter::loaded_mod_ids() const
{
    return cata::lua_platform::loaded_mod_ids();
}

bool LuaDomainScriptPortAdapter::has_primary_mapgen_for( const std::string_view terrain_id ) const
{
    return cata::lua_platform::has_primary_mapgen_for( terrain_id );
}

bool LuaDomainScriptPortAdapter::reload_active_mods( std::string &error )
{
    return cata::lua_platform::reload_active_mods( error );
}

bool LuaDomainScriptPortAdapter::reset_active_mods_for_world_setup(
    ccb::sim::WorldRuntime *const world, std::string &error )
{
    return cata::lua_platform::reset_active_mods_for_world_setup( world, error );
}

bool LuaDomainScriptPortAdapter::execute_console(
    const std::string &mod_id, const std::string &source,
    std::string &output, std::string &error )
{
    return cata::lua_platform::execute_console( mod_id, source, output, error );
}

void LuaDomainScriptPortAdapter::on_world_load_started()
{
    cata::lua_platform::on_world_load_started();
}

void LuaDomainScriptPortAdapter::on_world_ready_with_callback(
    ccb::sim::WorldRuntime *const world, const bool new_game,
    const std::function<void()> &finish_native_load )
{
    cata::lua_platform::on_world_ready( new_game, world, finish_native_load );
}

void LuaDomainScriptPortAdapter::on_restored_avatar_event( const cata::event &event )
{
    cata::lua_platform::on_restored_avatar_event( event );
}

void LuaDomainScriptPortAdapter::before_save()
{
    cata::lua_platform::before_save();
}

bool LuaDomainScriptPortAdapter::save_persistent_state(
    ccb::sim::WorldRuntime *const world, std::string &error )
{
    return cata::lua_platform::save_persistent_state( world, error );
}

void LuaDomainScriptPortAdapter::after_save( const bool success, const std::string_view error )
{
    cata::lua_platform::after_save( success, error );
}

void LuaDomainScriptPortAdapter::on_turn()
{
    cata::lua_platform::on_turn();
}

bool LuaDomainScriptPortAdapter::has_mapgen_postprocess_for( const std::string_view terrain_id,
        const int zlevel ) const
{
    return cata::lua_platform::has_mapgen_postprocess_for( terrain_id, zlevel );
}

void LuaDomainScriptPortAdapter::dispatch_mapgen_postprocess( mapgendata &data )
{
    cata::lua_platform::dispatch_mapgen_postprocess( data );
}

bool LuaDomainScriptPortAdapter::dispatch_mapgen_generate( mapgendata &data )
{
    return cata::lua_platform::dispatch_mapgen_generate( data );
}

std::vector<ccb::sim::scripting::NativeMenuEntry>
LuaDomainScriptPortAdapter::collect_native_hook_menu_entries(
    const std::string_view name,
    const ccb::sim::scripting::DomainCallbackArgs &arguments )
{
    const std::vector<native_menu_entry> src =
        cata::lua_platform::collect_native_hook_menu_entries(
            name, detail::to_native_domain_arguments( arguments ) );
    std::vector<ccb::sim::scripting::NativeMenuEntry> out;
    out.reserve( src.size() );
    for( const native_menu_entry &e : src ) {
        out.push_back( ccb::sim::scripting::NativeMenuEntry{ e.id, e.label, e.enabled } );
    }
    return out;
}

void LuaDomainScriptPortAdapter::invoke_damage_type_handler(
    const std::string_view damage_id, const std::string_view phase,
    Creature *const source, Creature *const target,
    const std::string_view body_part, const double total_damage,
    const double damage_taken )
{
    cata::lua_platform::invoke_damage_type_handler(
        damage_id, phase, source, target, body_part, total_damage, damage_taken );
}

void LuaDomainScriptPortAdapter::invoke_ammo_effect_handler(
    const std::string_view ammo_effect_id, Creature *const source,
    Creature *const target, const ccb::sim::scripting::DomainPoint3 position,
    const int dealt_damage )
{
    cata::lua_platform::invoke_ammo_effect_handler(
        ammo_effect_id, source, target,
        tripoint_bub_ms( position.x, position.y, position.z ), dealt_damage );
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_addiction_type_handler(
    const std::string_view addiction_type_id, Character &character,
    const int intensity, const std::int64_t sated_turns )
{
    return cata::lua_platform::invoke_addiction_type_handler(
               addiction_type_id, character, intensity, sated_turns );
}

std::optional<double> LuaDomainScriptPortAdapter::invoke_character_modifier_handler(
    const std::string_view modifier_id, const Character &character,
    const std::string_view skill_id )
{
    return cata::lua_platform::invoke_character_modifier_handler(
               modifier_id, character, skill_id );
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_shop_condition_handler(
    const std::string_view mod_id, const std::string_view owner_id,
    const std::string_view policy_kind, const std::string_view selector_kind,
    const std::string_view selector_id, const std::string_view handler_id,
    const item *const candidate, const npc &shopkeeper, const Character &customer )
{
    return cata::lua_platform::invoke_shop_condition_handler(
               mod_id, owner_id, policy_kind, selector_kind, selector_id,
               handler_id, candidate, shopkeeper, customer );
}

void LuaDomainScriptPortAdapter::invoke_overmap_special_placement_handler(
    const std::string_view special_id,
    const ccb::sim::scripting::DomainPoint3 position, const int rotation,
    const std::string_view city_name, const int city_size,
    const int city_population )
{
    cata::lua_platform::invoke_overmap_special_placement_handler(
        special_id, tripoint_abs_omt( position.x, position.y, position.z ),
        rotation, city_name, city_size, city_population );
}

void LuaDomainScriptPortAdapter::invoke_vehicle_part_activation_handler(
    const std::string_view part_id, vehicle &subject, vehicle_part &part,
    Character &character )
{
    cata::lua_platform::invoke_vehicle_part_activation_handler(
        part_id, subject, part, character );
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_trap_trigger_handler(
    const std::string_view trap_id, const std::string_view mod_id,
    const std::string_view handler_id,
    const ccb::sim::scripting::DomainPoint3 position, Creature *const creature,
    const item *const triggering_item )
{
    return cata::lua_platform::invoke_trap_trigger_handler(
               trap_id, mod_id, handler_id,
               tripoint_abs_ms( position.x, position.y, position.z ),
               creature, triggering_item );
}

void LuaDomainScriptPortAdapter::invoke_martial_art_handler(
    const std::string_view martial_art_id, const std::string_view phase,
    const std::string_view mod_id, const std::string &handler_id,
    Character &character )
{
    cata::lua_platform::invoke_martial_art_handler(
        martial_art_id, phase, mod_id, handler_id, character );
}

bool LuaDomainScriptPortAdapter::invoke_technique_combat_predicate(
    const std::string_view mod_id, const std::string_view handler_id,
    const Character &attacker, const Creature &target )
{
    return cata::lua_platform::invoke_technique_combat_predicate(
               mod_id, handler_id, attacker, target );
}

std::optional<double> LuaDomainScriptPortAdapter::invoke_technique_cooldown_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, const Character &character,
    const double base_cooldown_seconds )
{
    return cata::lua_platform::invoke_technique_cooldown_handler(
               technique_id, mod_id, handler_id, character, base_cooldown_seconds );
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_technique_condition_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, const Character &character,
    const std::string_view phase, const Creature *const target )
{
    return cata::lua_platform::invoke_technique_condition_handler(
               technique_id, mod_id, handler_id, character, phase, target );
}

std::optional<double> LuaDomainScriptPortAdapter::invoke_mounted_charge_damage_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, const Character &character,
    const mounted_charge_profile &profile, const int completed_steps,
    const double mount_speed )
{
    return cata::lua_platform::invoke_mounted_charge_damage_handler(
               technique_id, mod_id, handler_id, character,
               profile, completed_steps, mount_speed );
}

void LuaDomainScriptPortAdapter::invoke_weakpoint_effect_handler(
    const std::string_view set_id, const std::string_view weakpoint_id,
    const std::string_view mod_id, const std::string_view handler_id,
    Creature &target, const int total_damage, const weakpoint_attack &attack )
{
    cata::lua_platform::invoke_weakpoint_effect_handler(
        set_id, weakpoint_id, mod_id, handler_id, target, total_damage, attack );
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_behavior_condition_handler(
    const std::string_view mod_id, const std::string_view behavior_id,
    const std::string_view handler_id, const Creature *const subject,
    const std::string_view argument )
{
    return cata::lua_platform::invoke_behavior_condition_handler(
               mod_id, behavior_id, handler_id, subject, argument );
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_shopkeeper_whitelist_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const item &candidate, const npc &shopkeeper )
{
    return cata::lua_platform::invoke_shopkeeper_whitelist_handler(
               mod_id, handler_id, candidate, shopkeeper );
}

std::optional<double> LuaDomainScriptPortAdapter::invoke_behavior_score_handler(
    const std::string_view mod_id, const std::string_view behavior_id,
    const std::string_view handler_id, const Creature *const subject,
    const std::string_view argument )
{
    return cata::lua_platform::invoke_behavior_score_handler(
               mod_id, behavior_id, handler_id, subject, argument );
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_monster_attack_handler(
    const std::string_view mod_id, const std::string_view attack_id,
    const std::string_view handler_id, const Creature &attacker,
    const Creature *const target )
{
    return cata::lua_platform::invoke_monster_attack_handler(
               mod_id, attack_id, handler_id, attacker, target );
}

void LuaDomainScriptPortAdapter::invoke_monster_attack_result_handler(
    const std::string_view monster_type_id, const std::string_view attack_id,
    const std::string_view mod_id, const std::string_view handler_id,
    Creature &attacker, Creature *const target, const int total_damage )
{
    cata::lua_platform::invoke_monster_attack_result_handler(
        monster_type_id, attack_id, mod_id, handler_id,
        attacker, target, total_damage );
}

void LuaDomainScriptPortAdapter::invoke_examine_handler(
    const std::string_view target_kind, const std::string_view target_id,
    const std::string_view mod_id, const std::string_view handler_id,
    Character &character, const ccb::sim::scripting::DomainPoint3 position )
{
    cata::lua_platform::invoke_examine_handler(
        target_kind, target_id, mod_id, handler_id, character,
        tripoint_bub_ms( position.x, position.y, position.z ) );
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_mortar_condition_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const const_dialogue &dialogue )
{
    return cata::lua_platform::invoke_mortar_condition_handler(
               mod_id, handler_id, dialogue );
}

std::optional<double> LuaDomainScriptPortAdapter::invoke_mortar_number_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const const_dialogue &dialogue )
{
    return cata::lua_platform::invoke_mortar_number_handler(
               mod_id, handler_id, dialogue );
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_monster_revive_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const const_dialogue &dialogue )
{
    return cata::lua_platform::invoke_monster_revive_handler(
               mod_id, handler_id, dialogue );
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_weather_type_handler(
    const std::string_view weather_type_id, const w_point &sample,
    const std::optional<bool> climate_match )
{
    return cata::lua_platform::invoke_weather_type_handler(
               weather_type_id, sample, climate_match );
}

bool LuaDomainScriptPortAdapter::invoke_weather_debug_handler(
    const std::string_view weather_type_id, const bool entering,
    Character &character )
{
    return cata::lua_platform::invoke_weather_debug_handler(
               weather_type_id, entering, character );
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_end_screen_handler(
    const std::string_view end_screen_id, const Character &character )
{
    return cata::lua_platform::invoke_end_screen_handler( end_screen_id, character );
}

bool LuaDomainScriptPortAdapter::invoke_activity_type_handler(
    const std::string_view activity_type_id, const std::string_view phase,
    player_activity &activity, Character &character )
{
    return cata::lua_platform::invoke_activity_type_handler(
               activity_type_id, phase, activity, character );
}

bool LuaDomainScriptPortAdapter::invoke_snippet_examine_handler(
    const std::string_view snippet_id, const std::string_view item_type_id,
    Character &character )
{
    return cata::lua_platform::invoke_snippet_examine_handler(
               snippet_id, item_type_id, character );
}

std::optional<ccb::sim::scripting::EmissionProfile>
LuaDomainScriptPortAdapter::invoke_emission_profile_handler(
    const std::string_view emission_id,
    const ccb::sim::scripting::DomainPoint3 position,
    const ccb::sim::scripting::EmissionProfile &fallback )
{
    const emission_profile native_fallback{
        fallback.field, fallback.intensity, fallback.quantity, fallback.chance
    };
    const std::optional<emission_profile> res =
        cata::lua_platform::invoke_emission_profile_handler(
            emission_id, tripoint_bub_ms( position.x, position.y, position.z ),
            native_fallback );
    if( !res ) {
        return std::nullopt;
    }
    return ccb::sim::scripting::EmissionProfile{
        res->field, res->intensity, res->quantity, res->chance
    };
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_mission_condition_handler(
    const std::string_view mod_id, const std::string_view mission_type,
    const std::string_view phase, const std::string_view handler_id,
    const const_dialogue &dialogue )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::detail::invoke_mission_condition_handler(
               mod_id, mission_type, phase, handler_id, dialogue );
#else
    static_cast<void>( mod_id );
    static_cast<void>( mission_type );
    static_cast<void>( phase );
    static_cast<void>( handler_id );
    static_cast<void>( dialogue );
    return std::nullopt;
#endif
}

std::optional<std::int64_t> LuaDomainScriptPortAdapter::invoke_mission_deadline_handler(
    const std::string_view mod_id, const std::string_view mission_type,
    const std::string_view handler_id, const const_dialogue &dialogue )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::detail::invoke_mission_deadline_handler(
               mod_id, mission_type, handler_id, dialogue );
#else
    static_cast<void>( mod_id );
    static_cast<void>( mission_type );
    static_cast<void>( handler_id );
    static_cast<void>( dialogue );
    return std::nullopt;
#endif
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_mission_place_handler(
    const std::string_view mod_id, const std::string_view mission_type,
    const std::string_view handler_id,
    const ccb::sim::scripting::DomainPoint3 position )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::detail::invoke_mission_place_handler(
               mod_id, mission_type, handler_id,
               tripoint_abs_omt( position.x, position.y, position.z ) );
#else
    static_cast<void>( mod_id );
    static_cast<void>( mission_type );
    static_cast<void>( handler_id );
    static_cast<void>( position );
    return std::nullopt;
#endif
}

void LuaDomainScriptPortAdapter::invoke_mission_phase_handler(
    const std::string_view mod_id, const std::string_view mission_type,
    const std::string_view phase, const std::string_view handler_id,
    mission *const active_mission, Character &character )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::detail::invoke_mission_phase_handler(
        mod_id, mission_type, phase, handler_id, active_mission, character );
#else
    static_cast<void>( mod_id );
    static_cast<void>( mission_type );
    static_cast<void>( phase );
    static_cast<void>( handler_id );
    static_cast<void>( active_mission );
    static_cast<void>( character );
#endif
}

void LuaDomainScriptPortAdapter::invoke_mutation_lifecycle_handler(
    const std::string_view mod_id, const std::string_view mutation_id,
    const std::string_view phase, const std::string_view handler_id,
    Character &character )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::detail::invoke_mutation_lifecycle_handler(
        mod_id, mutation_id, phase, handler_id, character );
#else
    static_cast<void>( mod_id );
    static_cast<void>( mutation_id );
    static_cast<void>( phase );
    static_cast<void>( handler_id );
    static_cast<void>( character );
#endif
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_mutation_condition_handler(
    const std::string_view mod_id, const std::string_view mutation_id,
    const std::string_view handler_id, const const_dialogue &dialogue )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::detail::invoke_mutation_condition_handler(
               mod_id, mutation_id, handler_id, dialogue );
#else
    static_cast<void>( mod_id );
    static_cast<void>( mutation_id );
    static_cast<void>( handler_id );
    static_cast<void>( dialogue );
    return std::nullopt;
#endif
}

void LuaDomainScriptPortAdapter::invoke_spell_effect_handler(
    const std::string_view mod_id, const std::string_view spell_id_value,
    const std::string_view handler_id, const spell &cast_spell,
    Creature &caster, const ccb::sim::scripting::DomainPoint3 target )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::detail::invoke_spell_effect_handler(
        mod_id, spell_id_value, handler_id, cast_spell, caster,
        tripoint_bub_ms( target.x, target.y, target.z ) );
#else
    static_cast<void>( mod_id );
    static_cast<void>( spell_id_value );
    static_cast<void>( handler_id );
    static_cast<void>( cast_spell );
    static_cast<void>( caster );
    static_cast<void>( target );
#endif
}

bool LuaDomainScriptPortAdapter::invoke_ordered_dialogue_predicate(
    const std::string_view mod_id, const std::string_view handler_id,
    const const_dialogue &dialogue )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::detail::invoke_ordered_dialogue_predicate(
               mod_id, handler_id, dialogue );
#else
    static_cast<void>( mod_id );
    static_cast<void>( handler_id );
    static_cast<void>( dialogue );
    return false;
#endif
}

void LuaDomainScriptPortAdapter::invoke_ordered_dialogue_action(
    const std::string_view mod_id, const std::string_view handler_id,
    ::dialogue &dialogue )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::detail::invoke_ordered_dialogue_action(
        mod_id, handler_id, dialogue );
#else
    static_cast<void>( mod_id );
    static_cast<void>( handler_id );
    static_cast<void>( dialogue );
#endif
}

std::string LuaDomainScriptPortAdapter::invoke_ordered_dialogue_line(
    const std::string_view mod_id, const std::string_view handler_id,
    ::dialogue &dialogue )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::detail::invoke_ordered_dialogue_line(
               mod_id, handler_id, dialogue );
#else
    static_cast<void>( mod_id );
    static_cast<void>( handler_id );
    static_cast<void>( dialogue );
    return {};
#endif
}

bool LuaDomainScriptPortAdapter::dispatch_befor_installs_cbm(
    const Character &character, const Character &installer,
    const std::string_view bionic, const bool autodoc )
{
    return cata::lua_platform::dispatch_befor_installs_cbm(
               character, installer, bionic, autodoc );
}

void LuaDomainScriptPortAdapter::dispatch_character_gender_changed(
    Character &character, const bool old_male, const bool new_male )
{
    cata::lua_platform::dispatch_character_gender_changed(
        character, old_male, new_male );
}

} // namespace cata::lua_platform
