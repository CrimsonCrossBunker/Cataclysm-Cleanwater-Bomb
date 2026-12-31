#include "sim/scripting/domain_script_port.h"

#include <atomic>

#include "sim/world/world_runtime.h"

namespace ccb::sim::scripting
{

namespace
{
NullDomainScriptPort g_null_domain_script_port;
std::atomic<IDomainScriptPort *> g_default_port_slot{ nullptr };

NullDomainScriptPort &null_domain_script_port() noexcept
{
    return g_null_domain_script_port;
}

std::atomic<IDomainScriptPort *> &default_port_slot() noexcept
{
    return g_default_port_slot;
}
} // namespace

bool NullDomainScriptPort::is_enabled() const noexcept
{
    return false;
}

void NullDomainScriptPort::on_world_ready( ccb::sim::WorldRuntime *, bool ) {}

void NullDomainScriptPort::shutdown() {}

bool NullDomainScriptPort::has_native_hook( std::string_view ) const
{
    return false;
}

bool NullDomainScriptPort::dispatch_native_hook( std::string_view,
        const DomainCallbackArgs & )
{
    return true;
}

bool NullDomainScriptPort::dispatch_avatar_fatal( Character &, const Creature * )
{
    return true;
}

bool NullDomainScriptPort::dispatch_npc_fatal( Character &, const Creature * )
{
    return true;
}

void NullDomainScriptPort::notify_avatar_death( const Character & ) {}

void NullDomainScriptPort::dispatch_native_monster_spawn( const Creature &,
        std::string_view ) {}

void NullDomainScriptPort::dispatch_native_npc_spawn( const Character &,
        std::string_view ) {}

void NullDomainScriptPort::invoke_monster_death_handler(
    std::string_view, std::string_view, std::string_view,
    Creature &, Creature *, DomainPoint3 ) {}

std::optional<bool> NullDomainScriptPort::invoke_npc_death_handler(
    std::string_view, std::string_view, std::string_view,
    npc &, Creature *, DomainPoint3 )
{
    return std::nullopt;
}

void NullDomainScriptPort::retire_item_handle_identity( item & ) {}

void NullDomainScriptPort::retire_npc_handle_identity( npc & ) {}

void NullDomainScriptPort::register_camp_handle_identity( basecamp & ) {}

void NullDomainScriptPort::retire_camp_handle_identity( const basecamp & ) {}

void NullDomainScriptPort::runtime_process_character_recurring( Character & ) {}

void NullDomainScriptPort::process_character_turn_tasks( Character & ) {}

void NullDomainScriptPort::clear_character_turn_tasks( Character & ) {}

void NullDomainScriptPort::notify_character_ready( Character &, bool ) {}

void NullDomainScriptPort::notify_character_conditions_changed( Character & ) {}

void NullDomainScriptPort::invoke_character_start_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, Character & ) {}

void NullDomainScriptPort::begin_dialogue_session( ::dialogue & ) {}

void NullDomainScriptPort::end_dialogue_session( ::dialogue & ) noexcept {}

void NullDomainScriptPort::clear_dialogue_response_callbacks( ::dialogue & ) {}

DomainHookResult NullDomainScriptPort::dispatch_native_dialogue_hook(
    std::string_view, const const_talker &, const const_talker &,
    std::string_view, std::optional<std::string_view>, bool,
    std::optional<std::string_view> )
{
    return DomainHookResult{};
}

std::optional<std::string> NullDomainScriptPort::dialogue_dynamic_line(
    ::dialogue &, const talk_topic & )
{
    return std::nullopt;
}

void NullDomainScriptPort::apply_lua_dialogue_speaker_effects(
    ::dialogue &, const talk_topic & ) {}

bool NullDomainScriptPort::gen_lua_dialogue_responses(
    ::dialogue &, const talk_topic & )
{
    return false;
}

void NullDomainScriptPort::extend_lua_dialogue_responses(
    ::dialogue &, const talk_topic & ) {}

void NullDomainScriptPort::apply_lua_dialogue_response(
    ::dialogue &, std::uint64_t, const talk_topic &, bool, talk_topic & ) {}

bool NullDomainScriptPort::begin_native_npc_interaction(
    const Character &, const Character & )
{
    return true;
}

bool NullDomainScriptPort::allow_native_monster_interaction(
    const Character &, const Creature & )
{
    return true;
}

bool NullDomainScriptPort::allow_native_elevator_use(
    const Character &, const DomainCallbackPoint &, const DomainCallbackPoint & )
{
    return true;
}

std::optional<bool> NullDomainScriptPort::invoke_computer_access_handler(
    computer &, Character & )
{
    return std::nullopt;
}

bool NullDomainScriptPort::has_platform_item_use_handler( std::string_view ) const
{
    return false;
}

