#include <algorithm>
#include "sim/prompts/inventory_prompt_port.h"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/items/game_inventory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/spell_impact.h"
#include "domains/systems/magic_spell_effect_helpers.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/systems/magic_ter_furn_transform.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/items/pickup.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/character/player_control.h"
#include "domains/systems/magic_spell_effect_internal.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

static const efftype_id effect_teleglow( "teleglow" );

namespace
{
int run_area_expander( area_expander &exp, const ::map &here, const tripoint_bub_ms &center )
{
    exp.enqueue( center, center, 0.0 );

    static constexpr std::array<int, 8> x_offset = {{ -1, 1,  0, 0,  1, -1, -1, 1  }};
    static constexpr std::array<int, 8> y_offset = {{  0, 0, -1, 1, -1,  1, -1, 1  }};

    // Number of nodes expanded.
    int expanded = 0;

    while( !exp.frontier.empty() ) {
        int best_index = exp.frontier.top();
        exp.frontier.pop();

        for( size_t i = 0; i < 8; i++ ) {
            area_expander::node &best = exp.area[best_index];
            const tripoint_bub_ms &pt = best.position + point( x_offset[ i ], y_offset[ i ] );

            if( here.impassable( pt ) ) {
                continue;
            }

            float center_range = static_cast<float>( rl_dist( center, pt ) );
            if( exp.max_range > 0 && center_range > exp.max_range ) {
                continue;
            }

            if( exp.max_expand > 0 && expanded > exp.max_expand && exp.contains( pt ) ) {
                continue;
            }

            float delta_range = trig_dist( best.position, pt );
            if( delta_range == 0.0f ) {
                continue;
            }

            if( best.cost + delta_range > exp.max_range && exp.max_range > 0 ) {
                continue;
            }

            if( exp.enqueue( best.position, pt, best.cost + delta_range ) ) {
                expanded++;
            }
        }
    }

    return expanded;
}
} // namespace

namespace ccb::internal::magic_spell_effect_split
{

void move_items( map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to )
{
    for( const item &it : here.i_at( from ) ) {
        here.add_item( to, it );
    }
    here.i_clear( from );
}

void move_field( map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to )
{
    field &src_field = here.field_at( from );
    std::map<field_type_id, int> moving_fields;
    for( const std::pair<const field_type_id, field_entry> &fd : src_field ) {
        if( fd.first.is_valid() && !fd.first.id().is_null() ) {
            const int intensity = fd.second.get_field_intensity();
            moving_fields.emplace( fd.first, intensity );
        }
    }
    for( const std::pair<const field_type_id, int> &fd : moving_fields ) {
        here.remove_field( from, fd.first );
        ccb::domains::maps::set_field_intensity( here,  to, fd.first, fd.second );
    }
}

} // namespace ccb::internal::magic_spell_effect_split


// Moving all objects from one point to another by the power of magic.
static void spell_move( const spell &sp, const Creature &caster,
                        const tripoint_bub_ms &from, const tripoint_bub_ms &to )
{
    if( from == to ) {
        return;
    }

    map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );

    // Moving creatures
    const bool can_target_self = sp.is_valid_target( spell_target::self );
    const bool can_target_ally = sp.is_valid_target( spell_target::ally );
    const bool can_target_hostile = sp.is_valid_target( spell_target::hostile );
    const bool can_target_creature = can_target_self || can_target_ally || can_target_hostile;

    ccb::sim::WorldRuntime *const wr = caster.world() != nullptr ? caster.world() : here.world();
    if( can_target_creature && wr != nullptr && wr->creatures() != nullptr ) {
        if( Creature *victim = wr->creatures()->creature_at<Creature>( from ) ) {
            Creature::Attitude cr_att = victim->attitude_to( wr->player() );
            bool valid = cr_att != Creature::Attitude::FRIENDLY && can_target_hostile;
            if( victim == &caster ) {
                valid = can_target_self;
            } else {
                valid |= cr_att == Creature::Attitude::FRIENDLY && can_target_ally;
                valid |= victim == &caster && can_target_self;
            }
            if( valid ) {
                victim->knock_back_to( to );
            }
        }
    }

    // Moving items
    if( sp.is_valid_target( spell_target::item ) ) {
        ccb::internal::magic_spell_effect_split::move_items( here, from, to );
    }

    // Moving fields.
    if( sp.is_valid_target( spell_target::field ) ) {
        ccb::internal::magic_spell_effect_split::move_field( here, from, to );
    }
}

