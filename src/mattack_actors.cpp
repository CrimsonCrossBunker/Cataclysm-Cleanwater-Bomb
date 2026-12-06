#include "mattack_actors.h"
#include "sim/session/viewport_presentation_port.h"

#include <damage.h>
#include <magic.h>
#include <mattack_common.h>
#include <translation.h>
#include <type_id.h>
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "bodypart.h"
#include "calendar.h"
#include "cata_assert.h"
#include "character.h"
#include "character_attire.h"
#include "condition.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "enums.h"
#include "flexbuffer_json.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}
} // namespace
#include "generic_factory.h"
#include "gun_mode.h"
#include "item.h"
#include "item_factory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "line.h"
#include "lua_platform_runtime.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "math_parser_diag_value.h"
#include "melee.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "options.h"
#include "output.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "ranged.h"
#include "ret_val.h"
#include "rng.h"
#include "sounds.h"
#include "talker.h"
#include "tileray.h"
#include "translations.h"
#include "units.h"
#include "veh_type.h"
#include "vehicle.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weighted_list.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"

static const damage_type_id damage_bash( "bash" );

static const efftype_id effect_badpoison( "badpoison" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_grabbing( "grabbing" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_laserlocked( "laserlocked" );
static const efftype_id effect_null( "null" );
static const efftype_id effect_poison( "poison" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_run( "run" );
static const efftype_id effect_sensor_stun( "sensor_stun" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_targeted( "targeted" );
static const efftype_id effect_vampire_virus( "vampire_virus" );
static const efftype_id effect_was_laserlocked( "was_laserlocked" );
static const efftype_id effect_zombie_virus( "zombie_virus" );

static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const flag_id json_flag_GRAB( "GRAB" );
static const flag_id json_flag_GRAB_FILTER( "GRAB_FILTER" );

static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );

static const itype_id itype_backpack( "backpack" );

static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );

static const skill_id skill_gun( "gun" );
static const skill_id skill_throw( "throw" );

static const trait_id trait_TOXICFLESH( "TOXICFLESH" );
static const trait_id trait_VAMPIRE( "VAMPIRE" );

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
        read_condition( obj, "condition", condition, false );
        has_condition = true;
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

bool leap_actor::call( monster &z ) const
{
    if( !z.has_dest() || !z.can_act() || !z.move_effects( false ) ) {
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

    std::vector<tripoint_bub_ms> options;
    const tripoint_abs_ms target_abs = z.get_dest();
    // Calculate distance to target
    const float best_float = rl_dist( z.pos_abs(), target_abs );
    add_msg_debug( debugmode::DF_MATTACK, "Target distance %.1f", best_float );
    if( best_float < min_consider_range || best_float > max_consider_range ) {
        add_msg_debug( debugmode::DF_MATTACK, "Best float outside of considered range" );
        return false;
    }

    // We wanted the float for range check
    // int here will make the jumps more random
    int best = std::numeric_limits<int>::max();
    if( !allow_no_target && z.attack_target() == nullptr ) {
        add_msg_debug( debugmode::DF_MATTACK, "Leaping without a target disabled" );
        return false;
    }
    map &here = target_map( z );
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
        float leap_dist = trigdist ? trig_dist( z.pos_bub(), candidate ) :
                          square_dist( z.pos_bub(), candidate );
        add_msg_debug( debugmode::DF_MATTACK,
                       "Candidate coordinates %s, distance %.1f, min range %.1f, max range %.1f",
                       candidate.to_string_writable(), leap_dist, min_range, max_range );
        if( leap_dist > max_range || leap_dist < min_range ) {
            add_msg_debug( debugmode::DF_MATTACK,
                           "Candidate outside of allowed range, discarded" );
            continue;
        }
        int candidate_dist = rl_dist( candidate, target );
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
    for( const auto &candidate : candidates ) {
        const int &cur_dist = candidate.first;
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
        bool blocked_path = false;
        // check if monster has a clear path to the proposed point
        std::vector<tripoint_bub_ms> line = ccb::domains::maps::find_clear_path( here,  z.pos_bub(), dest );
        for( tripoint_bub_ms &i : line ) {
            if( here.impassable( i ) ) {
                add_msg_debug( debugmode::DF_MATTACK, "Path blocked, candidate discarded" );
                blocked_path = true;
                break;
            } else if( here.has_flag_ter( ter_furn_flag::TFLAG_SMALL_PASSAGE, i ) &&
                       z.get_size() > creature_size::medium ) {
                add_msg_debug( debugmode::DF_MATTACK, "Small passage can't pass, candidate discarded" );
                blocked_path = true;
                break;
            }
        }
        if( blocked_path ) {
            continue;
        }

        options.push_back( dest );
        best = cur_dist;
    }

    if( options.empty() ) {
        add_msg_debug( debugmode::DF_MATTACK, "No acceptable leap candidates" );
        return false;    // Nowhere to leap!
    }

    z.mod_moves( -move_cost );
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr );
    viewer &player_view = *rt->player_view();
    const tripoint_bub_ms chosen = random_entry( here.world(),  options );
    bool seen = player_view.sees( here, z ); // We can see them jump...
    z.setpos( here, chosen );
    seen |= player_view.sees( here, z ); // ... or we can see them land
    if( seen &&
        options_manager::get_option<bool>( rt->options(), "LOG_MONSTER_MOVEMENT" ) ) {
        ccb::sim::messages::push( here.world(),  message, z.name() );
    }

    for( const mon_effect_data &eff : self_effects ) {
        if( ccb::sim::random::ratio( here.world(),  eff.chance, 100 ) ) {
            z.add_effect( eff.id, time_duration::from_turns( ccb::sim::random::range( here.world(),
                          eff.duration.first, eff.duration.second ) ),
                          eff.permanent,
                          ccb::sim::random::range( here.world(),  eff.intensity.first, eff.intensity.second ) );
        }
    }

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
        if( field->has_source_file() || obj.has_member( "eoc" ) ) {
            field->throw_error( "Monster attack action metadata is reserved for ordered Lua definitions" );
        }
        lua_action_handler = field->get_string();
        if( lua_action_handler.empty() || lua_action_handler.find( '\0' ) != std::string::npos ) {
            field->throw_error( "A scripted monster attack requires a handler name" );
        }
        lua_action_owner = src;
        eoc.clear();
    } else if( obj.has_member( "eoc" ) ) {
        optional( obj, was_loaded, "eoc", eoc );
        lua_action_handler.clear();
        lua_action_owner.clear();
    }
    allow_no_target = obj.get_bool( "allow_no_target", false );

    if( obj.has_member( "condition" ) ) {
        read_condition( obj, "condition", condition, false );
        has_condition = true;
    }

}

bool mon_action_actor::call( monster &mon ) const
{
    map &here = target_map( mon );
    Creature *target = ( allow_no_target ) ? nullptr : mon.attack_target();

    if( !mon.can_act() ) {
        return false;
    }


    if( !mon.attack_target() && !allow_no_target ) {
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
        return cata::lua_platform::invoke_monster_attack_handler(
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
        read_condition( obj, "condition", condition, false );
        has_condition = true;
    }

}

bool mon_spellcasting_actor::call( monster &mon ) const
{
    if( !mon.can_act() ) {
        return false;
    }

    if( !mon.attack_target() && !allow_no_target ) {
        // this is an attack. there is no reason to attack if there isn't a real target.
        // Unless we don't need one
        return false;
    }

    if( has_condition ) {
        dialogue d( talker::create( &mon ),
                    allow_no_target ? nullptr : talker::create( mon.attack_target() ) );
        if( !condition( d ) ) {
            add_msg_debug( debugmode::DF_MATTACK, "Attack conditionals failed" );
            return false;
        }
    }

    const tripoint_bub_ms target = ( spell_data.self ||
                                     allow_no_target ) ? mon.pos_bub() : mon.attack_target()->pos_bub();
    spell spell_instance = spell_data.get_spell( mon );
    spell_instance.set_message( spell_data.trigger_message );

    const ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    if( !spell_data.self && !allow_no_target ) {
        Creature *tgt_creature = rt->creatures()->creature_at( target );
        if( tgt_creature && mon.is_underwater() && !tgt_creature->is_underwater() &&
            target_map( mon ).has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIM_UNDER, mon.pos_bub() ) ) {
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
    optional( obj, was_loaded, "attack_amount", attack_amount, pair_reader<int> {}, {1, 1} );
    optional( obj, was_loaded, "spread_damage", spread_damage, false );
    optional( obj, was_loaded, "throw_strength", throw_strength, 0 );

    optional( obj, was_loaded, "eoc", eoc );
    if( const auto field = obj.get_member_opt( "//ccb_lua_attack_hit" ) ) {
        if( field->has_source_file() || obj.has_member( "eoc" ) ) {
            field->throw_error( "Monster attack hit metadata is reserved for ordered Lua definitions" );
        }
        lua_hit_handler = field->get_string();
        if( lua_hit_handler.empty() || lua_hit_handler.find( '\0' ) != std::string::npos ) {
            field->throw_error( "A monster attack on_hit callback requires a handler name" );
        }
        lua_hit_owner = src;
        lua_hit_replaces_eoc = true;
        eoc.clear();
    } else if( lua_hit_replaces_eoc && obj.has_member( "eoc" ) ) {
        lua_hit_handler.clear();
        lua_hit_owner.clear();
        lua_hit_replaces_eoc = false;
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
        read_condition( obj, "condition", condition, false );
        has_condition = true;
    }
    if( is_grab ) {
        grab_data.load_grab( obj.get_object( "grab_data" ) );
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
    const map &here = target_map( z );

    if( !z.can_act() ) {
        return nullptr;
    }

    Creature *target = z.attack_target();

    if( target == nullptr || ( no_adjacent && z.is_adjacent( target, false ) ) ) {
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

    if( range == 1 && !z.is_adjacent( target, /*bool allow_z_levels =*/ false ) ) {
        return nullptr;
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
        for( const tripoint_bub_ms &path_point : path ) {
            Creature *collateral_damage = rt->creatures()->creature_at( path_point );
            if( collateral_damage ) {
                return nullptr; // Something else in the way, can't attack
            }
            // All ranged melee specials are considered to be "Spear" type attacks or otherwise capable of passing through thin obstacles
            if( here.impassable( path_point ) &&
                !here.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE, path_point ) ) {
                return nullptr; // Wall or something
            }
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
    ccb::sim::prompts::redraw_invalidated_gameplay_ui();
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
            if( !foe->body_state().in_vehicle && here.veh_at( zpt ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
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

// Returns: 1 = proceed to grab, 0 = blocked (return true from call), -1 = fail silently (return false)
int prepare_grab_bodypart( monster &z, Creature *target, const melee_actor &actor,
                           const game_message_type msg_type, const std::string &mon_name,
                           bodypart_id &bp_id, bool &switched_to_another_bp )
{
    const int eff_grab_strength = actor.grab_data.grab_strength == -1 ? z.get_grab_strength() :
                                  actor.grab_data.grab_strength;
    add_msg_debug( debugmode::DF_MATTACK,
                   "Grab attack targeting bp %s, grab strength %d, pull chance %d", bp_id->name,
                   eff_grab_strength, actor.grab_data.pull_chance );

    if( target->has_effect_with_flag( json_flag_GRAB ) && actor.grab_data.exclusive_grab ) {
        add_msg_debug( debugmode::DF_MATTACK, "Exclusive grab, begin filtering" );
        map &here = target_map( z );
        const tripoint_range<tripoint_bub_ms> &surrounding = here.points_in_radius( target->pos_bub(), 1, 0 );
        const ccb::sim::WorldRuntime *const rt = z.world();
        cata_assert( rt != nullptr && rt->creatures() != nullptr );
        creature_tracker &creatures = *rt->creatures();
        for( const effect &eff : target->get_effects_with_flag( json_flag_GRAB ) ) {
            monster *grabber = nullptr;
            for( const tripoint_bub_ms loc : surrounding ) {
                monster *mon = creatures.creature_at<monster>( loc );
                if( mon && mon->has_effect_with_flag( json_flag_GRAB_FILTER ) &&
                    mon->attack_target() == target && target->grab_effect_matches_grabber( *mon, eff ) ) {
                    grabber = mon;
                    break;
                }
            }
            if( grabber == &z ) {
                add_msg_debug( debugmode::DF_MATTACK, "Grabber %s is the attacker, continue grab filtering",
                               grabber->name() );
                continue;
            }
            if( !ccb::sim::random::ratio( ( target != nullptr ? target->world() : nullptr ),
                                          eff_grab_strength / 2.0f, eff.get_intensity() ) ) {
                target->add_msg_player_or_npc( msg_type,
                                               _( "%1s tries to drag you, but something holds you in place!" ),
                                               _( "%1s tries to drag <npcname>, but something holds them in place!" ),
                                               z.disp_name( false, true ) );
                return 0;
            }
            target->remove_effect( eff.get_id(), eff.get_bp() );
        }
    }

    if( target->rejects_additional_grab() && target->has_effect_with_flag( json_flag_GRAB ) ) {
        add_msg_debug( debugmode::DF_MATTACK, "Target monster already grabbed, attack failed silently" );
        return -1;
    }

    if( target->has_effect_with_flag( json_flag_GRAB, bp_id ) &&
        actor.grab_data.grab_effect != effect_null ) {
        add_msg_debug( debugmode::DF_MATTACK, "Target bodypart %s already grabbed", bp_id->name );
        for( const bodypart_id bp : target->get_all_eligable_parts( actor.hitsize_min, actor.hitsize_max,
                actor.attack_upper ) ) {
            if( target->has_effect_with_flag( json_flag_GRAB, bp ) ) {
                add_msg_debug( debugmode::DF_MATTACK, "Alternative target bodypart %s already grabbed", bp->name );
                continue;
            }
            bp_id = bp;
            switched_to_another_bp = true;
            add_msg_debug( debugmode::DF_MATTACK, "Retargeted to ungrabbed %s", bp->name );
        }
        if( target->has_effect_with_flag( json_flag_GRAB, bp_id ) ) {
            target->add_msg_player_or_npc( msg_type, actor.miss_msg_u, actor.miss_msg_npc, mon_name,
                                           body_part_name_accusative( bp_id ) );
            return 0;
        }
    }
    return 1;
}

void apply_melee_actor_post_hit( const melee_actor &actor, monster &z, Creature *target,
                                 const std::vector<bodypart_id> &bodyparts_hit,
                                 const std::optional<bodypart_id> &grabbed_bp_id,
                                 dealt_damage_instance &dealt_damage,
                                 const game_message_type msg_type, const std::string &mon_name )
{
    for( const mon_effect_data &eff : actor.self_effects_onhit ) {
        if( ccb::sim::random::ratio( ( target != nullptr ? target->world() : nullptr ),  eff.chance,
                                     100 ) ) {
            z.add_effect( eff.id, time_duration::from_turns( ccb::sim::random::range( (
                              target != nullptr ? target->world() : nullptr ),  eff.duration.first, eff.duration.second ) ),
                          eff.permanent, ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),
                                  eff.intensity.first, eff.intensity.second ) );
            target->add_msg_if_player( msg_type, eff.message, mon_name );
        }
    }

    const int damage_total = dealt_damage.total_damage();
    add_msg_debug( debugmode::DF_MATTACK, "%s's melee_attack did %d damage", z.name(), damage_total );
    if( damage_total > 0 ) {
        actor.on_damage( z, *target, dealt_damage );
    } else {
        sfx::play_variant_sound( z.world(), "mon_bite", "bite_miss",
                                 sfx::get_heard_volume( z.world(), z.pos_bub() ),
                                 sfx::get_heard_angle( z.world(), z.pos_bub() ) );
        target->add_msg_player_or_npc( msg_type, actor.no_dmg_msg_u,
                                       options_manager::get_option<bool>( ( z.world() != nullptr ? z.world()->options() : nullptr ),
                                               "LOG_MONSTER_ATTACK_MONSTER" ) ? actor.no_dmg_msg_npc : translation(),
                                       mon_name, body_part_name_accusative( grabbed_bp_id.value_or( bodyparts_hit.front() ) ) );
        if( !actor.effects_require_dmg ) {
            for( const mon_effect_data &eff : actor.effects ) {
                if( ccb::sim::random::ratio( ( target != nullptr ? target->world() : nullptr ),  eff.chance,
                                             100 ) ) {
                    for( const bodypart_id &bp_id : bodyparts_hit ) {
                        const bodypart_id affected_bp = eff.affect_hit_bp ? bp_id : eff.bp.id();
                        if( !( actor.effects_require_organic && affected_bp->has_flag( json_flag_BIONIC_LIMB ) ) ) {
                            target->add_effect( eff.id, time_duration::from_turns( ccb::sim::random::range( (
                                                    target != nullptr ? target->world() : nullptr ),  eff.duration.first,
                                                eff.duration.second ) ), affected_bp, eff.permanent,
                                                ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  eff.intensity.first,
                                                        eff.intensity.second ) );
                        }
                    }
                }
            }
        }
    }

    if( actor.throw_strength > 0 && !( target->has_flag( mon_flag_IMMOBILE ) ||
                                       target->has_effect_with_flag( json_flag_CANNOT_MOVE ) ) ) {
        ccb::sim::WorldRuntime *const rt = z.world();
        cata_assert( rt != nullptr );
        if( ccb::domains::game::fling_creature( *rt, target, coord_to_angle( z.pos_bub(),
                                                target->pos_bub() ),
                                                actor.throw_strength ) ) {
            if( z.has_flag( json_flag_GRAB ) && target->has_effect_with_flag( json_flag_GRAB_FILTER ) ) {
                for( const effect &eff : z.get_effects_with_flag( json_flag_GRAB ) ) {
                    z.remove_effect( eff.get_id(), eff.get_bp() );
                }
            }
            target->add_msg_player_or_npc( msg_type, actor.throw_msg_u,
                                           options_manager::get_option<bool>( rt->options(),
                                                   "LOG_MONSTER_ATTACK_MONSTER" ) ? actor.throw_msg_npc : translation(),
                                           mon_name );
            target->on_grab_throw_pocket_spill( z );
        }
    }

    cata::lua_platform::invoke_monster_attack_result_handler(
        z.type->id.str(), actor.id, actor.lua_hit_owner, actor.lua_hit_handler, z, target, damage_total );
    const auto handler = z.type->lua_platform_attack_handlers.find( actor.id );
    if( handler != z.type->lua_platform_attack_handlers.end() ) {
        cata::lua_platform::invoke_monster_attack_result_handler(
            z.type->id.str(), actor.id, z.type->lua_platform_attack_mod,
            handler->second, z, target, damage_total );
    }
}

} // namespace

int melee_actor::do_grab( monster &z, Creature *target, bodypart_id bp_id ) const
{
    if( !target ) {
        return -1;
    }
    map &here = target_map( z );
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

    if( grab_data.grab_effect != effect_null ) {
        if( foe ) {
            z.add_grab( bp_id.id() );
            add_msg_debug( debugmode::DF_MATTACK, "Added grabbing on %s", bp_id->name );
            target->add_effect( grab_data.grab_effect, 1_days, bp_id, true, eff_grab_strength );
        } else {
            target->add_effect( grab_data.grab_effect, 1_days, bodypart_str_id::NULL_ID().id(), true,
                                eff_grab_strength );
            z.add_effect( effect_grabbing, 1_days, true, 1 );
        }
    }

    if( grab_data.drag_distance > 0 ) {
        return execute_grab_drag_phase( here, z, target, foe, grab_data, animate, monster_pos, target_pos );
    }
    return 1;
}

std::vector<bodypart_id> melee_actor::pick_bodyparts_hit( const Creature *target,
        const int hitspread ) const
{
    std::vector<bodypart_id> bodyparts_hit;
    const int attack_amt = ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),
                           attack_amount.first, attack_amount.second );

    // if damage is spread, just grab all possible bodyparts
    if( spread_damage ) {
        bodyparts_hit = target->get_all_body_parts();
        return bodyparts_hit;
    }

    // target specific bodyparts, by picking from a list of all possible bpts
    if( !body_parts_types.empty() ) {
        weighted_int_list<bodypart_id> potential_bps;
        for( const auto &[bp, weight] : body_parts_types ) {
            for( const bodypart_id &bp_of_type : target->get_all_body_parts_of_type( bp ) ) {
                potential_bps.add( bp_of_type, weight );
            }
        }

        if( !potential_bps.empty() ) {
            for( int i = 0; i < attack_amt; i++ ) {
                const bodypart_id bp = *potential_bps.pick( ccb::sim::random::bits( ( target != nullptr ?
                                       target->world() : nullptr ) ) );
                bodyparts_hit.emplace_back( bp );
            }
            return bodyparts_hit;
        }
    }

    // if no early return, use default selection
    for( int i = 0; i < attack_amt; i++ ) {
        const bodypart_id &bp =
            target->select_body_part( hitsize_min, hitsize_max, attack_upper, hitspread );
        bodyparts_hit.emplace_back( bp );
    }

    return bodyparts_hit;
}

bool melee_actor::call( monster &z ) const
{
    map &here = target_map( z );

    Creature *target = find_target( z );
    if( target == nullptr ) {
        return false;
    }
    if( z.is_underwater() && !target->is_underwater() &&
        here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIM_UNDER, z.pos_bub() ) ) {
        return false;
    }
    if( has_condition ) {
        dialogue d( talker::create( &z ), talker::create( *target ) );
        if( !condition( d ) ) {
            add_msg_debug( debugmode::DF_MATTACK, "Attack conditionals failed" );
            return false;
        }
    }

    int eff_cost = move_cost;
    if( is_grab && eff_cost < 100 ) {
        eff_cost = 100;
    }
    z.mod_moves( -eff_cost );

    const ccb::sim::WorldRuntime *const rt = here.world() != nullptr ? here.world() : z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    const std::string mon_name = rt->player().sees( here, z.pos_bub( here ) ) ?
                                 z.disp_name( false, true ) : _( "Something" );

    for( const mon_effect_data &eff : self_effects_always ) {
        if( ccb::sim::random::ratio( ( target != nullptr ? target->world() : nullptr ),  eff.chance,
                                     100 ) ) {
            z.add_effect( eff.id, time_duration::from_turns( ccb::sim::random::range( (
                              target != nullptr ? target->world() : nullptr ),  eff.duration.first, eff.duration.second ) ),
                          eff.permanent, ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),
                                  eff.intensity.first, eff.intensity.second ) );
            target->add_msg_if_player( m_mixed, eff.message, mon_name );
        }
    }

    const int acc = accuracy >= 0 ? accuracy : z.type->melee_skill;
    const int hitspread = target->deal_melee_attack( &z, melee::melee_hit_range( acc ) );
    std::vector<bodypart_id> bodyparts_hit = pick_bodyparts_hit( target, hitspread );
    if( bodyparts_hit.empty() ) {
        debugmsg( "Monster %s tries to attack, but fails to pick bodypart/bodyparts", z.type->id.c_str() );
        return false;
    }

    const game_message_type msg_type = ( target->world() != nullptr &&
                                         target == target->world()->primary_avatar() ) ?
                                       m_warning : m_info;
    add_msg_debug( debugmode::DF_MATTACK, "Accuracy %d, hitspread %d, dodgeable %s", acc, hitspread,
                   dodgeable ? "true" : "false" );
    if( z.has_flag( mon_flag_HIT_AND_RUN ) ) {
        z.add_effect( effect_run, 4_turns );
    }

    if( uncanny_dodgeable && target->uncanny_dodge() ) {
        sfx::play_variant_sound( z.world(), "mon_bite", "bite_miss",
                                 sfx::get_heard_volume( z.world(), z.pos_bub() ),
                                 sfx::get_heard_angle( z.world(), z.pos_bub() ) );
        target->add_msg_player_or_npc( msg_type, miss_msg_u,
                                       options_manager::get_option<bool>( rt->options(),
                                               "LOG_MONSTER_ATTACK_MONSTER" ) ? miss_msg_npc : translation(),
                                       z.name(), body_part_name_accusative( bodyparts_hit.front() ) );
        return true;
    }
    if( dodgeable && hitspread < 0 ) {
        sfx::play_variant_sound( z.world(), "mon_bite", "bite_miss",
                                 sfx::get_heard_volume( z.world(), z.pos_bub() ),
                                 sfx::get_heard_angle( z.world(), z.pos_bub() ) );
        target->add_msg_player_or_npc( msg_type, miss_msg_u,
                                       options_manager::get_option<bool>( rt->options(),
                                               "LOG_MONSTER_ATTACK_MONSTER" ) ? miss_msg_npc : translation(),
                                       mon_name, body_part_name_accusative( bodyparts_hit.front() ) );
        return true;
    }

    std::optional<bodypart_id> grabbed_bp_id;
    if( is_grab ) {
        if( bodyparts_hit.size() > 1 ) {
            debugmsg( "Monster %s tries to grab, but target multiple limbs.  Currently it is not supported, only limb %s will be picked.",
                      z.type->id.c_str(), bodyparts_hit.front()->id.c_str() );
        }
        bodypart_id bp_id = bodyparts_hit.front();
        bool switched_to_another_bp = false;
        const int prep = prepare_grab_bodypart( z, target, *this, msg_type, mon_name, bp_id,
                                                switched_to_another_bp );
        if( prep < 0 ) {
            return false;
        }
        if( prep == 0 ) {
            return true;
        }
        const int result = do_grab( z, target, bp_id );
        if( result < 0 ) {
            return false;
        }
        if( result == 0 ) {
            return true;
        }
        grabbed_bp_id = bp_id;
        if( switched_to_another_bp ) {
            bodyparts_hit.clear();
            bodyparts_hit.emplace_back( bp_id );
        }
    }

    damage_instance damage = damage_max_instance;
    const double multiplier = rng_float( ( target != nullptr ? target->world() : nullptr ),  min_mul,
                                         max_mul );
    add_msg_debug( debugmode::DF_MATTACK, "Damage multiplier %.1f (range %.1f - %.1f)", multiplier,
                   min_mul, max_mul );
    damage.mult_damage( multiplier );
    damage.mult_damage( 1.0 / bodyparts_hit.size() );
    if( blockable ) {
        for( bodypart_id &bp_id : bodyparts_hit ) {
            target->block_hit( &z, bp_id, damage );
        }
    }

    dealt_damage_instance dealt_damage;
    for( bodypart_id &bp_id : bodyparts_hit ) {
        dealt_damage += target->deal_damage( &z, bp_id, damage );
        dealt_damage.bp_hit = bp_id;
        target->on_hit( &here, &z, bp_id );
    }

    apply_melee_actor_post_hit( *this, z, target, bodyparts_hit, grabbed_bp_id, dealt_damage,
                                msg_type, mon_name );
    return true;
}

