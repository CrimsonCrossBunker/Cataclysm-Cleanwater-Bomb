#pragma once
#ifndef CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_PORT_H
#define CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_PORT_H

#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "sim/scripting/domain_script_port_ext.h"
#include "sim/scripting/domain_script_types.h"

class Character;
class Creature;
class basecamp;
class computer;
class const_talker;
class item;
class map;
class npc;
class spell;
class vehicle;
struct const_dialogue;
struct dialogue;
struct oter_t;
struct talk_topic;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::sim::scripting
{

struct DomainCallbackPoint {
    std::string coordinate_space;
    int x = 0;
    int y = 0;
    int z = 0;

    DomainCallbackPoint() = default;
    DomainCallbackPoint( std::string space, const int px, const int py, const int pz ) :
        coordinate_space( std::move( space ) ), x( px ), y( py ), z( pz ) {}

    template<typename Pt,
             std::enable_if_t<std::is_integral_v<decltype( std::declval<const Pt &>().x() )>, int> = 0>
    DomainCallbackPoint( std::string space, const Pt &p ) :
        coordinate_space( std::move( space ) ),
        x( static_cast<int>( p.x() ) ),
        y( static_cast<int>( p.y() ) ),
        z( static_cast<int>( p.z() ) ) {}
};

struct DomainCallbackId {
    std::string kind;
    std::string value;
};

class DomainCallbackValue final
{
    public:
        using storage_type = std::variant <
                             std::monostate,
                             bool,
                             std::int64_t,
                             double,
                             std::string,
                             const Character *,
                             const Creature *,
                             const item *,
                             const vehicle *,
                             DomainCallbackPoint,
                             DomainCallbackId,
                             DomainCallbackMission,
                             std::vector<std::string> >;

        DomainCallbackValue() = default;
        // NOLINTBEGIN(google-explicit-constructor)
        DomainCallbackValue( std::nullptr_t ) : value_( std::monostate{} ) {}
        DomainCallbackValue( bool v ) : value_( v ) {}
        template < typename T,
                   std::enable_if_t < std::is_integral_v<T> &&
                                      !std::is_same_v<std::remove_cv_t<T>, bool>, int > = 0 >
        DomainCallbackValue( T v ) : value_( static_cast<std::int64_t>( v ) ) {}
        DomainCallbackValue( double v ) : value_( v ) {}
        DomainCallbackValue( float v ) : value_( static_cast<double>( v ) ) {}
        DomainCallbackValue( std::string v ) : value_( std::move( v ) ) {}
        DomainCallbackValue( std::string_view v ) : value_( std::string( v ) ) {}
        DomainCallbackValue( const char *v ) : value_( v != nullptr ? std::string( v ) : std::string() ) {}
        DomainCallbackValue( const Character *v ) : value_( v ) {}
        DomainCallbackValue( const Creature *v ) : value_( v ) {}
        DomainCallbackValue( const item *v ) : value_( v ) {}
        DomainCallbackValue( const vehicle *v ) : value_( v ) {}
        DomainCallbackValue( DomainCallbackPoint v ) : value_( std::move( v ) ) {}
        DomainCallbackValue( DomainCallbackId v ) : value_( std::move( v ) ) {}
        DomainCallbackValue( DomainCallbackMission v ) : value_( v ) {}
        DomainCallbackValue( std::vector<std::string> v ) : value_( std::move( v ) ) {}
        // NOLINTEND(google-explicit-constructor)

        const storage_type &storage() const noexcept {
            return value_;
        }

