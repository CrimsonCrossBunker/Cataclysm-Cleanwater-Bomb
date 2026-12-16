#pragma once
#ifndef CATA_SRC_TALKER_CONST_STATE_DEFAULTS_H
#define CATA_SRC_TALKER_CONST_STATE_DEFAULTS_H

#include "domains/dialogue/talker.h"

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

inline std::vector<mission *> const_talker::available_missions() const
{
    return {};
}

inline std::vector<mission *> const_talker::assigned_missions() const
{
    return {};
}

inline mission *const_talker::selected_mission() const
{
    return nullptr;
}

inline faction *const_talker::get_faction() const
{
    return nullptr;
}

inline bool const_talker::is_following() const
{
    return false;
}

inline bool const_talker::is_friendly( const Character & ) const
{
    return false;
}

inline bool const_talker::is_player_ally() const
{
    return false;
}

inline bool const_talker::turned_hostile() const
{
    return false;
}

inline bool const_talker::is_enemy() const
{
    return false;
}

inline bool const_talker::has_ai_rule( const std::string &, const std::string & ) const
{
    return false;
}

inline std::string const_talker::get_job_description() const
{
    return "";
}

inline std::string const_talker::evaluation_by( const_talker const & ) const
{
    return "";
}

inline std::string const_talker::view_personality_traits() const
{
    return "";
}

inline std::string const_talker::short_description() const
{
    return "";
}

inline bool const_talker::has_activity() const
{
    return false;
}

inline bool const_talker::is_mounted() const
{
    return false;
}

inline bool const_talker::is_myclass( const npc_class_id & ) const
{
    return false;
}

inline int const_talker::get_activity_level() const
{
    return 0;
}

inline int const_talker::get_sleepiness() const
{
    return 0;
}

inline int const_talker::get_hunger() const
{
    return 0;
}

inline int const_talker::get_thirst() const
{
    return 0;
}

inline int const_talker::get_instant_thirst() const
{
    return 0;
}

inline int const_talker::get_oxygen() const
{
    return 0;
}

inline int const_talker::get_oxygen_max() const
{
    return 0;
}

inline int const_talker::get_stored_kcal() const
{
    return 0;
}

inline int const_talker::get_healthy_kcal() const
{
    return 0;
}

inline int const_talker::get_size() const
{
    return 0;
}

inline int const_talker::get_stim() const
{
    return 0;
}

inline int const_talker::get_sensitive() const
{
    return 100;
}

inline int const_talker::get_sensitive_mod() const
{
    return 100;
}

inline int const_talker::get_addiction_intensity( const addiction_id & ) const
{
    return 0;
}

inline int const_talker::get_addiction_turns( const addiction_id & ) const
{
    return 0;
}

inline bool const_talker::is_in_control_of( const vehicle & ) const
{
    return false;
}

inline std::string const_talker::opinion_text() const
{
    return "";
}

inline bool const_talker::is_safe() const
{
    return true;
}

inline int const_talker::pain_cur() const
{
    return 0;
}

inline int const_talker::perceived_pain_cur() const
{
    return 0;
}

inline int const_talker::attack_speed() const
{
    return 0;
}

inline int const_talker::get_speed() const
{
    return 0;
}

inline dealt_damage_instance const_talker::deal_damage( Creature *, bodypart_id, const damage_instance & ) const
{
    return dealt_damage_instance();
}

inline double const_talker::armor_at( damage_type_id &, bodypart_id & ) const
{
    return 0;
}

inline int const_talker::coverage_at( bodypart_id & ) const
{
    return 0;
}

inline int const_talker::encumbrance_at( bodypart_id & ) const
{
    return 0;
}

inline bool const_talker::worn_with_flag( const flag_id &, const bodypart_id & ) const
{
    return false;
}

inline bool const_talker::wielded_with_flag( const flag_id & ) const
{
    return false;
}

inline bool const_talker::wielded_with_weapon_category( const weapon_category_id & ) const
{
    return false;
}

#endif // CATA_SRC_TALKER_CONST_STATE_DEFAULTS_H
