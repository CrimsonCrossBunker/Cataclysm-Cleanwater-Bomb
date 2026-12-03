#include "iuse_actor.h"

#include <cstdint>

#include "item_activation.h"
#include "item_source.h"

#include <color.h>
#include <iuse.h>
#include <ret_val.h>
#include <translation.h>
#include <units.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h" // IWYU pragma: keep
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "character_action_guard.h"
#include "charcoal_kiln.h"
#include "smoking_rack.h"
#include "repair_activity.h"
#include "character_id.h"
#include "clothing_mod.h"
#include "clzones.h"
#include "condition.h"
#include "coordinates.h"
#include "sim/world/choice_session.h"
#include "crafting.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_source.h"
#include "enum_conversions.h"
#include "enums.h"
#include "explosion.h"
#include "explosion_light.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game_inventory.h"
#include "generic_factory.h"
#include "hsv_color.h"
#include "iexamine.h"
#include "item_healing.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "itype.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "north_america.h"
#include "mp_gamestate.h"
#include "mp_client_conn.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "material.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "vfx_emit.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "game.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    return g->runtime().current_map();
}
} // namespace

static const proficiency_id proficiency_prof_traps( "prof_traps" );
static const proficiency_id proficiency_prof_trapsetting( "prof_trapsetting" );
static const quality_id qual_DIG( "DIG" );
static const skill_id skill_traps( "traps" );


void place_trap_actor::data::load( const JsonObject &obj )
{
    optional( obj, false, "trap", trap, trap_str_id::NULL_ID() );
    optional( obj, false, "done_message", done_message );
    optional( obj, false, "practice", practice, 0 );
    optional( obj, false, "moves", moves, 100 );
}

void place_trap_actor::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "allow_underwater", allow_underwater, false );
    optional( obj, false, "allow_under_player", allow_under_player, false );
    optional( obj, false, "needs_solid_neighbor", needs_solid_neighbor, false );
    optional( obj, false, "needs_neighbor_terrain", needs_neighbor_terrain, ter_str_id::NULL_ID() );
    optional( obj, false, "bury_question", bury_question );
    if( !bury_question.empty() ) {
        optional( obj, false, "bury", buried_data );
    }
    unburied_data.load( obj );
    optional( obj, false, "outer_layer_trap", outer_layer_trap, trap_str_id::NULL_ID() );
}

std::unique_ptr<iuse_actor> place_trap_actor::clone() const
{
    return std::make_unique<place_trap_actor>( *this );
}

static bool is_solid_neighbor( map &here, const tripoint_bub_ms &pos, const point_rel_ms &offset )
{
    const tripoint_bub_ms a = pos + offset;
    const tripoint_bub_ms b = pos - offset;
    return here.move_cost( a ) != 2 && here.move_cost( b ) != 2;
}

static bool has_neighbor( map &here, const tripoint_bub_ms &pos, const ter_id &terrain_id )
{
    for( const tripoint_bub_ms &t : here.points_in_radius( pos, 1, 0 ) ) {
        if( here.ter( t ) == terrain_id ) {
            return true;
        }
    }
    return false;
}

bool place_trap_actor::is_allowed( Character &p, const tripoint_bub_ms &pos,
                                   const std::string &name ) const
{
    if( !allow_under_player && pos == p.pos_bub() ) {
        p.add_msg_if_player( m_info, _( "Yeah.  Place the %s at your feet.  Real damn smart move." ),
                             name );
        return false;
    }
    map &here = target_map( p );
    if( here.move_cost( pos ) != 2 ) {
        p.add_msg_if_player( m_info, _( "You can't place a %s there." ), name );
        return false;
    }
    if( needs_solid_neighbor ) {
        if( !is_solid_neighbor( here, pos, point_rel_ms::east ) &&
            !is_solid_neighbor( here, pos, point_rel_ms::south ) &&
            !is_solid_neighbor( here, pos, point_rel_ms::south_east ) &&
            !is_solid_neighbor( here, pos, point_rel_ms::north_east ) ) {
            p.add_msg_if_player( m_info, _( "You must place the %s between two solid tiles." ), name );
            return false;
        }
    }
    if( needs_neighbor_terrain && !has_neighbor( here, pos, needs_neighbor_terrain ) ) {
        //~ %1$s - trap name, %2$s - terrain name
        p.add_msg_if_player( m_info, _( "The %1$s needs a %2$s adjacent to it." ), name,
                             needs_neighbor_terrain.obj().name() );
        return false;
    }
    const trap &existing_trap = here.tr_at( pos );
    if( !existing_trap.is_null() ) {
        if( existing_trap.can_see( pos, p ) ) {
            p.add_msg_if_player( m_info,
                                 existing_trap.is_benign()
                                 ? _( "You can't place a %s there.  It contains a deployed object already." )
                                 : _( "You can't place a %s there.  It contains a trap already." ),
                                 name );
        } else {
            //~ %s - trap name
            p.add_msg_if_player( m_bad, _( "You trigger a %s!" ), existing_trap.name() );
            existing_trap.trigger( pos, p );
        }
        return false;
    }
    return true;
}