    private:
        storage_type value_;
};

struct DomainCallbackArg {
    std::string name;
    DomainCallbackValue value;
};

using DomainCallbackArgs = std::vector<DomainCallbackArg>;

struct DomainHookResult {
    bool allowed = true;
    bool handled = false;
    std::string text;
    std::optional<std::string> result;
    std::vector<std::string> results;
};

struct GrapplePlan {
    bool allowed = false;
    int stamina_cost = 0;
    int move_cost = 0;
    int duration_turns = 0;
    float damage = 0.0f;
};

struct TechniquePositionPlan {
    bool allowed = false;
    int stamina_cost = 0;
    int move_cost = 0;
    int bash_power = 0;
};

struct WidgetCustomHandlerResult {
    int value = 0;
    int minimum = std::numeric_limits<int>::min();
    int normal_minimum = std::numeric_limits<int>::min();
    int normal_maximum = std::numeric_limits<int>::max();
    int maximum = std::numeric_limits<int>::max();
};

/**
 * Pure L1 inversion boundary for domain -> L2 scripting callbacks.
 * L2 src/scripting/lua_platform mounts the live implementation at startup.
 * Headless / pure-L1 builds fall back to NullDomainScriptPort without linking Lua.
 */
class IDomainScriptPort : public IDomainScriptPortExt
{
    public:
        ~IDomainScriptPort() override = default;

        // Generic native hook queries & dispatch
        virtual bool is_enabled() const noexcept = 0;
        virtual void on_world_ready( ccb::sim::WorldRuntime *world, bool new_game ) = 0;
        virtual void shutdown() = 0;
        virtual bool has_native_hook( std::string_view name ) const = 0;
        virtual bool dispatch_native_hook( std::string_view name,
                                           const DomainCallbackArgs &args = {} ) = 0;

        // Entity lifecycle, spawns, deaths, handles
        virtual bool dispatch_avatar_fatal( Character &character, const Creature *killer ) = 0;
        virtual bool dispatch_npc_fatal( Character &character, const Creature *killer ) = 0;
        virtual void notify_avatar_death( const Character &actor ) = 0;
        virtual void dispatch_native_monster_spawn( const Creature &monster,
                std::string_view source ) = 0;
        virtual void dispatch_native_npc_spawn( const Character &npc,
                                                std::string_view source ) = 0;
        virtual void invoke_monster_death_handler(
            std::string_view monster_type_id, std::string_view mod_id,
            std::string_view handler_id, Creature &monster, Creature *killer,
            DomainPoint3 abs_ms ) = 0;
        virtual std::optional<bool> invoke_npc_death_handler(
            std::string_view npc_template_id, std::string_view mod_id,
            std::string_view handler_id, npc &subject, Creature *killer,
            DomainPoint3 abs_ms ) = 0;
        virtual void retire_item_handle_identity( item &value ) = 0;
        virtual void retire_npc_handle_identity( npc &value ) = 0;
        virtual void register_camp_handle_identity( basecamp &value ) = 0;
        virtual void retire_camp_handle_identity( const basecamp &value ) = 0;

        // Character recurring tasks & lifecycle notifications
        virtual void runtime_process_character_recurring( Character &character ) = 0;
        virtual void process_character_turn_tasks( Character &actor ) = 0;
        virtual void clear_character_turn_tasks( Character &actor ) = 0;
        virtual void notify_character_ready( Character &actor, bool new_character ) = 0;
        virtual void notify_character_conditions_changed( Character &actor ) = 0;
        virtual void invoke_character_start_handler(
            std::string_view kind, std::string_view definition_id,
            std::string_view mod_id, std::string_view handler_id,
            Character &character ) = 0;

        // Dialogue hooks & session lifecycle
        virtual void begin_dialogue_session( ::dialogue &d ) = 0;
        virtual void end_dialogue_session( ::dialogue &d ) noexcept = 0;
        virtual void clear_dialogue_response_callbacks( ::dialogue &d ) = 0;
        virtual DomainHookResult dispatch_native_dialogue_hook(
            std::string_view name, const const_talker &speaker,
            const const_talker &interlocutor, std::string_view topic,
            std::optional<std::string_view> option, bool by_radio,
            std::optional<std::string_view> reason ) = 0;
        virtual std::optional<std::string> dialogue_dynamic_line(
            ::dialogue &d, const talk_topic &topic ) = 0;
        virtual void apply_lua_dialogue_speaker_effects(
            ::dialogue &d, const talk_topic &topic ) = 0;
        virtual bool gen_lua_dialogue_responses(
            ::dialogue &d, const talk_topic &topic ) = 0;
        virtual void extend_lua_dialogue_responses(
            ::dialogue &d, const talk_topic &topic ) = 0;
        virtual void apply_lua_dialogue_response(
            ::dialogue &d, std::uint64_t response_id, const talk_topic &fallback,
            bool trial_success, talk_topic &out_topic ) = 0;

