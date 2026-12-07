#include "domains/game/game_internal.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json-inl.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "protocol/command.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/movement_prompt_port.h"
#include "sim/world/choice_session.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/map/maptile_fwd.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monexamine.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/game/world_ops.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/tileray.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/game/sim_world.h"

static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_stunned( "stunned" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const flag_id json_flag_CONVECTS_TEMPERATURE( "CONVECTS_TEMPERATURE" );
static const json_character_flag json_flag_GRAB( "GRAB" );
static const trait_id trait_LEG_TENT_BRACE( "LEG_TENT_BRACE" );

static int maptile_field_intensity( maptile &mt, field_type_id fld )
{
    const field_entry *field_ptr = mt.find_field( fld );

    return field_ptr == nullptr ? 0 : field_ptr->get_field_intensity();
}

units::temperature_delta get_heat_radiation( const ccb::sim::WorldRuntime &wr,
        const tripoint_bub_ms &location )
{
    units::temperature_delta temp_mod = units::from_kelvin_delta( 0 );
    if( wr.primary_character() == nullptr || wr.active_map_context() == nullptr ) {
        return temp_mod;
    }
    Character &player_character = wr.player();
    map &here = wr.current_map();
    // Convert it to an int id once, instead of 139 times per turn
    const field_type_id fd_fire_int = fd_fire.id();
    for( const tripoint_bub_ms &dest : here.points_in_radius( location, 6 ) ) {
        int heat_intensity = 0;

        maptile mt = here.maptile_at( dest );

        int ffire = maptile_field_intensity( mt, fd_fire_int );
        if( ffire > 0 ) {
            heat_intensity = ffire;
        } else  {
            heat_intensity = mt.get_ter()->heat_radiation;
        }
        if( heat_intensity == 0 ) {
            // No heat source here
            continue;
        }
        if( player_character.pos_bub() == location ) {
            bool heat_can_spread = true;
            for( const tripoint_bub_ms &p : line_to( player_character.pos_bub(), dest ) ) {
                if( !here.has_flag( ter_furn_flag::TFLAG_PERMEABLE, p ) && here.impassable( p ) ) {
                    heat_can_spread = false;
                    break;
                }
            }
            if( !heat_can_spread ) {
                continue;
            }
        } else if( !here.sees( location, dest, -1 ) ) {
            continue;
        }
        // Ensure fire_dist >= 1 to avoid divide-by-zero errors.
        const int fire_dist = std::max( 1, square_dist( dest, location ) );
        temp_mod += units::from_fahrenheit_delta( 6.f * heat_intensity * heat_intensity / fire_dist );
    }
    return temp_mod;
}

int get_best_fire( const ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &location )
{
    int best_fire = 0;
    if( wr.primary_character() == nullptr || wr.active_map_context() == nullptr ) {
        return best_fire;
    }
    Character &player_character = wr.player();
    map &here = wr.current_map();
    // Convert it to an int id once, instead of 139 times per turn
    const field_type_id fd_fire_int = fd_fire.id();
    for( const tripoint_bub_ms &dest : here.points_in_radius( location, 6 ) ) {
        int heat_intensity = 0;

        maptile mt = here.maptile_at( dest );

        int ffire = maptile_field_intensity( mt, fd_fire_int );
        if( ffire > 0 ) {
            heat_intensity = ffire;
        } else  {
            heat_intensity = mt.get_ter()->heat_radiation;
        }
        if( heat_intensity == 0 ) {
            // No heat source here
            continue;
        }
        if( player_character.pos_bub() == location ) {
            if( !here.clear_path( dest, location, -1, 1, 100 ) ) {
                continue;
            }
        } else if( !here.sees( location, dest, -1 ) ) {
            continue;
        }
        if( square_dist( dest, location ) <= 1 ) {
            // Extend limbs/lean over a single adjacent fire to warm up
            best_fire = std::max( best_fire, heat_intensity );
        }
    }
    return best_fire;
}

units::temperature_delta get_convection_temperature( const ccb::sim::WorldRuntime &wr,
        const tripoint_bub_ms &location )
{
    units::temperature_delta temp_mod = units::from_kelvin_delta( 0 );
    if( wr.active_map_context() == nullptr ) {
        return temp_mod;
    }
    map &here = wr.current_map();
    // Directly on lava tiles
    units::temperature_delta lava_mod = here.tr_at( location ).has_flag(
                                            json_flag_CONVECTS_TEMPERATURE ) ?
                                        units::from_fahrenheit_delta( fd_fire->get_intensity_level().convection_temperature_mod ) :
                                        units::from_kelvin_delta( 0 );
    // Modifier from fields
    for( auto &fd : here.field_at( location ) ) {
        // Nullify lava modifier when there is open fire
        if( fd.first.obj().has_fire ) {
            lava_mod = units::from_kelvin_delta( 0 );
        }
        temp_mod += units::from_fahrenheit_delta(
                        fd.second.get_intensity_level().convection_temperature_mod );
    }
    return temp_mod + lava_mod;
}
/* Knockback target at t by force number of tiles in direction from s to t
   stun > 0 indicates base stun duration, and causes impact stun; stun == -1 indicates only impact stun
   dam_mult multiplies impact damage, bash effect on impact, and sound level on impact */

namespace ccb::domains::game
{

void knockback( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &s, const tripoint_bub_ms &t,
                int force, int stun, int dam_mult )
{
    std::vector<tripoint_bub_ms> traj;
    traj.clear();
    traj = line_to( s, t, 0, 0 );
    traj.insert( traj.begin(), s ); // how annoying, line_to() doesn't include the originating point!
    traj = continue_line( traj, force );
    traj.insert( traj.begin(), t ); // how annoying, continue_line() doesn't either!

    knockback( wr, traj, stun, dam_mult );
}

} // namespace ccb::domains::game

/* Knockback target at traj.front() along line traj; traj should already have considered knockback distance.
   stun > 0 indicates base stun duration, and causes impact stun; stun == -1 indicates only impact stun
   dam_mult multiplies impact damage, bash effect on impact, and sound level on impact */

namespace
{

void apply_knockback_wall_bash( Character &ch, map &here, std::size_t force_remaining, int dam_mult )
{
    static const std::array<bodypart_id, 8> bps = {{
            bodypart_id( "head" ), bodypart_id( "arm_l" ), bodypart_id( "arm_r" ),
            bodypart_id( "hand_l" ), bodypart_id( "hand_r" ), bodypart_id( "torso" ),
            bodypart_id( "leg_l" ), bodypart_id( "leg_r" )
        }
    };
    for( const bodypart_id &bp : bps ) {
        if( ccb::sim::random::chance( ch.world(),  2 ) ) {
            ch.deal_damage( nullptr, bp, damage_instance( damage_bash, force_remaining * dam_mult ) );
        }
    }
    ch.check_dead_state( &here );
}

void apply_player_impact_stun( Character &u, std::size_t force_remaining )
{
    if( u.has_effect( effect_stunned ) ) {
        ccb::sim::messages::push( u.world(),  m_bad, n_gettext( "You were stunned AGAIN for %d turn!",
                                   "You were stunned AGAIN for %d turns!", force_remaining ), force_remaining );
    } else {
        ccb::sim::messages::push( u.world(),  m_bad, n_gettext( "You were stunned for %d turn!",
                                   "You were stunned for %d turns!", force_remaining ), force_remaining );
    }
    u.add_effect( effect_stunned, 1_turns * force_remaining );
}

void knockback_monster( ccb::sim::WorldRuntime &wr, map &here, creature_tracker &creatures,
                        monster *targ, std::vector<tripoint_bub_ms> &traj,
                        const tripoint_bub_ms &pos, int stun, int dam_mult )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const tripoint_bub_ms targ_pos = targ->pos_bub( here );
    if( stun > 0 ) {
        targ->add_effect( effect_stunned, 1_turns * stun );
        ccb::sim::messages::push( here.world(),  _( "%s was stunned!" ), targ->name() );
    }
    for( size_t i = 1; i < traj.size(); i++ ) {
        if( here.impassable( traj[i].xy() ) ) {
            targ->setpos( here, traj[i - 1] );
            const std::size_t force_remaining = traj.size() - i;
            if( stun != 0 ) {
                targ->add_effect( effect_stunned, 1_turns * force_remaining );
                ccb::sim::messages::push( here.world(),  _( "%s was stunned!" ), targ->name() );
                ccb::sim::messages::push( here.world(),  _( "%s slammed into an obstacle!" ), targ->name() );
                targ->apply_damage( nullptr, bodypart_id( "torso" ), dam_mult * force_remaining );
                targ->check_dead_state( &here );
            }
            ccb::domains::maps::bash( here, traj[i], 2 * dam_mult * force_remaining );
            break;
        } else if( creatures.creature_at( traj[i] ) ) {
            targ->setpos( here, traj[i - 1] );
            const std::size_t force_remaining = traj.size() - i;
            if( stun != 0 ) {
                targ->add_effect( effect_stunned, 1_turns * force_remaining );
                ccb::sim::messages::push( here.world(),  _( "%s was stunned!" ), targ->name() );
            }
            traj.erase( traj.begin(), traj.begin() + i );
            if( creatures.creature_at<monster>( traj.front() ) ) {
                ccb::sim::messages::push( here.world(),  _( "%s collided with something else and sent it flying!" ),
                                          targ->name() );
            } else if( npc *const guy = creatures.creature_at<npc>( traj.front() ) ) {
                ccb::sim::messages::push( ( guy != nullptr ? guy->world() : nullptr ),  guy->identity().male ?
                         _( "%s collided with someone else and sent him flying!" ) :
                         _( "%s collided with someone else and sent her flying!" ), targ->name() );
            } else if( pos == traj.front() ) {
                ccb::sim::messages::push( here.world(),  m_bad, _( "%s collided with you and sent you flying!" ),
                                          targ->name() );
            }
            ccb::domains::game::knockback( wr, traj, stun, dam_mult );
            break;
        }
        targ->setpos( here, traj[i] );
        if( here.has_flag( ter_furn_flag::TFLAG_LIQUID, targ_pos ) && targ->can_drown() &&
            !targ->is_dead() ) {
            targ->die( &here, nullptr );
            if( sw.u.sees( here, *targ ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s drowns!" ), targ->name() );
            }
        }
        if( !here.has_flag( ter_furn_flag::TFLAG_LIQUID, targ_pos ) &&
            targ->has_flag( mon_flag_AQUATIC ) && !targ->is_dead() ) {
            targ->die( &here, nullptr );
            if( sw.u.sees( here, *targ ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s flops around and dies!" ), targ->name() );
            }
        }
    }
}

void knockback_npc( ccb::sim::WorldRuntime &wr, map &here, creature_tracker &creatures, npc *targ,
                    std::vector<tripoint_bub_ms> &traj, const tripoint_bub_ms &pos,
                    int stun, int dam_mult )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( stun > 0 ) {
        targ->add_effect( effect_stunned, 1_turns * stun );
        ccb::sim::messages::push( here.world(),  _( "%s was stunned!" ), targ->get_name() );
    }
    for( size_t i = 1; i < traj.size(); i++ ) {
        if( here.impassable( traj[i].xy() ) ) {
            targ->setpos( here, traj[i - 1] );
            const std::size_t force_remaining = traj.size() - i;
            if( stun != 0 ) {
                targ->add_effect( effect_stunned, 1_turns * force_remaining );
                if( targ->has_effect( effect_stunned ) ) {
                    ccb::sim::messages::push( here.world(),  _( "%s was stunned!" ), targ->get_name() );
                }
                apply_knockback_wall_bash( *targ, here, force_remaining, dam_mult );
            }
            ccb::domains::maps::bash( here, traj[i], 2 * dam_mult * force_remaining );
            break;
        } else if( creatures.creature_at( traj[i] ) ) {
            targ->setpos( here, traj[i - 1] );
            const std::size_t force_remaining = traj.size() - i;
            if( stun != 0 ) {
                ccb::sim::messages::push( here.world(),  _( "%s was stunned!" ), targ->get_name() );
                targ->add_effect( effect_stunned, 1_turns * force_remaining );
            }
            traj.erase( traj.begin(), traj.begin() + i );
            const tripoint_bub_ms &traj_front = traj.front();
            if( creatures.creature_at<monster>( traj_front ) ) {
                ccb::sim::messages::push( here.world(),  _( "%s collided with something else and sent it flying!" ),
                                          targ->get_name() );
            } else if( npc *const guy = creatures.creature_at<npc>( traj_front ) ) {
                ccb::sim::messages::push( ( guy != nullptr ? guy->world() : nullptr ),  guy->identity().male ?
                         _( "%s collided with someone else and sent him flying!" ) :
                         _( "%s collided with someone else and sent her flying!" ), targ->get_name() );
            } else if( pos.x() == traj_front.x() && pos.y() == traj_front.y() &&
                       sw.u.has_trait( trait_LEG_TENT_BRACE ) &&
                       ccb::domains::character::is_barefoot( sw.u ) ) {
                ccb::sim::messages::push( ( guy != nullptr ? guy->world() : nullptr ),
                                          _( "%s collided with you, and barely dislodges your tentacles!" ), targ->get_name() );
            } else if( pos.x() == traj_front.x() && pos.y() == traj_front.y() ) {
                ccb::sim::messages::push( ( guy != nullptr ? guy->world() : nullptr ),  m_bad,
                                          _( "%s collided with you and sent you flying!" ), targ->get_name() );
            }
            ccb::domains::game::knockback( wr, traj, stun, dam_mult );
            break;
        }
        targ->setpos( here, traj[i] );
    }
}

void knockback_player( ccb::sim::WorldRuntime &wr, map &here, creature_tracker &creatures,
                       std::vector<tripoint_bub_ms> &traj, const tripoint_bub_ms &pos,
                       int stun, int dam_mult )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    std::size_t force_remaining = traj.size();
    if( stun > 0 ) {
        sw.u.add_effect( effect_stunned, 1_turns * stun );
        ccb::sim::messages::push( here.world(),  m_bad, n_gettext( "You were stunned for %d turn!",
                                   "You were stunned for %d turns!", stun ), stun );
    }
    for( size_t i = 1; i < traj.size(); i++ ) {
        if( here.impassable( traj[i] ) ) {
            sw.u.setpos( here, traj[i - 1] );
            force_remaining = traj.size() - i;
            if( stun != 0 ) {
                apply_player_impact_stun( sw.u, force_remaining );
                apply_knockback_wall_bash( sw.u, here, force_remaining, dam_mult );
            }
            ccb::domains::maps::bash( here, traj[i], 2 * dam_mult * force_remaining );
            break;
        } else if( creatures.creature_at( traj[i] ) ) {
            sw.u.setpos( here, traj[i - 1] );
            force_remaining = traj.size() - i;
            if( stun != 0 ) {
                apply_player_impact_stun( sw.u, force_remaining );
            }
            traj.erase( traj.begin(), traj.begin() + i );
            if( creatures.creature_at<monster>( traj.front() ) ) {
                ccb::sim::messages::push( here.world(),  _( "You collided with something and sent it flying!" ) );
            } else if( npc *const guy = creatures.creature_at<npc>( traj.front() ) ) {
                ccb::sim::messages::push( ( guy != nullptr ? guy->world() : nullptr ),  guy->identity().male ?
                         _( "You collided with someone and sent him flying!" ) :
                         _( "You collided with someone and sent her flying!" ) );
            }
            ccb::domains::game::knockback( wr, traj, stun, dam_mult );
            break;
        }
        if( here.has_flag( ter_furn_flag::TFLAG_LIQUID, pos ) && force_remaining == 0 ) {
            avatar_action::swim( here, sw.u, pos );
        } else {
            sw.u.setpos( here, traj[i] );
        }
    }
}

bool prepare_fling_velocity( Creature *c, Character *you, float &flvel, bool intentional )
{
    for( const effect &eff : c->get_effects_with_flag( json_flag_GRAB ) ) {
        if( !ccb::sim::random::ratio( ( you != nullptr ? you->world() : nullptr ),  flvel / 2,
                                      eff.get_intensity() ) ) {
            c->add_msg_player_or_npc( m_warning,
                                      _( "You're almost sent flying, but something holds you in place!" ),
                                      _( "<npcname> is almost sent flying, but something holds them in place!" ) );
            return false;
        }
        c->remove_effect( eff.get_id(), eff.get_bp() );
    }
    if( !intentional && you != nullptr ) {
        const double knockback_resist = you->calculate_by_enchantment( 0.0,
                                        enchant_vals::mod::KNOCKBACK_RESIST );
        if( knockback_resist >= 1 ) {
            return false;
        }
        flvel *= 1 - knockback_resist;
    }
    return true;
}

bool resolve_fling_step_collision( map &here, creature_tracker &creatures, Creature *c,
                                   const tripoint_bub_ms &pt, float flvel, float &force )
{
    if( monster *const mon_ptr = creatures.creature_at<monster>( pt ) ) {
        monster &critter = *mon_ptr;
        force = std::min<float>( 1.5f * critter.type->hp, flvel );
        const int damage = ccb::sim::random::range( here.world(),  force, force * 2.0f ) / 6;
        c->impact( damage, pt );
        const int zed_damage = std::max( 0,
                                         ( damage - critter.get_armor_type( damage_bash, bodypart_id( "torso" ) ) ) * 6 );
        critter.apply_damage( c, bodypart_id( "torso" ), zed_damage );
        critter.check_dead_state( &here );
        return critter.is_dead();
    }
    if( here.impassable( pt ) ) {
        force = !here.veh_at( pt ).obstacle_at_part() ?
                std::min<float>( here.bash_strength( pt ), flvel ) : flvel - 1;
        const int damage = ccb::sim::random::range( here.world(),  force, force * 2.0f ) / 9;
        c->impact( damage, pt );
        if( ccb::domains::maps::is_bashable( here, pt ) ) {
            ccb::domains::maps::bash( here, pt, flvel );
            return here.passable( pt );
        }
        return false;
    }
    return true;
}

void finish_fling_landing( const ccb::sim::WorldRuntime &wr, map &here, Creature *c,
                           Character *you, const tripoint_bub_ms &pos, float flvel, bool thru,
                           bool controlled, bool is_u )
{
    if( !here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, pos ) ) {
        if( thru && ccb::domains::maps::is_open_air( here, pos ) ) {
            ccb::domains::maps::creature_on_trap( here, *c, false );
        } else {
            int force = ccb::sim::random::range( ( you != nullptr ? you->world() : nullptr ),  flvel,
                                                 flvel * 2 ) / 9;
            if( controlled ) {
                force = std::max( force / 2 - 5, 0 );
            }
            if( force > 0 ) {
                const int dmg = c->impact( force, pos );
                ccb::domains::maps::bash( here, pos, dmg / 4, false, false, false );
            }
            ccb::domains::maps::creature_on_trap( here, *c, false );
        }
    } else {
        c->underwater = true;
        if( you != nullptr ) {
            ccb::domains::game::water_affect_items( wr, *you );
        }
        if( is_u ) {
            if( controlled ) {
                ccb::sim::messages::push( ( you != nullptr ? you->world() : nullptr ),
                                          _( "You dive into water." ) );
            } else {
                ccb::sim::messages::push( ( you != nullptr ? you->world() : nullptr ),  m_warning,
                                          _( "You fall into water." ) );
            }
        }
    }
}

} // namespace