static std::pair<field, tripoint_bub_ms> spell_remove_field( const spell &sp,
        const field_type_id &target_field_type_id,
        const tripoint_bub_ms &center,
        const Creature &caster )
{
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    area_expander expander;

    expander.max_range = sp.aoe( caster );
    run_area_expander( expander, here, center );
    expander.sort_ascending();

    field field_removed = field();
    tripoint_bub_ms field_position = tripoint_bub_ms();

    bool did_field_removal = false;

    for( const area_expander::node &node : expander.area ) {
        if( node.from == node.position ) {
            continue;
        }

        field &target_field = here.field_at( node.position );
        for( const std::pair<const field_type_id, field_entry> &fd : target_field ) {
            if( fd.first.is_valid() && !fd.first.id().is_null() &&
                fd.second.get_field_type() == target_field_type_id ) {
                field_removed = target_field;
                field_position = node.position;
                here.remove_field( node.position, target_field_type_id );
                did_field_removal = true;
            }
        }

        if( did_field_removal ) {
            // only remove one field in case of multiple
            break;
        }
    }

    return std::pair<field, tripoint_bub_ms> {field_removed, field_position};
}

static void handle_remove_fd_fatigue_field( const std::pair<field, tripoint_bub_ms>
        &fd_fatigue_field, Creature &caster )
{
    const map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );

    for( const std::pair<const field_type_id, field_entry> &fd : std::get<0>
         ( fd_fatigue_field ) ) {
        const int &intensity = fd.second.get_field_intensity();
        const translation &intensity_name = fd.second.get_intensity_level().name;
        const tripoint_bub_ms &field_position = std::get<1>( fd_fatigue_field );
        const bool sees_field = caster.sees( here, field_position );

        switch( intensity ) {
            case 1:

                if( sees_field ) {
                    caster.add_msg_if_player( m_neutral, _( "The %s fades.  You feel strange." ), intensity_name );
                } else {
                    caster.add_msg_if_player( m_neutral, _( "You suddenly feel strange." ) );
                }

                caster.add_effect( effect_teleglow, 1_hours );
                break;
            case 2:
                if( sees_field ) {
                    caster.add_msg_if_player( m_neutral, _( "The %s dissipates.  You feel strange." ), intensity_name );
                } else {
                    caster.add_msg_if_player( m_neutral, _( "You suddenly feel strange." ) );
                }

                caster.add_effect( effect_teleglow, 5_hours );
                break;
            case 3:
                if( sees_field ) {
                    caster.add_msg_if_player( m_bad, _( "The %s pulls you in as it closes and ejects you violently!" ),
                                              intensity_name );
                } else {
                    caster.add_msg_if_player( m_bad,
                                              _( "A nearby %s pulls you in as it closes and ejects you violently!" ),
                                              intensity_name );
                }

                caster.hurt_all_parts( 10, nullptr );
                caster.add_effect( effect_teleglow, 630_minutes );
                teleport::teleport_creature( caster );
                break;
        }
        break;
    }
}

void spell_effect::remove_field( const spell &sp, Creature &caster, const tripoint_bub_ms &center )
{
    const field_type_id &target_field_type_id = field_type_id( sp.effect_data() );
    std::pair<field, tripoint_bub_ms> field_removed = spell_remove_field( sp, target_field_type_id,
            center, caster );

    for( const std::pair<const field_type_id, field_entry> &fd : std::get<0>( field_removed ) ) {
        if( fd.first.is_valid() && !fd.first.id().is_null() ) {
            sp.make_sound( caster.pos_bub(), caster );

            if( fd.first.id() == fd_fatigue ) {
                handle_remove_fd_fatigue_field( field_removed, caster );
            } else {
                caster.add_msg_if_player( m_neutral, _( "The %s dissipates." ),
                                          fd.second.get_intensity_level().name );
            }
        }
    }
}

void spell_effect::area_pull( const spell &sp, Creature &caster, const tripoint_bub_ms &center )
{
    area_expander expander;

    expander.max_range = sp.aoe( caster );
    run_area_expander( expander, ccb::internal::magic_spell_effect_split::target_map( &caster ),
                       center );
    expander.sort_ascending();

    for( const area_expander::node &node : expander.area ) {
        if( node.from == node.position ) {
            continue;
        }

        spell_move( sp, caster, node.position, node.from );
    }
    sp.make_sound( caster.pos_bub(), caster );
}

