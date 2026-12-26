#include "domains/creatures/mattack_actors.h"
#include "sim/session/viewport_presentation_port.h"

#include "domains/combat/damage.h"
#include "domains/systems/magic.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <functional>
#include <limits>
#include <memory>
#include <optional>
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
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_script_port.h"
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
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"

#include "domains/creatures/mattack_actors_internal.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const efftype_id effect_grabbing( "grabbing" );
static const efftype_id effect_null( "null" );

namespace ccb::internal::mattack_actors_split
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}

const efftype_id &effect_grabbing_id()
{
    return effect_grabbing;
}

const efftype_id &effect_null_id()
{
    return effect_null;
}

} // namespace ccb::internal::mattack_actors_split

bool invalid_mattack_actor::call( monster &m ) const
{
    debugmsg( "%s has invalid mattack actor definition!", m.type->id.str() );
    return false;
}

std::unique_ptr<mattack_actor> invalid_mattack_actor::clone() const
{
    return std::make_unique<invalid_mattack_actor>( *this );
}

void leap_actor::load_internal( const JsonObject &obj, const std::string & )
{
    // Mandatory:
    max_range = obj.get_float( "max_range" );
    // Optional:
    min_range = obj.get_float( "min_range", 1.0f );
    allow_no_target = obj.get_bool( "allow_no_target", false );
    optional( obj, was_loaded, "prefer_leap", prefer_leap, false );
    optional( obj, was_loaded, "random_leap", random_leap, false );
    optional( obj, was_loaded, "ignore_dest_terrain", ignore_dest_terrain, false );
    optional( obj, was_loaded, "ignore_dest_danger", ignore_dest_danger, false );
    move_cost = obj.get_int( "move_cost", 150 );
    min_consider_range = obj.get_float( "min_consider_range", 0.0f );
    max_consider_range = obj.get_float( "max_consider_range", 200.0f );
    optional( obj, was_loaded, "message", message,
              to_translation( "The %s leaps!" ) );

    if( obj.has_member( "condition" ) ) {
        obj.throw_error_at( "condition",
                            "Monster attack JSON conditions are retired; use Lua monster attack predicates" );
    }

    if( obj.has_array( "self_effects" ) ) {
        for( JsonObject eff : obj.get_array( "self_effects" ) ) {
            mon_effect_data effect;
            effect.load( eff );
            self_effects.push_back( std::move( effect ) );
        }
    }
}

std::unique_ptr<mattack_actor> leap_actor::clone() const
{
    return std::make_unique<leap_actor>( *this );
}

namespace
{
bool has_clear_leap_path( const map &here, const monster &z, const tripoint_bub_ms &dest )
{
    std::vector<tripoint_bub_ms> line = ccb::domains::maps::find_clear_path( here, z.pos_bub(), dest );
    for( const tripoint_bub_ms &i : line ) {
        if( here.impassable( i ) ) {
            add_msg_debug( debugmode::DF_MATTACK, "Path blocked, candidate discarded" );
            return false;
        }
        if( here.has_flag_ter( ter_furn_flag::TFLAG_SMALL_PASSAGE, i ) &&
            z.get_size() > creature_size::medium ) {
            add_msg_debug( debugmode::DF_MATTACK, "Small passage can't pass, candidate discarded" );
            return false;
        }
    }
    return true;
}

std::vector<tripoint_bub_ms> filter_leap_options(
    const map &here, const monster &z,
    const std::multimap<int, tripoint_bub_ms> &candidates,
    bool random_leap )
{
    std::vector<tripoint_bub_ms> options;
    int best = std::numeric_limits<int>::max();
    for( const auto &candidate : candidates ) {
        const int cur_dist = candidate.first;
        const tripoint_bub_ms &dest = candidate.second;
        if( cur_dist > best && !random_leap ) {
            add_msg_debug( debugmode::DF_MATTACK,
                           "Distance %d larger than previous best %d, candidate discarded", cur_dist, best );
            break;
        }
        if( !z.sees( here, dest ) ) {
            add_msg_debug( debugmode::DF_MATTACK, "Can't see destination, candidate discarded" );
            continue;
        }
        if( !ccb::domains::game::is_empty( *z.world(), dest ) ) {
            continue;
        }
        if( !has_clear_leap_path( here, z, dest ) ) {
            continue;
        }
        options.push_back( dest );
        best = cur_dist;
    }
    return options;
}

void apply_leap_self_effects( monster &z, map &here,
                              const std::vector<mon_effect_data> &self_effects )
{
    for( const mon_effect_data &eff : self_effects ) {
        if( ccb::sim::random::ratio( here.world(), eff.chance, 100 ) ) {
            z.add_effect( eff.id, time_duration::from_turns( ccb::sim::random::range( here.world(),
                          eff.duration.first, eff.duration.second ) ),
                          eff.permanent,
                          ccb::sim::random::range( here.world(), eff.intensity.first, eff.intensity.second ) );
        }
    }
}
} // namespace