        // Interactions, items, crafting, plants, mapgen, overmap
        virtual bool begin_native_npc_interaction(
            const Character &avatar_actor, const Character &npc_actor ) = 0;
        virtual bool allow_native_monster_interaction(
            const Character &avatar_actor, const Creature &monster ) = 0;
        virtual bool allow_native_elevator_use(
            const Character &character, const DomainCallbackPoint &position,
            const DomainCallbackPoint &destination ) = 0;
        virtual std::optional<bool> invoke_computer_access_handler(
            computer &terminal, Character &character ) = 0;
        virtual bool has_platform_item_use_handler( std::string_view item_id ) const = 0;
        virtual std::optional<int> invoke_platform_item_use_handler(
            Character *character, item &used_item, map *here,
            DomainPoint3 bub_ms ) = 0;
        virtual void invoke_item_consumption_handler(
            std::string_view item_id, std::string_view mod_id,
            std::string_view handler_id, Character &character,
            item &consumed_item ) = 0;
        virtual void invoke_recipe_completion_handler(
            std::string_view recipe_id, std::string_view mod_id,
            std::string_view handler_id, Character &character, int batch ) = 0;
        virtual void invoke_plant_lifecycle_handlers(
            std::string_view phase, Character &character, map &here,
            DomainPoint3 bub_ms, std::string_view seed_id,
            std::string_view old_stage, std::string_view new_stage,
            int effective_growth_turns, int water,
            const std::map<std::string, std::string> &string_context,
            const std::map<std::string, double> &number_context ) = 0;
        virtual std::vector<std::string> collect_native_mapgen_factory_usages(
            const std::vector<std::string> &candidates ) = 0;
        virtual void invoke_overmap_terrain_handler(
            const oter_t &terrain, std::string_view phase,
            DomainPoint3 old_abs_omt, DomainPoint3 new_abs_omt,
            const Character &character ) = 0;
        virtual std::optional<bool> invoke_overmap_special_condition_handler(
            std::string_view special_id, DomainPoint3 abs_omt, int rotation,
            std::string_view city_name, int city_size, int city_population ) = 0;

        // Combat techniques
        virtual void invoke_technique_application_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, Character &attacker, Creature &target,
            int repeat_index, int repeat_count, double total_damage,
            std::string_view weapon_id ) = 0;
        virtual std::optional<GrapplePlan> invoke_technique_grapple_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &attacker,
            const Creature &target, int power, int base_stamina ) = 0;
        virtual std::optional<TechniquePositionPlan> invoke_technique_position_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &attacker,
            DomainPoint3 bub_ms, std::string_view phase ) = 0;

        // Magic & widget custom callbacks
        virtual std::optional<double> invoke_magic_type_number_handler(
            std::string_view magic_type_id, std::string_view phase,
            std::string_view spell_id, const Creature *caster = nullptr,
            double input = 0.0 ) = 0;
        virtual void invoke_magic_type_failure_handler(
            std::string_view magic_type_id, std::string_view spell_id,
            Character &caster ) = 0;
        virtual void invoke_spell_impact_handler(
            std::string_view mod_id, std::string_view handler_id,
            const spell &cast_spell, Creature &caster, DomainPoint3 bub_ms ) = 0;
        virtual std::optional<bool> invoke_spell_condition_handler(
            std::string_view mod_id, std::string_view spell_id_value,
            std::string_view phase, std::string_view handler_id,
            const const_dialogue &dlg ) = 0;
        virtual std::optional<double> invoke_spell_stat_handler(
            std::string_view mod_id, std::string_view spell_id_value,
            std::string_view stat, std::string_view handler_id,
            const const_dialogue &dlg ) = 0;
        virtual std::optional<bool> invoke_widget_condition_handler(
            std::string_view mod_id, std::string_view widget_id_value,
            std::string_view clause_id, std::string_view handler_id,
            std::string_view bodypart ) = 0;
        virtual std::optional<WidgetCustomHandlerResult> invoke_widget_custom_handler(
            std::string_view mod_id, std::string_view widget_id_value,
            std::string_view handler_id, const Character &subject ) = 0;
};

