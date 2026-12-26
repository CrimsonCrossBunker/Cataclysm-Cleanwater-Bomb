#include <cassert>
#include <string>
#include <vector>

#include "sim/scripting/domain_script_port.h"
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/world_runtime.h"

namespace
{

class TestDomainScriptPort final : public ccb::sim::scripting::IDomainScriptPort
{
    public:
        bool enabled = true;
        std::vector<std::string> dispatched_hooks;

        bool is_enabled() const noexcept override {
            return enabled;
        }
        void on_world_ready( ccb::sim::WorldRuntime *, bool ) override {}
        void shutdown() override {}
        bool has_native_hook( const std::string_view name ) const override {
            return name == "on_character_try_move";
        }
        bool dispatch_native_hook( const std::string_view name,
                                   const ccb::sim::scripting::DomainCallbackArgs & ) override {
            dispatched_hooks.emplace_back( name );
            return false;
        }
        bool dispatch_avatar_fatal( Character &, const Creature * ) override {
            return true;
        }
        bool dispatch_npc_fatal( Character &, const Creature * ) override {
            return true;
        }
        void notify_avatar_death( const Character & ) override {}
        void dispatch_native_monster_spawn( const Creature &, std::string_view ) override {}
        void dispatch_native_npc_spawn( const Character &, std::string_view ) override {}
        void invoke_monster_death_handler(
            std::string_view, std::string_view, std::string_view,
            Creature &, Creature *, ccb::sim::scripting::DomainPoint3 ) override {}
        std::optional<bool> invoke_npc_death_handler(
            std::string_view, std::string_view, std::string_view,
            npc &, Creature *, ccb::sim::scripting::DomainPoint3 ) override {
            return std::nullopt;
        }
        void retire_npc_handle_identity( npc & ) override {}
        void retire_item_handle_identity( item & ) override {}
        void register_camp_handle_identity( basecamp & ) override {}
        void retire_camp_handle_identity( const basecamp & ) override {}
        void runtime_process_character_recurring( Character & ) override {}
        void process_character_turn_tasks( Character & ) override {}
        void clear_character_turn_tasks( Character & ) override {}
        void notify_character_ready( Character &, bool ) override {}
        void notify_character_conditions_changed( Character & ) override {}
        void invoke_character_start_handler(
            std::string_view, std::string_view, std::string_view,
            std::string_view, Character & ) override {}
        void begin_dialogue_session( ::dialogue & ) override {}
        void end_dialogue_session( ::dialogue & ) noexcept override {}
        void clear_dialogue_response_callbacks( ::dialogue & ) override {}
        ccb::sim::scripting::DomainHookResult dispatch_native_dialogue_hook(
            std::string_view, const const_talker &, const const_talker &,
            std::string_view, std::optional<std::string_view>, bool,
            std::optional<std::string_view> ) override {
            return {};
        }
        std::optional<std::string> dialogue_dynamic_line(
            ::dialogue &, const talk_topic & ) override {
            return std::nullopt;
        }
        void apply_lua_dialogue_speaker_effects( ::dialogue &, const talk_topic & ) override {}
        bool gen_lua_dialogue_responses( ::dialogue &, const talk_topic & ) override {
            return false;
        }
        void extend_lua_dialogue_responses( ::dialogue &, const talk_topic & ) override {}
        void apply_lua_dialogue_response(
            ::dialogue &, std::uint64_t, const talk_topic &, bool, talk_topic & ) override {}
        bool begin_native_npc_interaction( const Character &, const Character & ) override {
            return true;
        }
        bool allow_native_monster_interaction( const Character &, const Creature & ) override {
            return true;
        }
        bool allow_native_elevator_use(
            const Character &, const ccb::sim::scripting::DomainCallbackPoint &,
            const ccb::sim::scripting::DomainCallbackPoint & ) override {
            return true;
        }
        std::optional<bool> invoke_computer_access_handler( computer &, Character & ) override {
            return std::nullopt;
        }
        bool has_platform_item_use_handler( std::string_view ) const override {
            return false;
        }
        std::optional<int> invoke_platform_item_use_handler(
            Character *, item &, map *, ccb::sim::scripting::DomainPoint3 ) override {
            return std::nullopt;
        }
        void invoke_item_consumption_handler(
            std::string_view, std::string_view, std::string_view,
            Character &, item & ) override {}
        void invoke_recipe_completion_handler(
            std::string_view, std::string_view, std::string_view,
            Character &, int ) override {}
        void invoke_plant_lifecycle_handlers(
            std::string_view, Character &, map &, ccb::sim::scripting::DomainPoint3,
            std::string_view, std::string_view, std::string_view,
            int, int, const std::map<std::string, std::string> &,
            const std::map<std::string, double> & ) override {}
        std::vector<std::string> collect_native_mapgen_factory_usages(
            const std::vector<std::string> &candidates ) override {
            return candidates;
        }
        void invoke_overmap_terrain_handler(
            const oter_t &, std::string_view, ccb::sim::scripting::DomainPoint3,
            ccb::sim::scripting::DomainPoint3, const Character & ) override {}
        bool has_overmap_special_handlers() const override {
            return false;
        }
        std::optional<bool> invoke_overmap_special_condition_handler(
            std::string_view, ccb::sim::scripting::DomainPoint3, int,
            std::string_view, int, int ) override {
            return std::nullopt;
        }
        void invoke_technique_application_handler(
            std::string_view, std::string_view, std::string_view,
            Character &, Creature &, int, int, double, std::string_view ) override {}
        std::optional<ccb::sim::scripting::GrapplePlan> invoke_technique_grapple_handler(
            std::string_view, std::string_view, std::string_view,
            const Character &, const Creature &, int, int ) override {
            return std::nullopt;
        }
        std::optional<ccb::sim::scripting::TechniquePositionPlan> invoke_technique_position_handler(
            std::string_view, std::string_view, std::string_view,
            const Character &, ccb::sim::scripting::DomainPoint3, std::string_view ) override {
            return std::nullopt;
        }
        std::optional<double> invoke_magic_formula_handler(
            std::string_view, std::string_view, std::string_view,
            std::string_view, std::string_view, const Creature *, double ) override {
            return std::nullopt;
        }
        std::optional<double> invoke_magic_type_number_handler(
            std::string_view, std::string_view, std::string_view,
            const Creature *, double ) override {
            return std::nullopt;
        }
        void invoke_magic_type_failure_handler(
            std::string_view, std::string_view, Character & ) override {}
        void invoke_spell_impact_handler(
            std::string_view, std::string_view, const spell &, Creature &,
            ccb::sim::scripting::DomainPoint3 ) override {}
        std::optional<bool> invoke_spell_condition_handler(
            std::string_view, std::string_view, std::string_view,
            std::string_view, const const_dialogue & ) override {
            return std::nullopt;
        }
        std::optional<double> invoke_spell_stat_handler(
            std::string_view, std::string_view, std::string_view,
            std::string_view, const const_dialogue & ) override {
            return std::nullopt;
        }
        std::optional<bool> invoke_widget_condition_handler(
            std::string_view, std::string_view, std::string_view,
            std::string_view, std::string_view ) override {
            return std::nullopt;
        }
        std::optional<ccb::sim::scripting::WidgetCustomHandlerResult> invoke_widget_custom_handler(
            std::string_view, std::string_view, std::string_view, const Character & ) override {
            return std::nullopt;
        }
};

} // namespace