bool leap_actor::call( monster &z ) const
{
    if( z.is_dead_state() || !z.has_dest() || !z.can_act() || !z.move_effects( false ) ) {
        add_msg_debug( debugmode::DF_MATTACK, "Monster has no destination or can't act" );
        return false;
    }

    if( has_condition ) {
        dialogue d( talker::create( &z ), nullptr );
        if( !condition( d ) ) {
            add_msg_debug( debugmode::DF_MATTACK, "Attack conditionals failed" );
            return false;
        }
    }

    const tripoint_abs_ms target_abs = z.get_dest();
    // Calculate distance to target
    const float best_float = rl_dist( z.pos_abs(), target_abs );
    add_msg_debug( debugmode::DF_MATTACK, "Target distance %.1f", best_float );
    if( best_float < min_consider_range || best_float > max_consider_range ) {
        add_msg_debug( debugmode::DF_MATTACK, "Best float outside of considered range" );
        return false;
    }

    if( !allow_no_target && z.attack_target() == nullptr ) {
        add_msg_debug( debugmode::DF_MATTACK, "Leaping without a target disabled" );
        return false;
    }
    map &here = ccb::internal::mattack_actors_split::target_map( z );
    const tripoint_bub_ms target = here.get_bub( target_abs );
    add_msg_debug( debugmode::DF_MATTACK, "Target at coordinates %s",
                   target.to_string_writable() );

    std::multimap<int, tripoint_bub_ms> candidates;
    for( const tripoint_bub_ms &candidate : here.points_in_radius( z.pos_bub(), max_range ) ) {
        if( candidate == z.pos_bub() ) {
            add_msg_debug( debugmode::DF_MATTACK, "Monster at coordinates %s",
                           candidate.to_string_writable() );
            continue;
        }
        const float leap_dist = trigdist ? trig_dist( z.pos_bub(), candidate ) :
                                square_dist( z.pos_bub(), candidate );
        add_msg_debug( debugmode::DF_MATTACK,
                       "Candidate coordinates %s, distance %.1f, min range %.1f, max range %.1f",
                       candidate.to_string_writable(), leap_dist, min_range, max_range );
        if( leap_dist > max_range || leap_dist < min_range ) {
            add_msg_debug( debugmode::DF_MATTACK,
                           "Candidate outside of allowed range, discarded" );
            continue;
        }
        const int candidate_dist = rl_dist( candidate, target );
        if( candidate_dist >= best_float && !( prefer_leap || random_leap ) ) {
            add_msg_debug( debugmode::DF_MATTACK,
                           "Candidate farther from target than optimal path, discarded" );
            continue;
        }
        if( !ignore_dest_terrain && !z.will_move_to( candidate ) ) {
            add_msg_debug( debugmode::DF_MATTACK,
                           "Candidate place it can't enter, discarded" );
            continue;
        }
        if( !ignore_dest_danger && !z.know_danger_at( candidate ) ) {
            add_msg_debug( debugmode::DF_MATTACK,
                           "Candidate with dangerous conditions, discarded" );
            continue;
        }
        candidates.emplace( candidate_dist, candidate );
    }

    const std::vector<tripoint_bub_ms> options = filter_leap_options( here, z, candidates,
            random_leap );
    if( options.empty() ) {
        add_msg_debug( debugmode::DF_MATTACK, "No acceptable leap candidates" );
        return false;    // Nowhere to leap!
    }

    z.mod_moves( -move_cost );
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr );
    viewer &player_view = *rt->player_view();
    const tripoint_bub_ms chosen = random_entry( here.world(), options );
    bool seen = player_view.sees( here, z ); // We can see them jump...
    z.setpos( here, chosen );
    seen |= player_view.sees( here, z ); // ... or we can see them land
    if( seen &&
        options_manager::get_option<bool>( rt->options(), "LOG_MONSTER_MOVEMENT" ) ) {
        ccb::sim::messages::push( here.world(), message, z.name() );
    }

    apply_leap_self_effects( z, here, self_effects );
    return true;
}

std::unique_ptr<mattack_actor> mon_action_actor::clone() const
{
    return std::make_unique<mon_action_actor>( *this );
}

