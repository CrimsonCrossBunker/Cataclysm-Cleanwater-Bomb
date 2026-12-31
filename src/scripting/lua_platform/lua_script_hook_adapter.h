#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_SCRIPT_HOOK_ADAPTER_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_SCRIPT_HOOK_ADAPTER_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "scripting/lua_platform/lua_platform_hooks.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/scripting/script_hook_registry.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{

namespace detail
{
native_callback_arguments to_native_domain_arguments(
    const ccb::sim::scripting::DomainCallbackArgs &args );
} // namespace detail

/**
 * L2 adapter implementing the L1 IScriptHookRegistry port by delegating to
 * lua_platform_hooks. Safe to construct and mount in both Lua-enabled and
 * Lua-disabled builds.
 */
class LuaScriptHookAdapter final : public ccb::sim::IScriptHookRegistry
{
    public:
        bool has_hook( std::string_view hook_id ) const override;
        ccb::sim::HookResult invoke_item_use( std::string_view hook_id,
                                              const ccb::sim::HookArgs &args ) override;
        ccb::sim::HookResult invoke_mapgen_hook( std::string_view hook_id,
                const ccb::sim::HookArgs &args ) override;
        ccb::sim::HookResult invoke_event_hook( std::string_view hook_id,
                                                const ccb::sim::HookArgs &args ) override;
};

/**
 * L2 adapter implementing IDomainScriptPort + IDomainScriptPortExt against
 * lua_platform_* services. Declared here so base methods live in
 * lua_script_hook_adapter.cpp and extension overrides live in
 * lua_script_hook_adapter_ext.cpp.
 */
