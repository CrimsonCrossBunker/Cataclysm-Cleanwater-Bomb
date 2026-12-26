#include "sim/scripting/domain_script_port.h"

namespace ccb::sim::scripting
{

namespace
{
constexpr const char *inactive_platform_error = "Lua-first Platform support is disabled";

class NullOrderedDataSession final : public IOrderedDataSession
{
    public:
        void load_file( const std::string &, const std::filesystem::path & ) override {}
};
} // namespace

int IDomainScriptPortExt::platform_version() const noexcept
{
    return 1;
}

void IDomainScriptPortExt::load_core_content( const std::filesystem::path & ) {}

void IDomainScriptPortExt::load_mod_content_with_data( const ModSource &,
        const std::set<std::string> & ) {}

void IDomainScriptPortExt::flush_bytecode_cache() {}

void IDomainScriptPortExt::flush_static_fb_cache() {}

std::unique_ptr<IOrderedDataSession> IDomainScriptPortExt::create_ordered_data_session(
    const std::string &, const std::filesystem::path &,
    const std::set<std::string> &, ModSourceType )
{
    return std::make_unique<NullOrderedDataSession>();
}

void IDomainScriptPortExt::bind_ordered_mutation_lifecycle(
    mutation_branch &, const JsonObject &, std::string_view ) {}

bool IDomainScriptPortExt::read_mod_definition( const std::filesystem::path &,
        ModDefinition &, std::string &error )
{
    error = inactive_platform_error;
    return false;
}

bool IDomainScriptPortExt::prepare_mods( const std::vector<ModSource> &sources,
        std::string &error, const std::set<std::string> & )
{
    if( sources.empty() ) {
        error.clear();
        return true;
    }
    error = inactive_platform_error;
    return false;
}

bool IDomainScriptPortExt::apply_prepared_content( std::string &error, ccb::sim::WorldRuntime * )
{
    error.clear();
    return true;
}

bool IDomainScriptPortExt::validate_finalized_prepared_content( std::string &error )
{
    error.clear();
    return true;
}

void IDomainScriptPortExt::commit_prepared_mods( ccb::sim::WorldRuntime * ) {}

void IDomainScriptPortExt::discard_prepared_mods() {}

bool IDomainScriptPortExt::validate_mods( const std::vector<ModSource> &sources,
        std::string &error )
{
    return prepare_mods( sources, error, {} );
}

bool IDomainScriptPortExt::list_registered_hooks(
    const std::vector<std::string> &, bool, std::ostream &, std::string &error )
{
    error = inactive_platform_error;
    return false;
}

std::vector<std::string> IDomainScriptPortExt::loaded_mod_ids() const
{
    return {};
}

bool IDomainScriptPortExt::has_primary_mapgen_for( std::string_view ) const
{
    return false;
}

bool IDomainScriptPortExt::reload_active_mods( std::string &error )
{
    error.clear();
    return true;
}

bool IDomainScriptPortExt::execute_console( const std::string &, const std::string &,
        std::string &output, std::string &error )
{
    output.clear();
    error = inactive_platform_error;
    return false;
}

void IDomainScriptPortExt::on_world_load_started() {}

void IDomainScriptPortExt::on_world_ready_with_callback(
    ccb::sim::WorldRuntime *, bool, const std::function<void()> &finish_native_load )
{
    if( finish_native_load ) {
        finish_native_load();
    }
}

void IDomainScriptPortExt::on_restored_avatar_event( const cata::event & ) {}

void IDomainScriptPortExt::before_save() {}

bool IDomainScriptPortExt::save_persistent_state( ccb::sim::WorldRuntime *, std::string &error )
{
    error.clear();
    return true;
}

void IDomainScriptPortExt::after_save( bool, std::string_view ) {}

void IDomainScriptPortExt::on_turn() {}

bool IDomainScriptPortExt::has_mapgen_postprocess_for( std::string_view, int ) const
{
    return false;
}

void IDomainScriptPortExt::dispatch_mapgen_postprocess( mapgendata & ) {}

bool IDomainScriptPortExt::dispatch_mapgen_generate( mapgendata & )
{
    return false;
}

std::vector<NativeMenuEntry> IDomainScriptPortExt::collect_native_hook_menu_entries(
    std::string_view, const DomainCallbackArgs & )
{
    return {};
}

void IDomainScriptPortExt::invoke_damage_type_handler(
    std::string_view, std::string_view, Creature *, Creature *,
    std::string_view, double, double ) {}

void IDomainScriptPortExt::invoke_ammo_effect_handler(
    std::string_view, Creature *, Creature *, DomainPoint3, int ) {}

std::optional<bool> IDomainScriptPortExt::invoke_addiction_type_handler(
    std::string_view, Character &, int, std::int64_t )
{
    return std::nullopt;
}

std::optional<double> IDomainScriptPortExt::invoke_character_modifier_handler(
    std::string_view, const Character &, std::string_view )
{
    return std::nullopt;
}

std::optional<bool> IDomainScriptPortExt::invoke_shop_condition_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, std::string_view, std::string_view,
    const item *, const npc &, const Character & )
{
    return std::nullopt;
}