std::optional<int> NullDomainScriptPort::invoke_platform_item_use_handler(
    Character *, item &, map *, DomainPoint3 )
{
    return std::nullopt;
}

void NullDomainScriptPort::invoke_item_consumption_handler(
    std::string_view, std::string_view, std::string_view,
    Character &, item & ) {}

void NullDomainScriptPort::invoke_recipe_completion_handler(
    std::string_view, std::string_view, std::string_view,
    Character &, int ) {}

void NullDomainScriptPort::invoke_plant_lifecycle_handlers(
    std::string_view, Character &, map &, DomainPoint3,
    std::string_view, std::string_view, std::string_view,
    int, int, const std::map<std::string, std::string> &,
    const std::map<std::string, double> & ) {}

std::vector<std::string> NullDomainScriptPort::collect_native_mapgen_factory_usages(
    const std::vector<std::string> & )
{
    return {};
}

void NullDomainScriptPort::invoke_overmap_terrain_handler(
    const oter_t &, std::string_view, DomainPoint3, DomainPoint3,
    const Character & ) {}

bool NullDomainScriptPort::has_overmap_special_handlers() const
{
    return false;
}

std::optional<bool> NullDomainScriptPort::invoke_overmap_special_condition_handler(
    std::string_view, DomainPoint3, int, std::string_view, int, int )
{
    return std::nullopt;
}

void NullDomainScriptPort::invoke_technique_application_handler(
    std::string_view, std::string_view, std::string_view,
    Character &, Creature &, int, int, double, std::string_view ) {}

std::optional<GrapplePlan> NullDomainScriptPort::invoke_technique_grapple_handler(
    std::string_view, std::string_view, std::string_view,
    const Character &, const Creature &, int, int )
{
    return std::nullopt;
}

std::optional<TechniquePositionPlan> NullDomainScriptPort::invoke_technique_position_handler(
    std::string_view, std::string_view, std::string_view,
    const Character &, DomainPoint3, std::string_view )
{
    return std::nullopt;
}

std::optional<double> NullDomainScriptPort::invoke_magic_formula_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, std::string_view, const Creature *, double )
{
    return std::nullopt;
}

std::optional<double> NullDomainScriptPort::invoke_magic_type_number_handler(
    std::string_view, std::string_view, std::string_view,
    const Creature *, double )
{
    return std::nullopt;
}

void NullDomainScriptPort::invoke_magic_type_failure_handler(
    std::string_view, std::string_view, Character & ) {}

void NullDomainScriptPort::invoke_spell_impact_handler(
    std::string_view, std::string_view, const spell &, Creature &, DomainPoint3 ) {}

std::optional<bool> NullDomainScriptPort::invoke_spell_condition_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<double> NullDomainScriptPort::invoke_spell_stat_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<bool> NullDomainScriptPort::invoke_widget_condition_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, std::string_view )
{
    return std::nullopt;
}

std::optional<WidgetCustomHandlerResult> NullDomainScriptPort::invoke_widget_custom_handler(
    std::string_view, std::string_view, std::string_view, const Character & )
{
    return std::nullopt;
}

bool IDomainScriptPortExt::reset_active_mods_for_world_setup(
    ccb::sim::WorldRuntime *, std::string &error )
{
    error.clear();
    return true;
}

bool NullDomainScriptPort::reset_active_mods_for_world_setup(
    ccb::sim::WorldRuntime *const world, std::string &error )
{
    return IDomainScriptPortExt::reset_active_mods_for_world_setup( world, error );
}

void mount_domain_script_port( ccb::sim::WorldRuntime &rt, IDomainScriptPort *const port ) noexcept
{
    rt.set_domain_script_port( port );
}

void set_default_domain_script_port( IDomainScriptPort *const port ) noexcept
{
    default_port_slot().store( port, std::memory_order_release );
}

IDomainScriptPort &default_domain_script_port() noexcept
{
    IDomainScriptPort *const port = default_port_slot().load( std::memory_order_acquire );
    return port != nullptr ? *port : null_domain_script_port();
}

IDomainScriptPort &domain_script_port( const ccb::sim::WorldRuntime *const rt ) noexcept
{
    if( rt != nullptr ) {
        IDomainScriptPort *const port = rt->domain_script_port();
        return port != nullptr ? *port : null_domain_script_port();
    }
    return default_domain_script_port();
}

IDomainScriptPort &active_domain_script_port( const ccb::sim::WorldRuntime *const rt ) noexcept
{
    IDomainScriptPort *const port = rt != nullptr ? rt->domain_script_port() : nullptr;
    return port != nullptr ? *port : default_domain_script_port();
}

} // namespace ccb::sim::scripting
