#pragma once
#ifndef CATA_SRC_CREATURE_HDR_INL_H
#define CATA_SRC_CREATURE_HDR_INL_H

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"

inline bool Creature::is_controlled_in( const player_control_registry & ) const
{
    return false;
}

inline std::string_view Creature::script_actor_kind() const
{
    return "creature";
}

inline std::optional<int> Creature::character_stable_id() const
{
    return std::nullopt;
}

inline std::optional<mtype_id> Creature::monster_type_id() const
{
    return std::nullopt;
}

inline std::optional<uint64_t> Creature::ensure_monster_uid()
{
    return std::nullopt;
}

inline std::string_view Creature::creature_bodytype() const
{
    return "human";
}

inline bool Creature::has_multi_part_anatomy() const
{
    return false;
}

inline bool Creature::is_limb_broken( const bodypart_id & ) const
{
    return false;
}

inline bool Creature::is_grabbing( bodypart_str_id )
{
    return false;
}

inline bool Creature::can_converse_with_player() const
{
    return false;
}

inline std::string Creature::stack_display_name() const
{
    return disp_name();
}

inline bool Creature::is_friendly_monster() const
{
    return false;
}

inline bool Creature::is_hostile_monster_to( const Character & ) const
{
    return false;
}

inline bool Creature::yields_stairs_passage() const
{
    return false;
}

inline bool Creature::matches_gun_targeting_mask( bool, bool, bool ) const
{
    return false;
}

inline bool Creature::counts_for_kill_morale() const
{
    return false;
}

inline bool Creature::was_hit_by_player() const
{
    return false;
}

inline bool Creature::is_monster_of_species( const species_id & ) const
{
    return false;
}

inline bool Creature::can_be_recursively_pushed() const
{
    return false;
}

inline bool Creature::uses_hostile_monster_target_power_bonus() const
{
    return false;
}

inline bool Creature::can_embed_projectile() const
{
    return false;
}

inline bool Creature::wields_gun_item() const
{
    return false;
}

inline float Creature::limb_block_score( const bodypart_id & ) const
{
    return 0.0f;
}

inline std::optional<bool> Creature::monster_ignores_this_attacker( const monster & ) const
{
    return std::nullopt;
}

inline double Creature::ranged_stance_factor() const
{
    return 1.0;
}

inline float Creature::threat_difficulty_rating() const
{
    return 0.0f;
}

inline int Creature::sum_character_part_hp() const
{
    return 0;
}

inline bool Creature::is_hard_to_hit_character() const
{
    return false;
}

inline double Creature::modify_weakpoint_coverage( double base ) const
{
    return base;
}

inline float Creature::weakpoint_attack_skill( const weakpoint_attack & ) const
{
    return 0.0f;
}

inline float Creature::weakpoint_family_proficiency( const Creature & ) const
{
    return 0.0f;
}

inline float Creature::character_family_modifier( const weakpoint_families & ) const
{
    return 0.0f;
}

inline bool Creature::blocks_player_automove_npc() const
{
    return false;
}

inline bool Creature::is_swap_character_priority() const
{
    return false;
}

inline bool Creature::is_guaranteed_hostile_npc() const
{
    return false;
}

inline double Creature::eye_level_stance_multiplier( const map & ) const
{
    return 1.0;
}

inline bool Creature::bypasses_ground_traps() const
{
    return false;
}

inline bool Creature::is_controlling_vehicle( const map &, const vehicle & ) const
{
    return false;
}

inline bool Creature::is_boarded_in_vehicle() const
{
    return false;
}

inline bool Creature::has_dimensional_anchor() const
{
    return false;
}

inline bool Creature::avoids_electric_melee_shock() const
{
    return false;
}

inline bool Creature::apply_blast_character_if_applicable( Creature *, const tripoint_abs_ms &,
        float )
{
    return false;
}

inline bool Creature::check_open_door_schizo_hallucination() const
{
    return false;
}

inline bool Creature::allow_vehicle_door_open_theft( vehicle & ) const
{
    return true;
}

inline bool Creature::is_blocking_other_player_stairs( const Character & ) const
{
    return false;
}

