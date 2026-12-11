#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_IMPL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_IMPL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_creatures/types.h" // IWYU pragma: export

namespace cata::lua_platform
{

using namespace creatures_detail;

struct creatures_content_transaction::impl {
    impl( std::string owner_id, const std::size_t owner_generation ) :
        owner( std::move( owner_id ) ), generation( owner_generation ),
        token( std::make_shared<owner_token>( owner_token{ owner, generation,
                handle_lifecycle::building } ) ) {}

    std::string owner;
    std::size_t generation = 0;
    std::shared_ptr<owner_token> token;

    // Registration order is part of the Lua-first contract.  Keep one vector
    // per native catalogue so edit() replaces the latest staged definition.
    std::vector<behavior_registration> behaviors;
    std::vector<effect_type_registration> effect_types;
    std::vector<monster_attack_registration> monster_attacks;
    std::vector<weakpoint_set_registration> weakpoint_sets;
    std::vector<field_type_registration> field_types;
    std::vector<sub_body_part_registration> sub_body_parts;
    std::vector<wound_type_registration> wound_types;
    std::vector<body_part_registration> body_parts;
    std::vector<wound_fix_registration> wound_fixes;
    std::vector<anatomy_registration> anatomies;
    std::vector<body_graph_registration> body_graphs;
    std::vector<monster_registration> monsters;
    std::map<std::string, std::string> monster_death_bindings;
    std::vector<morale_type_registration> morale_types;
    std::vector<disease_type_registration> disease_types;
    std::vector<monster_flag_registration> monster_flags;
    std::vector<species_registration> species;
    std::vector<emission_registration> emissions;
    std::vector<monster_faction_registration> monster_factions;
    std::vector<mutation_type_registration> mutation_types;
    std::vector<connect_group_registration> connect_groups;
    std::vector<mutation_category_registration> mutation_categories;
    std::vector<mutation_registration> mutations;

    std::vector<std::pair<string_id<behavior::node_t>,
        std::optional<behavior::node_t>>> behavior_undo;
    std::vector<std::pair<std::string, std::optional<effect_type>>> effect_type_undo;
    std::vector<std::pair<std::string, std::optional<mtype_special_attack>>>
    monster_attack_undo;
    std::vector<std::pair<weakpoints_id, std::optional<weakpoints>>> weakpoint_set_undo;
    std::vector<std::pair<field_type_str_id, std::optional<field_type>>> field_type_undo;
    std::vector<std::pair<sub_bodypart_str_id, std::optional<sub_body_part_type>>>
    sub_body_part_undo;
    std::vector<std::pair<wound_type_id, std::optional<wound_type>>> wound_type_undo;
    std::vector<std::pair<bodypart_str_id, std::optional<body_part_type>>> body_part_undo;
    std::vector<std::pair<wound_fix_id, std::optional<wound_fix>>> wound_fix_undo;
    std::vector<std::pair<anatomy_id, std::optional<anatomy>>> anatomy_undo;
    std::vector<std::pair<bodygraph_id, std::optional<bodygraph>>> body_graph_undo;
    std::vector<std::pair<mtype_id, std::optional<mtype>>> monster_undo;
    std::vector<std::pair<morale_type, std::optional<morale_type_data>>> morale_type_undo;
    std::vector<std::pair<diseasetype_id, std::optional<disease_type>>> disease_type_undo;
    std::vector<std::pair<mon_flag_str_id, std::optional<mon_flag>>> monster_flag_undo;
    std::vector<std::pair<species_id, std::optional<species_type>>> species_undo;
    std::vector<std::pair<std::string, std::optional<emit>>> emission_undo;
    std::vector<std::pair<mfaction_str_id, std::optional<monfaction>>>
    monster_faction_undo;
    std::vector<std::pair<std::string, bool>> mutation_type_undo;
    std::vector<std::pair<std::string, std::optional<connect_group>>> connect_group_undo;
    std::vector<std::pair<std::string, std::optional<mutation_category_trait>>>
    mutation_category_undo;
    std::vector<std::pair<trait_id, std::optional<mutation_branch>>> mutation_undo;

    void apply_foundations();
    void apply_behavior();
    void apply_effect_type();
    void apply_sub_body_part();
    void apply_wound_type();
    void apply_body_part();
    void apply_anatomy();
    void apply_body_graph();
    void apply_field_type();
    void apply_monster_attack();
    void apply_weakpoint_set();
    void apply_morale_type();
    void apply_disease_type();
    void apply_wound_fix();
    void apply_monster();
    void apply_monster_scalar_fields( mtype &native, const monster_definition_data &source,
                                      bool inherited, MonsterGenerator &generator ) const;
    void apply_monster_attacks( mtype &native, const monster_definition_data &source,
                                bool inherited ) const;
    static void apply_monster_collections( mtype &native, const monster_definition_data &source,
                                           bool inherited );
    void apply_mutation();
    void apply_finalize();

    creatures_content_apply_phase next_apply_phase =
        creatures_content_apply_phase::foundations;
    mutable bool finalization_validated = false;
    bool wound_fix_registry_dirty = false;
    bool wound_fix_links_dirty = false;

    void validate_core( const runtime &owner_runtime, bool check_engine_state,
                        const creatures_content_validation_index &index ) const;
    void validate_entities( const runtime &owner_runtime, bool check_engine_state,
                            const creatures_content_validation_index &index ) const;

    void append_fingerprint_early( creatures_content_fingerprint_phase phase,
                                   std::uint64_t &state ) const;
    void append_fingerprint_late( creatures_content_fingerprint_phase phase,
                                  std::uint64_t &state ) const;

    void install_builders( sol::table &content );

    bool applied = false;
};

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_IMPL_H
