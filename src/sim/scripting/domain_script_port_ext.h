#pragma once
#ifndef CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_PORT_EXT_H
#define CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_PORT_EXT_H

#include <cstdint>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "sim/scripting/domain_script_husbandry_types.h" // IWYU pragma: export
#include "sim/scripting/domain_script_types.h"

class Character;
class Creature;
class JsonObject;
class item;
class mapgendata;
class mission;
class npc;
class player_activity;
class spell;
class vehicle;
struct const_dialogue;
struct dialogue;
struct mounted_charge_profile;
struct mutation_branch;
struct vehicle_part;
struct w_point;
struct weakpoint_attack;

namespace cata
{
class event;
} // namespace cata

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::sim::scripting
{

struct DomainCallbackArg;
using DomainCallbackArgs = std::vector<DomainCallbackArg>;

/**
 * Extended L1 inversion boundary for loader, mapgen, lifecycle, and typed
 * domain script callbacks. Inherited by IDomainScriptPort; default bodies in
 * domain_script_port_ext.cpp provide safe non-Lua no-ops so existing mock
 * implementations remain valid while NullDomainScriptPort and
 * LuaDomainScriptPortAdapter override explicitly.
 */
class IDomainScriptPortExt
{
    public:
        virtual ~IDomainScriptPortExt() = default;

        // Platform metadata, mod loading, and world lifecycle
        virtual int platform_version() const noexcept;
        virtual void load_core_content( const std::filesystem::path &root );
        virtual void load_mod_content_with_data( const ModSource &source,
                const std::set<std::string> &selected_mod_ids );
        virtual void flush_bytecode_cache();
        virtual void flush_static_fb_cache();
        virtual std::unique_ptr<IOrderedDataSession> create_ordered_data_session(
            const std::string &mod_id,
            const std::filesystem::path &root,
            const std::set<std::string> &selected_mod_ids,
            ModSourceType type = ModSourceType::mod );
        virtual void bind_ordered_mutation_lifecycle(
            mutation_branch &definition, const JsonObject &object,
            std::string_view source );
        virtual bool read_mod_definition( const std::filesystem::path &root,
                                          ModDefinition &result, std::string &error );
        virtual bool prepare_mods( const std::vector<ModSource> &sources,
                                   std::string &error,
                                   const std::set<std::string> &selected_mod_ids = {} );
        virtual bool apply_prepared_content( std::string &error,
                                             ccb::sim::WorldRuntime *world = nullptr );
        virtual bool validate_finalized_prepared_content( std::string &error );
        virtual void commit_prepared_mods( ccb::sim::WorldRuntime *world = nullptr );
        virtual void discard_prepared_mods();
        virtual bool validate_mods( const std::vector<ModSource> &sources,
                                    std::string &error );
        virtual bool list_registered_hooks(
            const std::vector<std::string> &filter_mods,
            bool json_output, std::ostream &out, std::string &error );
        virtual std::vector<std::string> loaded_mod_ids() const;
        virtual bool has_primary_mapgen_for( std::string_view terrain_id ) const;
        virtual bool reload_active_mods( std::string &error );
        virtual bool reset_active_mods_for_world_setup(
            ccb::sim::WorldRuntime *world, std::string &error );
        virtual bool execute_console( const std::string &mod_id,
                                      const std::string &source,
                                      std::string &output, std::string &error );
        virtual void on_world_load_started();
        virtual void on_world_ready_with_callback(
            ccb::sim::WorldRuntime *world, bool new_game,
            const std::function<void()> &finish_native_load );
        virtual void on_restored_avatar_event( const cata::event &event );
        virtual void before_save();
        virtual bool save_persistent_state( ccb::sim::WorldRuntime *world,
                                            std::string &error );
        virtual void after_save( bool success, std::string_view error );
        virtual void on_turn();

        // Mapgen & native menu hooks
        virtual bool has_mapgen_postprocess_for( std::string_view terrain_id, int zlevel ) const;
        virtual void dispatch_mapgen_postprocess( mapgendata &data );
        virtual bool dispatch_mapgen_generate( mapgendata &data );
        virtual std::vector<NativeMenuEntry> collect_native_hook_menu_entries(
            std::string_view name, const DomainCallbackArgs &arguments );

        // Typed domain handlers
        virtual void invoke_damage_type_handler(
            std::string_view damage_id, std::string_view phase,
            Creature *source, Creature *target,
            std::string_view body_part = {}, double total_damage = 0.0,
            double damage_taken = 0.0 );
        virtual void invoke_ammo_effect_handler(
            std::string_view ammo_effect_id, Creature *source,
            Creature *target, DomainPoint3 position, int dealt_damage );
        virtual std::optional<bool> invoke_addiction_type_handler(
            std::string_view addiction_type_id, Character &character,
            int intensity, std::int64_t sated_turns );
        virtual std::optional<double> invoke_character_modifier_handler(
            std::string_view modifier_id, const Character &character,
            std::string_view skill_id );
        virtual std::optional<bool> invoke_shop_condition_handler(
            std::string_view mod_id, std::string_view owner_id,
            std::string_view policy_kind, std::string_view selector_kind,
            std::string_view selector_id, std::string_view handler_id,
            const item *candidate, const npc &shopkeeper,
            const Character &customer );
        virtual void invoke_overmap_special_placement_handler(
            std::string_view special_id, DomainPoint3 position, int rotation,
            std::string_view city_name, int city_size, int city_population );
        virtual void invoke_vehicle_part_activation_handler(
            std::string_view part_id, vehicle &subject, vehicle_part &part,
            Character &character );
        virtual std::optional<bool> invoke_trap_trigger_handler(
            std::string_view trap_id, std::string_view mod_id,
            std::string_view handler_id, DomainPoint3 position,
            Creature *creature, const item *triggering_item );
        virtual void invoke_martial_art_handler(
            std::string_view martial_art_id, std::string_view phase,
            std::string_view mod_id, const std::string &handler_id,
            Character &character );
        virtual bool invoke_technique_combat_predicate(
            std::string_view mod_id, std::string_view handler_id,
            const Character &attacker, const Creature &target );
        virtual std::optional<double> invoke_technique_cooldown_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &character,
            double base_cooldown_seconds );
        virtual std::optional<bool> invoke_technique_condition_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &character,
            std::string_view phase, const Creature *target = nullptr );
        virtual std::optional<double> invoke_mounted_charge_damage_handler(
            std::string_view technique_id, std::string_view mod_id,
            std::string_view handler_id, const Character &character,
            const mounted_charge_profile &profile, int completed_steps,
            double mount_speed );
        virtual void invoke_weakpoint_effect_handler(
            std::string_view set_id, std::string_view weakpoint_id,
            std::string_view mod_id, std::string_view handler_id,
            Creature &target, int total_damage,
            const weakpoint_attack &attack );
        virtual std::optional<bool> invoke_behavior_condition_handler(
            std::string_view mod_id, std::string_view behavior_id,
            std::string_view handler_id, const Creature *subject,
            std::string_view argument );
        virtual std::optional<bool> invoke_shopkeeper_whitelist_handler(
            std::string_view mod_id, std::string_view handler_id,
            const item &candidate, const npc &shopkeeper );
        virtual std::optional<double> invoke_behavior_score_handler(
            std::string_view mod_id, std::string_view behavior_id,
            std::string_view handler_id, const Creature *subject,
            std::string_view argument );
        virtual std::optional<bool> invoke_monster_attack_handler(
            std::string_view mod_id, std::string_view attack_id,
            std::string_view handler_id, const Creature &attacker,
            const Creature *target );
        virtual void invoke_monster_attack_result_handler(
            std::string_view monster_type_id, std::string_view attack_id,
            std::string_view mod_id, std::string_view handler_id,
            Creature &attacker, Creature *target, int total_damage );
        virtual void invoke_examine_handler(
            std::string_view target_kind, std::string_view target_id,
            std::string_view mod_id, std::string_view handler_id,
            Character &character, DomainPoint3 position );
        virtual std::optional<bool> invoke_mortar_condition_handler(
            std::string_view mod_id, std::string_view handler_id,
            const const_dialogue &dialogue );
        virtual std::optional<double> invoke_mortar_number_handler(
            std::string_view mod_id, std::string_view handler_id,
            const const_dialogue &dialogue );
        virtual std::optional<bool> invoke_monster_revive_handler(
            std::string_view mod_id, std::string_view handler_id,
            const const_dialogue &dialogue );
        virtual std::optional<bool> invoke_weather_type_handler(
            std::string_view weather_type_id, const w_point &sample,
            std::optional<bool> climate_match = std::nullopt );
        virtual bool invoke_weather_debug_handler(
            std::string_view weather_type_id, bool entering,
            Character &character );
        virtual std::optional<bool> invoke_end_screen_handler(
            std::string_view end_screen_id, const Character &character );
        virtual bool invoke_activity_type_handler(
            std::string_view activity_type_id, std::string_view phase,
            player_activity &activity, Character &character );
        virtual bool invoke_snippet_examine_handler(
            std::string_view snippet_id, std::string_view item_type_id,
            Character &character );
        virtual std::optional<EmissionProfile> invoke_emission_profile_handler(
            std::string_view emission_id, DomainPoint3 position,
            const EmissionProfile &fallback );
        virtual std::optional<bool> invoke_mission_condition_handler(
            std::string_view mod_id, std::string_view mission_type,
            std::string_view phase, std::string_view handler_id,
            const const_dialogue &dialogue );
        virtual std::optional<std::int64_t> invoke_mission_deadline_handler(
            std::string_view mod_id, std::string_view mission_type,
            std::string_view handler_id, const const_dialogue &dialogue );
        virtual std::optional<bool> invoke_mission_place_handler(
            std::string_view mod_id, std::string_view mission_type,
            std::string_view handler_id, DomainPoint3 position );
        virtual void invoke_mission_phase_handler(
            std::string_view mod_id, std::string_view mission_type,
            std::string_view phase, std::string_view handler_id,
            mission *active_mission, Character &character );
        virtual void invoke_mutation_lifecycle_handler(
            std::string_view mod_id, std::string_view mutation_id,
            std::string_view phase, std::string_view handler_id,
            Character &character );
        virtual std::optional<bool> invoke_mutation_condition_handler(
            std::string_view mod_id, std::string_view mutation_id,
            std::string_view handler_id, const const_dialogue &dialogue );
        virtual void invoke_spell_effect_handler(
            std::string_view mod_id, std::string_view spell_id_value,
            std::string_view handler_id, const spell &cast_spell,
            Creature &caster, DomainPoint3 target );
        virtual bool invoke_ordered_dialogue_predicate(
            std::string_view mod_id, std::string_view handler_id,
            const const_dialogue &dialogue );
        virtual void invoke_ordered_dialogue_action(
            std::string_view mod_id, std::string_view handler_id,
            ::dialogue &dialogue );
        virtual std::string invoke_ordered_dialogue_line(
            std::string_view mod_id, std::string_view handler_id,
            ::dialogue &dialogue );
        virtual bool dispatch_befor_installs_cbm(
            const Character &character, const Character &installer,
            std::string_view bionic, bool autodoc );
        virtual void dispatch_character_gender_changed(
            Character &character, bool old_male, bool new_male );
        virtual MonsterRefillUddersPlan dispatch_monster_refill_udders(
            const Creature &monster, std::string_view item_id,
            int current_amount, int default_amount, int cooldown_turns );
        virtual MonsterShearPlan dispatch_monster_shear(
            const Character &actor, const Creature &monster,
            const std::vector<MonsterDropEntry> &default_drops,
            int default_cooldown_turns );
        virtual ButcheryHarvestPlan dispatch_butchery_harvest(
            const Character &actor, const item &corpse,
            std::string_view monster_type_id, std::string_view action,
            const std::vector<MonsterDropEntry> &default_products );
        virtual MonsterBeforeReproducePlan dispatch_monster_before_reproduce(
            const Creature &monster, std::int64_t due_turn,
            std::string_view season, bool season_match,
            bool native_will_spawn, int default_count,
            int default_next_interval_turns );
        virtual void dispatch_monster_reproduce(
            const Creature &parent,
            const std::vector<const Creature *> &offspring,
            const std::vector<const item *> &eggs,
            DomainPoint3 position, std::int64_t due_turn );
        virtual void dispatch_egg_hatch(
            const item &egg,
            const std::vector<const Creature *> &offspring,
            DomainPoint3 position );
};

} // namespace ccb::sim::scripting

#endif // CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_PORT_EXT_H
