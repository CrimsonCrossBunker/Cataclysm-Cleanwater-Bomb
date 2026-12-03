#pragma once
#ifndef CATA_SRC_MESSAGES_H
#define CATA_SRC_MESSAGES_H

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "color.h"
#include "coords_fwd.h"
#include "debug.h"
#include "enums.h"
#include "string_formatter.h"
#include "translation.h"

class Creature;
class JsonObject;
class JsonOut;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::sim::messages
{

struct display_message_snapshot {
    std::string text_with_count;
    nc_color color;
    bool is_recent = false;
    bool in_cooldown = false;
};

std::vector<std::pair<std::string, std::string>> recent(
            const WorldRuntime *world, size_t count, bool formatted = false );
bool filter( debugmode::debug_filter type );
void push( const WorldRuntime *world, std::string msg );
void push( const WorldRuntime *world, const game_message_params &params, std::string msg );

template<typename ...Args>
inline void push( const WorldRuntime *const world, const std::string &msg, Args &&... args )
{
    return push( world, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void push( const WorldRuntime *const world, const char *const msg, Args &&... args )
{
    return push( world, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void push( const WorldRuntime *const world, const translation &msg, Args &&... args )
{
    return push( world, string_format( msg.translated(), std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void push( const WorldRuntime *const world, const game_message_params &params,
                  const std::string &msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return push( world, params, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void push( const WorldRuntime *const world, const game_message_params &params,
                  const char *const msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return push( world, params, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void push( const WorldRuntime *const world, const game_message_params &params,
                  const translation &msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return push( world, params, string_format( msg.translated(), std::forward<Args>( args )... ) );
}

template<typename ...Args>
inline void push( const WorldRuntime &world, Args &&... args )
{
    return push( &world, std::forward<Args>( args )... );
}

void clear( const WorldRuntime *world );
void deactivate( const WorldRuntime *world );
size_t size( const WorldRuntime *world );
bool has_undisplayed( const WorldRuntime *world );
void display( const WorldRuntime *world );
std::vector<display_message_snapshot> snapshot(
    const WorldRuntime *world, bool &out_log_from_top );
void serialize( const WorldRuntime *world, JsonOut &json );
void deserialize( const WorldRuntime *world, const JsonObject &json );
void bind_world( const WorldRuntime *world ) noexcept;
void emit_debug( const WorldRuntime *world, debugmode::debug_filter type,
                 const std::string &msg );

} // namespace ccb::sim::messages

void add_msg_if_player_sees( const tripoint_bub_ms &target, std::string msg );
void add_msg_if_player_sees( const Creature &target, std::string msg );
void add_msg_if_player_sees( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &target,
                             std::string msg );
template<typename ...Args>
inline void add_msg_if_player_sees( const tripoint_bub_ms &target, const std::string &msg,
                                    Args &&... args )
{
    return add_msg_if_player_sees( target, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const Creature &target, const std::string &msg,
                                    Args &&... args )
{
    return add_msg_if_player_sees( target, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const ccb::sim::WorldRuntime *const world,
                                    const tripoint_bub_ms &target,
                                    const std::string &msg, Args &&... args )
{
    return add_msg_if_player_sees( world, target,
                                   string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const tripoint_bub_ms &target, const char *const msg,
                                    Args &&... args )
{
    return add_msg_if_player_sees( target, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const Creature &target, const char *const msg, Args &&... args )
{
    return add_msg_if_player_sees( target, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const ccb::sim::WorldRuntime *const world,
                                    const tripoint_bub_ms &target,
                                    const char *const msg, Args &&... args )
{
    return add_msg_if_player_sees( world, target,
                                   string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const tripoint_bub_ms &target, const translation &msg,
                                    Args &&... args )
{
    return add_msg_if_player_sees( target, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const Creature &target, const translation &msg,
                                    Args &&... args )
{
    return add_msg_if_player_sees( target, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const ccb::sim::WorldRuntime *const world,
                                    const tripoint_bub_ms &target,
                                    const translation &msg, Args &&... args )
{
    return add_msg_if_player_sees( world, target,
                                   string_format( msg, std::forward<Args>( args )... ) );
}

void add_msg_if_player_sees( const tripoint_bub_ms &target, const game_message_params &params,
                             std::string msg );
void add_msg_if_player_sees( const Creature &target, const game_message_params &params,
                             std::string msg );
void add_msg_if_player_sees( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &target,
                             const game_message_params &params, std::string msg );
template<typename ...Args>
inline void add_msg_if_player_sees( const tripoint_bub_ms &target,
                                    const game_message_params &params,
                                    const std::string &msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player_sees( target, params, string_format( msg,
                                   std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const Creature &target, const game_message_params &params,
                                    const std::string &msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player_sees( target, params, string_format( msg,
                                   std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const ccb::sim::WorldRuntime *const world,
                                    const tripoint_bub_ms &target,
                                    const game_message_params &params,
                                    const std::string &msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player_sees( world, target, params, string_format( msg,
                                   std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const tripoint_bub_ms &target,
                                    const game_message_params &params,
                                    const char *const msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player_sees( target, params, string_format( msg,
                                   std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const Creature &target, const game_message_params &params,
                                    const char *const msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player_sees( target, params, string_format( msg,
                                   std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg_if_player_sees( const ccb::sim::WorldRuntime *const world,
                                    const tripoint_bub_ms &target,
                                    const game_message_params &params,
                                    const char *const msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg_if_player_sees( world, target, params, string_format( msg,
                                   std::forward<Args>( args )... ) );
}

// This function acts as a marker to clang-tidy to enforce no translations
// in developer facing debug messages.
template <typename T>
inline T &&clang_tidy_no_translations( T &&t )
{
    return std::forward<T>( t );
}

#define add_msg_debug_world_if(world_ptr, condition, type, ...)                                         \
    do {                                                                                                \
        if( debug_mode && ccb::sim::messages::filter( type ) && ( condition ) ) {                       \
            std::string cata_dbg_msg = clang_tidy_no_translations( string_format( __VA_ARGS__ ) );      \
            ccb::sim::messages::emit_debug( world_ptr, type, cata_dbg_msg );                            \
            debug_menu::log_debug_msg( type, cata_dbg_msg );                                            \
        }                                                                                               \
    } while( false )

#define add_msg_debug_world(world_ptr, type, ...) \
    add_msg_debug_world_if( world_ptr, true, type, __VA_ARGS__ )

#define add_msg_debug_if(condition, type, ...) \
    add_msg_debug_world_if( nullptr, condition, type, __VA_ARGS__ )

#define add_msg_debug(type, ...) \
    add_msg_debug_if( true, type, __VA_ARGS__ )

namespace debug_menu
{
void log_debug_msg( debugmode::debug_filter type, const std::string &msg );
} // namespace debug_menu

void modify_msg_with_exclamations( std::string &msg, game_message_type type );

#endif // CATA_SRC_MESSAGES_H