static void place_and_add_as_known( Character &p, const tripoint_bub_ms &pos,
                                    const trap_str_id &id )
{
    map &here = target_map( p );
    here.trap_set( pos, id );
    const trap &tr = here.tr_at( pos );
    if( !tr.can_see( pos, p ) ) {
        ccb::domains::character::add_known_trap( p,  pos, tr );
    }
}

std::optional<int> place_trap_actor::use( Character *p, item &it, map *here,
        const tripoint_bub_ms & ) const
{
    if( !here || !here->is_reality_bubble() ) { // Or make 'choose_adjacent' and 'is_allowed' map aware.
        debugmsg( "place_trap_actor::use cannot act on non reality bubble map." );
        return std::nullopt;
    }

    const tripoint_bub_ms p_pos = p->pos_bub( *here );

    const bool could_bury = !bury_question.empty();
    if( !allow_underwater && p->cant_do_underwater() ) {
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *( p ) ) ) {
        return std::nullopt;
    }
    const ccb::protocol::ChoiceAnswer *const pos_ans = ccb::sim::ChoiceSession::query_active( (
            p != nullptr &&
            p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
        ccb::protocol::ChoiceSpec::target_coord(
            "iuse_actor::place_trap_pos", string_format( _( "Place %s where?" ), it.tname() ) ) );
    if( !pos_ans || pos_ans->cancelled || !pos_ans->target_coord ) {
        return std::nullopt;
    }
    tripoint_bub_ms pos = here->get_bub( tripoint_abs_ms(
        pos_ans->target_coord->x, pos_ans->target_coord->y, pos_ans->target_coord->z ) );

    if( !is_allowed( *p, pos, it.tname() ) ) {
        return std::nullopt;
    }

    int distance_to_trap_center = unburied_data.trap.obj().get_trap_radius() +
                                  outer_layer_trap.obj().get_trap_radius() + 1;
    if( unburied_data.trap.obj().get_trap_radius() > 0 ) {
        // Math correction for multi-tile traps
        pos.x() = ( pos.x() - p_pos.x() ) * distance_to_trap_center + p_pos.x();
        pos.y() = ( pos.y() - p_pos.y() ) * distance_to_trap_center + p_pos.y();
        for( const tripoint_bub_ms &t : here->points_in_radius( pos,
                outer_layer_trap.obj().get_trap_radius(),
                0 ) ) {
            if( !is_allowed( *p, t, it.tname() ) ) {
                p->add_msg_if_player( m_info,
                                      _( "That trap needs a space in %d tiles radius to be clear, centered %d tiles from you." ),
                                      outer_layer_trap.obj().get_trap_radius(), distance_to_trap_center );
                return std::nullopt;
            }
        }
    }

    const bool has_shovel = p->has_quality( qual_DIG, 3 );
    const bool is_diggable = here->has_flag( ter_furn_flag::TFLAG_DIGGABLE, pos );
    bool bury = false;
    if( could_bury && has_shovel && is_diggable ) {
        const std::string bury_msg = bury_question.translated();
        const ccb::protocol::ChoiceAnswer *const bury_ans = ccb::sim::ChoiceSession::query_active( (
                p != nullptr &&
                p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
            ccb::protocol::ChoiceSpec::confirm( "iuse_actor::place_trap_bury", bury_msg ) );
        if( !bury_ans ) {
            return std::nullopt;
        }
        bury = !bury_ans->cancelled && bury_ans->confirmed;
    }
    const place_trap_actor::data &data = bury ? buried_data : unburied_data;

    p->add_msg_if_player( m_info, data.done_message.translated(), here->tername( pos ) );
    p->practice( skill_traps, data.practice );
    p->practice_proficiency( proficiency_prof_traps,
                             time_duration::from_seconds( data.practice * 30 ) );
    p->practice_proficiency( proficiency_prof_trapsetting,
                             time_duration::from_seconds( data.practice * 30 ) );

    //Total time to set the trap will be determined by player's skills and proficiencies
    int move_cost_final = std::round( ( data.moves * std::min( 1,
        ( data.practice ^ 2 ) ) ) / ( p->get_skill_level( skill_traps ) <= 1 ? 1 : p->get_skill_level(
                                          skill_traps ) ) );
    if( !p->has_proficiency( proficiency_prof_trapsetting ) ) {
        move_cost_final = move_cost_final * 2;
    }
    if( !p->has_proficiency( proficiency_prof_traps ) ) {
        move_cost_final = move_cost_final * 4;
    }

    //This probably needs to be done via assign_activity
    p->mod_moves( -move_cost_final );

    place_and_add_as_known( *p, pos, data.trap );
    const trap &placed_trap = here->tr_at( pos );
    if( !placed_trap.is_null() ) {
        const_cast<trap &>( placed_trap ).set_trap_data( it.typeId() );
    }
    for( const tripoint_bub_ms &t : here->points_in_radius( pos, data.trap.obj().get_trap_radius(),
            0 ) ) {
        if( t != pos ) {
            place_and_add_as_known( *p, t, outer_layer_trap );
        }
    }
    return 1;
}

std::unique_ptr<iuse_actor> deploy_tent_actor::clone() const
{
    return std::make_unique<deploy_tent_actor>( *this );
}

void deploy_tent_actor::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "radius", radius, 1 );
    optional( obj, false, "wall", wall );
    optional( obj, false, "floor", floor );
    optional( obj, false, "floor_center", floor_center );
    optional( obj, false, "door_opened", door_opened );
    optional( obj, false, "door_closed", door_closed );
    optional( obj, false, "broken_type", broken_type );
}

