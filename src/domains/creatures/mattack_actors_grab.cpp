#include "domains/creatures/mattack_actors.h"
#include "sim/session/viewport_presentation_port.h"

#include "domains/combat/damage.h"
#include "domains/systems/magic.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <set>
#include <string>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/combat/melee.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"

#include "domains/creatures/mattack_actors_internal.h"
#include "domains/creatures/monster_ops.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/map/map.h"

static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_grabbed( "grabbed" );

void grab::load_grab( const JsonObject &jo )
{
    optional( jo, was_loaded, "grab_strength", grab_strength, -1 );
    optional( jo, was_loaded, "pull_chance", pull_chance, -1 );
    optional( jo, was_loaded, "grab_effect", grab_effect, effect_grabbed );
    optional( jo, was_loaded, "exclusive_grab", exclusive_grab, false );
    optional( jo, was_loaded, "respect_seatbelts", respect_seatbelts, true );
    optional( jo, was_loaded, "drag_distance", drag_distance, 0 );
    optional( jo, was_loaded, "drag_deviation", drag_deviation, 0 );
    optional( jo, was_loaded, "drag_grab_break_distance", drag_grab_break_distance, 0 );
    optional( jo, was_loaded, "drag_movecost_mod", drag_movecost_mod, 1.0f );
    optional( jo, was_loaded, "pull_msg_u", pull_msg_u, to_translation( "%s pulls you in!" ) );
    optional( jo, was_loaded, "pull_fail_msg_u", pull_fail_msg_u,
              to_translation( "%s strains trying to pull you in but fails!" ) );
    optional( jo, was_loaded, "pull_msg_npc", pull_msg_npc,
              to_translation( "%s pulls <npcname> in!" ) );
    optional( jo, was_loaded, "pull_fail_msg_npc", pull_fail_msg_npc,
              to_translation( "%s strains trying to pull <npcname> in but fails!" ) );
    optional( jo, was_loaded, "pull_weight_ratio", pull_weight_ratio, 0.75f );
    was_loaded = true;
}

melee_actor::melee_actor() :
    damage_max_instance( damage_bash, 9 ),
    miss_msg_u( to_translation( "%s lunges at you, but you dodge!" ) ),
    no_dmg_msg_u( to_translation( "%1$s bites your %2$s, but fails to penetrate armor!" ) ),
    hit_dmg_u( to_translation( "%1$s bites your %2$s!" ) ),
    throw_msg_u( to_translation( "%s hits you with such a force that it sends you flying!" ) ),
    miss_msg_npc( to_translation( "%s lunges at <npcname>, but they dodge!" ) ),
    no_dmg_msg_npc( to_translation( "%1$s bites <npcname>'s %2$s, but fails to penetrate armor!" ) ),
    hit_dmg_npc( to_translation( "%1$s bites <npcname>'s %2$s!" ) ),
    throw_msg_npc( to_translation( "%s hits <npcname> with such a force that it sends them flying!" ) )
{
}

