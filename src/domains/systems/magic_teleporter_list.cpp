#include "domains/systems/magic_teleporter_list.h"
#include "sim/prompts/session_prompt_port.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"
#include "domains/map/tinymap.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/map/point.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"

static const efftype_id effect_ignore_fall_damage( "ignore_fall_damage" );

bool teleporter_list::activate_teleporter( const tripoint_abs_omt &omt_pt, const tripoint_bub_ms & )
{
    std::string point_name;
    if( const std::optional<std::string> input =
            ccb::sim::prompts::prompt_gameplay_text_imgui(
                "magic_teleporter_list::activate_teleporter", -1, "", _( "Name this gate." ) ) ) {
        point_name = *input;
    }
    return known_teleporters.emplace( omt_pt, point_name ).second;
}

void teleporter_list::deactivate_teleporter( const tripoint_abs_omt &omt_pt,
        const tripoint_bub_ms & )
{
    known_teleporters.erase( omt_pt );
}

// returns the first valid teleport location near a teleporter
// returns map square (global coordinates)
static std::optional<tripoint_abs_ms> find_valid_teleporters_omt( ccb::sim::WorldRuntime &rt,
        const tripoint_abs_omt &omt_pt )
{
    // this is the top left hand square of the global absolute coordinate
    // of the overmap terrain we want to try to teleport to.
    // an OMT is (2 * SEEX) * (2 * SEEY) in size
    tinymap checker( &rt );
    checker.load( omt_pt, true );
    for( const tripoint_omt_ms &p : checker.points_on_zlevel() ) {
        if( checker.has_flag_furn( ter_furn_flag::TFLAG_TRANSLOCATOR, p ) ) {
            return checker.get_abs( p );
        }
    }
    return std::nullopt;
}

bool teleporter_list::place_avatar_overmap( Character &you, const tripoint_abs_omt &omt_pt ) const
{
    ccb::sim::WorldRuntime *const wr = you.world();
    if( wr == nullptr ) {
        return false;
    }
    tinymap omt_dest( wr );
    omt_dest.load( omt_pt, true );
    std::optional<tripoint_abs_ms> global_dest = find_valid_teleporters_omt( *wr, omt_pt );
    if( !global_dest ) {
        return false;
    }
    tripoint_omt_ms local_dest = omt_dest.get_omt( *global_dest ) + point( 60,
        60 );
    you.add_effect( effect_ignore_fall_damage, 1_seconds, false, 0, true );
    ccb::domains::game::place_player_overmap( *wr, omt_pt );
    ccb::domains::game::place_player( *wr, rebase_bub( local_dest ) );
    return true;
}

void teleporter_list::translocate( ccb::sim::WorldRuntime &rt,
                                   const std::set<tripoint_bub_ms> &targets )
{
    if( known_teleporters.empty() ) {
        // we can't go somewhere if we don't know how to get there!
        ccb::sim::messages::push( &rt,  m_bad, _( "No translocator target known." ) );
        return;
    }
    std::vector<std::pair<ccb::protocol::world_coord, std::string>> entries;
    entries.reserve( known_teleporters.size() );
    for( const auto &[omt, name] : known_teleporters ) {
        entries.emplace_back( ccb::protocol::world_coord{ omt.x(), omt.y(), omt.z() }, name );
    }
    const std::optional<ccb::protocol::world_coord> chosen =
        ccb::sim::prompts::choose_teleport_location( entries );
    std::optional<tripoint_abs_omt> omt_dest;
    if( chosen.has_value() ) {
        omt_dest = tripoint_abs_omt( chosen->x, chosen->y, chosen->z );
    }
    if( !omt_dest ) {
        ccb::sim::messages::push( &rt,  _( "Teleport canceled." ) );
        return;
    }

    bool valid_targets = false;
    for( const tripoint_bub_ms &pt : targets ) {
        Character *you = rt.creatures()->creature_at<Character>( pt );

        if( you && rt.primary_avatar() != nullptr && you == &rt.u() ) {
            valid_targets = true;
            if( !place_avatar_overmap( *you, *omt_dest ) ) {
                ccb::sim::messages::push( &rt,  _( "Failed to teleport.  Teleporter obstructed or destroyed." ) );
                deactivate_teleporter( *omt_dest, pt );
            }
        }
    }

    if( !valid_targets ) {
        ccb::sim::messages::push( &rt,  _( "No valid targets to teleport." ) );
    }
}

bool teleporter_list::knows_translocator( const tripoint_abs_omt &omt_pos ) const
{
    return known_teleporters.find( omt_pos ) != known_teleporters.end();
}

bool teleporter_list::copy_translocator( const tripoint_abs_omt &omt_pos,
        const tripoint_abs_omt &omt_pos_new )
{
    const bool activated = knows_translocator( omt_pos );
    if( !activated ) {
        return false;
    }
    std::string point_name = known_teleporters[omt_pos];
    return known_teleporters.emplace( omt_pos_new, point_name ).second;
}

bool teleporter_list::remove_translocator( const tripoint_abs_omt &omt_pos )
{
    const bool activated = knows_translocator( omt_pos );
    if( !activated ) {
        return false;
    }
    return known_teleporters.erase( omt_pos ) > 0;
}

void teleporter_list::serialize( JsonOut &json ) const
{
    json.start_object();

    json.member( "known_teleporters" );
    json.start_array();
    for( const std::pair<const tripoint_abs_omt, std::string> &pair : known_teleporters ) {
        json.start_object();
        json.member( "position", pair.first );
        json.member( "name", pair.second );
        json.end_object();
    }
    json.end_array();

    json.end_object();
}

void teleporter_list::deserialize( const JsonObject &data )
{
    for( JsonObject jo : data.get_array( "known_teleporters" ) ) {
        tripoint_abs_omt temp_pos;
        jo.read( "position", temp_pos );
        std::string name;
        jo.read( "name", name );

        known_teleporters.emplace( temp_pos, name );
    }
}
