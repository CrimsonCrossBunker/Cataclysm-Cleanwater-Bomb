#pragma once
#ifndef CATA_SRC_DEBUG_MENU_H
#define CATA_SRC_DEBUG_MENU_H

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/coordinates.h"  // IWYU pragma: keep
#include "domains/systems/debug_menu_types.h"  // IWYU pragma: export
#include "domains/systems/type_id.h"

class Character;
class Creature;
struct mongroup;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace debug_menu
{

void wisheffect( Creature &p );
void wishitem( Character *you = nullptr );
void wishitem( Character *you, const tripoint_bub_ms & );
// Shows a menu to debug item groups. Spawns items if test is false, otherwise displays would be spawned items.
void wishitemgroup( bool test );
void wishmonster( const std::optional<tripoint_bub_ms> &p );
void wishmonstergroup( tripoint_abs_omt &loc );
void wishmonstergroup_mon_selection( mongroup &group );
void wishmutate( Character *you );
void wishbionics( Character *you );
/*
 * Set skill on any Character object; player character or NPC
 * Can change skill theory level
 */
void wishskill( Character *you, bool change_theory = false );
/*
 * Set proficiency on any Character object; player character or NPC
 */
void wishproficiency( Character *you );

void debug();
bool teleport_to_overmap( tripoint_abs_omt where );
void execute_action( debug_menu_index action );
void open_console();

void export_save_archive_and_game_report( ccb::sim::WorldRuntime *rt );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void export_save_archive_and_game_report();
bool should_exclude_from_min_archive( const std::filesystem::path &dep, bool &disable_recursion );
void show_game_report( const ccb::sim::WorldRuntime *rt );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void show_game_report();
void normalize_body( Character &u );
const std::vector<trait_id> &get_setup_traits();

void do_debug_quick_setup( ccb::sim::WorldRuntime *rt );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void do_debug_quick_setup();

/* Splits a string by @param delimiter and push_back's the elements into _Container */
template<typename Container>
Container string_to_iterable( const std::string_view str, const std::string_view delimiter )
{
    Container res;

    size_t pos = 0;
    size_t start = 0;
    while( ( pos = str.find( delimiter, start ) ) != std::string::npos ) {
        if( pos > start ) {
            res.emplace_back( str.substr( start, pos - start ) );
        }
        start = pos + delimiter.length();
    }
    if( start != str.length() ) {
        res.emplace_back( str.substr( start, str.length() - start ) );
    }

    return res;
}

bool is_debug_character( const ccb::sim::WorldRuntime *rt );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_debug_character();
void prompt_map_reveal( const std::optional<tripoint_abs_omt> &p = std::nullopt );
void map_reveal( ccb::sim::WorldRuntime *rt, int reveal_level_int,
                 const std::optional<tripoint_abs_omt> &p = std::nullopt );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void map_reveal( int reveal_level_int, const std::optional<tripoint_abs_omt> &p = std::nullopt );

/* Merges iterable elements into std::string with
 * @param delimiter between them
 * @param f is callable that is called to transform each value
 * */
template<typename Container, typename Mapper>
std::string iterable_to_string( const Container &values, const std::string_view delimiter,
                                const Mapper &f )
{
    std::string res;
    for( auto iter = values.begin(); iter != values.end(); ++iter ) {
        if( iter != values.begin() ) {
            res += delimiter;
        }
        res += f( *iter );
    }
    return res;
}

template<typename Container>
std::string iterable_to_string( const Container &values, const std::string_view delimiter )
{
    return iterable_to_string( values, delimiter, []( const std::string_view f ) {
        return f;
    } );
}

} // namespace debug_menu

#endif // CATA_SRC_DEBUG_MENU_H