void melee_actor::on_damage( monster &z, Creature &target, dealt_damage_instance &dealt ) const
{
    const map &here = target_map( z );

    if( target.world() != nullptr && &target == target.world()->primary_avatar() ) {
        sfx::play_variant_sound( z.world(), "mon_bite", "bite_hit",
                                 sfx::get_heard_volume( z.world(), z.pos_bub() ),
                                 sfx::get_heard_angle( z.world(), z.pos_bub() ) );
        target.play_hurt_sfx( false );
    }
    const ccb::sim::WorldRuntime *const rt = here.world() != nullptr ? here.world() : z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    game_message_type msg_type = target.attitude_to( player_character ) ==
                                 Creature::Attitude::FRIENDLY ?
                                 m_bad : m_neutral;
    const bodypart_id &bp = dealt.bp_hit ;
    const std::string mon_name = player_character.sees( here, z.pos_bub( here ) ) ?
                                 z.disp_name( false, true ) : _( "Something" );
    target.add_msg_player_or_npc( msg_type, hit_dmg_u,
                                  options_manager::get_option<bool>( rt->options(),
                                          "LOG_MONSTER_ATTACK_MONSTER" ) ? hit_dmg_npc : translation(),
                                  mon_name, body_part_name_accusative( bp ) );

    for( const mon_effect_data &eff : effects ) {
        if( ccb::sim::random::ratio( player_character.world(),  eff.chance, 100 ) ) {
            const bodypart_id affected_bp = eff.affect_hit_bp ? bp : eff.bp.id();
            if( !( effects_require_organic && affected_bp->has_flag( json_flag_BIONIC_LIMB ) ) ) {
                target.add_effect( eff.id, time_duration::from_turns( ccb::sim::random::range(
                                       player_character.world(),  eff.duration.first,
                                       eff.duration.second ) ), affected_bp, eff.permanent,
                                   ccb::sim::random::range( player_character.world(),  eff.intensity.first,
                                           eff.intensity.second ) );
            }
        }
    }

    // Apply ondmg self effects
    for( const mon_effect_data &eff : self_effects_ondmg ) {
        if( ccb::sim::random::ratio( player_character.world(),  eff.chance, 100 ) ) {
            z.add_effect( eff.id, time_duration::from_turns( ccb::sim::random::range( player_character.world(),
                          eff.duration.first, eff.duration.second ) ),
                          eff.permanent,
                          ccb::sim::random::range( player_character.world(),  eff.intensity.first, eff.intensity.second ) );
            target.add_msg_if_player( m_mixed, eff.message, mon_name );
        }
    }
}

