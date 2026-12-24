#include "domains/creatures/mattack_actors.h"
#include "sim/session/viewport_presentation_port.h"

#include "domains/combat/damage.h"
#include "domains/systems/magic.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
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
#include "sim/scripting/domain_script_port.h"
#include "domains/map/map_iterator.h"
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
#include "domains/systems/weighted_list.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"

#include "domains/creatures/mattack_actors_internal.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const efftype_id effect_badpoison( "badpoison" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_poison( "poison" );
static const efftype_id effect_run( "run" );
static const efftype_id effect_vampire_virus( "vampire_virus" );
static const efftype_id effect_zombie_virus( "zombie_virus" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const flag_id json_flag_GRAB( "GRAB" );
static const flag_id json_flag_GRAB_FILTER( "GRAB_FILTER" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const trait_id trait_TOXICFLESH( "TOXICFLESH" );
static const trait_id trait_VAMPIRE( "VAMPIRE" );

namespace
{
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
        map &here = ccb::internal::mattack_actors_split::target_map( z );
        const tripoint_range<tripoint_bub_ms> &surrounding = here.points_in_radius( target->pos_bub(), 1,
                0 );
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
        actor.grab_data.grab_effect != ccb::internal::mattack_actors_split::effect_null_id() ) {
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

const std::string grab_sequence_key( "mattack_grab_sequence" );

std::string grab_sequence_target( const Creature &target )
{
    if( const Character *character = target.as_character() ) {
        if( character->getID().is_valid() ) {
            return "character:" + std::to_string( character->getID().get_value() );
        }
    } else if( const monster *mon = target.as_monster() ) {
        if( mon->uid().is_valid() ) {
            return "monster:" + std::to_string( mon->uid().get_value() );
        }
    }
    return {};
}

std::string grab_sequence_token( const std::string &target_id, const effect &held )
{
    return target_id + ":" + held.get_bp().id().str() + ":" +
           std::to_string( to_turn<std::int64_t>( held.get_start_time() ) );
}

bool ready_grab_followup( monster &z, const Creature &target )
{
    const diag_value *recorded = z.maybe_get_value( grab_sequence_key );
    if( !recorded || !recorded->is_str() ) {
        return false;
    }
    const std::string target_id = grab_sequence_target( target );
    if( !target_id.empty() &&
        z.has_effect( ccb::internal::mattack_actors_split::effect_grabbing_id() ) ) {
        for( const effect &held : target.get_effects_with_flag( json_flag_GRAB ) ) {
            if( held.get_id() == effect_grabbed &&
                ( target.is_monster() || z.is_grabbing( held.get_bp().id() ) ) &&
                recorded->str() == grab_sequence_token( target_id, held ) ) {
                // Special attacks can run in the same move, even after spending moves on the grab.
                return held.get_start_time() < calendar::now( z.world() );
            }
        }
    }
    z.remove_value( grab_sequence_key );
    return false;
}

void apply_non_dmg_effects( const melee_actor &actor, Creature *target,
                            const std::vector<bodypart_id> &bodyparts_hit )
{
    ccb::sim::WorldRuntime *const eff_world = target != nullptr ? target->world() : nullptr;
    for( const mon_effect_data &eff : actor.effects ) {
        if( !ccb::sim::random::ratio( eff_world, eff.chance, 100 ) ) {
            continue;
        }
        for( const bodypart_id &bp_id : bodyparts_hit ) {
            const bodypart_id affected_bp = eff.affect_hit_bp ? bp_id : eff.bp.id();
            if( actor.effects_require_organic && affected_bp->has_flag( json_flag_BIONIC_LIMB ) ) {
                continue;
            }
            const int dur_turns = ccb::sim::random::range( eff_world, eff.duration.first, eff.duration.second );
            const int intensity = ccb::sim::random::range( eff_world, eff.intensity.first,
                                  eff.intensity.second );
            target->add_effect( eff.id, time_duration::from_turns( dur_turns ), affected_bp, eff.permanent,
                                intensity );
        }
    }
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
            apply_non_dmg_effects( actor, target, bodyparts_hit );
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

    auto &script_port = ccb::sim::scripting::domain_script_port( z.world() );
    script_port.invoke_monster_attack_result_handler(
        z.type->id.str(), actor.id, actor.lua_hit_owner, actor.lua_hit_handler, z, target, damage_total );
    const auto handler = z.type->lua_platform_attack_handlers.find( actor.id );
    if( handler != z.type->lua_platform_attack_handlers.end() ) {
        script_port.invoke_monster_attack_result_handler(
            z.type->id.str(), actor.id, z.type->lua_platform_attack_mod,
            handler->second, z, target, damage_total );
    }
}

bool try_melee_dodge_miss( const melee_actor &actor, const ccb::sim::WorldRuntime *rt,
                           monster &z, Creature *target,
                           const std::vector<bodypart_id> &bodyparts_hit,
                           const game_message_type msg_type, const std::string &mon_name,
                           const int hitspread )
{
    const translation npc_miss =
        options_manager::get_option<bool>( rt->options(), "LOG_MONSTER_ATTACK_MONSTER" ) ?
        actor.miss_msg_npc : translation();
    if( actor.uncanny_dodgeable && target->uncanny_dodge() ) {
        sfx::play_variant_sound( z.world(), "mon_bite", "bite_miss",
                                 sfx::get_heard_volume( z.world(), z.pos_bub() ),
                                 sfx::get_heard_angle( z.world(), z.pos_bub() ) );
        target->add_msg_player_or_npc( msg_type, actor.miss_msg_u, npc_miss,
                                       z.name(), body_part_name_accusative( bodyparts_hit.front() ) );
        return true;
    }
    if( actor.dodgeable && hitspread < 0 ) {
        sfx::play_variant_sound( z.world(), "mon_bite", "bite_miss",
                                 sfx::get_heard_volume( z.world(), z.pos_bub() ),
                                 sfx::get_heard_angle( z.world(), z.pos_bub() ) );
        target->add_msg_player_or_npc( msg_type, actor.miss_msg_u, npc_miss,
                                       mon_name, body_part_name_accusative( bodyparts_hit.front() ) );
        return true;
    }
    return false;
}

int execute_melee_grab_step( const melee_actor &actor, monster &z, Creature *target,
                             const game_message_type msg_type, const std::string &mon_name,
                             std::vector<bodypart_id> &bodyparts_hit,
                             std::optional<bodypart_id> &grabbed_bp_id )
{
    if( bodyparts_hit.size() > 1 ) {
        debugmsg( "Monster %s tries to grab, but target multiple limbs.  Currently it is not supported, only limb %s will be picked.",
                  z.type->id.c_str(), bodyparts_hit.front()->id.c_str() );
    }
    bodypart_id bp_id = bodyparts_hit.front();
    bool switched_to_another_bp = false;
    const int prep = prepare_grab_bodypart( z, target, actor, msg_type, mon_name, bp_id,
                                            switched_to_another_bp );
    if( prep <= 0 ) {
        return prep;
    }
    const int result = actor.do_grab( z, target, bp_id );
    if( result <= 0 ) {
        return result;
    }
    grabbed_bp_id = bp_id;
    if( actor.grab_sequence ) {
        const bodypart_id held_bp = target->is_monster() ? bodypart_str_id::NULL_ID().id() : bp_id;
        const effect &held = target->get_effect( effect_grabbed, held_bp );
        const std::string target_id = grab_sequence_target( *target );
        if( !target_id.empty() && !held.is_null() && held.get_start_time() == calendar::now( z.world() ) ) {
            z.set_value( grab_sequence_key, grab_sequence_token( target_id, held ) );
        }
    }
    if( switched_to_another_bp ) {
        bodyparts_hit.clear();
        bodyparts_hit.emplace_back( bp_id );
    }
    return 1;
}

} // namespace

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
    map &here = ccb::internal::mattack_actors_split::target_map( z );

    Creature *target = find_target( z );
    if( z.is_dead_state() || target == nullptr || target->is_dead_state() ) {
        return false;
    }
    if( z.is_underwater() && !target->is_underwater() &&
        here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIM_UNDER, z.pos_bub() ) ) {
        return false;
    }
    if( grab_sequence && !is_grab && !ready_grab_followup( z, *target ) ) {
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

    if( try_melee_dodge_miss( *this, rt, z, target, bodyparts_hit, msg_type, mon_name, hitspread ) ) {
        return true;
    }

    std::optional<bodypart_id> grabbed_bp_id;
    if( is_grab ) {
        const int grab_res = execute_melee_grab_step( *this, z, target, msg_type, mon_name,
                             bodyparts_hit, grabbed_bp_id );
        if( grab_res <= 0 ) {
            return grab_res == 0;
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
    const map &here = ccb::internal::mattack_actors_split::target_map( z );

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
