#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_IMPL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_IMPL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_character/types.h" // IWYU pragma: export

namespace cata::lua_platform
{

using namespace character_detail;

struct character_content_transaction::impl {
    impl( std::string owner_id, const std::size_t owner_generation ) :
        owner( std::move( owner_id ) ), generation( owner_generation ),
        token( std::make_shared < owner_token > ( owner_token{ owner, generation,
                handle_lifecycle::building } ) ) {}

    std::string owner;
    std::size_t generation = 0;
    std::shared_ptr < owner_token > token;

    std::vector < profession_registration > professions;
    std::vector<profession_patch> profession_patches;
    std::vector < profession_group_registration > profession_groups;
    std::vector < widget_registration > widgets;
    std::vector<sidebar_extension> sidebar_extensions;
    std::vector < enchantment_registration > enchantments;
    std::vector < bionic_registration > bionics;
    std::vector < spell_registration > spells;
    std::vector < mission_definition_registration > mission_definitions;
    std::vector < profession_item_substitution_registration >
    profession_item_substitutions;
    std::vector < profession_item_bonus_registration > profession_item_bonuses;
    std::vector < technique_registration > techniques;
    std::vector < martial_art_registration > martial_arts;
    std::vector < magic_type_registration > magic_types;
    std::vector < movement_mode_registration > movement_modes;

    std::vector < std::pair < profession_id, std::optional<profession>>> profession_undo;
    std::vector < std::pair < profession_group_id, std::optional<profession_group>>>
    profession_group_undo;
    std::vector < std::pair < widget_id, std::optional<widget>>> widget_undo;
    std::vector < std::pair < enchantment_id, std::optional<enchantment>>> enchantment_undo;
    std::vector < std::pair < bionic_id, std::optional<bionic_data>>> bionic_undo;
    std::vector < std::pair < spell_id, std::optional<spell_type>>> spell_undo;
    std::vector < std::pair < mission_type_id, std::optional<mission_type>>>
    mission_definition_undo;
    std::optional < detail::profession_item_substitution_native_snapshot >
    profession_item_substitution_undo;
    std::vector < std::pair < matec_id, std::optional<ma_technique>>> technique_undo;
    std::vector < std::pair < matype_id, std::optional<martialart>>> martial_art_undo;
    std::vector < std::pair < magic_type_id, std::optional<magic_type>>> magic_type_undo;
    std::vector < std::pair < move_mode_id, std::optional<move_mode>>> movement_mode_undo;

    character_content_apply_phase next_apply_phase =
        character_content_apply_phase::profession;
    std::size_t applied_phase_count = 0;
    mutable bool finalization_validated = false;
    void install_profession( sol::table &content );
    void install_profession_group( sol::table &content );
    void install_widget( sol::table &content );
    void install_enchantment( sol::table &content );
    void install_bionic( sol::table &content );
    void install_spell( sol::table &content );
    void install_mission( sol::table &content );
    void install_profession_item_substitution( sol::table &content );
    void install_profession_item_bonus( sol::table &content );
    void install_technique( sol::table &content );
    void install_martial_art( sol::table &content );
    void install_magic_type( sol::table &content );
    void install_movement_mode( sol::table &content );

    void apply_profession();
    void apply_profession_group();
    void apply_widget();
    void apply_enchantment();
    void apply_bionic();
    void apply_spell();
    void apply_mission_definition();
    void apply_profession_item();
    void apply_technique();
    void apply_martial_art();
    void apply_magic_type();
    void apply_movement_mode();


    void validate_professions_and_widgets( const runtime &owner_runtime, bool check_engine_state,
                                           const character_content_validation_index &index ) const;
    void validate_sidebar_extensions_and_cycles( bool check_engine_state,
            const std::set<std::string> &widget_ids ) const;
    void validate_enchantments_and_bionics( const runtime &owner_runtime, bool check_engine_state,
                                            const character_content_validation_index &index ) const;
    void validate_spells_and_missions( const runtime &owner_runtime, bool check_engine_state,
                                       const character_content_validation_index &index ) const;
    void validate_combat_and_movement( const runtime &owner_runtime, bool check_engine_state,
                                       const character_content_validation_index &index ) const;

    void append_fingerprint_early( character_content_fingerprint_phase phase,
                                   std::uint64_t &state ) const;
    void append_fingerprint_late( character_content_fingerprint_phase phase,
                                  std::uint64_t &state ) const;

    bool applied = false;
};

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_IMPL_H