inline bool Creature::is_npc() const
{
    return false;
}

inline bool Creature::is_monster() const
{
    return false;
}

inline Character *Creature::as_character()
{
    return nullptr;
}

inline const Character *Creature::as_character() const
{
    return nullptr;
}

inline npc *Creature::as_npc()
{
    return nullptr;
}

inline const npc *Creature::as_npc() const
{
    return nullptr;
}

inline monster *Creature::as_monster()
{
    return nullptr;
}

inline const monster *Creature::as_monster() const
{
    return nullptr;
}

inline int Creature::posx( const map &here ) const
{
    return pos_bub( here ).x();
}

inline int Creature::posy( const map &here ) const
{
    return pos_bub( here ).y();
}

inline int Creature::posz() const
{
    return pos_abs().z();
}

inline bool Creature::is_immune_field( const field_type_id & ) const
{
    return false;
}

inline bool Creature::check_immunity_data( const field_immunity_data & ) const
{
    return false;
}

inline void Creature::add_effect( const effect &eff, bool force, bool deferred )
{
    add_effect( effect_source::empty(), eff, force, deferred );
}

inline void Creature::add_effect( const efftype_id &eff_id, const time_duration &dur,
                                  bodypart_id bp, bool permanent, int intensity, bool force, bool deferred )
{
    add_effect( effect_source::empty(), eff_id, dur, bp, permanent, intensity, force, deferred );
}

inline void Creature::add_effect( const efftype_id &eff_id, const time_duration &dur,
                                  bool permanent, int intensity, bool force, bool deferred )
{
    add_effect( effect_source::empty(), eff_id, dur, permanent, intensity, force, deferred );
}

template <typename... Args>
inline void Creature::set_value( const std::string &key, Args... args )
{
    set_value( key, diag_value{ std::forward<Args>( args )... } );
}

inline bool Creature::has_flag( const mon_flag_id & ) const
{
    return false;
}

inline bool Creature::has_flag( const flag_id & ) const
{
    return false;
}

inline bool Creature::uncanny_dodge()
{
    return false;
}

inline bool Creature::check_avoid_friendly_fire() const
{
    return false;
}

inline void Creature::set_reachable_zone( int zone )
{
    reachable_zone = zone;
}

inline int Creature::get_reachable_zone() const
{
    return reachable_zone;
}

