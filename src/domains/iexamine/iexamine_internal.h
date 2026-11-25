#pragma once
#ifndef CATA_SRC_DOMAINS_IEXAMINE_IEXAMINE_INTERNAL_H
#define CATA_SRC_DOMAINS_IEXAMINE_IEXAMINE_INTERNAL_H

#include <map>
#include <string>
#include <utility>

#include "coordinates.h"
#include "iuse_actor.h"
#include "safe_reference.h"
#include "smoking_rack.h"
#include "string_formatter.h"

class Character;
class item;
class map;
struct farming_command;
struct safe_interaction;
struct terrain_examine_selection;

namespace ccb::internal::iexamine_split
{

void submit_terrain_examine( Character &who, map &here,
                             const terrain_examine_selection &choice );
void submit_safe_interaction( Character &who, map &here, const safe_interaction &choice );
void submit_farming_choice( Character &who, const farming_command &command );
bool reachable_crop( const Character &who, map &here, const tripoint_bub_ms &position );
bool query_pick( Character &who, const tripoint_bub_ms &target );

void add_firestarter( item *it, std::multimap<int, safe_reference<item>> &firestarters,
                      Character &you, const tripoint_bub_ms &examp );
void submit_smoking_rack_choice( Character &who, map &here,
                                 const smoking_rack::command &command );
void pick_firestarter_and_fire( Character &you, const tripoint_bub_ms &examp,
                                firestarter_actor::start_type st );

Character &player_on_couch( Character &you, const tripoint_bub_ms &autodoc_loc,
                            Character &null_patient, bool &adjacent_couch,
                            tripoint_bub_ms &couch_pos );
Character &operator_present( Character &you, const tripoint_bub_ms &autodoc_loc,
                             Character &null_patient );
item &cyborg_on_couch( const tripoint_bub_ms &couch_pos, item &null_cyborg );
Character &best_installer( Character &you, Character &null_player, int difficulty );
void notify_autodoc_notice( const std::string &msg );

template<typename ...Args>
inline void popup_player_or_npc( Character &you, const char *player_mes, const char *npc_mes,
                                 Args &&... args )
{
    const std::string msg = you.is_avatar()
                            ? string_format( player_mes, std::forward<Args>( args )... )
                            : you.replace_with_npc_name( string_format( npc_mes, std::forward<Args>( args )... ) );
    notify_autodoc_notice( msg );
}

} // namespace ccb::internal::iexamine_split

#endif // CATA_SRC_DOMAINS_IEXAMINE_IEXAMINE_INTERNAL_H
