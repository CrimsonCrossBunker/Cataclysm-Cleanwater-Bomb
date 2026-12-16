#include "scripting/lua_platform/lua_script_hook_adapter.h"

#include <string>
#include <utility>

#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/spell_impact.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "sim/scripting/domain_script_port.h"

namespace cata::lua_platform
{

void LuaDomainScriptPortAdapter::invoke_technique_application_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, Character &attacker, Creature &target,
    const int repeat_index, const int repeat_count, const double total_damage,
    const std::string_view weapon_id )
{
    cata::lua_platform::invoke_technique_application_handler(
        technique_id, mod_id, handler_id, attacker, target,
        repeat_index, repeat_count, total_damage, weapon_id );
}

std::optional<ccb::sim::scripting::GrapplePlan>
LuaDomainScriptPortAdapter::invoke_technique_grapple_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, const Character &attacker,
    const Creature &target, const int power, const int base_stamina )
{
    const std::optional<grapple_plan> res =
        cata::lua_platform::invoke_technique_grapple_handler(
            technique_id, mod_id, handler_id, attacker, target, power, base_stamina );
    if( !res ) {
        return std::nullopt;
    }
    return ccb::sim::scripting::GrapplePlan{
        res->allowed, res->stamina_cost, res->move_cost,
        res->duration_turns, res->damage
    };
}

std::optional<ccb::sim::scripting::TechniquePositionPlan>
LuaDomainScriptPortAdapter::invoke_technique_position_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, const Character &attacker,
    const ccb::sim::scripting::DomainPoint3 bub_ms,
    const std::string_view phase )
{
    const std::optional<technique_position_plan> res =
        cata::lua_platform::invoke_technique_position_handler(
            technique_id, mod_id, handler_id, attacker,
            tripoint_bub_ms( bub_ms.x, bub_ms.y, bub_ms.z ), phase );
    if( !res ) {
        return std::nullopt;
    }
    return ccb::sim::scripting::TechniquePositionPlan{
        res->allowed, res->stamina_cost, res->move_cost, res->bash_power
    };
}

std::optional<double> LuaDomainScriptPortAdapter::invoke_magic_formula_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const std::string_view magic_type_id, const std::string_view phase,
    const std::string_view spell_id, const Creature *const caster,
    const double input )
{
    return cata::lua_platform::invoke_magic_formula_handler(
               mod_id, handler_id, magic_type_id, phase, spell_id, caster, input );
}

std::optional<double> LuaDomainScriptPortAdapter::invoke_magic_type_number_handler(
    const std::string_view magic_type_id, const std::string_view phase,
    const std::string_view spell_id, const Creature *const caster,
    const double input )
{
    return cata::lua_platform::invoke_magic_type_number_handler(
               magic_type_id, phase, spell_id, caster, input );
}

void LuaDomainScriptPortAdapter::invoke_magic_type_failure_handler(
    const std::string_view magic_type_id, const std::string_view spell_id,
    Character &caster )
{
    cata::lua_platform::invoke_magic_type_failure_handler(
        magic_type_id, spell_id, caster );
}

void LuaDomainScriptPortAdapter::invoke_spell_impact_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const spell &cast_spell, Creature &caster,
    const ccb::sim::scripting::DomainPoint3 bub_ms )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::detail::invoke_spell_impact_handler(
        mod_id, handler_id, cast_spell, caster,
        tripoint_bub_ms( bub_ms.x, bub_ms.y, bub_ms.z ) );
#else
    static_cast<void>( mod_id );
    static_cast<void>( handler_id );
    static_cast<void>( cast_spell );
    static_cast<void>( caster );
    static_cast<void>( bub_ms );
#endif
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_spell_condition_handler(
    const std::string_view mod_id, const std::string_view spell_id_value,
    const std::string_view phase, const std::string_view handler_id,
    const const_dialogue &dlg )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::detail::invoke_spell_condition_handler(
               mod_id, spell_id_value, phase, handler_id, dlg );
#else
    static_cast<void>( mod_id );
    static_cast<void>( spell_id_value );
    static_cast<void>( phase );
    static_cast<void>( handler_id );
    static_cast<void>( dlg );
    return std::nullopt;
#endif
}

std::optional<double> LuaDomainScriptPortAdapter::invoke_spell_stat_handler(
    const std::string_view mod_id, const std::string_view spell_id_value,
    const std::string_view stat, const std::string_view handler_id,
    const const_dialogue &dlg )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::detail::invoke_spell_stat_handler(
               mod_id, spell_id_value, stat, handler_id, dlg );
#else
    static_cast<void>( mod_id );
    static_cast<void>( spell_id_value );
    static_cast<void>( stat );
    static_cast<void>( handler_id );
    static_cast<void>( dlg );
    return std::nullopt;
#endif
}

std::optional<bool> LuaDomainScriptPortAdapter::invoke_widget_condition_handler(
    const std::string_view mod_id, const std::string_view widget_id_value,
    const std::string_view clause_id, const std::string_view handler_id,
    const std::string_view bodypart )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::detail::invoke_widget_condition_handler(
               mod_id, widget_id_value, clause_id, handler_id, bodypart );
#else
    static_cast<void>( mod_id );
    static_cast<void>( widget_id_value );
    static_cast<void>( clause_id );
    static_cast<void>( handler_id );
    static_cast<void>( bodypart );
    return std::nullopt;
#endif
}

std::optional<ccb::sim::scripting::WidgetCustomHandlerResult>
LuaDomainScriptPortAdapter::invoke_widget_custom_handler(
    const std::string_view mod_id, const std::string_view widget_id_value,
    const std::string_view handler_id, const Character &subject )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    const std::optional<detail::widget_custom_handler_result> res =
        cata::lua_platform::detail::invoke_widget_custom_handler(
            mod_id, widget_id_value, handler_id, subject );
    if( !res ) {
        return std::nullopt;
    }
    return ccb::sim::scripting::WidgetCustomHandlerResult{
        res->value, res->minimum, res->normal_minimum, res->normal_maximum, res->maximum
    };
#else
    static_cast<void>( mod_id );
    static_cast<void>( widget_id_value );
    static_cast<void>( handler_id );
    static_cast<void>( subject );
    return std::nullopt;
#endif
}

} // namespace cata::lua_platform