template<typename ...Args>
inline void Creature::add_msg_if_player( const char *const msg, Args &&... args ) const
{
    return add_msg_if_player( string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_if_player( const std::string &msg, Args &&... args ) const
{
    return add_msg_if_player( string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_if_player( const translation &msg, Args &&... args ) const
{
    return add_msg_if_player( string_format( msg.translated(), std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_if_player( const game_message_params &params, const char *const msg,
        Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player( params, string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_if_player( const game_message_params &params, const std::string &msg,
        Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player( params, string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_if_player( const game_message_params &params, const translation &msg,
        Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player( params, string_format( msg.translated(),
            std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_if_npc( const char *const msg, Args &&... args ) const
{
    return add_msg_if_npc( string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_if_npc( const std::string &msg, Args &&... args ) const
{
    return add_msg_if_npc( string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_if_npc( const translation &msg, Args &&... args ) const
{
    return add_msg_if_npc( string_format( msg.translated(), std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_if_npc( const game_message_params &params, const char *const msg,
                                      Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_npc( params, string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_if_npc( const game_message_params &params, const std::string &msg,
                                      Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_npc( params, string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_if_npc( const game_message_params &params, const translation &msg,
                                      Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_npc( params, string_format( msg.translated(), std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_npc( const char *const player_msg,
        const char *const npc_msg, const Args &... args ) const
{
    return add_msg_player_or_npc( string_format( player_msg, args... ),
                                  string_format( npc_msg, args... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_npc( const std::string &player_msg,
        const std::string &npc_msg, const Args &... args ) const
{
    return add_msg_player_or_npc( string_format( player_msg, args... ),
                                  string_format( npc_msg, args... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_npc( const translation &player_msg,
        const translation &npc_msg, const Args &... args ) const
{
    return add_msg_player_or_npc( string_format( player_msg.translated(), args... ),
                                  string_format( npc_msg.translated(), args... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_npc( const game_message_params &params,
        const char *const player_msg, const char *const npc_msg, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_npc( params, string_format( player_msg, args... ),
                                  string_format( npc_msg, args... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_npc( const game_message_params &params,
        const std::string &player_msg, const std::string &npc_msg, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_npc( params, string_format( player_msg, args... ),
                                  string_format( npc_msg, args... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_npc( const game_message_params &params,
        const translation &player_msg, const translation &npc_msg, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_npc( params, string_format( player_msg.translated(), args... ),
                                  string_format( npc_msg.translated(), args... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_say( const char *const player_msg,
        const char *const npc_speech, const Args &... args ) const
{
    return add_msg_player_or_say( string_format( player_msg, args... ),
                                  string_format( npc_speech, args... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_say( const std::string &player_msg,
        const std::string &npc_speech, const Args &... args ) const
{
    return add_msg_player_or_say( string_format( player_msg, args... ),
                                  string_format( npc_speech, args... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_say( const translation &player_msg,
        const translation &npc_speech, const Args &... args ) const
{
    return add_msg_player_or_say( string_format( player_msg.translated(), args... ),
                                  string_format( npc_speech.translated(), args... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_say( const game_message_params &params,
        const char *const player_msg, const char *const npc_speech, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_say( params, string_format( player_msg, args... ),
                                  string_format( npc_speech, args... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_say( const game_message_params &params,
        const std::string &player_msg, const std::string &npc_speech, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_say( params, string_format( player_msg, args... ),
                                  string_format( npc_speech, args... ) );
}

template<typename ...Args>
inline void Creature::add_msg_player_or_say( const game_message_params &params,
        const translation &player_msg, const translation &npc_speech, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_say( params, string_format( player_msg.translated(), args... ),
                                  string_format( npc_speech.translated(), args... ) );
}

inline bool Creature::has_effect_removed_lua_hook() const
{
    return false;
}

inline double Creature::electric_status_chance_multiplier() const
{
    return 1.0;
}

inline double Creature::apply_electric_pain_multiplier()
{
    return 1.0;
}

inline int Creature::get_longpull_strength() const
{
    return 10;
}

inline int Creature::attack_air_move_cost()
{
    return 100;
}

inline bool Creature::can_dodge_slow_projectile() const
{
    return true;
}

inline int Creature::all_seeing_vision_range() const
{
    return -1;
}

inline bool Creature::is_turret_hostile_target( const Character & ) const
{
    return false;
}

inline std::optional<character_id> Creature::summoner_character_id() const
{
    return std::nullopt;
}

inline int Creature::modify_overkill_damage( int current_hp ) const
{
    return current_hp;
}

inline bool Creature::triggers_monster_character_aggro() const
{
    return false;
}

inline bool Creature::marks_monster_hit_by_player( const Character & ) const
{
    return false;
}

inline int Creature::cut_bleed_bonus_percent() const
{
    return 0;
}

inline bool Creature::is_alive_in_range() const
{
    return true;
}

inline bool Creature::rejects_additional_grab() const
{
    return false;
}

inline bool Creature::on_cot_stumble()
{
    return false;
}

inline void Creature::on_tripwire_trap( map &, const tripoint_bub_ms & )
{
}

inline int Creature::heavy_snare_bash_damage() const
{
    return 10;
}

inline bool Creature::on_dissector_trap_precheck( map &, const tripoint_bub_ms &, bool )
{
    return true;
}

inline Creature::sinkhole_outcome Creature::on_sinkhole_trap_escape( map &,
        const tripoint_bub_ms & )
{
    return sinkhole_outcome::ignored;
}

inline bool Creature::on_map_regen_trap( map &, const tripoint_bub_ms & )
{
    return false;
}

inline void Creature::bind_world( ccb::sim::WorldRuntime *w ) noexcept
{
    world_.bind( w );
}

inline ccb::sim::WorldRuntime *Creature::world() const noexcept
{
    return world_.get();
}

#endif // CATA_SRC_CREATURE_HDR_INL_H