class NullDomainScriptPort final : public IDomainScriptPort
{
    public:
        bool is_enabled() const noexcept override;
        void on_world_ready( ccb::sim::WorldRuntime *world, bool new_game ) override;
        void shutdown() override;
        bool has_native_hook( std::string_view name ) const override;
        bool dispatch_native_hook( std::string_view name,
                                   const DomainCallbackArgs &args ) override;
        bool dispatch_avatar_fatal( Character &character, const Creature *killer ) override;
        bool dispatch_npc_fatal( Character &character, const Creature *killer ) override;
        void notify_avatar_death( const Character &actor ) override;
        void dispatch_native_monster_spawn( const Creature &monster,
                                            std::string_view source ) override;
        void dispatch_native_npc_spawn( const Character &npc,
                                        std::string_view source ) override;
        void invoke_monster_death_handler(
            std::string_view monster_type_id, std::string_view mod_id,
            std::string_view handler_id, Creature &monster, Creature *killer,
            DomainPoint3 abs_ms ) override;
        std::optional<bool> invoke_npc_death_handler(
            std::string_view npc_template_id, std::string_view mod_id,
            std::string_view handler_id, npc &subject, Creature *killer,
            DomainPoint3 abs_ms ) override;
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
        DomainHookResult dispatch_native_dialogue_hook( std::string_view name, const const_talker &speaker,
                const const_talker &interlocutor, std::string_view topic, std::optional<std::string_view> option,
                bool by_radio, std::optional<std::string_view> reason ) override;
        std::optional<std::string> dialogue_dynamic_line( ::dialogue &d, const talk_topic &topic ) override;
        void apply_lua_dialogue_speaker_effects( ::dialogue &d, const talk_topic &topic ) override;
        bool gen_lua_dialogue_responses( ::dialogue &d, const talk_topic &topic ) override;
        void extend_lua_dialogue_responses( ::dialogue &d, const talk_topic &topic ) override;
        void apply_lua_dialogue_response( ::dialogue &d, std::uint64_t response_id, const talk_topic &fallback,
                                          bool trial_success, talk_topic &out_topic ) override;
        bool begin_native_npc_interaction( const Character &avatar_actor, const Character &npc_actor ) override;
        bool allow_native_monster_interaction( const Character &avatar_actor, const Creature &monster ) override;
        bool allow_native_elevator_use( const Character &character, const DomainCallbackPoint &position,
                                        const DomainCallbackPoint &destination ) override;
        std::optional<bool> invoke_computer_access_handler( computer &terminal, Character &character ) override;
        bool has_platform_item_use_handler( std::string_view item_id ) const override;
        std::optional<int> invoke_platform_item_use_handler( Character *character, item &used_item, map *here,
                DomainPoint3 bub_ms ) override;
        void invoke_item_consumption_handler( std::string_view item_id, std::string_view mod_id,
                                              std::string_view handler_id, Character &character, item &consumed_item ) override;
        void invoke_recipe_completion_handler( std::string_view recipe_id, std::string_view mod_id,
                                               std::string_view handler_id, Character &character, int batch ) override;
        void invoke_plant_lifecycle_handlers( std::string_view phase, Character &character, map &here,
                                              DomainPoint3 bub_ms, std::string_view seed_id, std::string_view old_stage,
                                              std::string_view new_stage, int effective_growth_turns, int water,
                                              const std::map<std::string, std::string> &string_context,
                                              const std::map<std::string, double> &number_context ) override;
        std::vector<std::string> collect_native_mapgen_factory_usages( const std::vector<std::string> &candidates ) override;
        void invoke_overmap_terrain_handler( const oter_t &terrain, std::string_view phase, DomainPoint3 old_abs_omt,
                                             DomainPoint3 new_abs_omt, const Character &character ) override;
        std::optional<bool> invoke_overmap_special_condition_handler( std::string_view special_id, DomainPoint3 abs_omt,
                int rotation, std::string_view city_name, int city_size, int city_population ) override;
        void invoke_technique_application_handler( std::string_view technique_id, std::string_view mod_id,
                std::string_view handler_id, Character &attacker, Creature &target, int repeat_index,
                int repeat_count, double total_damage, std::string_view weapon_id ) override;
        std::optional<GrapplePlan> invoke_technique_grapple_handler( std::string_view technique_id,
                std::string_view mod_id, std::string_view handler_id, const Character &attacker,
                const Creature &target, int power, int base_stamina ) override;
        std::optional<TechniquePositionPlan> invoke_technique_position_handler( std::string_view technique_id,
                std::string_view mod_id, std::string_view handler_id, const Character &attacker,
                DomainPoint3 bub_ms, std::string_view phase ) override;
        std::optional<double> invoke_magic_type_number_handler( std::string_view magic_type_id,
                std::string_view phase, std::string_view spell_id, const Creature *caster, double input ) override;
        void invoke_magic_type_failure_handler( std::string_view magic_type_id, std::string_view spell_id,
                                                Character &caster ) override;
        void invoke_spell_impact_handler( std::string_view mod_id, std::string_view handler_id,
                                          const spell &cast_spell, Creature &caster, DomainPoint3 bub_ms ) override;
        std::optional<bool> invoke_spell_condition_handler( std::string_view mod_id, std::string_view spell_id_value,
                std::string_view phase, std::string_view handler_id, const const_dialogue &dlg ) override;
        std::optional<double> invoke_spell_stat_handler( std::string_view mod_id, std::string_view spell_id_value,
                std::string_view stat, std::string_view handler_id, const const_dialogue &dlg ) override;
        std::optional<bool> invoke_widget_condition_handler( std::string_view mod_id, std::string_view widget_id_value,
                std::string_view clause_id, std::string_view handler_id, std::string_view bodypart ) override;
        std::optional<WidgetCustomHandlerResult> invoke_widget_custom_handler( std::string_view mod_id,
                std::string_view widget_id_value, std::string_view handler_id, const Character &subject ) override;