std::optional<int> deploy_tent_actor::use( Character *p, item &it, map *here,
        const tripoint_bub_ms & ) const
{
    if( !here || !here->is_reality_bubble() ) { // Or make 'choose_direction' map aware.
        debugmsg( "deply_tent_actor::use can only be called from the reality bubble" );
        return std::nullopt;
    }

    int diam = 2 * radius + 1;
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    ccb::protocol::ChoiceSpec dir_spec = ccb::protocol::ChoiceSpec::target_coord(
        "iuse_actor::deploy_tent_dir",
        string_format( _( "Put up the %s where (%dx%d clear area)?" ), it.tname(), diam, diam ) );
    dir_spec.prompt_key = "relative_dir";
    const ccb::protocol::ChoiceAnswer *const dir_ans = ccb::sim::ChoiceSession::query_active( (
            p != nullptr &&
            p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
        std::move( dir_spec ) );
    if( !dir_ans || dir_ans->cancelled || !dir_ans->target_coord ) {
        return std::nullopt;
    }
    const tripoint_rel_ms direction( dir_ans->target_coord->x, dir_ans->target_coord->y,
                                     dir_ans->target_coord->z );

    // We place the center of the structure (radius + 1)
    // spaces away from the player.
    // First check there's enough room.
    const tripoint_bub_ms center = p->pos_bub( *here ) + point_rel_ms( ( radius + 1 ) * direction.x(),
        ( radius + 1 ) * direction.y() );
    creature_tracker &creatures = ( *( p->world() != nullptr &&
                                       p->world()->creatures() != nullptr ? p->world()->creatures() : g->runtime().creatures() ) );
    for( const tripoint_bub_ms &dest : here->points_in_radius( center, radius ) ) {
        if( const optional_vpart_position vp = here->veh_at( dest ) ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                      _( "The %s is in the way." ), vp->vehicle().name );
            return std::nullopt;
        }
        if( const Creature *const c = creatures.creature_at( dest ) ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                      _( "The %s is in the way." ), c->disp_name() );
            return std::nullopt;
        }
        if( here->impassable( dest ) || !here->has_flag( ter_furn_flag::TFLAG_FLAT, dest ) ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                      _( "The %s in that direction isn't suitable for placing the %s." ),
                                      here->name( dest ), it.tname() );
            return std::nullopt;
        }
        if( here->has_furn( dest ) ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                      _( "There is already furniture (%s) there." ), here->furnname( dest ) );
            return std::nullopt;
        }
    }

    //checks done start activity:
    tent_placement_activity_actor actor( to_moves<int>( 20_minutes ), direction, radius, it, wall,
                                         floor, floor_center, door_closed );
    ( ( p != nullptr &&
        p->world() != nullptr ) ? p->world()->player() : ( here->world() != nullptr ?
                here->world()->player() : g->runtime().player() ) ).assign_activity( actor );
    p->i_rem( &it );
    return 0;
}

bool deploy_tent_actor::check_intact( const tripoint_bub_ms &center ) const
{
    map &here = g->runtime().current_map();
    for( const tripoint_bub_ms &dest : here.points_in_radius( center, radius ) ) {
        const furn_id &fid = here.furn( dest );
        if( dest == center && floor_center ) {
            if( fid != *floor_center ) {
                return false;
            }
        } else if( square_dist( dest, center ) < radius ) {
            // So we are inside the tent
            if( fid != floor ) {
                return false;
            }
        } else {
            // We are on the border of the tent
            if( fid != wall && fid != door_opened && fid != door_closed ) {
                return false;
            }
        }
    }
    return true;
}

place_trap_actor::place_trap_actor( const std::string &type ) :
    iuse_actor( type ), needs_neighbor_terrain( ter_str_id::NULL_ID() ),
    outer_layer_trap( trap_str_id::NULL_ID() ) {}

place_trap_actor::data::data() : trap( trap_str_id::NULL_ID() ) {}


