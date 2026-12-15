#pragma once
#ifndef CATA_SRC_TALKER_DEFAULTS_H
#define CATA_SRC_TALKER_DEFAULTS_H

#include "domains/dialogue/talker.h"

inline bool const_talker::wielded_with_weapon_skill( const skill_id & ) const
{
    return false;
}

inline bool const_talker::wielded_with_item_ammotype( const ammotype & ) const
{
    return false;
}

inline bool const_talker::has_item_with_flag( const flag_id & ) const
{
    return false;
}

inline int const_talker::item_rads( const flag_id &, aggregate_type ) const
{
    return 0;
}

inline units::energy const_talker::power_cur() const
{
    return 0_kJ;
}

inline units::energy const_talker::power_max() const
{
    return 0_kJ;
}

inline int const_talker::mana_cur() const
{
    return 0;
}

inline int const_talker::mana_max() const
{
    return 0;
}

inline int const_talker::morale_cur() const
{
    return 0;
}

inline int const_talker::focus_cur() const
{
    return 0;
}

inline int const_talker::focus_effective_cur() const
{
    return 0;
}

inline int const_talker::get_pkill() const
{
    return 0;
}

inline int const_talker::get_stamina() const
{
    return 0;
}

inline int const_talker::get_stamina_max() const
{
    return 0;
}

inline int const_talker::get_sleep_deprivation() const
{
    return 0;
}

inline int const_talker::get_rad() const
{
    return 0;
}

inline int const_talker::get_anger() const
{
    return 0;
}

inline int const_talker::get_friendly() const
{
    return 0;
}

inline int const_talker::get_difficulty() const
{
    return 0;
}

inline int const_talker::get_kill_xp() const
{
    return 0;
}

inline int const_talker::get_age() const
{
    return 0;
}

inline int const_talker::get_height() const
{
    return 0;
}

inline int const_talker::get_volume() const
{
    return 0;
}

inline int const_talker::get_weight() const
{
    return 0;
}

inline int const_talker::get_npc_trust() const
{
    return 0;
}

inline int const_talker::get_npc_fear() const
{
    return 0;
}

inline int const_talker::get_npc_value() const
{
    return 0;
}

inline int const_talker::get_npc_anger() const
{
    return 0;
}

inline int const_talker::get_ugliness() const
{
    return 0;
}

inline int const_talker::get_bmi_permil() const
{
    return 0;
}

inline const move_mode_id &const_talker::get_move_mode() const
{
    return move_mode_id::NULL_ID();
}

inline int const_talker::get_fine_detail_vision_mod() const
{
    return 0;
}

inline int const_talker::get_health() const
{
    return 0;
}

inline int const_talker::get_daily_health() const
{
    return 0;
}

inline units::temperature const_talker::get_body_temp() const
{
    return 0_K;
}

inline units::temperature_delta const_talker::get_body_temp_delta() const
{
    return 0_C_delta;
}

inline std::vector<bodypart_id> const_talker::get_all_body_parts( get_body_part_flags /* flags */ ) const
{
    return std::vector<bodypart_id>();
}

inline int const_talker::get_part_hp_cur( const bodypart_id & ) const
{
    return 0;
}

inline int const_talker::get_part_hp_max( const bodypart_id & ) const
{
    return 0;
}

inline matec_id const_talker::get_random_technique( Creature const &, bool, bool, bool, const std::vector<matec_id> & ) const
{
    return matec_id();
}

inline bool const_talker::knows_martial_art( const matype_id & ) const
{
    return false;
}

inline bool const_talker::using_martial_art( const matype_id & ) const
{
    return false;
}

inline int const_talker::climate_control_str_heat() const
{
    return 0;
}

inline int const_talker::climate_control_str_chill() const
{
    return 0;
}

inline int const_talker::get_quality( const std::string &, bool ) const
{
    return 0;
}

inline bool const_talker::is_driven() const
{
    return false;
}

inline bool const_talker::is_remote_controlled() const
{
    return false;
}

inline int const_talker::get_vehicle_facing() const
{
    return 0;
}

inline bool const_talker::can_fly() const
{
    return false;
}

inline bool const_talker::is_flying() const
{
    return false;
}

inline bool const_talker::can_float() const
{
    return false;
}

inline bool const_talker::is_floating() const
{
    return false;
}

inline bool const_talker::is_falling() const
{
    return false;
}

inline bool const_talker::is_skidding() const
{
    return false;
}

inline bool const_talker::is_sinking() const
{
    return false;
}

inline bool const_talker::is_on_rails() const
{
    return false;
}

inline int const_talker::get_current_speed() const
{
    return 0;
}

inline int const_talker::get_unloaded_weight() const
{
    return 0;
}

inline int const_talker::get_friendly_passenger_count() const
{
    return 0;
}

inline int const_talker::get_hostile_passenger_count() const
{
    return 0;
}

inline bool const_talker::has_part_flag( const std::string &, bool ) const
{
    return false;
}

inline bool const_talker::is_passenger( Character & ) const
{
    return false;
}

inline bool const_talker::is_in_vehicle() const
{
    return false;
}

inline int const_talker::get_price() const
{
    return 0;
}

inline int const_talker::get_price_postapoc() const
{
    return 0;
}

inline std::unique_ptr<talker> talker::clone() const
{
    return std::make_unique<talker>();
}

inline Character *talker::get_character()
{
    return nullptr;
}

inline npc *talker::get_npc()
{
    return nullptr;
}

inline item_location *talker::get_item()
{
    return nullptr;
}

inline monster *talker::get_monster()
{
    return nullptr;
}

inline Creature *talker::get_creature()
{
    return nullptr;
}

inline computer *talker::get_computer()
{
    return nullptr;
}

inline vehicle *talker::get_vehicle()
{
    return nullptr;
}

inline zone_data *talker::get_zone()
{
    return nullptr;
}

inline void talker::add_effect( const efftype_id &, const time_duration &, const std::string &, bool, bool, int )
{
}

inline std::list<item> talker::use_charges( const itype_id &, int )
{
    return {};
}

inline std::list<item> talker::use_charges( const itype_id &, int, bool )
{
    return {};
}

inline std::list<item> talker::use_amount( const itype_id &, int )
{
    return {};
}

inline std::string talker::give_item_to( bool )
{
    return _( "Nope." );
}

inline bool talker::buy_from( int )
{
    return false;
}

inline bool talker::buy_monster( talker &, const mtype_id &, int, int, bool, const translation & )
{
    return false;
}

inline bool talker::enslave_mind()
{
    return false;
}

inline std::vector<item *> talker::items_with( const std::function<bool( const item & )> & )
{
    return {};
}

#endif // CATA_SRC_TALKER_DEFAULTS_H