        int platform_version() const noexcept override;
        void load_core_content( const std::filesystem::path &root ) override;
        void load_mod_content_with_data( const ModSource &source,
                const std::set<std::string> &selected_mod_ids ) override;
        void flush_bytecode_cache() override;
        void flush_static_fb_cache() override;
        std::unique_ptr<IOrderedDataSession> create_ordered_data_session(
            const std::string &mod_id, const std::filesystem::path &root,
            const std::set<std::string> &selected_mod_ids,
            ModSourceType type ) override;
        void bind_ordered_mutation_lifecycle(
            mutation_branch &definition, const JsonObject &object,
            std::string_view source ) override;
        bool read_mod_definition( const std::filesystem::path &root,
                                  ModDefinition &result, std::string &error ) override;
        bool prepare_mods( const std::vector<ModSource> &sources, std::string &error,
                           const std::set<std::string> &selected_mod_ids ) override;
        bool apply_prepared_content( std::string &error,
                                     ccb::sim::WorldRuntime *world ) override;
        bool validate_finalized_prepared_content( std::string &error ) override;
        void commit_prepared_mods( ccb::sim::WorldRuntime *world ) override;
        void discard_prepared_mods() override;
        bool validate_mods( const std::vector<ModSource> &sources, std::string &error ) override;
        std::vector<std::string> loaded_mod_ids() const override;
        bool has_primary_mapgen_for( std::string_view terrain_id ) const override;
        bool reload_active_mods( std::string &error ) override;
        bool execute_console( const std::string &mod_id, const std::string &source,
                              std::string &output, std::string &error ) override;
        void on_world_load_started() override;
        void on_world_ready_with_callback(
            ccb::sim::WorldRuntime *world, bool new_game,
            const std::function<void()> &finish_native_load ) override;
        void on_restored_avatar_event( const cata::event &event ) override;
        void before_save() override;
        bool save_persistent_state( ccb::sim::WorldRuntime *world, std::string &error ) override;
        void after_save( bool success, std::string_view error ) override;
        void on_turn() override;
        void dispatch_mapgen_postprocess( mapgendata &data ) override;
        bool dispatch_mapgen_generate( mapgendata &data ) override;
        std::vector<NativeMenuEntry> collect_native_hook_menu_entries(
            std::string_view name, const DomainCallbackArgs &arguments ) override;
        void invoke_damage_type_handler(
            std::string_view damage_id, std::string_view phase,
            Creature *source, Creature *target, std::string_view body_part,
            double total_damage, double damage_taken ) override;
        void invoke_ammo_effect_handler(
            std::string_view ammo_effect_id, Creature *source,
            Creature *target, DomainPoint3 position, int dealt_damage ) override;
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
            std::string_view special_id, DomainPoint3 position, int rotation,
            std::string_view city_name, int city_size, int city_population ) override;
        void invoke_vehicle_part_activation_handler(
            std::string_view part_id, vehicle &subject, vehicle_part &part,
            Character &character ) override;
        std::optional<bool> invoke_trap_trigger_handler(
            std::string_view trap_id, std::string_view mod_id,
            std::string_view handler_id, DomainPoint3 position,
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
            Character &character, DomainPoint3 position ) override;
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
        std::optional<EmissionProfile> invoke_emission_profile_handler(
            std::string_view emission_id, DomainPoint3 position,
            const EmissionProfile &fallback ) override;
        std::optional<bool> invoke_mission_condition_handler(
            std::string_view mod_id, std::string_view mission_type,
            std::string_view phase, std::string_view handler_id,
            const const_dialogue &dialogue ) override;
        std::optional<std::int64_t> invoke_mission_deadline_handler(
            std::string_view mod_id, std::string_view mission_type,
            std::string_view handler_id, const const_dialogue &dialogue ) override;
        std::optional<bool> invoke_mission_place_handler(
            std::string_view mod_id, std::string_view mission_type,
            std::string_view handler_id, DomainPoint3 position ) override;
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
            Creature &caster, DomainPoint3 target ) override;
        bool invoke_ordered_dialogue_predicate(
            std::string_view mod_id, std::string_view handler_id,
            const const_dialogue &dialogue ) override;
        void invoke_ordered_dialogue_action(
            std::string_view mod_id, std::string_view handler_id,
            ::dialogue &dialogue ) override;
        std::string invoke_ordered_dialogue_line(
            std::string_view mod_id, std::string_view handler_id,
            ::dialogue &dialogue ) override;
};

void mount_domain_script_port( ccb::sim::WorldRuntime &rt, IDomainScriptPort *port ) noexcept;
void set_default_domain_script_port( IDomainScriptPort *port ) noexcept;
IDomainScriptPort &default_domain_script_port() noexcept;
IDomainScriptPort &domain_script_port( const ccb::sim::WorldRuntime *rt ) noexcept;
IDomainScriptPort &active_domain_script_port( const ccb::sim::WorldRuntime *rt = nullptr ) noexcept;

} // namespace ccb::sim::scripting

#endif // CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_PORT_H