void IDomainScriptPortExt::invoke_overmap_special_placement_handler(
    std::string_view, DomainPoint3, int, std::string_view, int, int ) {}

void IDomainScriptPortExt::invoke_vehicle_part_activation_handler(
    std::string_view, vehicle &, vehicle_part &, Character & ) {}

std::optional<bool> IDomainScriptPortExt::invoke_trap_trigger_handler(
    std::string_view, std::string_view, std::string_view,
    DomainPoint3, Creature *, const item * )
{
    return std::nullopt;
}

void IDomainScriptPortExt::invoke_martial_art_handler(
    std::string_view, std::string_view, std::string_view,
    const std::string &, Character & ) {}

bool IDomainScriptPortExt::invoke_technique_combat_predicate(
    std::string_view, std::string_view, const Character &, const Creature & )
{
    return false;
}

std::optional<double> IDomainScriptPortExt::invoke_technique_cooldown_handler(
    std::string_view, std::string_view, std::string_view,
    const Character &, double )
{
    return std::nullopt;
}

std::optional<bool> IDomainScriptPortExt::invoke_technique_condition_handler(
    std::string_view, std::string_view, std::string_view,
    const Character &, std::string_view, const Creature * )
{
    return std::nullopt;
}

std::optional<double> IDomainScriptPortExt::invoke_mounted_charge_damage_handler(
    std::string_view, std::string_view, std::string_view,
    const Character &, const mounted_charge_profile &, int, double )
{
    return std::nullopt;
}

void IDomainScriptPortExt::invoke_weakpoint_effect_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, Creature &, int, const weakpoint_attack & ) {}

std::optional<bool> IDomainScriptPortExt::invoke_behavior_condition_handler(
    std::string_view, std::string_view, std::string_view,
    const Creature *, std::string_view )
{
    return std::nullopt;
}

std::optional<bool> IDomainScriptPortExt::invoke_shopkeeper_whitelist_handler(
    std::string_view, std::string_view, const item &, const npc & )
{
    return std::nullopt;
}

std::optional<double> IDomainScriptPortExt::invoke_behavior_score_handler(
    std::string_view, std::string_view, std::string_view,
    const Creature *, std::string_view )
{
    return std::nullopt;
}

std::optional<bool> IDomainScriptPortExt::invoke_monster_attack_handler(
    std::string_view, std::string_view, std::string_view,
    const Creature &, const Creature * )
{
    return std::nullopt;
}

void IDomainScriptPortExt::invoke_monster_attack_result_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, Creature &, Creature *, int ) {}

void IDomainScriptPortExt::invoke_examine_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, Character &, DomainPoint3 ) {}