std::unique_ptr<mattack_actor> melee_actor::clone() const
{
    return std::make_unique<melee_actor>( *this );
}

void melee_actor::validate_damage_types( const mtype_id &mon_id ) const
{
    for( const damage_unit &dt : damage_max_instance.damage_units ) {
        if( !dt.type.is_valid() ) {
            debugmsg( "Invalid monster attack damage type \"%s\" for monster %s", dt.type.c_str(),
                      mon_id.c_str() );
        }
    }
}

bite_actor::bite_actor() = default;

void bite_actor::load_internal( const JsonObject &obj, const std::string &src )
{
    // Infection chance is a % (i.e. 5/100)
    melee_actor::load_internal( obj, src );
    // If min hitsize is undefined restrict it to not biting eyes/mouths
    // Hands are fair game, though
    if( hitsize_min == -1 ) {
        hitsize_min = 1;
    }
    optional( obj, was_loaded, "infection_chance", infection_chance, 5 );
}

void bite_actor::on_damage( monster &z, Creature &target, dealt_damage_instance &dealt ) const
{
    melee_actor::on_damage( z, target, dealt );
    add_msg_debug( debugmode::DF_MATTACK, "Bite-type attack, infection chance %d", infection_chance );
    const bodypart_id &hit = dealt.bp_hit;

    // only do bitey things if the limb is fleshy
    if( !hit->has_flag( json_flag_BIONIC_LIMB ) ) {
        // first, do regular zombie infections
        if( ccb::sim::random::ratio( target.world(),  infection_chance, 100 ) ) {
            if( target.has_effect( effect_bite, hit.id() ) ) {
                add_msg_debug( debugmode::DF_MATTACK, "Incrementing bitten effect on %s", hit->name );
                target.add_effect( effect_bite, 40_minutes, hit, true );
            } else if( target.has_effect( effect_infected, hit.id() ) ) {
                add_msg_debug( debugmode::DF_MATTACK, "Incrementing infected effect on %s", hit->name );
                target.add_effect( effect_infected, 25_minutes, hit, true );
            } else {
                add_msg_debug( debugmode::DF_MATTACK, "Added bitten effect to %s", hit->name );
                target.add_effect( effect_bite, 1_turns, hit, true );
            }
        }
        // Flag only set for zombies in the deadly_bites mod
        if( ccb::sim::random::ratio( target.world(),  infection_chance, 20 ) ) {
            if( z.has_flag( mon_flag_DEADLY_VIRUS ) && !target.has_effect( effect_zombie_virus ) ) {
                target.add_effect( effect_zombie_virus, 1_turns, bodypart_str_id::NULL_ID(), true );
            } else if( z.has_flag( mon_flag_VAMP_VIRUS ) && !target.has_trait( trait_VAMPIRE ) ) {
                target.add_effect( effect_vampire_virus, 1_turns, bodypart_str_id::NULL_ID(), true );
            }
        }
        // lastly, poison it if we're yucky
        if( target.has_trait( trait_TOXICFLESH ) ) {
            z.add_effect( effect_poison, 5_minutes );
            z.add_effect( effect_badpoison, 5_minutes );
        }
    }
}

