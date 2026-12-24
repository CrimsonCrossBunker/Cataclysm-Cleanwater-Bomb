#include "domains/iuse/iuse.h"

#include <algorithm>
#include <climits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "activities/actor_defs_combat_tech.h"
#include "domains/character/character.h"
#include "domains/iexamine/iexamine.h"
#include "item.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_reload.h"
#include "domains/iuse/iuse_actor_transform_tools.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/enums.h"
#include "domains/systems/messages.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/world/world_runtime.h"

namespace
{

const trait_id trait_ILLITERATE( "ILLITERATE" );

map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iuse_vehicle_locks requires Character bound to active WorldRuntime map" );
}

vehicle *find_paired_vehicle_in_range( map &here, const tripoint_bub_ms &ppos,
                                       const std::string &lock_id, tripoint_bub_ms &veh_pos )
{
    vehicle *paired_veh = nullptr;
    int best_dist = INT_MAX;
    for( const wrapped_vehicle &wv : here.get_vehicles() ) {
        if( wv.v == nullptr || std::to_string( wv.v->lock_key_id ) != lock_id ||
            wv.pos.z() != ppos.z() ) {
            continue;
        }
        const int dist = rl_dist( ppos, wv.pos );
        if( dist <= 25 && dist < best_dist ) {
            best_dist = dist;
            paired_veh = wv.v;
            veh_pos = wv.pos;
        }
    }
    return paired_veh;
}

bool is_hackable_tile( const map &here, const tripoint_bub_ms &pnt )
{
    if( const optional_vpart_position vp = here.veh_at( pnt ) ) {
        if( vp->vehicle().has_locked_electronic_part_at( here, pnt ) ) {
            return true;
        }
    }
    const furn_t &xfurn_t = here.furn( pnt ).obj();
    const ter_t &xter_t = here.ter( pnt ).obj();
    return xter_t.has_examine( iexamine::pay_gas ) || xfurn_t.has_examine( iexamine::pay_gas ) ||
           xter_t.has_examine( "cardreader" ) || xfurn_t.has_examine( "cardreader" ) ||
           xter_t.has_examine( iexamine::gunsafe_el ) || xfurn_t.has_examine( iexamine::gunsafe_el );
}

} // namespace

std::optional<int> iuse::car_key( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p == nullptr || it == nullptr ) {
        return std::nullopt;
    }
    const std::string lock_id = it->get_var( "vehicle_lock_id" );
    if( lock_id.empty() ) {
        p->add_msg_if_player( m_info,
                              _( "This key fob is unprogrammed and not paired with any vehicle." ) );
        return 0;
    }
    map &here = target_map( *p );
    const tripoint_bub_ms ppos = p->pos_bub( here );
    tripoint_bub_ms veh_pos = ppos;
    vehicle *const paired_veh = find_paired_vehicle_in_range( here, ppos, lock_id, veh_pos );
    if( paired_veh == nullptr ) {
        p->add_msg_if_player( m_info,
                              _( "You press the %s button, but no paired vehicle is within range." ),
                              it->tname() );
        p->mod_moves( -20 );
        return 0;
    }
    const bool any_locked = paired_veh->is_locked ||
                            std::any_of( paired_veh->get_all_parts().begin(), paired_veh->get_all_parts().end(),
    []( const vpart_reference & vpr ) {
        return vpr.part().locked;
    } );
    if( any_locked ) {
        paired_veh->try_unlock_with_key( *p, &veh_pos );
    } else if( paired_veh->handle_potential_theft( *p ) ) {
        paired_veh->lock_all_closed();
        sounds::sound( here.world(), veh_pos, 4, sounds::sound_t::activity, _( "chirp-chirp!" ) );
        p->add_msg_if_player( m_good, _( "You remotely lock the %s with your paired car key fob." ),
                              paired_veh->name );
    }
    p->mod_moves( -20 );
    return 0;
}

std::optional<int> iuse::hack_device( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( p == nullptr || it == nullptr ) {
        return std::nullopt;
    }
    if( p->has_trait( trait_ILLITERATE ) ) {
        p->add_msg_if_player( m_info, _( "You cannot read!" ) );
        return std::nullopt;
    }
    if( !ccb::domains::items::ammo_sufficient( *it, p ) ) {
        p->add_msg_if_player( m_info, _( "Your %s does not have enough charges!" ), it->tname() );
        return std::nullopt;
    }
    map &here = target_map( *p );
    std::optional<tripoint_bub_ms> target;
    if( pos != p->pos_bub( here ) && is_hackable_tile( here, pos ) ) {
        target = pos;
    } else {
        const std::optional<ccb::protocol::world_coord> chosen_wc =
            ccb::sim::prompts::choose_adjacent_highlight_pred(
                here, _( "Hack what?" ),
                _( "There is no nearby electronic lock or terminal to hack." ),
        [&here]( const ccb::protocol::world_coord wc ) {
            return is_hackable_tile( here, tripoint_bub_ms( wc.x, wc.y, wc.z ) );
        },
        false, false );
        if( chosen_wc ) {
            target = tripoint_bub_ms( chosen_wc->x, chosen_wc->y, chosen_wc->z );
        }
    }
    if( !target ) {
        return std::nullopt;
    }
    item_location tool_loc = locate_cutting_tool( *p, *it );
    if( !tool_loc ) {
        tool_loc = form_loc_recursive<Character>( *p, *it );
    }
    if( !tool_loc ) {
        return std::nullopt;
    }
    ccb::domains::items::consume_tool_uses( *tool_loc, 1, here, tool_loc.pos_bub( here ), p );
    p->assign_activity( hacking_activity_actor( tool_loc ) );
    p->mind().activity.placement = here.get_abs( *target );
    return 0;
}