std::optional<bool> IDomainScriptPortExt::invoke_mortar_condition_handler(
    std::string_view, std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<double> IDomainScriptPortExt::invoke_mortar_number_handler(
    std::string_view, std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<bool> IDomainScriptPortExt::invoke_monster_revive_handler(
    std::string_view, std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<bool> IDomainScriptPortExt::invoke_weather_type_handler(
    std::string_view, const w_point &, std::optional<bool> )
{
    return std::nullopt;
}

bool IDomainScriptPortExt::invoke_weather_debug_handler(
    std::string_view, bool, Character & )
{
    return false;
}

std::optional<bool> IDomainScriptPortExt::invoke_end_screen_handler(
    std::string_view, const Character & )
{
    return std::nullopt;
}

bool IDomainScriptPortExt::invoke_activity_type_handler(
    std::string_view, std::string_view, player_activity &, Character & )
{
    return false;
}

bool IDomainScriptPortExt::invoke_snippet_examine_handler(
    std::string_view, std::string_view, Character & )
{
    return false;
}

std::optional<EmissionProfile> IDomainScriptPortExt::invoke_emission_profile_handler(
    std::string_view, DomainPoint3, const EmissionProfile & )
{
    return std::nullopt;
}

std::optional<bool> IDomainScriptPortExt::invoke_mission_condition_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<std::int64_t> IDomainScriptPortExt::invoke_mission_deadline_handler(
    std::string_view, std::string_view, std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<bool> IDomainScriptPortExt::invoke_mission_place_handler(
    std::string_view, std::string_view, std::string_view, DomainPoint3 )
{
    return std::nullopt;
}

void IDomainScriptPortExt::invoke_mission_phase_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, mission *, Character & ) {}

void IDomainScriptPortExt::invoke_mutation_lifecycle_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, Character & ) {}

std::optional<bool> IDomainScriptPortExt::invoke_mutation_condition_handler(
    std::string_view, std::string_view, std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

void IDomainScriptPortExt::invoke_spell_effect_handler(
    std::string_view, std::string_view, std::string_view,
    const spell &, Creature &, DomainPoint3 ) {}

bool IDomainScriptPortExt::invoke_ordered_dialogue_predicate(
    std::string_view, std::string_view, const const_dialogue & )
{
    return false;
}

void IDomainScriptPortExt::invoke_ordered_dialogue_action(
    std::string_view, std::string_view, ::dialogue & ) {}

std::string IDomainScriptPortExt::invoke_ordered_dialogue_line(
    std::string_view, std::string_view, ::dialogue & )
{
    return {};
}

// NullDomainScriptPort overrides delegating to IDomainScriptPortExt safe no-ops.
int NullDomainScriptPort::platform_version() const noexcept
{
    return IDomainScriptPortExt::platform_version();
}
void NullDomainScriptPort::load_core_content( const std::filesystem::path &root )
{
    IDomainScriptPortExt::load_core_content( root );
}
void NullDomainScriptPort::load_mod_content_with_data( const ModSource &source,
        const std::set<std::string> &selected_mod_ids )
{
    IDomainScriptPortExt::load_mod_content_with_data( source, selected_mod_ids );
}
void NullDomainScriptPort::flush_bytecode_cache()
{
    IDomainScriptPortExt::flush_bytecode_cache();
}
void NullDomainScriptPort::flush_static_fb_cache()
{
    IDomainScriptPortExt::flush_static_fb_cache();
}
std::unique_ptr<IOrderedDataSession> NullDomainScriptPort::create_ordered_data_session(
    const std::string &mod_id, const std::filesystem::path &root,
    const std::set<std::string> &selected_mod_ids, ModSourceType type )
{
    return IDomainScriptPortExt::create_ordered_data_session( mod_id, root, selected_mod_ids, type );
}
void NullDomainScriptPort::bind_ordered_mutation_lifecycle(
    mutation_branch &definition, const JsonObject &object, std::string_view source )
{
    IDomainScriptPortExt::bind_ordered_mutation_lifecycle( definition, object, source );
}
bool NullDomainScriptPort::read_mod_definition( const std::filesystem::path &root,
        ModDefinition &result, std::string &error )
{
    return IDomainScriptPortExt::read_mod_definition( root, result, error );
}
bool NullDomainScriptPort::prepare_mods( const std::vector<ModSource> &sources,
        std::string &error, const std::set<std::string> &selected_mod_ids )
{
    return IDomainScriptPortExt::prepare_mods( sources, error, selected_mod_ids );
}
bool NullDomainScriptPort::apply_prepared_content( std::string &error,
        ccb::sim::WorldRuntime *world )
{
    return IDomainScriptPortExt::apply_prepared_content( error, world );
}
bool NullDomainScriptPort::validate_finalized_prepared_content( std::string &error )
{
    return IDomainScriptPortExt::validate_finalized_prepared_content( error );
}
void NullDomainScriptPort::commit_prepared_mods( ccb::sim::WorldRuntime *world )
{
    IDomainScriptPortExt::commit_prepared_mods( world );
}
void NullDomainScriptPort::discard_prepared_mods()
{
    IDomainScriptPortExt::discard_prepared_mods();
}
bool NullDomainScriptPort::validate_mods( const std::vector<ModSource> &sources,
        std::string &error )
{
    return IDomainScriptPortExt::validate_mods( sources, error );
}
bool NullDomainScriptPort::list_registered_hooks(
    const std::vector<std::string> &filter_mods, bool json_output,
    std::ostream &out, std::string &error )
{
    return IDomainScriptPortExt::list_registered_hooks( filter_mods, json_output, out, error );
}
std::vector<std::string> NullDomainScriptPort::loaded_mod_ids() const
{
    return IDomainScriptPortExt::loaded_mod_ids();
}
bool NullDomainScriptPort::has_primary_mapgen_for( std::string_view terrain_id ) const
{
    return IDomainScriptPortExt::has_primary_mapgen_for( terrain_id );
}
bool NullDomainScriptPort::reload_active_mods( std::string &error )
{
    return IDomainScriptPortExt::reload_active_mods( error );
}
bool NullDomainScriptPort::execute_console( const std::string &mod_id, const std::string &source,
        std::string &output, std::string &error )
{
    return IDomainScriptPortExt::execute_console( mod_id, source, output, error );
}
void NullDomainScriptPort::on_world_load_started()
{
    IDomainScriptPortExt::on_world_load_started();
}
void NullDomainScriptPort::on_world_ready_with_callback(
    ccb::sim::WorldRuntime *world, bool new_game, const std::function<void()> &finish_native_load )
{
    IDomainScriptPortExt::on_world_ready_with_callback( world, new_game, finish_native_load );
}
void NullDomainScriptPort::on_restored_avatar_event( const cata::event &event )
{
    IDomainScriptPortExt::on_restored_avatar_event( event );
}
void NullDomainScriptPort::before_save()
{
    IDomainScriptPortExt::before_save();
}
bool NullDomainScriptPort::save_persistent_state( ccb::sim::WorldRuntime *world,
        std::string &error )
{
    return IDomainScriptPortExt::save_persistent_state( world, error );
}
void NullDomainScriptPort::after_save( bool success, std::string_view error )
{
    IDomainScriptPortExt::after_save( success, error );
}
void NullDomainScriptPort::on_turn()
{
    IDomainScriptPortExt::on_turn();
}
bool NullDomainScriptPort::has_mapgen_postprocess_for( std::string_view terrain_id,
        int zlevel ) const
{
    return IDomainScriptPortExt::has_mapgen_postprocess_for( terrain_id, zlevel );
}
void NullDomainScriptPort::dispatch_mapgen_postprocess( mapgendata &data )
{
    IDomainScriptPortExt::dispatch_mapgen_postprocess( data );
}
bool NullDomainScriptPort::dispatch_mapgen_generate( mapgendata &data )
{
    return IDomainScriptPortExt::dispatch_mapgen_generate( data );
}
std::vector<NativeMenuEntry> NullDomainScriptPort::collect_native_hook_menu_entries(
    std::string_view name, const DomainCallbackArgs &arguments )
{
    return IDomainScriptPortExt::collect_native_hook_menu_entries( name, arguments );
}
void NullDomainScriptPort::invoke_damage_type_handler(
    std::string_view damage_id, std::string_view phase, Creature *source, Creature *target,
    std::string_view body_part, double total_damage, double damage_taken )
{
    IDomainScriptPortExt::invoke_damage_type_handler(
        damage_id, phase, source, target, body_part, total_damage, damage_taken );
}
void NullDomainScriptPort::invoke_ammo_effect_handler(
    std::string_view ammo_effect_id, Creature *source, Creature *target,
    DomainPoint3 position, int dealt_damage )
{
    IDomainScriptPortExt::invoke_ammo_effect_handler(
        ammo_effect_id, source, target, position, dealt_damage );
}
std::optional<bool> NullDomainScriptPort::invoke_addiction_type_handler(
    std::string_view addiction_type_id, Character &character,
    int intensity, std::int64_t sated_turns )
{
    return IDomainScriptPortExt::invoke_addiction_type_handler(
               addiction_type_id, character, intensity, sated_turns );
}
std::optional<double> NullDomainScriptPort::invoke_character_modifier_handler(
    std::string_view modifier_id, const Character &character, std::string_view skill_id )
{
    return IDomainScriptPortExt::invoke_character_modifier_handler(
               modifier_id, character, skill_id );
}
std::optional<bool> NullDomainScriptPort::invoke_shop_condition_handler(
    std::string_view mod_id, std::string_view owner_id, std::string_view policy_kind,
    std::string_view selector_kind, std::string_view selector_id, std::string_view handler_id,
    const item *candidate, const npc &shopkeeper, const Character &customer )
{
    return IDomainScriptPortExt::invoke_shop_condition_handler(
               mod_id, owner_id, policy_kind, selector_kind, selector_id, handler_id,
               candidate, shopkeeper, customer );
}
void NullDomainScriptPort::invoke_overmap_special_placement_handler(
    std::string_view special_id, DomainPoint3 position, int rotation,
    std::string_view city_name, int city_size, int city_population )
{
    IDomainScriptPortExt::invoke_overmap_special_placement_handler(
        special_id, position, rotation, city_name, city_size, city_population );
}
void NullDomainScriptPort::invoke_vehicle_part_activation_handler(
    std::string_view part_id, vehicle &subject, vehicle_part &part, Character &character )
{
    IDomainScriptPortExt::invoke_vehicle_part_activation_handler(
        part_id, subject, part, character );
}
std::optional<bool> NullDomainScriptPort::invoke_trap_trigger_handler(
    std::string_view trap_id, std::string_view mod_id, std::string_view handler_id,
    DomainPoint3 position, Creature *creature, const item *triggering_item )
{
    return IDomainScriptPortExt::invoke_trap_trigger_handler(
               trap_id, mod_id, handler_id, position, creature, triggering_item );
}
void NullDomainScriptPort::invoke_martial_art_handler(
    std::string_view martial_art_id, std::string_view phase, std::string_view mod_id,
    const std::string &handler_id, Character &character )
{
    IDomainScriptPortExt::invoke_martial_art_handler(
        martial_art_id, phase, mod_id, handler_id, character );
}
bool NullDomainScriptPort::invoke_technique_combat_predicate(
    std::string_view mod_id, std::string_view handler_id,
    const Character &attacker, const Creature &target )
{
    return IDomainScriptPortExt::invoke_technique_combat_predicate(
               mod_id, handler_id, attacker, target );
}
std::optional<double> NullDomainScriptPort::invoke_technique_cooldown_handler(
    std::string_view technique_id, std::string_view mod_id, std::string_view handler_id,
    const Character &character, double base_cooldown_seconds )
{
    return IDomainScriptPortExt::invoke_technique_cooldown_handler(
               technique_id, mod_id, handler_id, character, base_cooldown_seconds );
}
std::optional<bool> NullDomainScriptPort::invoke_technique_condition_handler(
    std::string_view technique_id, std::string_view mod_id, std::string_view handler_id,
    const Character &character, std::string_view phase, const Creature *target )
{
    return IDomainScriptPortExt::invoke_technique_condition_handler(
               technique_id, mod_id, handler_id, character, phase, target );
}
std::optional<double> NullDomainScriptPort::invoke_mounted_charge_damage_handler(
    std::string_view technique_id, std::string_view mod_id, std::string_view handler_id,
    const Character &character, const mounted_charge_profile &profile,
    int completed_steps, double mount_speed )
{
    return IDomainScriptPortExt::invoke_mounted_charge_damage_handler(
               technique_id, mod_id, handler_id, character, profile, completed_steps, mount_speed );
}
void NullDomainScriptPort::invoke_weakpoint_effect_handler(
    std::string_view set_id, std::string_view weakpoint_id, std::string_view mod_id,
    std::string_view handler_id, Creature &target, int total_damage, const weakpoint_attack &attack )
{
    IDomainScriptPortExt::invoke_weakpoint_effect_handler(
        set_id, weakpoint_id, mod_id, handler_id, target, total_damage, attack );
}
std::optional<bool> NullDomainScriptPort::invoke_behavior_condition_handler(
    std::string_view mod_id, std::string_view behavior_id, std::string_view handler_id,
    const Creature *subject, std::string_view argument )
{
    return IDomainScriptPortExt::invoke_behavior_condition_handler(
               mod_id, behavior_id, handler_id, subject, argument );
}
std::optional<bool> NullDomainScriptPort::invoke_shopkeeper_whitelist_handler(
    std::string_view mod_id, std::string_view handler_id,
    const item &candidate, const npc &shopkeeper )
{
    return IDomainScriptPortExt::invoke_shopkeeper_whitelist_handler(
               mod_id, handler_id, candidate, shopkeeper );
}
std::optional<double> NullDomainScriptPort::invoke_behavior_score_handler(
    std::string_view mod_id, std::string_view behavior_id, std::string_view handler_id,
    const Creature *subject, std::string_view argument )
{
    return IDomainScriptPortExt::invoke_behavior_score_handler(
               mod_id, behavior_id, handler_id, subject, argument );
}
std::optional<bool> NullDomainScriptPort::invoke_monster_attack_handler(
    std::string_view mod_id, std::string_view attack_id, std::string_view handler_id,
    const Creature &attacker, const Creature *target )
{
    return IDomainScriptPortExt::invoke_monster_attack_handler(
               mod_id, attack_id, handler_id, attacker, target );
}
void NullDomainScriptPort::invoke_monster_attack_result_handler(
    std::string_view monster_type_id, std::string_view attack_id, std::string_view mod_id,
    std::string_view handler_id, Creature &attacker, Creature *target, int total_damage )
{
    IDomainScriptPortExt::invoke_monster_attack_result_handler(
        monster_type_id, attack_id, mod_id, handler_id, attacker, target, total_damage );
}
void NullDomainScriptPort::invoke_examine_handler(
    std::string_view target_kind, std::string_view target_id, std::string_view mod_id,
    std::string_view handler_id, Character &character, DomainPoint3 position )
{
    IDomainScriptPortExt::invoke_examine_handler(
        target_kind, target_id, mod_id, handler_id, character, position );
}
std::optional<bool> NullDomainScriptPort::invoke_mortar_condition_handler(
    std::string_view mod_id, std::string_view handler_id, const const_dialogue &dialogue )
{
    return IDomainScriptPortExt::invoke_mortar_condition_handler( mod_id, handler_id, dialogue );
}
std::optional<double> NullDomainScriptPort::invoke_mortar_number_handler(
    std::string_view mod_id, std::string_view handler_id, const const_dialogue &dialogue )
{
    return IDomainScriptPortExt::invoke_mortar_number_handler( mod_id, handler_id, dialogue );
}
std::optional<bool> NullDomainScriptPort::invoke_monster_revive_handler(
    std::string_view mod_id, std::string_view handler_id, const const_dialogue &dialogue )
{
    return IDomainScriptPortExt::invoke_monster_revive_handler( mod_id, handler_id, dialogue );
}
std::optional<bool> NullDomainScriptPort::invoke_weather_type_handler(
    std::string_view weather_type_id, const w_point &sample, std::optional<bool> climate_match )
{
    return IDomainScriptPortExt::invoke_weather_type_handler(
               weather_type_id, sample, climate_match );
}
bool NullDomainScriptPort::invoke_weather_debug_handler(
    std::string_view weather_type_id, bool entering, Character &character )
{
    return IDomainScriptPortExt::invoke_weather_debug_handler(
               weather_type_id, entering, character );
}
std::optional<bool> NullDomainScriptPort::invoke_end_screen_handler(
    std::string_view end_screen_id, const Character &character )
{
    return IDomainScriptPortExt::invoke_end_screen_handler( end_screen_id, character );
}
bool NullDomainScriptPort::invoke_activity_type_handler(
    std::string_view activity_type_id, std::string_view phase,
    player_activity &activity, Character &character )
{
    return IDomainScriptPortExt::invoke_activity_type_handler(
               activity_type_id, phase, activity, character );
}
bool NullDomainScriptPort::invoke_snippet_examine_handler(
    std::string_view snippet_id, std::string_view item_type_id, Character &character )
{
    return IDomainScriptPortExt::invoke_snippet_examine_handler(
               snippet_id, item_type_id, character );
}
std::optional<EmissionProfile> NullDomainScriptPort::invoke_emission_profile_handler(
    std::string_view emission_id, DomainPoint3 position, const EmissionProfile &fallback )
{
    return IDomainScriptPortExt::invoke_emission_profile_handler(
               emission_id, position, fallback );
}
std::optional<bool> NullDomainScriptPort::invoke_mission_condition_handler(
    std::string_view mod_id, std::string_view mission_type, std::string_view phase,
    std::string_view handler_id, const const_dialogue &dialogue )
{
    return IDomainScriptPortExt::invoke_mission_condition_handler(
               mod_id, mission_type, phase, handler_id, dialogue );
}
std::optional<std::int64_t> NullDomainScriptPort::invoke_mission_deadline_handler(
    std::string_view mod_id, std::string_view mission_type, std::string_view handler_id,
    const const_dialogue &dialogue )
{
    return IDomainScriptPortExt::invoke_mission_deadline_handler(
               mod_id, mission_type, handler_id, dialogue );
}
std::optional<bool> NullDomainScriptPort::invoke_mission_place_handler(
    std::string_view mod_id, std::string_view mission_type, std::string_view handler_id,
    DomainPoint3 position )
{
    return IDomainScriptPortExt::invoke_mission_place_handler(
               mod_id, mission_type, handler_id, position );
}
void NullDomainScriptPort::invoke_mission_phase_handler(
    std::string_view mod_id, std::string_view mission_type, std::string_view phase,
    std::string_view handler_id, mission *active_mission, Character &character )
{
    IDomainScriptPortExt::invoke_mission_phase_handler(
        mod_id, mission_type, phase, handler_id, active_mission, character );
}
void NullDomainScriptPort::invoke_mutation_lifecycle_handler(
    std::string_view mod_id, std::string_view mutation_id, std::string_view phase,
    std::string_view handler_id, Character &character )
{
    IDomainScriptPortExt::invoke_mutation_lifecycle_handler(
        mod_id, mutation_id, phase, handler_id, character );
}
std::optional<bool> NullDomainScriptPort::invoke_mutation_condition_handler(
    std::string_view mod_id, std::string_view mutation_id, std::string_view handler_id,
    const const_dialogue &dialogue )
{
    return IDomainScriptPortExt::invoke_mutation_condition_handler(
               mod_id, mutation_id, handler_id, dialogue );
}
void NullDomainScriptPort::invoke_spell_effect_handler(
    std::string_view mod_id, std::string_view spell_id_value, std::string_view handler_id,
    const spell &cast_spell, Creature &caster, DomainPoint3 target )
{
    IDomainScriptPortExt::invoke_spell_effect_handler(
        mod_id, spell_id_value, handler_id, cast_spell, caster, target );
}
bool NullDomainScriptPort::invoke_ordered_dialogue_predicate(
    std::string_view mod_id, std::string_view handler_id, const const_dialogue &dialogue )
{
    return IDomainScriptPortExt::invoke_ordered_dialogue_predicate(
               mod_id, handler_id, dialogue );
}
void NullDomainScriptPort::invoke_ordered_dialogue_action(
    std::string_view mod_id, std::string_view handler_id, ::dialogue &dialogue )
{
    IDomainScriptPortExt::invoke_ordered_dialogue_action( mod_id, handler_id, dialogue );
}
std::string NullDomainScriptPort::invoke_ordered_dialogue_line(
    std::string_view mod_id, std::string_view handler_id, ::dialogue &dialogue )
{
    return IDomainScriptPortExt::invoke_ordered_dialogue_line( mod_id, handler_id, dialogue );
}

bool IDomainScriptPortExt::dispatch_befor_installs_cbm(
    const Character &, const Character &, std::string_view, bool )
{
    return true;
}

void IDomainScriptPortExt::dispatch_character_gender_changed(
    Character &, bool, bool )
{
}

bool NullDomainScriptPort::dispatch_befor_installs_cbm(
    const Character &character, const Character &installer,
    std::string_view bionic, bool autodoc )
{
    return IDomainScriptPortExt::dispatch_befor_installs_cbm(
               character, installer, bionic, autodoc );
}

void NullDomainScriptPort::dispatch_character_gender_changed(
    Character &character, bool old_male, bool new_male )
{
    IDomainScriptPortExt::dispatch_character_gender_changed(
        character, old_male, new_male );
}

} // namespace ccb::sim::scripting