std::unique_ptr<mattack_actor> bite_actor::clone() const
{
    return std::make_unique<bite_actor>( *this );
}

gun_actor::gun_actor() : description( to_translation( "The %1$s fires its %2$s!" ) ),
    targeting_sound( to_translation( "beep-beep-beep!" ) )
{
}

void gun_actor::load_internal( const JsonObject &obj, const std::string & )
{
    obj.read( "gun_type", gun_type, true );

    obj.read( "ammo_type", ammo_type );

    if( obj.has_array( "fake_skills" ) ) {
        for( JsonArray cur : obj.get_array( "fake_skills" ) ) {
            fake_skills[skill_id( cur.get_string( 0 ) )] = cur.get_int( 1 );
        }
    }

    optional( obj, was_loaded, "fake_str", fake_str, 8 );
    optional( obj, was_loaded, "fake_dex", fake_dex, 8 );
    optional( obj, was_loaded, "fake_int", fake_int, 8 );
    optional( obj, was_loaded, "fake_per", fake_per, 8 );

    for( JsonArray mode : obj.get_array( "ranges" ) ) {
        if( mode.size() < 2 || mode.get_int( 0 ) > mode.get_int( 1 ) ) {
            obj.throw_error_at( "ranges", "incomplete or invalid range specified" );
        }
        ranges.emplace( std::make_pair<int, int>( mode.get_int( 0 ), mode.get_int( 1 ) ),
                        gun_mode_id( mode.size() > 2 ? mode.get_string( 2 ) : "" ) );
    }

    if( obj.has_member( "condition" ) ) {
        read_condition( obj, "condition", condition, false );
        has_condition = true;
    }

    obj.read( "max_ammo", max_ammo );

    obj.read( "move_cost", move_cost );

    obj.read( "description", description );
    obj.read( "failure_msg", failure_msg );
    if( !obj.read( "no_ammo_sound", no_ammo_sound ) ) {
        no_ammo_sound = to_translation( "Click." );
    }

    obj.read( "targeting_cost", targeting_cost );

    obj.read( "require_targeting_player", require_targeting_player );
    obj.read( "require_targeting_npc", require_targeting_npc );
    obj.read( "require_targeting_monster", require_targeting_monster );

    obj.read( "targeting_timeout", targeting_timeout );
    obj.read( "targeting_timeout_extend", targeting_timeout_extend );

    if( !obj.read( "targeting_sound", targeting_sound ) ) {
        targeting_sound = to_translation( "Beep." );
    }

    obj.read( "targeting_volume", targeting_volume );

    laser_lock = obj.get_bool( "laser_lock", false );

    obj.read( "target_moving_vehicles", target_moving_vehicles );

    obj.read( "require_sunlight", require_sunlight );
}

