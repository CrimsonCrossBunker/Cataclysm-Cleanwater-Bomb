#pragma once
#ifndef CATA_SRC_CREATURE_INLINE_H
#define CATA_SRC_CREATURE_INLINE_H

#include <string>
#include <utility>

#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"

inline std::string Creature::stack_display_name() const
{
    return disp_name();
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

inline void Creature::set_reachable_zone( int zone )
{
    reachable_zone = zone;
}

inline int Creature::get_reachable_zone() const
{
    return reachable_zone;
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_player( const char *const msg, Args &&... args ) const
{
    return add_msg_if_player( string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_player( const std::string &msg, Args &&... args ) const
{
    return add_msg_if_player( string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_player( const translation &msg, Args &&... args ) const
{
    return add_msg_if_player( string_format( msg.translated(), std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_player( const game_message_params &params,
        const char *const msg, Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player( params, string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_player( const game_message_params &params,
        const std::string &msg, Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player( params, string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_player( const game_message_params &params,
        const translation &msg, Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player( params, string_format( msg.translated(),
                              std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_npc( const char *const msg, Args &&... args ) const
{
    return add_msg_if_npc( string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_npc( const std::string &msg, Args &&... args ) const
{
    return add_msg_if_npc( string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_npc( const translation &msg, Args &&... args ) const
{
    return add_msg_if_npc( string_format( msg.translated(), std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_npc( const game_message_params &params,
        const char *const msg, Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_npc( params, string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_npc( const game_message_params &params,
        const std::string &msg, Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_npc( params, string_format( msg, std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_if_npc( const game_message_params &params,
        const translation &msg, Args &&... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_npc( params, string_format( msg.translated(),
                           std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_npc( const char *const player_msg,
        const char *const npc_msg, const Args &... args ) const
{
    return add_msg_player_or_npc( string_format( player_msg, args... ),
                                  string_format( npc_msg, args... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_npc( const std::string &player_msg,
        const std::string &npc_msg, const Args &... args ) const
{
    return add_msg_player_or_npc( string_format( player_msg, args... ),
                                  string_format( npc_msg, args... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_npc( const translation &player_msg,
        const translation &npc_msg, const Args &... args ) const
{
    return add_msg_player_or_npc( string_format( player_msg.translated(), args... ),
                                  string_format( npc_msg.translated(), args... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_npc( const game_message_params &params,
        const char *const player_msg, const char *const npc_msg, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_npc( params, string_format( player_msg, args... ),
                                  string_format( npc_msg, args... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_npc( const game_message_params &params,
        const std::string &player_msg, const std::string &npc_msg, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_npc( params, string_format( player_msg, args... ),
                                  string_format( npc_msg, args... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_npc( const game_message_params &params,
        const translation &player_msg, const translation &npc_msg, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_npc( params, string_format( player_msg.translated(), args... ),
                                  string_format( npc_msg.translated(), args... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_say( const char *const player_msg,
        const char *const npc_speech, const Args &... args ) const
{
    return add_msg_player_or_say( string_format( player_msg, args... ),
                                  string_format( npc_speech, args... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_say( const std::string &player_msg,
        const std::string &npc_speech, const Args &... args ) const
{
    return add_msg_player_or_say( string_format( player_msg, args... ),
                                  string_format( npc_speech, args... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_say( const translation &player_msg,
        const translation &npc_speech, const Args &... args ) const
{
    return add_msg_player_or_say( string_format( player_msg.translated(), args... ),
                                  string_format( npc_speech.translated(), args... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_say( const game_message_params &params,
        const char *const player_msg, const char *const npc_speech, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_say( params, string_format( player_msg, args... ),
                                  string_format( npc_speech, args... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_say( const game_message_params &params,
        const std::string &player_msg, const std::string &npc_speech, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_say( params, string_format( player_msg, args... ),
                                  string_format( npc_speech, args... ) );
}

template<typename ...Args>
inline void creature_hooks::add_msg_player_or_say( const game_message_params &params,
        const translation &player_msg, const translation &npc_speech, const Args &... args ) const
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_player_or_say( params, string_format( player_msg.translated(), args... ),
                                  string_format( npc_speech.translated(), args... ) );
}

inline void Creature::bind_world( ccb::sim::WorldRuntime *w ) noexcept
{
    world_.bind( w );
}

inline ccb::sim::WorldRuntime *Creature::world() const noexcept
{
    return world_.get();
}

#endif // CATA_SRC_CREATURE_INLINE_H