void spell_effect::area_push( const spell &sp, Creature &caster, const tripoint_bub_ms &center )
{
    area_expander expander;

    expander.max_range = sp.aoe( caster );
    run_area_expander( expander, ccb::internal::magic_spell_effect_split::target_map( &caster ),
                       center );
    expander.sort_descending();

    for( const area_expander::node &node : expander.area ) {
        if( node.from == node.position ) {
            continue;
        }

        spell_move( sp, caster, node.from, node.position );
    }
    sp.make_sound( caster.pos_bub(), caster );
}

static void character_push_effects( Creature *caster, Character &guy, tripoint_bub_ms &push_dest,
                                    const int push_distance, const std::vector<tripoint_bub_ms> &push_vec )
{
    map &here = ccb::internal::magic_spell_effect_split::target_map( caster != nullptr ? caster :
                &guy );

    int dist_left = std::abs( push_distance );
    tripoint_bub_ms old_pushed_point = guy.pos_bub( here );
    for( const tripoint_bub_ms &pushed_point : push_vec ) {
        if( here.impassable( pushed_point ) ) {
            guy.hurtall( dist_left * 4, caster );
            push_dest = old_pushed_point;
            break;
        } else if( const ccb::sim::WorldRuntime *const wr = ( caster != nullptr &&
                   caster->world() != nullptr ? caster->world() : here.world() );
                   wr != nullptr && wr->creatures() != nullptr &&
                   wr->creatures()->creature_at( pushed_point ) ) {
            push_dest = old_pushed_point;
            break;
        } else {
            dist_left--;
            old_pushed_point = pushed_point;
        }
    }
    guy.setpos( here, push_dest );
}

static void push_monster_along_ray( ::map &here, creature_tracker &creatures, Creature &caster,
                                    monster &mon, const tripoint_bub_ms &push_point,
                                    const std::vector<tripoint_bub_ms> &push_vec,
                                    const int push_distance, tripoint_bub_ms &push_dest )
{
    int dist_left = std::abs( push_distance );
    tripoint_bub_ms old_pushed_push_point = push_point;
    for( const tripoint_bub_ms &pushed_push_point : push_vec ) {
        if( here.impassable( pushed_push_point ) ) {
            mon.apply_damage( &caster, bodypart_id(), dist_left * 10 );
            push_dest = old_pushed_push_point;
            break;
        } else if( creatures.creature_at( pushed_push_point ) ) {
            push_dest = old_pushed_push_point;
            break;
        } else {
            dist_left--;
            old_pushed_push_point = pushed_push_point;
        }
    }
    mon.setpos( here, push_dest );
}

static bool is_valid_push_target( const spell &sp, const Creature &caster,
                                  const tripoint_bub_ms &push_point, const Creature &critter )
{
    if( sp.is_valid_target( spell_target::self ) && push_point == caster.pos_bub() ) {
        return true;
    }
    const Creature::Attitude attitude_to_target = caster.attitude_to( critter );
    if( attitude_to_target == Creature::Attitude::FRIENDLY &&
        sp.is_valid_target( spell_target::ally ) ) {
        return true;
    }
    return ( attitude_to_target == Creature::Attitude::HOSTILE ||
             attitude_to_target == Creature::Attitude::NEUTRAL ) &&
           sp.is_valid_target( spell_target::hostile );
}