void melee_actor::load_internal( const JsonObject &obj, const std::string &src )
{
    // Optional:
    optional( obj, was_loaded, "damage_max_instance", damage_max_instance, damage_max_instance );
    optional( obj, was_loaded, "accuracy", accuracy, INT_MIN );
    optional( obj, was_loaded, "min_mul", min_mul, 0.5f );
    optional( obj, was_loaded, "max_mul", max_mul, 1.0f );
    optional( obj, was_loaded, "move_cost", move_cost, 100 );
    optional( obj, was_loaded, "range", range, 1 );
    optional( obj, was_loaded, "no_adjacent", no_adjacent, false );
    optional( obj, was_loaded, "dodgeable", dodgeable, true );
    optional( obj, was_loaded, "uncanny_dodgeable", uncanny_dodgeable, dodgeable );
    optional( obj, was_loaded, "blockable", blockable, true );
    optional( obj, was_loaded, "effects_require_dmg", effects_require_dmg, true );
    optional( obj, was_loaded, "effects_require_organic", effects_require_organic, false );
    optional( obj, was_loaded, "grab", is_grab, false );
    optional( obj, was_loaded, "grab_sequence", grab_sequence, false );
    optional( obj, was_loaded, "attack_amount", attack_amount, pair_reader<int> {}, {1, 1} );
    optional( obj, was_loaded, "spread_damage", spread_damage, false );
    optional( obj, was_loaded, "throw_strength", throw_strength, 0 );

    if( const auto field = obj.get_member_opt( "//ccb_lua_attack_hit" ) ) {
        if( field->has_source_file() ) {
            field->throw_error( "Monster attack hit metadata is reserved for ordered Lua definitions" );
        }
        lua_hit_handler = field->get_string();
        if( lua_hit_handler.empty() || lua_hit_handler.find( '\0' ) != std::string::npos ) {
            field->throw_error( "A monster attack on_hit callback requires a handler name" );
        }
        lua_hit_owner = src;
    }
    optional( obj, was_loaded, "hitsize_min", hitsize_min, -1 );
    optional( obj, was_loaded, "hitsize_max", hitsize_max, -1 );
    optional( obj, was_loaded, "attack_upper", attack_upper, true );

    optional( obj, was_loaded, "miss_msg_u", miss_msg_u, miss_msg_u );
    optional( obj, was_loaded, "no_dmg_msg_u", no_dmg_msg_u, no_dmg_msg_u );
    optional( obj, was_loaded, "hit_dmg_u", hit_dmg_u, hit_dmg_u );
    optional( obj, was_loaded, "miss_msg_npc", miss_msg_npc, miss_msg_npc );
    optional( obj, was_loaded, "no_dmg_msg_npc", no_dmg_msg_npc, no_dmg_msg_npc );
    optional( obj, was_loaded, "hit_dmg_npc", hit_dmg_npc, hit_dmg_npc );
    optional( obj, was_loaded, "throw_msg_u", throw_msg_u, throw_msg_u );
    optional( obj, was_loaded, "throw_msg_npc", throw_msg_npc, throw_msg_npc );

    if( obj.has_member( "condition" ) ) {
        obj.throw_error_at( "condition",
                            "Monster attack JSON conditions are retired; use Lua monster attack predicates" );
    }
    if( is_grab ) {
        grab_data.load_grab( obj.get_object( "grab_data" ) );
        if( grab_sequence && grab_data.grab_effect != effect_grabbed ) {
            obj.throw_error_at( "grab_sequence", "A grab sequence must start with the grabbed effect." );
        }
    }

    optional( obj, was_loaded, "body_part_types", body_parts_types );

    if( obj.has_array( "effects" ) ) {
        for( JsonObject eff : obj.get_array( "effects" ) ) {
            mon_effect_data effect;
            effect.load( eff );
            effects.push_back( std::move( effect ) );
        }
    }

    if( obj.has_array( "self_effects_always" ) ) {
        for( JsonObject eff : obj.get_array( "self_effects_always" ) ) {
            mon_effect_data effect;
            effect.load( eff );
            self_effects_always.push_back( std::move( effect ) );
        }
    }
    if( obj.has_array( "self_effects_onhit" ) ) {
        for( JsonObject eff : obj.get_array( "self_effects_onhit" ) ) {
            mon_effect_data effect;
            effect.load( eff );
            self_effects_onhit.push_back( std::move( effect ) );
        }
    }
    if( obj.has_array( "self_effects_ondmg" ) ) {
        for( JsonObject eff : obj.get_array( "self_effects_ondmg" ) ) {
            mon_effect_data effect;
            effect.load( eff );
            self_effects_ondmg.push_back( std::move( effect ) );
        }
    }
}

static bool target_is_on_airborne_vehicle_or_ladder( const map &here,
        const tripoint_bub_ms &target_pos )
{
    if( const optional_vpart_position vp = here.veh_at( target_pos ) ) {
        return vp->vehicle().is_flying_in_air();
    }
    if( const std::optional<vpart_reference> ladder = here.vehicle_ladder_at( target_pos ) ) {
        return ladder->vehicle().is_flying_in_air();
    }
    return false;
}