std::unique_ptr<mattack_actor> gun_actor::clone() const
{
    return std::make_unique<gun_actor>( *this );
}

int gun_actor::get_max_range()  const
{
    int max_range = 0;
    for( const auto &e : ranges ) {
        max_range = std::max( { max_range, e.first.first, e.first.second } );
    }

    add_msg_debug( debugmode::DF_MATTACK, "Max range %d", max_range );
    return max_range;
}

bool gun_actor::try_return_fire( monster &z, const tripoint_bub_ms &fire_point,
                                 int distance_to_source, int dispersion ) const
{
    sounds::sound( z.world(), z.pos_bub(), 50, sounds::sound_t::alert,
                   _( "Detected shots from unseen attacker, return fire mode engaged." ) );
    if( get_max_range() < distance_to_source ) {
        return false;
    }
    return shoot( z, fire_point, gun_mode_DEFAULT, dispersion );
}

bool gun_actor::call( monster &z ) const
{
    map &here = target_map( z );

    Creature *target;
    tripoint_bub_ms aim_at;
    bool untargeted = false;

    if( has_condition ) {
        dialogue d( talker::create( &z ), nullptr );
        if( !condition( d ) ) {
            add_msg_debug( debugmode::DF_MATTACK, "Attack conditionals failed" );
            return false;
        }
    }

    if( z.friendly ) {
        int max_range = get_max_range();

        int hostiles; // hostiles which cannot be engaged without risking friendly fire
        target = z.auto_find_hostile_target( max_range, hostiles );
        if( !target ) {
            if( hostiles > 0 ) {
                add_msg_if_player_sees( z, m_warning,
                                        n_gettext( "Pointed in your direction, the %s emits an IFF warning beep.",
                                                   "Pointed in your direction, the %s emits %d annoyed sounding beeps.",
                                                   hostiles ),
                                        z.name(), hostiles );
            }
            return false;
        }
        aim_at = target->pos_bub( here );
    } else {
        target = z.attack_target();
        aim_at = target ? target->pos_bub( here ) : tripoint_bub_ms::zero;
        if( !target || !z.sees( here, *target ) || ( !target->monster_type_id().has_value() && !z.aggro_character ) ) {
            if( !target_moving_vehicles ) {
                return false;
            }
            untargeted = true; // no living targets, try to find moving car parts
            const std::set<tripoint_bub_ms> moving_veh_parts = ccb::domains::maps::get_moving_vehicle_targets( here
                ,  z, get_max_range() );
            if( moving_veh_parts.empty() ) {
                return false;
            }
            aim_at = random_entry( ( target != nullptr ? target->world() : nullptr ),  moving_veh_parts,
                                   tripoint_bub_ms() );
        }
    }

    if( target && z.is_underwater() && !target->is_underwater() &&
        here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIM_UNDER, z.pos_bub() ) ) {
        return false;
    }

    const int dist = rl_dist( z.pos_bub(), aim_at );
    if( target ) {
        add_msg_debug( debugmode::DF_MATTACK, "Target %s at range %d", target->disp_name(), dist );
    } else {
        add_msg_debug( debugmode::DF_MATTACK, "Shooting at vehicle at range %d", dist );
    }

    for( const auto &e : ranges ) {
        if( dist >= e.first.first && dist <= e.first.second ) {
            if( untargeted || try_target( z, *target ) ) {
                return shoot( z, aim_at, e.second );
            }
        }
    }
    return false;
}