namespace ccb::domains::game
{

void knockback( ccb::sim::WorldRuntime &wr, std::vector<tripoint_bub_ms> &traj, int stun,
                int dam_mult )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    tripoint_bub_ms tp = traj.front();
    map &here = wr.current_map();
    const tripoint_bub_ms pos = sw.u.pos_bub( here );

    creature_tracker &creatures = *wr.creatures();
    if( !creatures.creature_at( tp ) ) {
        debugmsg( _( "Nothing at (%d,%d,%d) to knockback!" ), tp.x(), tp.y(), tp.z() );
        return;
    }
    if( monster *const targ = creatures.creature_at<monster>( tp, true ) ) {
        knockback_monster( wr, here, creatures, targ, traj, pos, stun, dam_mult );
    } else if( npc *const targ = creatures.creature_at<npc>( tp ) ) {
        knockback_npc( wr, here, creatures, targ, traj, pos, stun, dam_mult );
    } else if( pos == tp ) {
        knockback_player( wr, here, creatures, traj, pos, stun, dam_mult );
    }
}

bool fling_creature( ccb::sim::WorldRuntime &wr, Creature *c, const units::angle &dir,
                     float flvel, bool controlled, bool intentional )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( c == nullptr ) {
        debugmsg( "game::fling_creature invoked on null target" );
        return false;
    }
    if( c->is_dead_state() || c->is_hallucination() || c->has_flag( json_flag_CANNOT_MOVE ) ) {
        return false;
    }

    map &here = wr.current_map();
    tripoint_bub_ms pos = c->pos_bub( here );
    const bool is_u = c == &sw.u;
    const bool animate = is_u ||
                         options_manager::get_option<bool>( wr.options(),  "ANIMATIONS" );
    Character *you = dynamic_cast<Character *>( c );

    if( !prepare_fling_velocity( c, you, flvel, intentional ) ) {
        return false;
    }

    bool thru = true;
    tileray tdir( dir );
    int range = flvel / 10;
    tripoint_bub_ms pt = pos;
    creature_tracker &creatures = *wr.creatures();
    while( range > 0 ) {
        c->underwater = false;
        const bool seen = is_u || sw.u.sees( here, *c );
        tdir.advance();
        pt.x() = pos.x() + tdir.dx();
        pt.y() = pos.y() + tdir.dy();
        float force = 0.0f;

        thru = resolve_fling_step_collision( here, creatures, c, pt, flvel, force );
        if( c->is_dead_state() ) {
            return true;
        }

        flvel -= force;
        if( thru ) {
            if( you != nullptr ) {
                if( you->body_state().in_vehicle ) {
                    ccb::domains::maps::unboard_vehicle( here, you->pos_bub( here ) );
                }
                if( is_u ) {
                    update_map( wr, pt.x(), pt.y() );
                    pos = c->pos_bub( here );
                } else {
                    you->setpos( here, pt );
                }
            } else if( !creatures.creature_at( pt ) ) {
                c->setpos( here, pt );
            }
        } else {
            break;
        }
        range--;
        if( animate && ( seen || sw.u.sees( here, *c ) ) ) {
            ccb::sim::session::invalidate_main_ui();
            ccb::sim::session::pump_input_events();
            ccb::sim::session::redraw_viewport();
            ccb::sim::session::refresh_display();
        }
    }

    finish_fling_landing( wr, here, c, you, pos, flvel, thru, controlled, is_u );
    return true;
}