Creature *melee_actor::find_target( monster &z ) const
{
    const map &here = ccb::internal::mattack_actors_split::target_map( z );

    if( z.is_dead_state() || !z.can_act() ) {
        return nullptr;
    }

    Creature *target = z.attack_target();

    if( target == nullptr || target->is_dead_state() ||
        ( no_adjacent && z.is_adjacent( target, false ) ) ) {
        return nullptr;
    }

    // Pulling a target laterally from another z-level can move them off an
    // airborne deck or its hanging ladder, after which gravity drops them to
    // the attacker.  Ground creatures must not be able to pull occupants or
    // climbers out of a flying vehicle this way.
    const bool repositions_target = is_grab &&
                                    ( grab_data.pull_chance > -1 || grab_data.drag_distance > 0 );
    if( repositions_target && z.posz() != target->posz() &&
        target_is_on_airborne_vehicle_or_ladder( here, target->pos_bub( here ) ) ) {
        return nullptr;
    }

    if( range == 1 ) {
        if( !z.is_adjacent( target, /*bool allow_z_levels =*/ false ) ||
            ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
                here, z.pos_bub( here ), target->pos_bub( here ), target, &z ) ) {
            return nullptr;
        }
        return target;
    }

    if( range > 1 ) {
        if( !z.sees( here, *target ) ) {
            return nullptr;
        }

        const int horiz_dist = rl_dist( z.pos_bub().xy(), target->pos_bub().xy() );

        // Little patch until trig_dist updates. Hopefully you aren't reading this in 2030+ :)
        const int vert_distance_scale = 4;
        const int vert_dist = std::abs( z.pos_bub().z() - target->pos_bub().z() ) * vert_distance_scale;

        if( horiz_dist + vert_dist > range ) {
            return nullptr;
        }

        std::vector<tripoint_bub_ms> path = line_to( z.pos_bub(), target->pos_bub(), 0, 0 );
        path.pop_back(); // Last point is our target

        // Scaled-down reimplementation of Character::reach_attack() with character-specific values removed.
        const ccb::sim::WorldRuntime *const rt = z.world();
        cata_assert( rt != nullptr && rt->creatures() != nullptr );
        tripoint_bub_ms prev_point = z.pos_bub( here );
        for( const tripoint_bub_ms &path_point : path ) {
            Creature *collateral_damage = rt->creatures()->creature_at( path_point );
            if( collateral_damage ) {
                return nullptr; // Something else in the way, can't attack
            }
            if( ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
                    here, prev_point, path_point, nullptr,
                    prev_point == z.pos_bub( here ) ? &z : nullptr ) ) {
                return nullptr;
            }
            // All ranged melee specials are considered to be "Spear" type attacks or otherwise capable of passing through thin obstacles
            if( here.impassable( path_point ) &&
                !here.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE, path_point ) ) {
                return nullptr; // Wall or something
            }
            prev_point = path_point;
        }
        if( ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
                here, prev_point, target->pos_bub( here ), target,
                prev_point == z.pos_bub( here ) ? &z : nullptr ) ) {
            return nullptr;
        }
        return target; // Nothing in the way, is in range, we can hit it!
    }

    return target;
}