class LuaDomainScriptPortAdapter final : public ccb::sim::scripting::IDomainScriptPort
{
    public:
        bool is_enabled() const noexcept override;
        void on_world_ready( ccb::sim::WorldRuntime *world, bool new_game ) override;
        void shutdown() override;
        bool has_native_hook( std::string_view name ) const override;
        bool dispatch_native_hook( std::string_view name,
                                   const ccb::sim::scripting::DomainCallbackArgs &args ) override;
        bool dispatch_avatar_fatal( Character &character, const Creature *killer ) override;
        bool dispatch_npc_fatal( Character &character, const Creature *killer ) override;
        void notify_avatar_death( const Character &actor ) override;
        void dispatch_native_monster_spawn( const Creature &monster,
                                            std::string_view source ) override;
        void dispatch_native_npc_spawn( const Character &npc_actor,
                                        std::string_view source ) override;
        void invoke_monster_death_handler(
            std::string_view monster_type_id, std::string_view mod_id,
            std::string_view handler_id, Creature &monster, Creature *killer,
            ccb::sim::scripting::DomainPoint3 abs_ms ) override;
        std::optional<bool> invoke_npc_death_handler(
            std::string_view npc_template_id, std::string_view mod_id,
            std::string_view handler_id, npc &subject, Creature *killer,
            ccb::sim::scripting::DomainPoint3 abs_ms ) override;
        void retire_item_handle_identity( item &value ) override;
        void retire_npc_handle_identity( npc &value ) override;
        void register_camp_handle_identity( basecamp &value ) override;
        void retire_camp_handle_identity( const basecamp &value ) override;
        void runtime_process_character_recurring( Character &character ) override;
        void process_character_turn_tasks( Character &actor ) override;
        void clear_character_turn_tasks( Character &actor ) override;
        void notify_character_ready( Character &actor, bool new_character ) override;
        void notify_character_conditions_changed( Character &actor ) override;
        void invoke_character_start_handler(
            std::string_view kind, std::string_view definition_id,
            std::string_view mod_id, std::string_view handler_id,
            Character &character ) override;
        void begin_dialogue_session( ::dialogue &d ) override;
        void end_dialogue_session( ::dialogue &d ) noexcept override;
        void clear_dialogue_response_callbacks( ::dialogue &d ) override;
        ccb::sim::scripting::DomainHookResult dispatch_native_dialogue_hook(
            std::string_view name, const const_talker &speaker,
            const const_talker &interlocutor, std::string_view topic,
            std::optional<std::string_view> option, bool by_radio,
            std::optional<std::string_view> reason ) override;
        std::optional<std::string> dialogue_dynamic_line(
            ::dialogue &d, const talk_topic &topic ) override;
        void apply_lua_dialogue_speaker_effects(
            ::dialogue &d, const talk_topic &topic ) override;
        bool gen_lua_dialogue_responses(
            ::dialogue &d, const talk_topic &topic ) override;
        void extend_lua_dialogue_responses(
            ::dialogue &d, const talk_topic &topic ) override;
        void apply_lua_dialogue_response(
            ::dialogue &d, std::uint64_t response_id, const talk_topic &fallback,
            bool trial_success, talk_topic &out_topic ) override;
        bool begin_native_npc_interaction(
            const Character &avatar_actor, const Character &npc_actor ) override;
        bool allow_native_monster_interaction(
            const Character &avatar_actor, const Creature &monster ) override;
        bool allow_native_elevator_use(
            const Character &character,
            const ccb::sim::scripting::DomainCallbackPoint &position,
            const ccb::sim::scripting::DomainCallbackPoint &destination ) override;
        std::optional<bool> invoke_computer_access_handler(
            computer &terminal, Character &character ) override;
        bool has_platform_item_use_handler( std::string_view item_id ) const override;
        std::optional<int> invoke_platform_item_use_handler(
            Character *character, item &used_item, map *here,
            ccb::sim::scripting::DomainPoint3 bub_ms ) override;
        void invoke_item_consumption_handler(
            std::string_view item_id, std::string_view mod_id,
            std::string_view handler_id, Character &character,
            item &consumed_item ) override;
        void invoke_recipe_completion_handler(
            std::string_view recipe_id, std::string_view mod_id,
            std::string_view handler_id, Character &character, int batch ) override;
        void invoke_plant_lifecycle_handlers(
            std::string_view phase, Character &character, map &here,
            ccb::sim::scripting::DomainPoint3 bub_ms, std::string_view seed_id,
            std::string_view old_stage, std::string_view new_stage,
            int effective_growth_turns, int water,
            const std::map<std::string, std::string> &string_context,
            const std::map<std::string, double> &number_context ) override;
        std::vector<std::string> collect_native_mapgen_factory_usages(
            const std::vector<std::string> &candidates ) override;
        void invoke_overmap_terrain_handler(
            const oter_t &terrain, std::string_view phase,
            ccb::sim::scripting::DomainPoint3 old_abs_omt,
            ccb::sim::scripting::DomainPoint3 new_abs_omt,
            const Character &character ) override;
        bool has_overmap_special_handlers() const override;
        std::optional<bool> invoke_overmap_special_condition_handler(
            std::string_view special_id,
            ccb::sim::scripting::DomainPoint3 abs_omt, int rotation,
            std::string_view city_name, int city_size,
            int city_population ) override;
        void invoke_technique_application_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, Character &attacker, Creature &target,
            int repeat_index, int repeat_count, double total_damage,
            std::string_view weapon_id ) override;
        std::optional<ccb::sim::scripting::GrapplePlan> invoke_technique_grapple_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &attacker,
            const Creature &target, int power, int base_stamina ) override;
        std::optional<ccb::sim::scripting::TechniquePositionPlan> invoke_technique_position_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &attacker,
            ccb::sim::scripting::DomainPoint3 bub_ms, std::string_view phase ) override;
        std::optional<double> invoke_magic_formula_handler(
            std::string_view mod_id, std::string_view handler_id,
            std::string_view magic_type_id, std::string_view phase,
            std::string_view spell_id, const Creature *caster, double input ) override;
        std::optional<double> invoke_magic_type_number_handler(
            std::string_view magic_type_id, std::string_view phase,
            std::string_view spell_id, const Creature *caster, double input ) override;
        void invoke_magic_type_failure_handler(
            std::string_view magic_type_id, std::string_view spell_id,
            Character &caster ) override;
        void invoke_spell_impact_handler(
            std::string_view mod_id, std::string_view handler_id,
            const spell &cast_spell, Creature &caster,
            ccb::sim::scripting::DomainPoint3 bub_ms ) override;
        std::optional<bool> invoke_spell_condition_handler(
            std::string_view mod_id, std::string_view spell_id_value,
            std::string_view phase, std::string_view handler_id,
            const const_dialogue &dlg ) override;
        std::optional<double> invoke_spell_stat_handler(
            std::string_view mod_id, std::string_view spell_id_value,
            std::string_view stat, std::string_view handler_id,
            const const_dialogue &dlg ) override;
        std::optional<bool> invoke_widget_condition_handler(
            std::string_view mod_id, std::string_view widget_id_value,
            std::string_view clause_id, std::string_view handler_id,
            std::string_view bodypart ) override;
        std::optional<ccb::sim::scripting::WidgetCustomHandlerResult> invoke_widget_custom_handler(
            std::string_view mod_id, std::string_view widget_id_value,
            std::string_view handler_id, const Character &subject ) override;

        // IDomainScriptPortExt overrides (defined in lua_script_hook_adapter_ext.cpp)
        int platform_version() const noexcept override;
        void load_core_content( const std::filesystem::path &root ) override;
        void load_mod_content_with_data(
            const ccb::sim::scripting::ModSource &source,
            const std::set<std::string> &selected_mod_ids ) override;
        void flush_bytecode_cache() override;
        void flush_static_fb_cache() override;
        std::unique_ptr<ccb::sim::scripting::IOrderedDataSession> create_ordered_data_session(
            const std::string &mod_id, const std::filesystem::path &root,
            const std::set<std::string> &selected_mod_ids,
            ccb::sim::scripting::ModSourceType type ) override;
        void bind_ordered_mutation_lifecycle(
            mutation_branch &definition, const JsonObject &object,
            std::string_view source ) override;
        bool read_mod_definition(
            const std::filesystem::path &root,
            ccb::sim::scripting::ModDefinition &result, std::string &error ) override;
        bool prepare_mods(
            const std::vector<ccb::sim::scripting::ModSource> &sources,
            std::string &error, const std::set<std::string> &selected_mod_ids ) override;
        bool apply_prepared_content( std::string &error,
                                     ccb::sim::WorldRuntime *world ) override;
        bool validate_finalized_prepared_content( std::string &error ) override;
        void commit_prepared_mods( ccb::sim::WorldRuntime *world ) override;
        void discard_prepared_mods() override;
        bool validate_mods(
            const std::vector<ccb::sim::scripting::ModSource> &sources,
            std::string &error ) override;
        bool list_registered_hooks(
            const std::vector<std::string> &filter_mods,
            bool json_output, std::ostream &out, std::string &error ) override;
        std::vector<std::string> loaded_mod_ids() const override;
        bool has_primary_mapgen_for( std::string_view terrain_id ) const override;
        bool reload_active_mods( std::string &error ) override;
        bool reset_active_mods_for_world_setup(
            ccb::sim::WorldRuntime *world, std::string &error ) override;
        bool execute_console( const std::string &mod_id, const std::string &source,
                              std::string &output, std::string &error ) override;
        void on_world_load_started() override;
        void on_world_ready_with_callback(
            ccb::sim::WorldRuntime *world, bool new_game,
            const std::function<void()> &finish_native_load ) override;
        void on_restored_avatar_event( const cata::event &event ) override;
        void before_save() override;
        bool save_persistent_state( ccb::sim::WorldRuntime *world,
                                    std::string &error ) override;
        void after_save( bool success, std::string_view error ) override;
        void on_turn() override;
        bool has_mapgen_postprocess_for( std::string_view terrain_id, int zlevel ) const override;
        void dispatch_mapgen_postprocess( mapgendata &data ) override;
        bool dispatch_mapgen_generate( mapgendata &data ) override;
        std::vector<ccb::sim::scripting::NativeMenuEntry> collect_native_hook_menu_entries(
            std::string_view name,
            const ccb::sim::scripting::DomainCallbackArgs &arguments ) override;
        void invoke_damage_type_handler(
            std::string_view damage_id, std::string_view phase,
            Creature *source, Creature *target, std::string_view body_part,
            double total_damage, double damage_taken ) override;
        void invoke_ammo_effect_handler(
            std::string_view ammo_effect_id, Creature *source,
            Creature *target, ccb::sim::scripting::DomainPoint3 position,
            int dealt_damage ) override;
        std::optional<bool> invoke_addiction_type_handler(
            std::string_view addiction_type_id, Character &character,
            int intensity, std::int64_t sated_turns ) override;
        std::optional<double> invoke_character_modifier_handler(
            std::string_view modifier_id, const Character &character,
            std::string_view skill_id ) override;
        std::optional<bool> invoke_shop_condition_handler(
            std::string_view mod_id, std::string_view owner_id,
            std::string_view policy_kind, std::string_view selector_kind,
            std::string_view selector_id, std::string_view handler_id,
            const item *candidate, const npc &shopkeeper,
            const Character &customer ) override;
        void invoke_overmap_special_placement_handler(
            std::string_view special_id, ccb::sim::scripting::DomainPoint3 position,
            int rotation, std::string_view city_name, int city_size,
            int city_population ) override;
        void invoke_vehicle_part_activation_handler(
            std::string_view part_id, vehicle &subject, vehicle_part &part,
            Character &character ) override;
        std::optional<bool> invoke_trap_trigger_handler(
            std::string_view trap_id, std::string_view mod_id,
            std::string_view handler_id, ccb::sim::scripting::DomainPoint3 position,
            Creature *creature, const item *triggering_item ) override;
        void invoke_martial_art_handler(
            std::string_view martial_art_id, std::string_view phase,
            std::string_view mod_id, const std::string &handler_id,
            Character &character ) override;
        bool invoke_technique_combat_predicate(
            std::string_view mod_id, std::string_view handler_id,
            const Character &attacker, const Creature &target ) override;
        std::optional<double> invoke_technique_cooldown_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &character,
            double base_cooldown_seconds ) override;
        std::optional<bool> invoke_technique_condition_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &character,
            std::string_view phase, const Creature *target ) override;
        std::optional<double> invoke_mounted_charge_damage_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &character,
            const mounted_charge_profile &profile, int completed_steps,
            double mount_speed ) override;
        void invoke_weakpoint_effect_handler(
            std::string_view set_id, std::string_view weakpoint_id,
            std::string_view mod_id, std::string_view handler_id,
            Creature &target, int total_damage,
            const weakpoint_attack &attack ) override;
        std::optional<bool> invoke_behavior_condition_handler(
            std::string_view mod_id, std::string_view behavior_id,
            std::string_view handler_id, const Creature *subject,
            std::string_view argument ) override;
        std::optional<bool> invoke_shopkeeper_whitelist_handler(
            std::string_view mod_id, std::string_view handler_id,
            const item &candidate, const npc &shopkeeper ) override;
        std::optional<double> invoke_behavior_score_handler(
            std::string_view mod_id, std::string_view behavior_id,
            std::string_view handler_id, const Creature *subject,
            std::string_view argument ) override;
        std::optional<bool> invoke_monster_attack_handler(
            std::string_view mod_id, std::string_view attack_id,
            std::string_view handler_id, const Creature &attacker,
            const Creature *target ) override;
        void invoke_monster_attack_result_handler(
            std::string_view monster_type_id, std::string_view attack_id,
            std::string_view mod_id, std::string_view handler_id,
            Creature &attacker, Creature *target, int total_damage ) override;
        void invoke_examine_handler(
            std::string_view target_kind, std::string_view target_id,
            std::string_view mod_id, std::string_view handler_id,
            Character &character, ccb::sim::scripting::DomainPoint3 position ) override;
        std::optional<bool> invoke_mortar_condition_handler(
            std::string_view mod_id, std::string_view handler_id,
            const const_dialogue &dialogue ) override;
        std::optional<double> invoke_mortar_number_handler(
            std::string_view mod_id, std::string_view handler_id,
            const const_dialogue &dialogue ) override;
        std::optional<bool> invoke_monster_revive_handler(
            std::string_view mod_id, std::string_view handler_id,
            const const_dialogue &dialogue ) override;
        std::optional<bool> invoke_weather_type_handler(
            std::string_view weather_type_id, const w_point &sample,
            std::optional<bool> climate_match ) override;
        bool invoke_weather_debug_handler(
            std::string_view weather_type_id, bool entering,
            Character &character ) override;
        std::optional<bool> invoke_end_screen_handler(
            std::string_view end_screen_id, const Character &character ) override;
        bool invoke_activity_type_handler(
            std::string_view activity_type_id, std::string_view phase,
            player_activity &activity, Character &character ) override;
        bool invoke_snippet_examine_handler(
            std::string_view snippet_id, std::string_view item_type_id,
            Character &character ) override;
        std::optional<ccb::sim::scripting::EmissionProfile> invoke_emission_profile_handler(
            std::string_view emission_id, ccb::sim::scripting::DomainPoint3 position,
            const ccb::sim::scripting::EmissionProfile &fallback ) override;
        std::optional<bool> invoke_mission_condition_handler(
            std::string_view mod_id, std::string_view mission_type,
            std::string_view phase, std::string_view handler_id,
            const const_dialogue &dialogue ) override;
        std::optional<std::int64_t> invoke_mission_deadline_handler(
            std::string_view mod_id, std::string_view mission_type,
            std::string_view handler_id, const const_dialogue &dialogue ) override;
        std::optional<bool> invoke_mission_place_handler(
            std::string_view mod_id, std::string_view mission_type,
            std::string_view handler_id,
            ccb::sim::scripting::DomainPoint3 position ) override;
        void invoke_mission_phase_handler(
            std::string_view mod_id, std::string_view mission_type,
            std::string_view phase, std::string_view handler_id,
            mission *active_mission, Character &character ) override;
        void invoke_mutation_lifecycle_handler(
            std::string_view mod_id, std::string_view mutation_id,
            std::string_view phase, std::string_view handler_id,
            Character &character ) override;
        std::optional<bool> invoke_mutation_condition_handler(
            std::string_view mod_id, std::string_view mutation_id,
            std::string_view handler_id, const const_dialogue &dialogue ) override;
        void invoke_spell_effect_handler(
            std::string_view mod_id, std::string_view spell_id_value,
            std::string_view handler_id, const spell &cast_spell,
            Creature &caster, ccb::sim::scripting::DomainPoint3 target ) override;
        bool invoke_ordered_dialogue_predicate(
            std::string_view mod_id, std::string_view handler_id,
            const const_dialogue &dialogue ) override;
        void invoke_ordered_dialogue_action(
            std::string_view mod_id, std::string_view handler_id,
            ::dialogue &dialogue ) override;
        std::string invoke_ordered_dialogue_line(
            std::string_view mod_id, std::string_view handler_id,
            ::dialogue &dialogue ) override;
        bool dispatch_befor_installs_cbm(
            const Character &character, const Character &installer,
            std::string_view bionic, bool autodoc ) override;
        void dispatch_character_gender_changed(
            Character &character, bool old_male, bool new_male ) override;
        ccb::sim::scripting::MonsterRefillUddersPlan dispatch_monster_refill_udders(
            const Creature &monster, std::string_view item_id,
            int current_amount, int default_amount, int cooldown_turns ) override;
        ccb::sim::scripting::MonsterShearPlan dispatch_monster_shear(
            const Character &actor, const Creature &monster,
            const std::vector<ccb::sim::scripting::MonsterDropEntry> &default_drops,
            int default_cooldown_turns ) override;
        ccb::sim::scripting::ButcheryHarvestPlan dispatch_butchery_harvest(
            const Character &actor, const item &corpse,
            std::string_view monster_type_id, std::string_view action,
            const std::vector<ccb::sim::scripting::MonsterDropEntry> &default_products ) override;
        ccb::sim::scripting::MonsterBeforeReproducePlan dispatch_monster_before_reproduce(
            const Creature &monster, std::int64_t due_turn,
            std::string_view season, bool season_match,
            bool native_will_spawn, int default_count,
            int default_next_interval_turns ) override;
        void dispatch_monster_reproduce(
            const Creature &parent,
            const std::vector<const Creature *> &offspring,
            const std::vector<const item *> &eggs,
            ccb::sim::scripting::DomainPoint3 position, std::int64_t due_turn ) override;
        void dispatch_egg_hatch(
            const item &egg,
            const std::vector<const Creature *> &offspring,
            ccb::sim::scripting::DomainPoint3 position ) override;
};

LuaScriptHookAdapter &shared_lua_script_hook_adapter() noexcept;
LuaDomainScriptPortAdapter &shared_lua_domain_script_port() noexcept;
void mount_lua_script_hook_registry( ccb::sim::WorldRuntime *rt = nullptr ) noexcept;
void unmount_lua_script_hook_registry( ccb::sim::WorldRuntime *rt = nullptr ) noexcept;

} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_SCRIPT_HOOK_ADAPTER_H
