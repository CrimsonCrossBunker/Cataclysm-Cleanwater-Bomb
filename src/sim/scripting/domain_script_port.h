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

class Character;
class Creature;
class avatar;
class basecamp;
class computer;
class const_dialogue;
class const_talker;
class item;
class map;
class npc;
class spell;
class vehicle;
struct dialogue;
struct oter_t;
struct talk_topic;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::sim::scripting
{

struct DomainPoint3 {
    int x = 0;
    int y = 0;
    int z = 0;
};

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
class IDomainScriptPort
{
    public:
        virtual ~IDomainScriptPort() = default;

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
            std::string_view handler_id, const avatar &subject ) = 0;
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
        DomainHookResult dispatch_native_dialogue_hook(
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
            const Character &character, const DomainCallbackPoint &position,
            const DomainCallbackPoint &destination ) override;
        std::optional<bool> invoke_computer_access_handler(
            computer &terminal, Character &character ) override;
        bool has_platform_item_use_handler( std::string_view item_id ) const override;
        std::optional<int> invoke_platform_item_use_handler(
            Character *character, item &used_item, map *here,
            DomainPoint3 bub_ms ) override;
        void invoke_item_consumption_handler(
            std::string_view item_id, std::string_view mod_id,
            std::string_view handler_id, Character &character,
            item &consumed_item ) override;
        void invoke_recipe_completion_handler(
            std::string_view recipe_id, std::string_view mod_id,
            std::string_view handler_id, Character &character, int batch ) override;
        void invoke_plant_lifecycle_handlers(
            std::string_view phase, Character &character, map &here,
            DomainPoint3 bub_ms, std::string_view seed_id,
            std::string_view old_stage, std::string_view new_stage,
            int effective_growth_turns, int water,
            const std::map<std::string, std::string> &string_context,
            const std::map<std::string, double> &number_context ) override;
        std::vector<std::string> collect_native_mapgen_factory_usages(
            const std::vector<std::string> &candidates ) override;
        void invoke_overmap_terrain_handler(
            const oter_t &terrain, std::string_view phase,
            DomainPoint3 old_abs_omt, DomainPoint3 new_abs_omt,
            const Character &character ) override;
        std::optional<bool> invoke_overmap_special_condition_handler(
            std::string_view special_id, DomainPoint3 abs_omt, int rotation,
            std::string_view city_name, int city_size, int city_population ) override;
        void invoke_technique_application_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, Character &attacker, Creature &target,
            int repeat_index, int repeat_count, double total_damage,
            std::string_view weapon_id ) override;
        std::optional<GrapplePlan> invoke_technique_grapple_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &attacker,
            const Creature &target, int power, int base_stamina ) override;
        std::optional<TechniquePositionPlan> invoke_technique_position_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &attacker,
            DomainPoint3 bub_ms, std::string_view phase ) override;
        std::optional<double> invoke_magic_type_number_handler(
            std::string_view magic_type_id, std::string_view phase,
            std::string_view spell_id, const Creature *caster, double input ) override;
        void invoke_magic_type_failure_handler(
            std::string_view magic_type_id, std::string_view spell_id,
            Character &caster ) override;
        void invoke_spell_impact_handler(
            std::string_view mod_id, std::string_view handler_id,
            const spell &cast_spell, Creature &caster, DomainPoint3 bub_ms ) override;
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
        std::optional<WidgetCustomHandlerResult> invoke_widget_custom_handler(
            std::string_view mod_id, std::string_view widget_id_value,
            std::string_view handler_id, const avatar &subject ) override;
};

void mount_domain_script_port( ccb::sim::WorldRuntime &rt, IDomainScriptPort *port ) noexcept;
IDomainScriptPort &domain_script_port( const ccb::sim::WorldRuntime *rt ) noexcept;

template<typename Pt>
inline DomainPoint3 to_domain_point3( const Pt &p ) noexcept
{
    return DomainPoint3{ static_cast<int>( p.x() ), static_cast<int>( p.y() ), static_cast<int>( p.z() ) };
}

} // namespace ccb::sim::scripting

#endif // CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_PORT_H
