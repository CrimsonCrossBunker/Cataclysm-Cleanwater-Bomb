#include "domains/movement/vertical_movement_ops.h"
#include "domains/movement/movement_system.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::movement::detail
{
namespace
{
const climbing_aid_id climbing_aid_ability_WALL_CLING( "ability_WALL_CLING" );
const efftype_id effect_gliding( "gliding" );
const furn_str_id furn_f_rope_up( "f_rope_up" );
const furn_str_id furn_f_vine_up( "f_vine_up" );
const furn_str_id furn_f_web_up( "f_web_up" );
const itype_id itype_manhole_cover( "manhole_cover" );
const json_character_flag json_flag_VINE_RAPPEL( "VINE_RAPPEL" );
const json_character_flag json_flag_WEB_RAPPEL( "WEB_RAPPEL" );
const ter_str_id ter_t_manhole( "t_manhole" );
const ter_str_id ter_t_manhole_cover( "t_manhole_cover" );
} // namespace

void finalize_vertical_landing( Character &who, map &here, creature_tracker &creatures,
                                const tripoint_abs_ms &old_abs_pos,
                                const tripoint_abs_ms &destination, const int movez,
                                const bool rope_ladder, const bool has_vehicle_stairs,
                                const int64_t deck_vehicle_uid,
                                const std::vector<shared_ptr_fast<monster>> &monsters_following,
                                const std::optional<tripoint_rel_ms> &push_dir,
                                const character_action_guard &lifetime, const bool resolve_gravity )
{
    const auto landing_context = here.get_context_reference();
    const tripoint_bub_ms pos = who.pos_bub( here );
    const tripoint_bub_ms old_pos = here.get_bub( old_abs_pos );
    const tripoint_bub_ms stairs = here.get_bub( destination );

    if( who.body_state().grab_point != tripoint_rel_ms::zero ) {
        who.body_state().grab_point.z() -= movez;
        if( !push_dir ) {
            who.grab( object_type::NONE );
        } else {
            const tripoint_rel_ms new_rel = pos - old_pos - who.body_state().grab_point;
            if( push_dir->z() == 0 && std::abs( push_dir->x() ) <= 1 && std::abs( push_dir->y() ) <= 1 &&
                *push_dir != tripoint_rel_ms::zero ) {
                ccb::internal::game_split::dispatch_grabbed_move( who, new_rel + *push_dir, false, true,
                        nullptr );
            }
        }
    }
    if( !lifetime ) {
        return;
    }
    if( who.is_mounted() ) {
        who.body_state().mounted_creature->setpos( here, pos );
    }
    if( rl_dist( pos, old_pos ) <= 1 ) {
        for( const auto &follower : monsters_following ) {
            if( follower && !follower->is_dead() &&
                creatures.find( follower->pos_abs() ) == follower ) {
                follower->set_dest( who.pos_abs() );
            }
        }
    }
    if( !lifetime ) {
        return;
    }
    if( rope_ladder ) {
        if( who.has_flag( json_flag_WEB_RAPPEL ) ) {
            here.furn_set( pos, furn_f_web_up );
        } else if( who.has_flag( json_flag_VINE_RAPPEL ) ) {
            here.furn_set( pos, furn_f_vine_up );
        } else {
            here.furn_set( pos, furn_f_rope_up );
        }
    }
    if( here.ter( stairs ) == ter_t_manhole_cover ) {
        here.spawn_item( stairs + point( ccb::sim::random::range( who.world(),  -1, 1 ),
                                         ccb::sim::random::range( who.world(),  -1, 1 ) ), itype_manhole_cover );
        here.ter_set( stairs, ter_t_manhole );
    }
    if( !lifetime ) {
        return;
    }
    if( who.is_hauling() ) {
        ccb::internal::game_split::start_hauling( who, old_pos );
    }
    if( !lifetime ) {
        return;
    }
    here.invalidate_map_cache( who.posz() );
    ccb::domains::maps::build_map_cache( here,  who.posz() );
    if( has_vehicle_stairs && landing_context && !who.body_state().in_vehicle &&
        who.pos_abs() == destination ) {
        const optional_vpart_position landing = here.veh_at( who.pos_bub( here ) );
        if( landing && landing->vehicle().uid().get_value() == deck_vehicle_uid &&
            landing.standing_part() ) {
            ccb::domains::maps::board_vehicle( here,  who.pos_bub( here ), &who );
        }
    }
    if( lifetime && resolve_gravity ) {
        who.gravity_check();
    }
    if( !lifetime ) {
        return;
    }
    who.body_state().recoil = MAX_RECOIL;
    cata_event_dispatch::character_moves( old_abs_pos, who, here );
}

bool prepare_vertical_descent_or_reject( Character &who, map &here, const tripoint_bub_ms &pos,
        const int movez, const bool force, const bool has_vehicle_stairs, const bool wall_cling,
        bool &climbing, climbing_aid_id &climbing_aid, int &move_cost )
{
    if( !force && !has_vehicle_stairs && movez == -1 &&
        !here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, pos ) &&
        !who.is_underwater() && !here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER, pos ) &&
        !who.has_effect( effect_gliding ) ) {
        tripoint_bub_ms dest_phase = pos;
        dest_phase.z() -= 1;
        if( wall_cling && !ccb::domains::maps::has_floor_or_support( here, pos ) ) {
            climbing = true;
            climbing_aid = climbing_aid_ability_WALL_CLING;
            ccb::domains::character::set_activity_level( who, EXTRA_EXERCISE );
            ccb::domains::character::burn_energy_all( who, -750 );
            move_cost += 500;
            return true;
        }
        if( ccb::internal::game_split::phasing_move_enchant(
                who, dest_phase, who.calculate_by_enchantment( 0, enchant_vals::mod::PHASE_DISTANCE ) ) ) {
            return false;
        }
        who.add_msg_if_player( m_info, _( "You can't go down here!" ) );
        return false;
    }
    if( !climbing && !force && !has_vehicle_stairs && movez == 1 &&
        !here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos ) && !who.is_underwater() ) {
        who.add_msg_if_player( m_info, _( "You can't go up here!" ) );
        return false;
    }
    return true;
}

bool apply_vertical_destination( Character &who, map &here,
                                 const tripoint_abs_ms &old_abs_pos,
                                 const tripoint_abs_ms &destination, const bool force,
                                 ccb::sim::WorldMutationLog *log )
{
    const character_action_guard lifetime( who );
    const bool z_level_changed = ( who.world() != nullptr &&
                                   who.world()->primary_character() == &who )
                                 ? ccb::domains::game::vertical_shift( *who.world(), destination.z() )
                                 : destination.z() != old_abs_pos.z();
    who.setpos( destination, false );
    if( !lifetime ) {
        return false;
    }
    detail::record_move_mutation( log, who, old_abs_pos, who.pos_abs() );
    if( who.world() != nullptr && who.world()->primary_character() == &who && !force ) {
        ccb::domains::game::update_map( *who.world(), who, z_level_changed );
    }
    return static_cast<bool>( lifetime );
}

} // namespace ccb::domains::movement::detail
