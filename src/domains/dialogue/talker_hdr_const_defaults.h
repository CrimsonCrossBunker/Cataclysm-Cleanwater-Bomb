#pragma once
#ifndef CATA_SRC_TALKER_HDR_CONST_DEFAULTS_H
#define CATA_SRC_TALKER_HDR_CONST_DEFAULTS_H

#include "domains/dialogue/talker.h"

inline std::unique_ptr<const_talker> const_talker::const_clone() const
{
    return std::make_unique<const_talker>();
}

inline bool const_talker::is_valid() const
{
    return true;
}

inline Character const *const_talker::get_const_character() const
{
    return nullptr;
}

inline npc const *const_talker::get_const_npc() const
{
    return nullptr;
}

inline item_location const *const_talker::get_const_item() const
{
    return nullptr;
}

inline monster const *const_talker::get_const_monster() const
{
    return nullptr;
}

inline Creature const *const_talker::get_const_creature() const
{
    return nullptr;
}

inline computer const *const_talker::get_const_computer() const
{
    return nullptr;
}

inline vehicle const *const_talker::get_const_vehicle() const
{
    return nullptr;
}

inline ccb::sim::WorldRuntime *const_talker::world() const noexcept
{
    return nullptr;
}

inline zone_data const *const_talker::get_const_zone() const
{
    return nullptr;
}

inline std::string const_talker::disp_name() const
{
    return "";
}

inline std::string const_talker::get_name() const
{
    return "";
}

inline character_id const_talker::getID() const
{
    return character_id( 0 );
}

inline bool const_talker::is_male() const
{
    return false;
}

inline std::vector<std::string> const_talker::get_grammatical_genders() const
{
    return {};
}

inline int const_talker::posx( const map & ) const
{
    return 0;
}

inline int const_talker::posy( const map & ) const
{
    return 0;
}

inline int const_talker::posz() const
{
    return 0;
}

inline tripoint_bub_ms const_talker::pos_bub( const map & ) const
{
    return {};
}

inline tripoint_abs_ms const_talker::pos_abs() const
{
    return {};
}

inline tripoint_abs_omt const_talker::pos_abs_omt() const
{
    return {};
}

inline std::string const_talker::distance_to_goal() const
{
    return "";
}

inline bool const_talker::will_talk_to_u( const Character &, bool ) const
{
    return false;
}

inline std::vector<std::string> const_talker::get_topics( bool ) const
{
    return {};
}

inline bool const_talker::check_hostile_response( int ) const
{
    return false;
}

inline int const_talker::parse_mod( const std::string &, int ) const
{
    return 0;
}

inline int const_talker::trial_chance_mod( const std::string & ) const
{
    return 0;
}

inline int const_talker::get_cur_hp( const bodypart_id & ) const
{
    return 0;
}

inline int const_talker::get_degradation() const
{
    return 0;
}

inline int const_talker::get_hp_max( const bodypart_id & ) const
{
    return 0;
}

inline int const_talker::get_count() const
{
    return 0;
}

inline units::temperature const_talker::get_cur_part_temp( const bodypart_id & ) const
{
    return 0_K;
}

inline bool const_talker::get_is_alive() const
{
    return false;
}

inline bool const_talker::is_warm() const
{
    return false;
}

inline int const_talker::get_artifact_resonance() const
{
    return 0;
}

inline double const_talker::get_enchant_custom_value( const std::string &, double base ) const
{
    return base;
}

inline int const_talker::str_cur() const
{
    return 0;
}

inline int const_talker::dex_cur() const
{
    return 0;
}

inline int const_talker::int_cur() const
{
    return 0;
}

inline int const_talker::per_cur() const
{
    return 0;
}

inline int const_talker::get_str_max() const
{
    return 0;
}

inline int const_talker::get_dex_max() const
{
    return 0;
}

inline int const_talker::get_int_max() const
{
    return 0;
}

inline int const_talker::get_per_max() const
{
    return 0;
}

inline int const_talker::get_str_bonus() const
{
    return 0;
}

inline int const_talker::get_dex_bonus() const
{
    return 0;
}

inline int const_talker::get_int_bonus() const
{
    return 0;
}

inline int const_talker::get_per_bonus() const
{
    return 0;
}

inline int const_talker::get_skill_level( const skill_id & ) const
{
    return 0;
}

inline int const_talker::get_skill_exp( const skill_id &, bool ) const
{
    return 0;
}

inline int const_talker::get_spell_level( const trait_id & ) const
{
    return 0;
}

inline int const_talker::get_spell_level( const spell_id & ) const
{
    return 0;
}

inline int const_talker::get_spell_difficulty( const spell_id &, bool ) const
{
    return 0;
}

inline int const_talker::get_spell_exp( const spell_id & ) const
{
    return 0;
}

inline int const_talker::get_highest_spell_level() const
{
    return 0;
}

inline int const_talker::get_spell_count( const trait_id & ) const
{
    return 0;
}

inline int const_talker::get_spell_sum( const trait_id &, int ) const
{
    return 0;
}

inline bool const_talker::has_trait( const trait_id & ) const
{
    return false;
}

inline int const_talker::get_total_in_category( const mutation_category_id &, enum mut_count_type ) const
{
    return 0;
}

inline int const_talker::get_total_in_category_char_has( const mutation_category_id &, enum mut_count_type ) const
{
    return 0;
}