void spell_effect::directed_push( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp,
                                     target, caster );
    // this group of variables is for deferring movement of the avatar
    int pushed_distance = 0;
    tripoint_bub_ms push_to;
    std::vector<tripoint_bub_ms> pushed_vec;
    bool player_pushed = false;

    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );

    // whether it's push or pull, so how the multimap is sorted
    // -1 is push and 1 is pull
    const int sign = sp.damage( caster ) > 0 ? -1 : 1;

    std::multimap<int, tripoint_bub_ms> targets_ordered_by_range;
    for( const tripoint_bub_ms &pt : area ) {
        targets_ordered_by_range.emplace( sign * rl_dist( pt, caster.pos_bub() ), pt );
    }

    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const std::pair<const int, tripoint_bub_ms> &pair : targets_ordered_by_range ) {
        const tripoint_bub_ms &push_point = pair.second;
        const units::angle angle = coord_to_angle( caster.pos_bub(), target );
        // positive is push, negative is pull
        int push_distance = sp.damage( caster );
        const int prev_distance = rl_dist( caster.pos_bub(), target );
        if( push_distance < 0 ) {
            push_distance = std::max( -std::abs( push_distance ), -std::abs( prev_distance ) );
        }
        if( push_distance == 0 ) {
            continue;
        }

        tripoint_bub_ms push_dest;
        calc_ray_end( angle, push_distance, push_point, push_dest );
        const std::vector<tripoint_bub_ms> push_vec = line_to( push_point, push_dest );

        const Creature *critter = creatures.creature_at<Creature>( push_point );
        if( critter != nullptr && is_valid_push_target( sp, caster, push_point, *critter ) ) {
            monster *mon = creatures.creature_at<monster>( push_point );
            npc *guy = creatures.creature_at<npc>( push_point );
            Character *const char_at = creatures.creature_at<Character>( push_point );
            if( char_at != nullptr && caster.world() != nullptr &&
                char_at == caster.world()->primary_character() ) {
                // defer this because this absolutely must be done last in order not to mess up our calculations
                player_pushed = true;
                pushed_distance = push_distance;
                push_to = push_dest;
                pushed_vec = push_vec;
            } else if( mon ) {
                push_monster_along_ray( here, creatures, caster, *mon, push_point, push_vec,
                                        push_distance, push_dest );
            } else if( guy ) {
                character_push_effects( &caster, *guy, push_dest, push_distance, push_vec );
            }
        }

        if( sp.is_valid_target( spell_target::item ) && here.has_items( push_point ) ) {
            ccb::internal::magic_spell_effect_split::move_items( here, push_point, push_dest );
        }

        if( sp.is_valid_target( spell_target::field ) ) {
            ccb::internal::magic_spell_effect_split::move_field( here, push_point, push_dest );
        }
    }

    // deferred avatar pushing
    if( player_pushed && caster.world() != nullptr ) {
        character_push_effects( &caster, caster.world()->u(), push_to, pushed_distance,
                                pushed_vec );
    }
}

void spell_effect::dash( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const tripoint_bub_ms source = caster.pos_bub();
    if( source == target ) {
        return;
    }
    const std::vector<tripoint_bub_ms> trajectory_local = line_to( source, target );
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    const tripoint_abs_ms source_abs = caster.pos_abs();
    const units::angle direction = coord_to_angle( source, target );
    // uses abs() coordinates
    std::vector<tripoint_abs_ms> trajectory;
    trajectory.reserve( trajectory_local.size() );
    for( const tripoint_bub_ms &local_point : trajectory_local ) {
        trajectory.push_back( here.get_abs( local_point ) );
    }
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    const bool is_local_player = &caster == &wr->player();
    tripoint_abs_ms last_reached = source_abs;
    // save the amount of moves the caster has so we can restore them after the dash
    const int cur_moves = caster.get_moves();
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_abs_ms &step : trajectory ) {
        if( is_local_player ) {
            const tripoint_bub_ms next = here.get_bub( step );
            if( !here.inbounds( next ) ||
                !ccb::domains::maps::valid_move( here,  here.get_bub( last_reached ), next, false, true ) ||
                creatures.creature_at( next ) ) {
                break;
            } else if( last_reached != source_abs ) {
                sp.create_field( here.get_bub( last_reached ), caster );
            }
        }
        last_reached = step;
    }
    if( is_local_player && last_reached != source_abs ) {
        // A leap crosses unsupported tiles in flight. Walking each tile opens
        // the ledge menu, whose climb action can move the caster off the path
        // before the remaining steps run. Apply gravity and landing effects
        // only at the reachable endpoint, using the normal placement routine.
        ccb::domains::game::place_player( *wr, here.get_bub( last_reached ), true );
        ccb::sim::session::draw_ter_default();
    }
    caster.set_moves( cur_moves );

    tripoint_bub_ms far_target;
    calc_ray_end( direction, sp.aoe( caster ),
                  is_local_player ? caster.pos_bub() : here.get_bub( last_reached ),
                  far_target );

    spell_effect::override_parameters params( sp, caster );
    params.range = sp.aoe( caster );
    const std::set<tripoint_bub_ms> hit_area =
        ccb::internal::magic_spell_effect_split::spell_effect_cone_range_override( &here, params,
                here.get_bub( source_abs ),
                far_target );
    ccb::internal::magic_spell_effect_split::damage_targets( sp, caster, hit_area );
}