bool gun_actor::try_target( monster &z, Creature &target ) const
{
    ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr );
    if( require_sunlight && !ccb::domains::game::is_in_sunlight( *rt, z.pos_bub() ) ) {
        add_msg_debug( debugmode::DF_MATTACK, "Requires sunlight" );
        if( ccb::sim::random::chance( target.world(),  3 ) ) {
            add_msg_if_player_sees( z, failure_msg.translated(), z.name() );
        }
        return false;
    }

    const bool require_targeting = target.matches_gun_targeting_mask(
                                       require_targeting_player, require_targeting_npc,
                                       require_targeting_monster );
    const bool not_targeted = require_targeting && !z.has_effect( effect_targeted );
    const bool not_laser_locked = require_targeting && laser_lock &&
                                  !target.has_effect( effect_was_laserlocked );

    if( not_targeted || not_laser_locked ) {
        if( targeting_volume > 0 && !targeting_sound.empty() ) {
            sounds::sound( z.world(), z.pos_bub(), targeting_volume, sounds::sound_t::alarm,
                           targeting_sound );
        }
        if( not_targeted ) {
            add_msg_debug( debugmode::DF_MATTACK, "%s targeted", target.disp_name() );
            z.add_effect( effect_targeted, time_duration::from_turns( targeting_timeout ) );
        }
        if( not_laser_locked ) {
            add_msg_debug( debugmode::DF_MATTACK, "%s laser-locked", target.disp_name() );
            target.add_effect( effect_laserlocked, time_duration::from_turns( targeting_timeout ) );
            target.add_effect( effect_was_laserlocked, time_duration::from_turns( targeting_timeout ) );
            target.add_msg_if_player( m_warning,
                                      _( "You're not sure why you've got a laser dot on you…" ) );
        }

        z.mod_moves( -targeting_cost );
        return false;
    }

    if( require_targeting ) {
        z.add_effect( effect_targeted, time_duration::from_turns( targeting_timeout_extend ) );
    }
    if( laser_lock ) {
        // To prevent spamming laser locks when the player can tank that stuff somehow
        target.add_effect( effect_was_laserlocked, 5_turns );
    }
    return true;
}