namespace
{

void pump_grab_animation_frame()
{
    ccb::sim::session::invalidate_main_ui();
    ccb::sim::session::pump_input_events();
    ccb::sim::session::redraw_viewport();
    ccb::sim::session::refresh_display();
}

int execute_grab_pull_phase( map &here, monster &z, Creature *target, Character *foe,
                             const grab &grab_data, const int range,
                             const game_message_type msg_type, const std::string &mon_name,
                             const bool animate, tripoint_bub_ms &monster_pos,
                             tripoint_bub_ms &target_pos )
{
    if( grab_data.pull_chance <= -1 ) {
        return 1;
    }
    if( !ccb::sim::random::ratio( ( target != nullptr ? target->world() : nullptr ),
                                  grab_data.pull_chance, 100 ) ) {
        add_msg_debug( debugmode::DF_MATTACK, "Pull chance roll failed.", grab_data.pull_chance );
        return -1;
    }
    add_msg_debug( debugmode::DF_MATTACK, "Pull chance roll succeeded" );
    int pull_range = std::min( range, rl_dist( monster_pos, target_pos ) + 1 );
    tripoint_bub_ms pt = target_pos;
    ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr );
    while( pull_range > 0 ) {
        const units::angle dir = coord_to_angle( target_pos, monster_pos );
        tileray tdir( dir );
        tdir.advance();
        pt.x() = target_pos.x() + tdir.dx();
        pt.y() = target_pos.y() + tdir.dy();
        if( !here.inbounds( pt ) || !ccb::domains::game::is_empty( *rt, pt ) ) {
            break;
        }
        if( foe != nullptr && foe->body_state().in_vehicle ) {
            ccb::domains::maps::unboard_vehicle( here, target_pos );
        }
        target->setpos( here, pt, false );
        target_pos = pt;
        pull_range--;
        if( animate ) {
            pump_grab_animation_frame();
        }
    }
    if( foe != nullptr && !foe->body_state().in_vehicle &&
        here.veh_at( pt ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        ccb::domains::maps::board_vehicle( here, pt, foe );
    }
    target->gravity_check();
    if( target->world() != nullptr && target == target->world()->primary_avatar() ) {
        ccb::domains::game::update_map( *rt, *foe );
    }
    monster_pos = z.pos_bub( here );
    target_pos = target->pos_bub( here );
    ccb::domains::maps::creature_on_trap( here, *target );
    target->add_msg_player_or_npc( msg_type, grab_data.pull_msg_u, grab_data.pull_msg_npc, mon_name,
                                   target->disp_name() );
    return 1;
}

int execute_grab_drag_phase( map &here, monster &z, Creature *target, Character *foe,
                             const grab &grab_data, const bool animate,
                             tripoint_bub_ms &monster_pos, tripoint_bub_ms &target_pos )
{
    int distance = grab_data.drag_distance;
    while( distance > 0 ) {
        const tripoint_bub_ms opposite_square = monster_pos - ( target_pos - monster_pos );
        std::set<tripoint_bub_ms> neighbors;
        for( const tripoint_bub_ms &trp : here.points_in_radius( monster_pos, 1 ) ) {
            if( trp != monster_pos && trp != target_pos ) {
                neighbors.insert( trp );
            }
        }
        std::set<tripoint_bub_ms> candidates;
        for( const tripoint_bub_ms &trp : here.points_in_radius( opposite_square,
                grab_data.drag_deviation ) ) {
            if( trp != monster_pos && trp != target_pos ) {
                candidates.insert( trp );
            }
        }
        std::set<tripoint_bub_ms> intersect;
        std::set_intersection( neighbors.begin(), neighbors.end(), candidates.begin(), candidates.end(),
                               std::inserter( intersect, intersect.begin() ) );
        const tripoint_bub_ms target_square = random_entry<std::set<tripoint_bub_ms>>( z.world(),
                                              intersect );
        if( intersect.empty() || !z.can_move_to( target_square ) ) {
            target->add_msg_player_or_npc( m_good, _( "You resist the %s as it tries to drag you!" ),
                                           _( "<npcname> resist the %s as it tries to drag them!" ), z.name() );
            return 0;
        }
        tripoint_bub_ms zpt = monster_pos;
        z.move_to( target_square, false, false, grab_data.drag_movecost_mod );
        monster_pos = target_square;
        ccb::sim::WorldRuntime *const rt = z.world();
        cata_assert( rt != nullptr );
        if( !ccb::domains::game::is_empty( *rt, zpt ) ) {
            return 0;
        }
        if( target->world() != nullptr && target == target->world()->primary_avatar() &&
            ( zpt.x() < HALF_MAPSIZE_X ||
              zpt.y() < HALF_MAPSIZE_Y ||
              zpt.x() >= HALF_MAPSIZE_X + SEEX || zpt.y() >= HALF_MAPSIZE_Y + SEEY ) ) {
            ccb::domains::game::update_map( *rt, zpt.x(), zpt.y() );
            monster_pos = z.pos_bub();
            target_pos = target->pos_bub( here );
            zpt = target_pos;
        }
        if( foe != nullptr ) {
            if( foe->body_state().in_vehicle ) {
                ccb::domains::maps::unboard_vehicle( here, target_pos );
            }
            foe->setpos( here, zpt );
            target_pos = zpt;
            if( !foe->body_state().in_vehicle &&
                here.veh_at( zpt ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
                ccb::domains::maps::board_vehicle( here, zpt, foe );
            }
        } else {
            target->setpos( here, zpt );
            target_pos = zpt;
        }
        target->add_msg_player_or_npc( m_bad, _( "You are dragged behind the %s!" ),
                                       _( "<npcname> gets dragged behind the %s!" ), z.name() );
        if( animate ) {
            pump_grab_animation_frame();
        }
        distance--;
        if( grab_data.drag_grab_break_distance > 0 && foe ) {
            if( ( grab_data.drag_distance - distance ) % grab_data.drag_grab_break_distance == 0 ) {
                if( ccb::domains::character::try_remove_grab( *( foe ) ) ) {
                    return 1;
                }
                target->set_moves( 0 );
            }
        }
    }
    return 1;
}
} // namespace

int melee_actor::do_grab( monster &z, Creature *target, bodypart_id bp_id ) const
{
    if( !target ) {
        return -1;
    }
    map &here = ccb::internal::mattack_actors_split::target_map( z );
    tripoint_bub_ms monster_pos = z.pos_bub( here );
    tripoint_bub_ms target_pos = target->pos_bub( here );

    const ccb::sim::WorldRuntime *const rt = here.world() != nullptr ? here.world() : z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    const game_message_type msg_type = ( target->world() != nullptr &&
                                         target == target->world()->primary_avatar() ) ?
                                       m_warning : m_info;
    const std::string mon_name = rt->player().sees( here, monster_pos ) ?
                                 z.disp_name( false, true ) : _( "Something" );
    Character *foe = target->as_character();

    const int eff_grab_strength = grab_data.grab_strength == -1 ? z.get_grab_strength() :
                                  grab_data.grab_strength;
    add_msg_debug( debugmode::DF_MATTACK,
                   "Grab attack targeting bp %s, grab strength %d, pull chance %d", bp_id->name,
                   eff_grab_strength, grab_data.pull_chance );

    if( grab_data.pull_chance > -1 || grab_data.drag_distance > 0 ) {
        if( target->get_weight() > z.get_weight() * grab_data.pull_weight_ratio ) {
            target->add_msg_player_or_npc( msg_type, grab_data.pull_fail_msg_u, grab_data.pull_fail_msg_npc,
                                           mon_name );
            add_msg_debug( debugmode::DF_MATTACK, "Target weight %d g above weight limit  %.1f g, ",
                           to_gram( target->get_weight() ), to_gram( z.get_weight() ) * grab_data.pull_weight_ratio );
            return 0;
        }
        add_msg_debug( debugmode::DF_MATTACK, "Target weight %d g under weight limit  %.1f g, ",
                       to_gram( target->get_weight() ), to_gram( z.get_weight() ) * grab_data.pull_weight_ratio );
        const optional_vpart_position veh_part = here.veh_at( target_pos );
        if( foe && foe->body_state().in_vehicle && veh_part ) {
            const std::optional<vpart_reference> vp_seatbelt = veh_part.avail_part_with_feature( "SEATBELT" );
            if( vp_seatbelt ) {
                if( grab_data.respect_seatbelts ) {
                    z.mod_moves( -move_cost * 2 );
                    foe->add_msg_player_or_npc( msg_type, _( "%1s tries to drag you, but is stopped by your %2s!" ),
                                                _( "%1s tries to drag <npcname>, but is stopped by their %2s!" ),
                                                z.disp_name( false, true ), vp_seatbelt->part().name( false ) );
                    add_msg_debug( debugmode::DF_MATTACK, "Target on vehicle part with seatbelt, attack failed" );
                    return 0;
                }
                foe->add_msg_player_or_npc( msg_type, _( "%1s tears you out of your %2s!" ),
                                            _( "%1s tears <npcname> out of their %2s!" ), z.disp_name( false, true ),
                                            vp_seatbelt->part().name( false ) );
                vp_seatbelt->vehicle().mod_hp( vp_seatbelt->part(), -2 );
                add_msg_debug( debugmode::DF_MATTACK,
                               "Target on vehicle part with seatbelt, attack does not respect seatbelts" );
            }
        }
    }

    const bool animate = options_manager::get_option<bool>( ( z.world() != nullptr ?
                         z.world()->options() : nullptr ), "ANIMATIONS" );
    if( execute_grab_pull_phase( here, z, target, foe, grab_data, range, msg_type, mon_name, animate,
                                 monster_pos, target_pos ) < 0 ) {
        return -1;
    }

    if( grab_data.grab_effect != ccb::internal::mattack_actors_split::effect_null_id() ) {
        if( foe ) {
            ccb::domains::creatures::add_grab( z,  bp_id.id() );
            add_msg_debug( debugmode::DF_MATTACK, "Added grabbing on %s", bp_id->name );
            target->add_effect( grab_data.grab_effect, 1_days, bp_id, true, eff_grab_strength );
        } else {
            target->add_effect( grab_data.grab_effect, 1_days, bodypart_str_id::NULL_ID().id(), true,
                                eff_grab_strength );
            z.add_effect( ccb::internal::mattack_actors_split::effect_grabbing_id(), 1_days, true, 1 );
        }
    }

    if( grab_data.drag_distance > 0 ) {
        return execute_grab_drag_phase( here, z, target, foe, grab_data, animate, monster_pos, target_pos );
    }
    return 1;
}