inline bool const_talker::is_trait_purifiable( const trait_id & ) const
{
    return false;
}

inline bool const_talker::has_recipe( const recipe_id & ) const
{
    return false;
}

inline int const_talker::get_daily_calories( int, std::string const & ) const
{
    return 0;
}

inline bool const_talker::has_flag( const json_character_flag & ) const
{
    return false;
}

inline bool const_talker::has_species( const species_id & ) const
{
    return false;
}

inline bool const_talker::bodytype( const bodytype_id & ) const
{
    return false;
}

inline int const_talker::get_grab_strength() const
{
    return 0;
}

inline bool const_talker::crossed_threshold() const
{
    return false;
}

inline int const_talker::num_bionics() const
{
    return 0;
}

inline bool const_talker::has_max_power() const
{
    return false;
}

inline bool const_talker::has_bionic( const bionic_id & ) const
{
    return false;
}

inline bool const_talker::knows_spell( const spell_id & ) const
{
    return false;
}

inline bool const_talker::knows_proficiency( const proficiency_id & ) const
{
    return false;
}

inline time_duration const_talker::proficiency_practiced_time( const proficiency_id & ) const
{
    return 0_seconds;
}

inline std::vector<skill_id> const_talker::skills_offered_to( const_talker const & ) const
{
    return {};
}

inline std::vector<skill_id> const_talker::skills_teacheable() const
{
    return {};
}

inline std::string const_talker::skill_seminar_text( const skill_id & ) const
{
    return {};
}

inline std::string const_talker::skill_training_text( const_talker const &, const skill_id & ) const
{
    return {};
}

inline std::vector<proficiency_id> const_talker::proficiencies_teacheable() const
{
    return {};
}

inline std::vector<proficiency_id> const_talker::proficiencies_offered_to( const_talker const & ) const
{
    return {};
}

inline std::string const_talker::proficiency_seminar_text( const proficiency_id & ) const
{
    return {};
}

inline std::string const_talker::proficiency_training_text( const_talker const &, const proficiency_id & ) const
{
    return {};
}

inline bool const_talker::has_chosen_training() const
{
    return false;
}

inline skill_id const_talker::chosen_training_skill() const
{
    return skill_id();
}

inline matype_id const_talker::chosen_training_style() const
{
    return matype_id();
}

inline spell_id const_talker::chosen_training_spell() const
{
    return spell_id();
}

inline proficiency_id const_talker::chosen_training_proficiency() const
{
    return proficiency_id();
}

inline std::vector<matype_id> const_talker::styles_teacheable() const
{
    return {};
}

inline std::vector<matype_id> const_talker::styles_offered_to( const_talker const & ) const
{
    return {};
}

inline std::string const_talker::style_seminar_text( const matype_id & ) const
{
    return {};
}

inline std::string const_talker::style_training_text( const_talker const &, const matype_id & ) const
{
    return {};
}

inline std::vector<spell_id> const_talker::spells_teacheable() const
{
    return {};
}

inline std::vector<spell_id> const_talker::spells_offered_to( const_talker const & ) const
{
    return {};
}

inline std::string const_talker::spell_seminar_text( const spell_id & ) const
{
    return {};
}

inline std::string const_talker::spell_training_text( const_talker const &, const spell_id & ) const
{
    return {};
}

inline bool const_talker::has_effect( const efftype_id &, const bodypart_id & ) const
{
    return false;
}

inline effect const_talker::get_effect( const efftype_id &, const bodypart_id & ) const
{
    return effect::null_effect;
}

inline float const_talker::get_limb_score( const limb_score_id & /*score*/, const bp_type & /*bp*/ ) const
{
    return 0.0;
}

inline bool const_talker::is_deaf() const
{
    return false;
}

inline bool const_talker::can_see() const
{
    return false;
}

inline bool const_talker::can_see_location( const tripoint_bub_ms & ) const
{
    return false;
}

inline bool const_talker::is_mute() const
{
    return false;
}

inline diag_value const *const_talker::maybe_get_value( const std::string & ) const
{
    return nullptr;
}

inline bool const_talker::is_wearing( const itype_id & ) const
{
    return false;
}

inline int const_talker::charges_of( const itype_id & ) const
{
    return 0;
}

inline bool const_talker::has_charges( const itype_id &, int ) const
{
    return false;
}

inline bool const_talker::has_charges( const itype_id &, int, bool ) const
{
    return false;
}

inline bool const_talker::has_amount( const itype_id &, int ) const
{
    return false;
}

inline int const_talker::get_amount( const itype_id & ) const
{
    return 0;
}

inline int const_talker::value( const item & ) const
{
    return 0;
}

inline int const_talker::cash() const
{
    return 0;
}

inline int const_talker::debt() const
{
    return 0;
}

inline int const_talker::sold() const
{
    return 0;
}

inline std::vector<const item *> const_talker::const_items_with( const std::function<bool( const item & )> & ) const
{
    return {};
}

inline bool const_talker::unarmed_attack() const
{
    return false;
}

inline bool const_talker::can_stash_weapon() const
{
    return false;
}

inline bool const_talker::has_stolen_item( const_talker const & ) const
{
    return false;
}

inline int const_talker::cash_to_favor( int ) const
{
    return 0;
}

inline bool const_talker::has_software( const itype_id &, int, const itype_id & ) const
{
    return false;
}

#endif // CATA_SRC_TALKER_HDR_CONST_DEFAULTS_H
