#include "domains/character/character.h"
#include "domains/character/player_session_state.h"

#include <algorithm>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/missions/mission.h"
#include "domains/systems/messages.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/character/char_progression_social_ops.h"

std::vector<mission *> Character::get_active_missions() const
{
    return identity_.active_missions;
}

std::vector<mission *> ccb::domains::character::get_completed_missions( const Character &char_self )
{
    return char_self.identity().completed_missions;
}

std::vector<mission *> ccb::domains::character::get_failed_missions( const Character &char_self )
{
    return char_self.identity().failed_missions;
}

mission *ccb::domains::character::get_active_mission( const Character &char_self )
{
    return char_self.identity().active_mission;
}

void ccb::domains::character::reset_all_missions( Character &char_self )
{
    char_self.identity().active_mission = nullptr;
    char_self.identity().active_missions.clear();
    char_self.identity().completed_missions.clear();
    char_self.identity().failed_missions.clear();
}

void ccb::domains::character::update_active_mission( Character &char_self )
{
    if( char_self.identity().active_missions.empty() ) {
        char_self.identity().active_mission = nullptr;
    } else {
        char_self.identity().active_mission = char_self.identity().active_missions.front();
    }
}

void ccb::domains::character::on_mission_assignment( Character &char_self,  mission &new_mission )
{
    if( ( new_mission.is_assigned() && new_mission.get_assigned_player_id() != char_self.getID() ) ||
        std::find( char_self.identity().active_missions.begin(), char_self.identity().active_missions.end(),
                   &new_mission ) != char_self.identity().active_missions.end() ) {
        return;
    }
    char_self.identity().active_missions.push_back( &new_mission );
    char_self.set_active_mission( new_mission );
}

void ccb::domains::character::on_mission_finished( Character &char_self,  mission &cur_mission )
{
    if( cur_mission.get_assigned_player_id() != char_self.getID() ) {
        return;
    }
    const auto iter = std::find( char_self.identity().active_missions.begin(),
                                 char_self.identity().active_missions.end(), &cur_mission );
    if( iter == char_self.identity().active_missions.end() ) {
        return; // A repeated notification must not duplicate the completion ledger.
    }
    char_self.identity().active_missions.erase( iter );
    if( cur_mission.has_failed() ) {
        if( !cur_mission.get_type().invisible_on_complete ) {
            char_self.identity().failed_missions.push_back( &cur_mission );
        }
        char_self.add_msg_if_player( m_bad, _( "Mission \"%s\" is failed." ), cur_mission.name() );
    } else {
        if( !cur_mission.get_type().invisible_on_complete ) {
            char_self.identity().completed_missions.push_back( &cur_mission );
        }
        char_self.add_msg_if_player( m_good, _( "Mission \"%s\" is successfully completed." ),
                                     cur_mission.name() );
    }
    if( &cur_mission == char_self.identity().active_mission ) {
        ccb::domains::character::update_active_mission( char_self );
    }
}

bool ccb::domains::character::has_mission_id( Character &char_self,
        const mission_type_id &miss_id )
{
    for( mission *miss : char_self.identity().active_missions ) {
        if( miss->mission_id() == miss_id ) {
            return true;
        }
    }
    return false;
}

void ccb::domains::character::remove_active_mission( Character &char_self,  mission &cur_mission )
{
    const auto iter = std::find( char_self.identity().active_missions.begin(),
                                 char_self.identity().active_missions.end(), &cur_mission );
    if( iter == char_self.identity().active_missions.end() ) {
        debugmsg( "removed mission %s was not in the active_missions list",
                  cur_mission.mission_id().c_str() );
        return;
    } else {
        char_self.identity().active_missions.erase( iter );
    }

    if( &cur_mission == char_self.identity().active_mission ) {
        ccb::domains::character::update_active_mission( char_self );
    }
    ccb::sim::WorldRuntime *const wr = char_self.world();
    if( wr != nullptr && wr->missions() != nullptr ) {
        wr->missions()->remove_active_world_mission( cur_mission );
    }
}

void Character::set_active_mission( mission &cur_mission )
{
    if( std::find( identity_.active_missions.begin(), identity_.active_missions.end(),
                   &cur_mission ) == identity_.active_missions.end() ) {
        debugmsg( "new objective %s is not in the active_missions list",
                  cur_mission.mission_id().c_str() );
        return;
    }
    identity_.active_mission = &cur_mission;
    if( auto *const ps = mind_.player_session_ptr() ) {
        ps->active_point_of_interest.pos = tripoint_abs_omt::invalid;
    }
}

void ccb::domains::character::transfer_missions_to( Character &char_self,  Character &successor )
{
    if( &successor == ( &char_self ) || !char_self.getID().is_valid() ||
        !successor.getID().is_valid() ) {
        return;
    }
    mission *selected = char_self.identity().active_mission;
    const auto transfer = [&]( const std::vector<mission *> &from, std::vector<mission *> &to,
    bool active ) {
        for( mission *entry : from ) {
            if( active && entry->is_assigned() && entry->get_assigned_player_id() != char_self.getID() ) {
                continue;
            }
            // Old local-takeover saves can retain historical owner IDs in
            // completed entries. Preserve that history without reassigning it.
            // Death releases active assignments. Only adopt released entries
            // from this character's own ledger, not every unassigned world quest.
            if( entry->get_assigned_player_id() == char_self.getID() || ( active && !entry->is_assigned() ) ) {
                entry->set_assigned_player_id( successor.getID() );
            }
            if( std::find( to.begin(), to.end(), entry ) == to.end() ) {
                to.push_back( entry );
            }
        }
    };
    transfer( char_self.identity().active_missions, successor.identity().active_missions, true );
    transfer( char_self.identity().completed_missions, successor.identity().completed_missions, false );
    transfer( char_self.identity().failed_missions, successor.identity().failed_missions, false );
    ccb::domains::character::reset_all_missions( char_self );
    if( selected &&
        std::find( successor.identity().active_missions.begin(), successor.identity().active_missions.end(),
                   selected ) != successor.identity().active_missions.end() ) {
        successor.set_active_mission( *selected );
    }
}