std::optional<tripoint_bub_ms> point_selection_menu( ccb::sim::WorldRuntime &wr,
        const std::vector<tripoint_bub_ms> &pts, bool /*up*/ )
{
    if( pts.empty() ) {
        debugmsg( "point_selection_menu called with empty point set" );
        return std::nullopt;
    }
    if( pts.size() == 1 ) {
        return pts.front();
    }
    map &here = wr.current_map();
    const tripoint_bub_ms origin = ccb::internal::game_split::sim_world_ref( wr ).u.pos_bub();
    const tripoint_abs_ms abs_origin = here.get_abs( origin );
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( pts.size() );
    for( const tripoint_bub_ms &pt : pts ) {
        const tripoint_abs_ms abs_pt = here.get_abs( pt );
        opts.push_back( {
            string_format( "%d,%d,%d", abs_pt.x(), abs_pt.y(), abs_pt.z() ),
            string_format( "(%d,%d,%d)", pt.x(), pt.y(), pt.z() ),
            true
        } );
    }
    ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::target_coord(
                                         "game::point_selection_menu", _( "Climb where?" ),
                                         std::move( opts ) );
    spec.prompt_key = "climb_landing";
    spec.suggested_target = ccb::protocol::world_coord{
        abs_origin.x(), abs_origin.y(), abs_origin.z()
    };
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            &wr, std::move( spec ) );
    if( ans == nullptr || ans->cancelled || !ans->target_coord ) {
        return std::nullopt;
    }
    return here.get_bub( tripoint_abs_ms(
                             ans->target_coord->x, ans->target_coord->y, ans->target_coord->z ) );
}

} // namespace ccb::domains::game
namespace cata_event_dispatch
{
void avatar_moves( const tripoint_abs_ms &old_abs_pos, Character &u, const map &m )
{
    character_moves( old_abs_pos, u, m );
}

void character_moves( const tripoint_abs_ms &old_abs_pos, Character &who, const map &m )
{
    const character_action_guard lifetime( who );
    const tripoint_bub_ms new_pos = who.pos_bub();
    const tripoint_abs_ms new_abs_pos = m.get_abs( new_pos );
    mtype_id mount_type;
    if( who.is_mounted() ) {
        mount_type = who.body_state().mounted_creature->type->id;
    }
    ccb::sim::WorldRuntime *const world = m.world() != nullptr ? m.world() : who.world();
    const bool is_u = world != nullptr && &who == world->primary_character();
    if( is_u && world->events() != nullptr ) {
        world->events()->send<event_type::avatar_moves>
        ( mount_type, m.ter( new_pos ).id(),
          who.current_movement_mode(), who.is_underwater(), new_pos.z() );
    }
    if( !lifetime ) {
        return;
    }

    const tripoint_abs_omt old_abs_omt( coords::project_to<coords::omt>(
                                            old_abs_pos ) );
    const tripoint_abs_omt new_abs_omt( coords::project_to<coords::omt>(
                                            new_abs_pos ) );
    if( old_abs_omt != new_abs_omt && world != nullptr && world->overmaps() != nullptr ) {
        overmapbuffer &omb = *world->overmaps();
        const oter_id &cur_ter = omb.ter( new_abs_omt );
        const oter_id &past_ter = omb.ter( old_abs_omt );
        if( is_u && world->events() != nullptr ) {
            world->events()->send<event_type::avatar_enters_omt>
            ( new_abs_omt.raw(), cur_ter );
            omb.add_extra_note( new_abs_omt );
        }
        if( !lifetime ) {
            return;
        }
        ccb::sim::scripting::domain_script_port( world ).invoke_overmap_terrain_handler(
            *past_ter, "exit", ccb::sim::scripting::to_domain_point3( old_abs_omt ),
            ccb::sim::scripting::to_domain_point3( new_abs_omt ), who );

        if( !lifetime ) {
            return;
        }
        ccb::sim::scripting::domain_script_port( world ).invoke_overmap_terrain_handler(
            *cur_ter, "entry", ccb::sim::scripting::to_domain_point3( old_abs_omt ),
            ccb::sim::scripting::to_domain_point3( new_abs_omt ), who );

    }
}
} // namespace cata_event_dispatch