int main()
{
    using namespace ccb::sim::scripting;

    ccb::sim::ContentDatabase content_db;
    ccb::sim::SimConfig sim_cfg;
    ccb::sim::WorldRuntime rt = ccb::sim::WorldRuntime::create_standalone( content_db, sim_cfg );

    // Default null port works with zero Lua linked.
    assert( !domain_script_port( &rt ).is_enabled() );
    assert( !domain_script_port( &rt ).has_native_hook( "on_character_try_move" ) );
    assert( domain_script_port( &rt ).dispatch_native_hook( "on_character_try_move", {
        { "id", DomainCallbackId{ "effect", "test" } },
        { "pt", DomainCallbackPoint{ "bub_ms", 1, 2, 0 } },
        { "n", std::int64_t{ 42 } }
    } ) );
    assert( domain_script_port( &rt ).collect_native_mapgen_factory_usages( { "a", "b" } ).empty() );

    // Mounting a custom L2 adapter intercepts calls cleanly.
    TestDomainScriptPort custom;
    mount_domain_script_port( rt, &custom );
    assert( domain_script_port( &rt ).is_enabled() );
    assert( domain_script_port( &rt ).has_native_hook( "on_character_try_move" ) );
    assert( !domain_script_port( &rt ).dispatch_native_hook( "on_character_try_move", {} ) );
    assert( custom.dispatched_hooks.size() == 1 );
    assert( custom.dispatched_hooks.front() == "on_character_try_move" );
    assert( domain_script_port( &rt ).collect_native_mapgen_factory_usages( { "x" } ).size() == 1 );

    // Unmounting reverts to the null port.
    mount_domain_script_port( rt, nullptr );
    assert( !domain_script_port( &rt ).is_enabled() );
    return 0;
}
