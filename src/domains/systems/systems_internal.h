#pragma once
#ifndef CATA_SRC_DOMAINS_SYSTEMS_SYSTEMS_INTERNAL_H
#define CATA_SRC_DOMAINS_SYSTEMS_SYSTEMS_INTERNAL_H

#include <set> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/character/bionics.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "domains/systems/color.h" // IWYU pragma: export
#include "domains/dialogue/condition.h" // IWYU pragma: export
#include "domains/systems/magic.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

class JsonObject;

namespace ccb::internal::condition_split
{
bodypart_id get_bp_from_str( const std::string &ctxt );
} // namespace ccb::internal::condition_split

namespace conditional_fun
{
conditional_t::func f_has_any_trait( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_trait( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_is_trait_purifiable( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_has_visible_trait( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_has_profession( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_martial_art( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_flag( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_part_flag( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_species( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_bodytype( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_activity( bool is_npc );
conditional_t::func f_has_activity( const JsonObject &, std::string_view, bool is_npc );
conditional_t::func f_has_proficiency( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_is_riding( bool is_npc );
conditional_t::func f_is_riding( const JsonObject &, std::string_view, bool is_npc );
conditional_t::func f_npc_has_class( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_u_has_mission( const JsonObject &jo, std::string_view member );
conditional_t::func f_u_monsters_in_direction( const JsonObject &jo, std::string_view member );
conditional_t::func f_u_safe_mode_trigger( const JsonObject &jo, std::string_view member );
conditional_t::func f_has_strength( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_dexterity( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_intelligence( const JsonObject &jo, std::string_view member,
                                        bool is_npc );
conditional_t::func f_has_perception( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_part_temp( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_is_wearing( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func current_dimension( const JsonObject &jo, std::string_view member );
conditional_t::func f_has_item( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_items( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_items_sum( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_item_with_flag( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_has_item_category( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_has_software( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_bionics( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_any_effect( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_effect( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_need( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_at_om_location( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_overmap_at_point( const JsonObject &jo, std::string_view member );
conditional_t::func f_near_om_location( const JsonObject &jo, std::string_view member,
                                        bool is_npc );
conditional_t::func f_expects_vars( const JsonObject &jo, std::string_view member );
conditional_t::func f_npc_role_nearby( const JsonObject &jo, std::string_view member );
conditional_t::func f_npc_is_travelling( bool is_npc );
conditional_t::func f_npc_allies( const JsonObject &jo, std::string_view member );
conditional_t::func f_npc_allies_global( const JsonObject &jo, std::string_view member );
conditional_t::func f_u_has_cash( const JsonObject &jo, std::string_view member );
conditional_t::func f_u_are_owed( const JsonObject &jo, std::string_view member );
conditional_t::func f_npc_aim_rule( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_npc_engagement_rule( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_npc_cbm_reserve_rule( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_npc_cbm_recharge_rule( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_npc_rule( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_npc_override( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_is_season( const JsonObject &jo, std::string_view member );
conditional_t::func f_mission_goal( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_is_gender( bool is_male, bool is_npc );
conditional_t::func f_is_male( bool is_npc );
conditional_t::func f_is_female( bool is_npc );
conditional_t::func f_is_alive( bool is_npc );
conditional_t::func f_is_warm( bool is_npc );
conditional_t::func f_exists( bool is_npc );
conditional_t::func f_is_avatar( bool is_npc );
conditional_t::func f_is_npc( bool is_npc );
conditional_t::func f_is_character( bool is_npc );
conditional_t::func f_is_monster( bool is_npc );
conditional_t::func f_is_item( bool is_npc );
conditional_t::func f_is_furniture( bool is_npc );
conditional_t::func f_is_vehicle( bool is_npc );
conditional_t::func f_vehicle_owned_by_avatar( bool is_npc );
conditional_t::func f_player_see( bool is_npc );
conditional_t::func f_see_opposite( bool is_npc );
conditional_t::func f_see_opposite_coordinates( bool is_npc );
conditional_t::func f_has_alpha();
conditional_t::func f_has_beta();
conditional_t::func f_is_driven( bool is_npc );
conditional_t::func f_is_remote_controlled( bool is_npc );
conditional_t::func f_can_fly( bool is_npc );
conditional_t::func f_is_flying( bool is_npc );
conditional_t::func f_can_float( bool is_npc );
conditional_t::func f_is_floating( bool is_npc );
conditional_t::func f_is_falling( bool is_npc );
conditional_t::func f_is_skidding( bool is_npc );
conditional_t::func f_is_sinking( bool is_npc );
conditional_t::func f_is_on_rails( bool is_npc );
conditional_t::func f_is_avatar_passenger( bool is_npc );
conditional_t::func f_is_in_vehicle( bool is_npc );
conditional_t::func f_no_assigned_mission();
conditional_t::func f_has_assigned_mission();
conditional_t::func f_has_many_assigned_missions();
conditional_t::func f_no_available_mission( bool is_npc );
conditional_t::func f_has_available_mission( bool is_npc );
conditional_t::func f_has_many_available_missions( bool is_npc );
conditional_t::func f_mission_complete( bool is_npc );
conditional_t::func f_mission_incomplete( bool is_npc );
conditional_t::func f_mission_failed( bool is_npc );
conditional_t::func f_npc_service( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_npc_available( bool is_npc );
conditional_t::func f_npc_following( bool is_npc );
conditional_t::func f_npc_friend( bool is_npc );
conditional_t::func f_npc_hostile( bool is_npc );
conditional_t::func f_npc_train_skills( bool is_npc );
conditional_t::func f_npc_train_styles( bool is_npc );
conditional_t::func f_npc_train_spells( bool is_npc );
conditional_t::func f_follower_present( const JsonObject &jo, std::string_view member );
conditional_t::func f_at_safe_space( bool is_npc );
conditional_t::func f_can_stow_weapon( bool is_npc );
conditional_t::func f_can_drop_weapon( bool is_npc );
conditional_t::func f_has_weapon( bool is_npc );
conditional_t::func f_is_controlling_vehicle( bool is_npc );
conditional_t::func f_is_driving( bool is_npc );
conditional_t::func f_has_stolen_item( bool /*is_npc*/ );
conditional_t::func f_is_day();
conditional_t::func f_is_outside( bool is_npc );
conditional_t::func f_tile_is_outside( const JsonObject &jo, std::string_view member );
conditional_t::func f_is_underwater( bool is_npc );
conditional_t::func f_one_in_chance( const JsonObject &jo, std::string_view member );
conditional_t::func f_line_of_sight( const JsonObject &jo, std::string_view member );
conditional_t::func f_query( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_x_in_y_chance( const JsonObject &jo, std::string_view member );
conditional_t::func f_is_weather( const JsonObject &jo, std::string_view member );
conditional_t::func f_map_ter_furn_with_flag( const JsonObject &jo, std::string_view member );
conditional_t::func f_map_is_passable( const JsonObject &jo, std::string_view member );
conditional_t::func f_map_ter_furn_id( const JsonObject &jo, std::string_view member );
conditional_t::func f_map_in_city( const JsonObject &jo, std::string_view member );
conditional_t::func f_map_is_outside( const JsonObject &jo, std::string_view member );
conditional_t::func f_mod_is_loaded( const JsonObject &jo, std::string_view member );
conditional_t::func f_has_faction_trust( const JsonObject &jo, std::string_view member );
conditional_t::func f_compare_string( const JsonObject &jo, std::string_view member );
conditional_t::func f_compare_string_match_all( const JsonObject &jo, std::string_view member );
conditional_t::func f_get_condition( const JsonObject &jo, std::string_view member );
conditional_t::func f_test_eoc( const JsonObject &jo, std::string_view member );
conditional_t::func f_has_ammo();
conditional_t::func f_math( const JsonObject &jo, std::string_view member );
conditional_t::func f_u_has_camp();
conditional_t::func f_npc_has_assigned_camp();
conditional_t::func f_has_pickup_list( bool is_npc );
conditional_t::func f_is_by_radio();
conditional_t::func f_has_reason();
conditional_t::func f_roll_contested( const JsonObject &jo, std::string_view member );
conditional_t::func f_u_know_recipe( const JsonObject &jo, std::string_view member );
conditional_t::func f_mission_has_generic_rewards();
conditional_t::func f_has_worn_with_flag( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_has_wielded_with_flag( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_has_wielded_with_weapon_category( const JsonObject &jo,
        std::string_view member, bool is_npc );
conditional_t::func f_has_wielded_with_skill( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_has_wielded_with_ammotype( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_can_see( bool is_npc );
conditional_t::func f_is_deaf( bool is_npc );
conditional_t::func f_is_on_terrain( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_is_on_furniture( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_is_on_terrain_with_flag( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_is_on_furniture_with_flag( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_is_in_field( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_has_move_mode( const JsonObject &jo, std::string_view member, bool is_npc );
conditional_t::func f_can_see_location( const JsonObject &jo, std::string_view member,
                                        bool is_npc );
conditional_t::func f_using_martial_art( const JsonObject &jo, std::string_view member,
        bool is_npc );
conditional_t::func f_is_rotten();
} // namespace conditional_fun

struct Character::bionic_fuels {
    std::vector<vehicle *> connected_vehicles;
    std::vector<item *> connected_solar;
    std::vector<item *> connected_fuel;
    bool can_be_on = true;
};

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::bionics_split
{
int prompt_bio_remote_choice( ccb::sim::WorldRuntime *world );
const std::vector<bionic_id> &faulty_bionics_list();
int bionic_manip_cos( const Character &char_self, float adjusted_skill, int bionic_difficulty );
} // namespace ccb::internal::bionics_split

namespace ccb::internal::magic_split
{
void blood_magic( Character *you, int cost );
std::string moves_to_string( int moves );
std::string target_to_string( spell_target data );

struct spell_display_summary {
    std::string aoe_line;
    std::string effect_prefix;
    std::string effect_text;
    nc_color effect_color = c_white;
};
spell_display_summary build_spell_display_summary( const spell &sp, const Character &pc );

struct spellbook_effect_labels {
    std::string damage_string;
    std::string aoe_string;
    bool has_damage_type = false;
};
spellbook_effect_labels build_spellbook_effect_labels( const spell_type &sp,
        const spell &fake_sp, const dialogue &d );

enum class minmax_row_type {
    DURATION,
    ENERGY,
    DEFAULT
};

struct minmax_row_strings {
    bool skip = false;
    bool draw_inc = false;
    std::string min_str;
    std::string inc_str;
    std::string max_str;
};

minmax_row_strings build_minmax_row_strings( const dialogue &d, const dbl_or_var &min_d,
        const dbl_or_var &inc_d, const dbl_or_var &max_d, minmax_row_type type,
        bool check_minmax, bool absolute, const spell_type *sp );
const std::set<int> &reserved_spell_invlets();
} // namespace ccb::internal::magic_split

#endif // CATA_SRC_DOMAINS_SYSTEMS_SYSTEMS_INTERNAL_H