static bool drain_caster_hp_for_banishment( const spell &sp, Creature &caster, int overflow )
{
    while( overflow > 0 ) {
        int caster_total_hp = 0;
        int unbroken_parts = 0;
        for( const bodypart_id &part : caster.get_all_body_parts( get_body_part_flags::only_main ) ) {
            const int cur_part_hp = caster.get_part_hp_cur( part );
            if( cur_part_hp != 0 ) {
                caster_total_hp += cur_part_hp;
                unbroken_parts++;
            }
        }
        // we wannt to leave 1 hp on each already unbroken limb
        caster_total_hp -= unbroken_parts;
        if( overflow > caster_total_hp ) {
            std::string spell_name = sp.name();
            caster.add_msg_if_player( m_bad, string_format( _( "%s failed, you are too weak!" ), spell_name ) );
            return false;
        }
        // can change if a part has less hp than this
        float damage_per_part = static_cast<float>( overflow ) / static_cast<float>( unbroken_parts );
        int parts_checked = 0;
        for( const bodypart_id &part : caster.get_all_body_parts( get_body_part_flags::only_main ) ) {
            const int cur_part_hp = caster.get_part_hp_cur( part );
            if( cur_part_hp > std::ceil( damage_per_part ) ) {
                const int rolled_dam = roll_remainder( caster.world(), damage_per_part );
                caster.mod_part_hp_cur( part, -rolled_dam );
                overflow -= rolled_dam;
            } else {
                caster.mod_part_hp_cur( part, -( cur_part_hp - 1 ) );
                overflow -= cur_part_hp - 1;
                damage_per_part = static_cast<float>( overflow ) /
                                  static_cast<float>( unbroken_parts - parts_checked );
            }
            parts_checked++;
        }
    }
    return true;
}

void spell_effect::banishment( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    class map &here = ccb::internal::magic_spell_effect_split::target_map(
                              &caster ); // "map" is overridden by a spell_effect operation...
    int total_dam = sp.damage( caster );
    if( total_dam <= 0 ) {
        debugmsg( "ERROR: Banishment has negative or 0 damage value" );
    }

    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area(
            sp, target, caster );

    std::vector<monster *> target_mons;
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &potential_target : area ) {
        if( !sp.is_valid_target( caster, potential_target ) ) {
            continue;
        }
        // you can't banish npcs.
        if( monster *mon = creatures.creature_at<monster>( potential_target ) ) {
            target_mons.push_back( mon );
        }
    }

    if( target_mons.empty() ) {
        return;
    }

    for( monster *mon : target_mons ) {
        const int overflow = mon->get_hp() - total_dam;
        // reset overflow in case we have more monsters to do
        total_dam = 0;
        if( !drain_caster_hp_for_banishment( sp, caster, overflow ) ) {
            return;
        }

        caster.add_msg_if_player( m_good, string_format( _( "The %s disappears." ), mon->name() ) );
        // banished monsters take their stuff with them
        mon->death_drops = false;
        mon->die( &here, &caster );
    }
}

void spell_effect::pickup( const spell &sp, Creature &caster,
                           const tripoint_bub_ms &target )
{
    Character *c = caster.as_character();
    if( !c ) {
        // Only characters can loot items.
        return;
    }
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area(
            sp, target, caster );
    std::set<tripoint_bub_ms> valid_targets = {};
    for( const tripoint_bub_ms &potential_target : area ) {
        if( sp.is_valid_target( caster, potential_target ) ) {
            valid_targets.emplace( potential_target );
        }
    }

    int extra_moves_per_pickup = sp.damage( caster );
    Pickup::pick_info pickup_info = Pickup::pick_info( extra_moves_per_pickup >= 0 ?
                                    extra_moves_per_pickup : 0, -1_ml, -1_gram );
    std::vector<ccb::protocol::world_coord> target_coords;
    target_coords.reserve( valid_targets.size() );
    for( const tripoint_bub_ms &pt : valid_targets ) {
        target_coords.push_back( { pt.x(), pt.y(), pt.z() } );
    }
    drop_locations picked;
    ccb::sim::prompts::inv_pickup_into( target_coords, {}, &pickup_info, [&picked](
    const item_location & loc, const int qty ) {
        picked.emplace_back( loc, qty );
    } );
    ( *c ).pick_up( picked, pickup_info );

}

void spell_effect::for_each_impact( const spell &sp, Creature &caster,
                                    const tripoint_bub_ms &target,
                                    const std::function<void( const tripoint_bub_ms &, Creature * )> &callback )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area(
            sp, target, caster );
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &potential_target : area ) {
        if( !sp.is_valid_target( caster, potential_target ) ) {
            continue;
        }
        const bool targets_creature = sp.is_valid_target( spell_target::ally ) ||
                                      sp.is_valid_target( spell_target::hostile ) ||
                                      sp.is_valid_target( spell_target::self );
        callback( potential_target, targets_creature ?
                  creatures.creature_at<Creature>( potential_target ) : nullptr );
    }
}