bool gun_actor::shoot( monster &z, const tripoint_bub_ms &target, const gun_mode_id &mode,
                       int inital_recoil ) const
{
    itype_id mig_gun_type = item_controller->migrate_id( gun_type );
    item gun( mig_gun_type );
    ccb::domains::items::gun_set_mode( gun,  mode );
    const bool throwing = fake_skills.count( skill_throw ) != 0;
    const gun_mode firing_mode = ccb::domains::items::gun_current_mode( gun );
    const bool full_auto = !throwing && firing_mode.full_auto();
    std::string firing_turn_key;
    const time_point now = calendar::now( z.world() );
    const double second = to_seconds<double>( now - calendar::turn_zero );
    if( full_auto ) {
        // The gun is a temporary item for each attack. Store its cadence on the monster.
        firing_turn_key = "gun_rpm_fired_turn:" + mig_gun_type.str();
        const diag_value *previous = z.maybe_get_value( firing_turn_key );
        if( ( previous && previous->dbl() == second ) ||
            firing_mode.shots_available( now ) == 0 ) {
            return false;
        }
    }

    itype_id ammo = item_controller->migrate_id( ammo_type );
    if( ammo.is_null() ) {
        if( ccb::domains::items::magazine_integral( gun ) ) {
            ammo = gun.ammo_default();
        } else {
            ammo = item( ccb::domains::items::magazine_default( gun ) ).ammo_default();
        }
    }

    if( !ammo.is_null() ) {
        if( ccb::domains::items::magazine_integral( gun ) ) {
            gun.ammo_set( ammo, z.ammo[ammo_type] );
        } else {
            item mag( ccb::domains::items::magazine_default( gun ) );
            mag.ammo_set( ammo, z.ammo[ammo_type] );
            gun.put_in( mag, pocket_type::MAGAZINE_WELL );
        }
    }

    if( z.has_effect( effect_stunned ) || z.has_effect( effect_psi_stunned ) ||
        z.has_effect( effect_sensor_stun ) ) {
        return false;
    }

    add_msg_debug( debugmode::DF_MATTACK, "%d ammo (%s) remaining", z.ammo[ammo_type],
                   ccb::domains::items::ammo_sort_name( gun ) );

    if( !ccb::domains::items::ammo_sufficient( gun,  nullptr ) ) {
        if( !no_ammo_sound.empty() ) {
            sounds::sound( z.world(), z.pos_bub(), 10, sounds::sound_t::combat, no_ammo_sound );
        }
        return false;
    }
    z.mod_moves( -move_cost );
    standard_npc tmp( z.world(), _( "The " ) + z.name(), z.pos_bub(), {}, 8,
                      fake_str, fake_dex, fake_int, fake_per );
    tmp.inventory_state().worn.wear_item( tmp, item( itype_backpack ), false, false, true, true );
    tmp.set_fake( true );
    tmp.set_attitude( z.friendly ? NPCATT_FOLLOW : NPCATT_KILL );

    tmp.body_state().recoil = inital_recoil; // set initial recoil
    for( const auto &pr : fake_skills ) {
        tmp.set_skill_level( pr.first, pr.second );
    }

    tmp.set_wielded_item( gun );

    add_msg_if_player_sees( z, m_warning, description.translated(), z.name(),
                            tmp.get_wielded_item()->tname() );

    add_msg_debug( debugmode::DF_MATTACK,
                   "Temp NPC:\nSTR %d, DEX %d, INT %d, PER %d\nGun skill (%s) %d",
                   tmp.get_str(), tmp.get_dex(), tmp.get_int(), tmp.get_per(),
                   ccb::domains::items::gun_skill( gun ).c_str(), static_cast<int>( tmp.get_skill_level( throwing ? skill_throw :
                           skill_gun ) ) );

    if( throwing ) {
        tmp.throw_item( target, item( ammo, calendar::now( z.world() ), 1 ) );
        z.ammo[ammo_type]--;
    } else {
        if( full_auto ) {
            z.set_value( firing_turn_key, second );
        }
        const gun_mode active_mode = ccb::domains::items::gun_current_mode( *(tmp.get_wielded_item()) );
        const int fired = tmp.fire_gun( target_map( z ), target, active_mode );
        z.ammo[ammo_type] -= fired;
        if( active_mode.fixed_burst() ) {
            z.mod_moves( -firearm_burst_move_cost( std::max( 1, fired ), active_mode.rpm, z.get_speed() ) );
        }
    }
    return true;
}