void mon_action_actor::load_internal( const JsonObject &obj, const std::string &src )
{

    optional( obj, was_loaded, "range", range, 1 );
    if( const auto field = obj.get_member_opt( "//ccb_lua_attack_action" ) ) {
        if( field->has_source_file() ) {
            field->throw_error( "Monster attack action metadata is reserved for ordered Lua definitions" );
        }
        lua_action_handler = field->get_string();
        if( lua_action_handler.empty() || lua_action_handler.find( '\0' ) != std::string::npos ) {
            field->throw_error( "A scripted monster attack requires a handler name" );
        }
        lua_action_owner = src;
    }
    allow_no_target = obj.get_bool( "allow_no_target", false );

    if( obj.has_member( "condition" ) ) {
        obj.throw_error_at( "condition",
                            "Monster attack JSON conditions are retired; use Lua monster attack predicates" );
    }

}

bool mon_action_actor::call( monster &mon ) const
{
    map &here = ccb::internal::mattack_actors_split::target_map( mon );
    if( mon.is_dead_state() || !mon.can_act() ) {
        return false;
    }

    Creature *target = ( allow_no_target ) ? nullptr : mon.attack_target();
    if( !allow_no_target && ( target == nullptr || target->is_dead_state() ) ) {
        // this is an attack. there is no reason to attack if there isn't a real target.
        // Unless we don't need one
        return false;
    }
    if( has_condition ) {
        dialogue d( talker::create( &mon ),
                    allow_no_target ? nullptr : talker::create( target ) );
        if( !condition( d ) ) {
            add_msg_debug( debugmode::DF_MATTACK, "Attack conditionals failed" );
            return false;
        }
    }

    if( range > 1 && !allow_no_target ) {
        if( !mon.sees( here, *target ) ||
            rl_dist( mon.pos_bub(), target->pos_bub() ) > range ) {
            return false;
        }
    }

    if( !lua_action_handler.empty() ) {
        return ccb::sim::scripting::domain_script_port( mon.world() ).invoke_monster_attack_handler(
                   lua_action_owner, id, lua_action_handler, mon, target ).value_or( false );
    }
    return true;
}

std::unique_ptr<mattack_actor> mon_spellcasting_actor::clone() const
{
    return std::make_unique<mon_spellcasting_actor>( *this );
}

void mon_spellcasting_actor::load_internal( const JsonObject &obj, const std::string & )
{
    mandatory( obj, was_loaded, "spell_data", spell_data );
    translation monster_message;
    optional( obj, was_loaded, "monster_message", monster_message,
              //~ "<Monster Display name> cast <Spell Name> on <Target name>!"
              to_translation( "%1$s casts %2$s at %3$s!" ) );
    spell_data.trigger_message = monster_message;
    optional( obj, was_loaded, "allow_no_target", allow_no_target, false );

    if( obj.has_member( "condition" ) ) {
        obj.throw_error_at( "condition",
                            "Monster attack JSON conditions are retired; use Lua monster attack predicates" );
    }

}

bool mon_spellcasting_actor::call( monster &mon ) const
{
    if( mon.is_dead_state() || !mon.can_act() ) {
        return false;
    }

    Creature *target_creature = allow_no_target ? nullptr : mon.attack_target();
    if( !allow_no_target && ( target_creature == nullptr || target_creature->is_dead_state() ) ) {
        // this is an attack. there is no reason to attack if there isn't a real target.
        // Unless we don't need one
        return false;
    }

    if( has_condition ) {
        dialogue d( talker::create( &mon ),
                    allow_no_target ? nullptr : talker::create( target_creature ) );
        if( !condition( d ) ) {
            add_msg_debug( debugmode::DF_MATTACK, "Attack conditionals failed" );
            return false;
        }
    }

    const tripoint_bub_ms target = ( spell_data.self ||
                                     allow_no_target ) ? mon.pos_bub() : target_creature->pos_bub();
    spell spell_instance = spell_data.get_spell( mon );
    spell_instance.set_message( spell_data.trigger_message );

    const ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    if( !spell_data.self && !allow_no_target ) {
        Creature *tgt_creature = rt->creatures()->creature_at( target );
        if( tgt_creature && mon.is_underwater() && !tgt_creature->is_underwater() &&
            ccb::internal::mattack_actors_split::target_map( mon ).has_flag_ter_or_furn(
                ter_furn_flag::TFLAG_SWIM_UNDER, mon.pos_bub() ) ) {
            return false;
        }
    }

    // Bail out if the target is out of range.
    if( !spell_data.self && rl_dist( mon.pos_bub(), target ) > spell_instance.range( mon ) ) {
        return false;
    }

    std::string target_name;
    if( const Creature *target_monster = rt->creatures()->creature_at( target ) ) {
        target_name = target_monster->disp_name();
    }

    add_msg_if_player_sees( mon.world(), target, spell_instance.message(), mon.disp_name(),
                            spell_instance.name(), target_name );

    Character fake_player;
    fake_player.bind_world( mon.world() );
    mon.mod_moves( -spell_instance.casting_time( fake_player, true ) );
    spell_instance.cast_all_effects( mon, target );

    return true;
}
