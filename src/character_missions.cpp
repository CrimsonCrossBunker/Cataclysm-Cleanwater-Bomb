#include "character.h"

#include <algorithm>
#include <vector>

#include "debug.h"
#include "mission.h"
#include "messages.h"
#include "translations.h"

std::vector<mission *> Character::get_active_missions() const
{
    return identity_.active_missions;
}

std::vector<mission *> Character::get_completed_missions() const
{
    return identity_.completed_missions;
}

std::vector<mission *> Character::get_failed_missions() const
{
    return identity_.failed_missions;
}

mission *Character::get_active_mission() const
{
    return identity_.active_mission;
}

void Character::reset_all_missions()
{
    identity_.active_mission = nullptr;
    identity_.active_missions.clear();
    identity_.completed_missions.clear();
    identity_.failed_missions.clear();
}

void Character::update_active_mission()
{
    if( identity_.active_missions.empty() ) {
        identity_.active_mission = nullptr;
    } else {
        identity_.active_mission = identity_.active_missions.front();
    }
}

void Character::on_mission_assignment( mission &new_mission )
{
    if( ( new_mission.is_assigned() && new_mission.get_assigned_player_id() != getID() ) ||
        std::find( identity_.active_missions.begin(), identity_.active_missions.end(),
                   &new_mission ) != identity_.active_missions.end() ) {
        return;
    }
    identity_.active_missions.push_back( &new_mission );
    set_active_mission( new_mission );
}

void Character::on_mission_finished( mission &cur_mission )
{
    if( cur_mission.get_assigned_player_id() != getID() ) {
        return;
    }
    const auto iter = std::find( identity_.active_missions.begin(), identity_.active_missions.end(), &cur_mission );
    if( iter == identity_.active_missions.end() ) {
        return; // A repeated notification must not duplicate the completion ledger.
    }
    identity_.active_missions.erase( iter );
    if( cur_mission.has_failed() ) {
        if( !cur_mission.get_type().invisible_on_complete ) {
            identity_.failed_missions.push_back( &cur_mission );
        }
        add_msg_if_player( m_bad, _( "Mission \"%s\" is failed." ), cur_mission.name() );
    } else {
        if( !cur_mission.get_type().invisible_on_complete ) {
            identity_.completed_missions.push_back( &cur_mission );
        }
        add_msg_if_player( m_good, _( "Mission \"%s\" is successfully completed." ),
                           cur_mission.name() );
    }
    if( &cur_mission == identity_.active_mission ) {
        update_active_mission();
    }
}

bool Character::has_mission_id( const mission_type_id &miss_id )
{
    for( mission *miss : identity_.active_missions ) {
        if( miss->mission_id() == miss_id ) {
            return true;
        }
    }
    return false;
}

void Character::remove_active_mission( mission &cur_mission )
{
    const auto iter = std::find( identity_.active_missions.begin(), identity_.active_missions.end(), &cur_mission );
    if( iter == identity_.active_missions.end() ) {
        debugmsg( "removed mission %s was not in the active_missions list",
                  cur_mission.mission_id().c_str() );
        return;
    } else {
        identity_.active_missions.erase( iter );
    }

    if( &cur_mission == identity_.active_mission ) {
        update_active_mission();
    }
    cur_mission.remove_active_world_mission( cur_mission );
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
}

void Character::transfer_missions_to( Character &successor )
{
    if( &successor == this || !getID().is_valid() || !successor.getID().is_valid() ) {
        return;
    }
    mission *selected = identity_.active_mission;
    const auto transfer = [&]( const std::vector<mission *> &from, std::vector<mission *> &to,
    bool active ) {
        for( mission *entry : from ) {
            if( active && entry->is_assigned() && entry->get_assigned_player_id() != getID() ) {
                continue;
            }
            // Old local-takeover saves can retain historical owner IDs in
            // completed entries. Preserve that history without reassigning it.
            // Death releases active assignments. Only adopt released entries
            // from this character's own ledger, not every unassigned world quest.
            if( entry->get_assigned_player_id() == getID() || ( active && !entry->is_assigned() ) ) {
                entry->set_assigned_player_id( successor.getID() );
            }
            if( std::find( to.begin(), to.end(), entry ) == to.end() ) {
                to.push_back( entry );
            }
        }
    };
    transfer( identity_.active_missions, successor.identity().active_missions, true );
    transfer( identity_.completed_missions, successor.identity().completed_missions, false );
    transfer( identity_.failed_missions, successor.identity().failed_missions, false );
    reset_all_missions();
    if( selected && std::find( successor.identity().active_missions.begin(), successor.identity().active_missions.end(),
                               selected ) != successor.identity().active_missions.end() ) {
        successor.set_active_mission( *selected );
    }
}
