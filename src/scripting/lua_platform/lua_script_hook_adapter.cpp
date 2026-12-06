#include "scripting/lua_platform/lua_script_hook_adapter.h"

#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "coordinates.h"
#include "dialogue.h"
#include "lua_platform_content.h"
#include "lua_platform_handle.h"
#include "lua_platform_hooks.h"
#include "lua_platform_loader.h"
#include "lua_platform_runtime.h"
#include "lua_platform_runtime_internal.h"
#include "options.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "spell_impact.h"

namespace cata::lua_platform
{

namespace
{

native_callback_id to_native_id( const ccb::protocol::entity_ref &ref )
{
    std::string kind_name = "unknown";
    switch( ref.kind() ) {
        case ccb::protocol::entity_kind::none:
            kind_name = "none";
            break;
        case ccb::protocol::entity_kind::character:
            kind_name = "character";
            break;
        case ccb::protocol::entity_kind::monster:
            kind_name = "monster";
            break;
        case ccb::protocol::entity_kind::vehicle:
            kind_name = "vehicle";
            break;
        case ccb::protocol::entity_kind::item_stack:
            kind_name = "item";
            break;
        case ccb::protocol::entity_kind::terrain:
            kind_name = "terrain";
            break;
        case ccb::protocol::entity_kind::furniture:
            kind_name = "furniture";
            break;
        case ccb::protocol::entity_kind::field:
            kind_name = "field";
            break;
        case ccb::protocol::entity_kind::trap:
            kind_name = "trap";
            break;
    }
    return native_callback_id{ std::move( kind_name ), std::to_string( ref.raw_id() ) };
}

native_callback_arguments to_native_arguments( const ccb::sim::HookArgs &args )
{
    native_callback_arguments out;
    out.reserve( args.entries.size() );
    for( const auto &entry : args.entries ) {
        native_callback_value converted = std::visit( []( const auto & val ) -> native_callback_value {
            using T = std::decay_t<decltype( val )>;
            if constexpr( std::is_same_v<T, ccb::protocol::entity_ref> ) {
                return native_callback_value( to_native_id( val ) );
            } else if constexpr( std::is_same_v<T, ccb::protocol::world_coord> ) {
                return native_callback_value( native_callback_point{
                    "abs_ms",
                    tripoint_rel_ms( val.x, val.y, val.z )
                } );
            } else {
                return native_callback_value( val );
            }
        }, entry.second );
        out.push_back( native_callback_argument{ entry.first, std::move( converted ) } );
    }
    return out;
}

native_callback_arguments to_native_domain_arguments(
    const ccb::sim::scripting::DomainCallbackArgs &args )
{
    native_callback_arguments out;
    out.reserve( args.size() );
    for( const ccb::sim::scripting::DomainCallbackArg &entry : args ) {
        native_callback_value converted = std::visit( []( const auto & val ) -> native_callback_value {
            using T = std::decay_t<decltype( val )>;
            if constexpr( std::is_same_v<T, std::monostate> ) {
                return native_callback_value( static_cast<const Creature *>( nullptr ) );
            } else if constexpr( std::is_same_v<T, ccb::sim::scripting::DomainCallbackPoint> ) {
                return native_callback_value( native_callback_point{
                    val.coordinate_space,
                    tripoint_rel_ms( val.x, val.y, val.z )
                } );
            } else if constexpr( std::is_same_v<T, ccb::sim::scripting::DomainCallbackId> ) {
                return native_callback_value( native_callback_id{ val.kind, val.value } );
            } else {
                return native_callback_value( val );
            }
        }, entry.value.storage() );
        out.push_back( native_callback_argument{ entry.name, std::move( converted ) } );
    }
    return out;
}

ccb::sim::HookResult invoke_via_platform( const std::string_view hook_id,
        const ccb::sim::HookArgs &args )
{
    const native_hook_result res = dispatch_native_hook_result(
                                       hook_id, to_native_arguments( args ) );
    ccb::sim::HookResult out;
    out.allowed = res.allowed;
    out.results = res.results;
    return out;
}

class LuaDomainScriptPortAdapter final : public ccb::sim::scripting::IDomainScriptPort
{
    public:
        bool is_enabled() const noexcept override {
            return cata::lua_platform::is_enabled();
        }
        void on_world_ready( ccb::sim::WorldRuntime *const world, const bool new_game ) override {
            if constexpr( cata::lua_platform::is_enabled() ) {
                cata::lua_platform::on_world_ready( new_game, world );
            }
        }
        void shutdown() override {
            cata::lua_platform::shutdown();
        }
        bool has_native_hook( const std::string_view name ) const override {
            return cata::lua_platform::has_native_hook( name );
        }
        bool dispatch_native_hook( const std::string_view name,
                                   const ccb::sim::scripting::DomainCallbackArgs &args ) override {
            return cata::lua_platform::dispatch_native_hook(
                       name, to_native_domain_arguments( args ) );
        }
        bool dispatch_avatar_fatal( Character &character, const Creature *const killer ) override {
            return cata::lua_platform::dispatch_avatar_fatal( character, killer );
        }
        bool dispatch_npc_fatal( Character &character, const Creature *const killer ) override {
            return cata::lua_platform::dispatch_npc_fatal( character, killer );
        }
        void notify_avatar_death( const Character &actor ) override {
            cata::lua_platform::notify_avatar_death( actor );
        }
        void dispatch_native_monster_spawn( const Creature &monster,
                                            const std::string_view source ) override {
            cata::lua_platform::dispatch_native_monster_spawn( monster, source );
        }
        void dispatch_native_npc_spawn( const Character &npc_actor,
                                        const std::string_view source ) override {
            cata::lua_platform::dispatch_native_npc_spawn( npc_actor, source );
        }
        void invoke_monster_death_handler(
            const std::string_view monster_type_id, const std::string_view mod_id,
            const std::string_view handler_id, Creature &monster, Creature *const killer,
            const ccb::sim::scripting::DomainPoint3 abs_ms ) override {
            cata::lua_platform::invoke_monster_death_handler(
                monster_type_id, mod_id, handler_id, monster, killer,
                tripoint_abs_ms( abs_ms.x, abs_ms.y, abs_ms.z ) );
        }
        std::optional<bool> invoke_npc_death_handler(
            const std::string_view npc_template_id, const std::string_view mod_id,
            const std::string_view handler_id, npc &subject, Creature *const killer,
            const ccb::sim::scripting::DomainPoint3 abs_ms ) override {
            return cata::lua_platform::invoke_npc_death_handler(
                       npc_template_id, mod_id, handler_id, subject, killer,
                       tripoint_abs_ms( abs_ms.x, abs_ms.y, abs_ms.z ) );
        }
        void retire_npc_handle_identity( npc &value ) override {
            cata::lua_platform::retire_npc_handle_identity( value );
        }
        void register_camp_handle_identity( basecamp &value ) override {
            cata::lua_platform::register_camp_handle_identity( value );
        }
        void retire_camp_handle_identity( const basecamp &value ) override {
            cata::lua_platform::retire_camp_handle_identity( value );
        }
        void runtime_process_character_recurring( Character &character ) override {
            cata::lua_platform::runtime_process_character_recurring( character );
        }
        void process_character_turn_tasks( Character &actor ) override {
            cata::lua_platform::process_character_turn_tasks( actor );
        }
        void clear_character_turn_tasks( Character &actor ) override {
            cata::lua_platform::clear_character_turn_tasks( actor );
        }
        void notify_character_ready( Character &actor, const bool new_character ) override {
            cata::lua_platform::notify_character_ready( actor, new_character );
        }
        void notify_character_conditions_changed( Character &actor ) override {
            cata::lua_platform::notify_character_conditions_changed( actor );
        }
        void invoke_character_start_handler(
            const std::string_view kind, const std::string_view definition_id,
            const std::string_view mod_id, const std::string_view handler_id,
            Character &character ) override {
            cata::lua_platform::invoke_character_start_handler(
                kind, definition_id, mod_id, handler_id, character );
        }
        void begin_dialogue_session( ::dialogue &d ) override {
            cata::lua_platform::begin_dialogue_session( d );
        }
        void end_dialogue_session( ::dialogue &d ) noexcept override {
            cata::lua_platform::end_dialogue_session( d );
        }
        void clear_dialogue_response_callbacks( ::dialogue &d ) override {
            cata::lua_platform::clear_dialogue_response_callbacks( d );
        }
        ccb::sim::scripting::DomainHookResult dispatch_native_dialogue_hook(
            const std::string_view name, const const_talker &speaker,
            const const_talker &interlocutor, const std::string_view topic,
            const std::optional<std::string_view> option, const bool by_radio,
            const std::optional<std::string_view> reason ) override {
            const native_hook_result res = cata::lua_platform::dispatch_native_dialogue_hook(
                                               name, speaker, interlocutor, topic, option,
                                               by_radio, reason );
            ccb::sim::scripting::DomainHookResult out;
            out.allowed = res.allowed;
            out.handled = res.handled;
            out.text = res.text;
            out.result = res.result;
            out.results = res.results;
            return out;
        }
        std::optional<std::string> dialogue_dynamic_line(
            ::dialogue &d, const talk_topic &topic ) override {
            return cata::lua_platform::dialogue_dynamic_line( d, topic );
        }
        void apply_lua_dialogue_speaker_effects(
            ::dialogue &d, const talk_topic &topic ) override {
            cata::lua_platform::apply_lua_dialogue_speaker_effects( d, topic );
        }
        bool gen_lua_dialogue_responses(
            ::dialogue &d, const talk_topic &topic ) override {
            return cata::lua_platform::gen_lua_dialogue_responses( d, topic );
        }
        void extend_lua_dialogue_responses(
            ::dialogue &d, const talk_topic &topic ) override {
            cata::lua_platform::extend_lua_dialogue_responses( d, topic );
        }
        void apply_lua_dialogue_response(
            ::dialogue &d, const std::uint64_t response_id, const talk_topic &fallback,
            const bool trial_success, talk_topic &out_topic ) override {
            out_topic = cata::lua_platform::apply_lua_dialogue_response(
                            d, response_id, fallback, trial_success );
        }
        bool begin_native_npc_interaction(
            const Character &avatar_actor, const Character &npc_actor ) override {
            return cata::lua_platform::begin_native_npc_interaction( avatar_actor, npc_actor );
        }
        bool allow_native_monster_interaction(
            const Character &avatar_actor, const Creature &monster ) override {
            return cata::lua_platform::allow_native_monster_interaction( avatar_actor, monster );
        }
        bool allow_native_elevator_use(
            const Character &character,
            const ccb::sim::scripting::DomainCallbackPoint &position,
            const ccb::sim::scripting::DomainCallbackPoint &destination ) override {
            const native_callback_point native_pos{
                position.coordinate_space, tripoint_rel_ms( position.x, position.y, position.z )
            };
            const native_callback_point native_dest{
                destination.coordinate_space,
                tripoint_rel_ms( destination.x, destination.y, destination.z )
            };
            return cata::lua_platform::allow_native_elevator_use(
                       character, native_pos, native_dest );
        }
        std::optional<bool> invoke_computer_access_handler(
            computer &terminal, Character &character ) override {
            return cata::lua_platform::invoke_computer_access_handler( terminal, character );
        }
        bool has_platform_item_use_handler( const std::string_view item_id ) const override {
            return cata::lua_platform::has_platform_item_use_handler( item_id );
        }
        std::optional<int> invoke_platform_item_use_handler(
            Character *const character, item &used_item, map *const here,
            const ccb::sim::scripting::DomainPoint3 bub_ms ) override {
            return cata::lua_platform::invoke_platform_item_use_handler(
                       character, used_item, here,
                       tripoint_bub_ms( bub_ms.x, bub_ms.y, bub_ms.z ) );
        }
        void invoke_item_consumption_handler(
            const std::string_view item_id, const std::string_view mod_id,
            const std::string_view handler_id, Character &character,
            item &consumed_item ) override {
            cata::lua_platform::invoke_item_consumption_handler(
                item_id, mod_id, handler_id, character, consumed_item );
        }
        void invoke_recipe_completion_handler(
            const std::string_view recipe_id, const std::string_view mod_id,
            const std::string_view handler_id, Character &character, const int batch ) override {
            cata::lua_platform::invoke_recipe_completion_handler(
                recipe_id, mod_id, handler_id, character, batch );
        }
        void invoke_plant_lifecycle_handlers(
            const std::string_view phase, Character &character, map &here,
            const ccb::sim::scripting::DomainPoint3 bub_ms, const std::string_view seed_id,
            const std::string_view old_stage, const std::string_view new_stage,
            const int effective_growth_turns, const int water,
            const std::map<std::string, std::string> &string_context,
            const std::map<std::string, double> &number_context ) override {
            cata::lua_platform::invoke_plant_lifecycle_handlers(
                phase, character, here, tripoint_bub_ms( bub_ms.x, bub_ms.y, bub_ms.z ),
                seed_id, old_stage, new_stage, effective_growth_turns, water,
                string_context, number_context );
        }
        std::vector<std::string> collect_native_mapgen_factory_usages(
            const std::vector<std::string> &candidates ) override {
            return cata::lua_platform::collect_native_mapgen_factory_usages( candidates );
        }
        void invoke_overmap_terrain_handler(
            const oter_t &terrain, const std::string_view phase,
            const ccb::sim::scripting::DomainPoint3 old_abs_omt,
            const ccb::sim::scripting::DomainPoint3 new_abs_omt,
            const Character &character ) override {
            cata::lua_platform::invoke_overmap_terrain_handler(
                terrain, phase,
                tripoint_abs_omt( old_abs_omt.x, old_abs_omt.y, old_abs_omt.z ),
                tripoint_abs_omt( new_abs_omt.x, new_abs_omt.y, new_abs_omt.z ),
                character );
        }
        std::optional<bool> invoke_overmap_special_condition_handler(
            const std::string_view special_id,
            const ccb::sim::scripting::DomainPoint3 abs_omt, const int rotation,
            const std::string_view city_name, const int city_size,
            const int city_population ) override {
            return cata::lua_platform::invoke_overmap_special_condition_handler(
                       special_id, tripoint_abs_omt( abs_omt.x, abs_omt.y, abs_omt.z ),
                       rotation, city_name, city_size, city_population );
        }
        void invoke_technique_application_handler(
            const std::string_view technique_id, const std::string_view mod_id,
            const std::string_view handler_id, Character &attacker, Creature &target,
            const int repeat_index, const int repeat_count, const double total_damage,
            const std::string_view weapon_id ) override {
            cata::lua_platform::invoke_technique_application_handler(
                technique_id, mod_id, handler_id, attacker, target,
                repeat_index, repeat_count, total_damage, weapon_id );
        }
        std::optional<ccb::sim::scripting::GrapplePlan> invoke_technique_grapple_handler(
            const std::string_view technique_id, const std::string_view mod_id,
            const std::string_view handler_id, const Character &attacker,
            const Creature &target, const int power, const int base_stamina ) override {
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
        std::optional<ccb::sim::scripting::TechniquePositionPlan> invoke_technique_position_handler(
            const std::string_view technique_id, const std::string_view mod_id,
            const std::string_view handler_id, const Character &attacker,
            const ccb::sim::scripting::DomainPoint3 bub_ms,
            const std::string_view phase ) override {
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
        std::optional<double> invoke_magic_type_number_handler(
            const std::string_view magic_type_id, const std::string_view phase,
            const std::string_view spell_id, const Creature *const caster,
            const double input ) override {
            return cata::lua_platform::invoke_magic_type_number_handler(
                       magic_type_id, phase, spell_id, caster, input );
        }
        void invoke_magic_type_failure_handler(
            const std::string_view magic_type_id, const std::string_view spell_id,
            Character &caster ) override {
            cata::lua_platform::invoke_magic_type_failure_handler(
                magic_type_id, spell_id, caster );
        }
        void invoke_spell_impact_handler(
            const std::string_view mod_id, const std::string_view handler_id,
            const spell &cast_spell, Creature &caster,
            const ccb::sim::scripting::DomainPoint3 bub_ms ) override {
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
        std::optional<bool> invoke_spell_condition_handler(
            const std::string_view mod_id, const std::string_view spell_id_value,
            const std::string_view phase, const std::string_view handler_id,
            const const_dialogue &dlg ) override {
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
        std::optional<double> invoke_spell_stat_handler(
            const std::string_view mod_id, const std::string_view spell_id_value,
            const std::string_view stat, const std::string_view handler_id,
            const const_dialogue &dlg ) override {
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
        std::optional<bool> invoke_widget_condition_handler(
            const std::string_view mod_id, const std::string_view widget_id_value,
            const std::string_view clause_id, const std::string_view handler_id,
            const std::string_view bodypart ) override {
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
        std::optional<ccb::sim::scripting::WidgetCustomHandlerResult> invoke_widget_custom_handler(
            const std::string_view mod_id, const std::string_view widget_id_value,
            const std::string_view handler_id, const Character &subject ) override {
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
};

LuaDomainScriptPortAdapter &shared_lua_domain_script_port() noexcept
{
    static LuaDomainScriptPortAdapter adapter;
    return adapter;
}

} // namespace

namespace detail
{

namespace
{

ccb::domains::registries::PlatformMigrationData to_domain_migration(
    const platform_migration_data &value )
{
    return ccb::domains::registries::PlatformMigrationData{
        value.kind, value.from_id, value.to_id, value.registered
    };
}

ccb::domains::registries::PlatformBlacklistData to_domain_blacklist(
    const platform_blacklist_data &value )
{
    return ccb::domains::registries::PlatformBlacklistData{
        value.kind, value.whitelist, value.entries, value.registered,
        value.exclusive, value.categories, value.species
    };
}

ccb::domains::registries::OptionSliderNativeDefinition to_domain_option_slider(
    const option_slider_native_definition &definition )
{
    ccb::domains::registries::OptionSliderNativeDefinition out;
    out.id = definition.id;
    out.name = definition.name;
    out.context = definition.context;
    out.default_level = definition.default_level;
    out.registered = definition.registered;
    out.levels.reserve( definition.levels.size() );
    for( const option_slider_native_level &lvl : definition.levels ) {
        ccb::domains::registries::OptionSliderNativeLevel dst_lvl;
        dst_lvl.level = lvl.level;
        dst_lvl.name = lvl.name;
        dst_lvl.description = lvl.description;
        dst_lvl.options.reserve( lvl.options.size() );
        for( const option_slider_native_option &opt : lvl.options ) {
            dst_lvl.options.push_back( ccb::domains::registries::OptionSliderNativeOption{
                opt.option, opt.type, opt.value
            } );
        }
        out.levels.push_back( std::move( dst_lvl ) );
    }
    return out;
}

} // namespace

generic_factory<bodygraph> &bodygraph_registry()
{
    return ccb::domains::registries::bodygraph_registry();
}

generic_factory<bionic_data> &bionic_registry()
{
    return ccb::domains::registries::bionic_registry();
}

void refresh_bionic_registry_cache()
{
    ccb::domains::registries::refresh_bionic_registry_cache();
}

void insert_platform_bionic_migration( const platform_migration_data &value )
{
    ccb::domains::registries::insert_platform_bionic_migration( to_domain_migration( value ) );
}

void erase_platform_bionic_migration( const platform_migration_data &value )
{
    ccb::domains::registries::erase_platform_bionic_migration( to_domain_migration( value ) );
}

generic_factory<construction> &construction_registry()
{
    return ccb::domains::registries::construction_registry();
}

generic_factory<crafting_category> &crafting_category_registry()
{
    return ccb::domains::registries::crafting_category_registry();
}

generic_factory<end_screen> &end_screen_registry()
{
    return ccb::domains::registries::end_screen_registry();
}

generic_factory<spell_type> &spell_registry()
{
    return ccb::domains::registries::spell_registry();
}

generic_factory<widget> &widget_registry()
{
    return ccb::domains::registries::widget_registry();
}

generic_factory<option_slider> &option_slider_registry()
{
    return ccb::domains::registries::option_slider_registry();
}

option_slider make_option_slider_native( const option_slider_native_definition &definition )
{
    return ccb::domains::registries::make_option_slider_native(
               to_domain_option_slider( definition ) );
}

std::size_t platform_item_blacklist_count()
{
    return ccb::domains::registries::platform_item_blacklist_count();
}

void insert_platform_item_blacklist( const platform_blacklist_data &value )
{
    ccb::domains::registries::insert_platform_item_blacklist( to_domain_blacklist( value ) );
}

void truncate_platform_item_blacklist( const std::size_t count )
{
    ccb::domains::registries::truncate_platform_item_blacklist( count );
}

void insert_platform_savegame_blacklist( const platform_blacklist_data &value )
{
    ccb::domains::registries::insert_platform_savegame_blacklist( to_domain_blacklist( value ) );
}

void erase_platform_savegame_blacklist( const platform_blacklist_data &value )
{
    ccb::domains::registries::erase_platform_savegame_blacklist( to_domain_blacklist( value ) );
}

void insert_platform_savegame_migration( const platform_migration_data &value )
{
    ccb::domains::registries::insert_platform_savegame_migration( to_domain_migration( value ) );
}

void erase_platform_savegame_migration( const platform_migration_data &value )
{
    ccb::domains::registries::erase_platform_savegame_migration( to_domain_migration( value ) );
}

std::vector<std::pair<std::string, std::string>> terrain_migration_snapshot()
{
    return ccb::domains::registries::terrain_migration_snapshot();
}

std::vector<std::pair<std::string, std::string>> furniture_migration_snapshot()
{
    return ccb::domains::registries::furniture_migration_snapshot();
}

std::vector<std::pair<std::string, std::string>> trap_migration_snapshot()
{
    return ccb::domains::registries::trap_migration_snapshot();
}

std::vector<std::string> charge_removal_blacklist_snapshot()
{
    return ccb::domains::registries::charge_removal_blacklist_snapshot();
}

std::vector<std::string> temperature_removal_blacklist_snapshot()
{
    return ccb::domains::registries::temperature_removal_blacklist_snapshot();
}

void insert_platform_oter_migration( const platform_migration_data &value )
{
    ccb::domains::registries::insert_platform_oter_migration( to_domain_migration( value ) );
}

void erase_platform_oter_migration( const platform_migration_data &value )
{
    ccb::domains::registries::erase_platform_oter_migration( to_domain_migration( value ) );
}

std::vector<std::pair<std::string, std::string>> oter_migration_snapshot()
{
    return ccb::domains::registries::oter_migration_snapshot();
}

} // namespace detail

bool LuaScriptHookAdapter::has_hook( const std::string_view hook_id ) const
{
    return has_native_hook( hook_id );
}

ccb::sim::HookResult LuaScriptHookAdapter::invoke_item_use(
    const std::string_view hook_id, const ccb::sim::HookArgs &args )
{
    return invoke_via_platform( hook_id, args );
}

ccb::sim::HookResult LuaScriptHookAdapter::invoke_mapgen_hook(
    const std::string_view hook_id, const ccb::sim::HookArgs &args )
{
    return invoke_via_platform( hook_id, args );
}

ccb::sim::HookResult LuaScriptHookAdapter::invoke_event_hook(
    const std::string_view hook_id, const ccb::sim::HookArgs &args )
{
    return invoke_via_platform( hook_id, args );
}

LuaScriptHookAdapter &shared_lua_script_hook_adapter() noexcept
{
    static LuaScriptHookAdapter adapter;
    return adapter;
}

void mount_lua_script_hook_registry( ccb::sim::WorldRuntime *rt ) noexcept
{
    if( rt != nullptr ) {
        rt->set_script_hooks( &shared_lua_script_hook_adapter() );
        ccb::sim::scripting::mount_domain_script_port( *rt, &shared_lua_domain_script_port() );
    }
}

void unmount_lua_script_hook_registry( ccb::sim::WorldRuntime *rt ) noexcept
{
    if( rt != nullptr ) {
        if( rt->script_hooks() == &shared_lua_script_hook_adapter() ) {
            rt->set_script_hooks( nullptr );
        }
        if( rt->domain_script_port() == &shared_lua_domain_script_port() ) {
            ccb::sim::scripting::mount_domain_script_port( *rt, nullptr );
        }
    }
}

} // namespace cata::lua_platform