void polymorph_special::load_internal( const JsonObject &jo, const std::string &/*src*/ )
{
    // required
    mon_id = mtype_id( jo.get_string( "mon_id" ) );

    // optional, default true
    optional( jo, was_loaded, "poly_keep_speed", keep_speed, true );
    optional( jo, was_loaded, "poly_keep_hp", keep_hp, true );
    optional( jo, was_loaded, "poly_keep_anger", keep_anger, true );

    if( jo.has_member( "condition" ) ) {
        read_condition( jo, "condition", condition, false );
        has_condition = true;
    }
}

bool polymorph_special::call( monster &z ) const
{
    const int old_speed = z.get_speed_base();
    const int old_hp = z.get_hp();
    const int old_anger = z.anger;

    z.poly( mon_id );

    if( keep_speed ) {
        z.set_speed_base( old_speed );
    }
    if( keep_hp ) {
        z.set_hp( old_hp );
    }
    if( keep_anger ) {
        z.anger = old_anger;
    }

    return true;
}

std::unique_ptr<mattack_actor> polymorph_special::clone() const
{
    return std::make_unique<polymorph_special>( *this );
}

bool Creature::grab_effect_matches_grabber( const monster &mon, const effect &eff ) const
{
    return mon.has_effect( effect_grabbing ) &&
           mon.grabbed_limbs.find( eff.get_bp().id() ) != mon.grabbed_limbs.end();
}

bool monster::grab_effect_matches_grabber( const monster &, const effect & ) const
{
    return true;
}

bool monster::rejects_additional_grab() const
{
    return true;
}

void Character::on_grab_throw_pocket_spill( const monster &z )
{
    if( mind_.player_session == nullptr ) {
        return;
    }
    std::vector<item_pocket *> pd = inventory_state().worn.grab_drop_pockets();
    if( !pd.empty() ) {
        int index = ccb::sim::random::range( z.world(),  0, pd.size() - 1 );
        int chance = ccb::sim::random::range( z.world(),  0, z.type->melee_sides * z.type->melee_dice );
        int sturdiness = ccb::sim::random::range( z.world(),  0, pd[index]->get_pocket_data()->ripoff );
        if( sturdiness < chance ) {
            float path_distance = rng_float( z.world(),  0, 1.0 );
            tripoint_rel_ms vector = pos_bub() - z.pos_bub();
            vector = { vector.x() * path_distance, vector.y() * path_distance, vector.z() * path_distance };
            pd[index]->spill_contents( &target_map( z ), z.pos_bub() + vector );
            ccb::sim::messages::push( z.world(),  m_bad,
                                      _( "As you hit the ground something comes loose and is knocked away from you!" ) );
            ccb::sim::prompts::notify_gameplay_popup(
                "mattack_actors::knock_loose",
                _( "As you hit the ground something comes loose and is knocked away from you!" ) );
        }
    }
}
