#include "activities/activity_actor.h"
#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_vehicle_leisure.h"
#include "activities/actor_defs_wait_service.h"

#include <cmath>
#include <functional>
#include <queue>
#include <stdexcept>
#include <unordered_set>

#include "domains/character/bodypart.h"
#include "domains/character/character_id.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/weather.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/char_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

static const activity_id ACT_TRAIN( "ACT_TRAIN" );
static const efftype_id effect_asocial_dissatisfied( "asocial_dissatisfied" );
static const efftype_id effect_npc_flee_player( "npc_flee_player" );
static const efftype_id effect_npc_run_away( "npc_run_away" );
static const efftype_id effect_social_dissatisfied( "social_dissatisfied" );
static const efftype_id effect_social_satisfied( "social_satisfied" );
static const efftype_id effect_socialized_recently( "socialized_recently" );
static const json_character_flag json_flag_ASOCIAL1( "ASOCIAL1" );
static const json_character_flag json_flag_ASOCIAL2( "ASOCIAL2" );
static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const json_character_flag json_flag_SOCIAL1( "SOCIAL1" );
static const json_character_flag json_flag_SOCIAL2( "SOCIAL2" );
static const morale_type morale_chat( "morale_chat" );
static const morale_type morale_feeling_good( "morale_feeling_good" );
static const morale_type morale_game( "morale_game" );
static const morale_type morale_tree_communion( "morale_tree_communion" );
static const skill_id skill_speech( "speech" );
static const trait_id trait_SPIRITUAL( "SPIRITUAL" );

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}

bool is_player_proxy_npc( const npc &n )
{
    const auto *tag = n.maybe_get_value( "mp_proxy" );
    return tag && tag->is_str() && tag->str() == "1";
}
} // namespace

void meditate_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( 20_minutes );
    act.moves_left = act.moves_total;
}

void meditate_activity_actor::finish( player_activity &act, Character &who )
{
    who.add_msg_if_player( m_good, _( "You pause to engage in spiritual contemplation." ) );
    who.add_morale( morale_feeling_good, 5, 10 );
    act.set_to_null();
}

void meditate_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.write_null();
}

std::unique_ptr<activity_actor> meditate_activity_actor::deserialize( JsonValue & )
{
    return meditate_activity_actor().clone();
}

void tree_communion_activity_actor::do_turn( player_activity &act, Character &who )
{
    // There's an initial rooting process.
    if( root_stage_turns > 0 ) {
        root_stage_turns--;
        if( root_stage_turns == 0 ) {
            if( who.has_trait( trait_id( trait_SPIRITUAL ) ) ) {
                who.add_msg_if_player( m_good, _( "The ancient tree spirits answer your call." ) );
            } else {
                who.add_msg_if_player( m_good, _( "Your communion with the trees has begun." ) );
            }
        }
        return;
    }
    // Information is received every minute.
    if( !calendar::once_every( who.world(), 1_minutes ) ) {
        return;
    }
    // Breadth-first search forest tiles until one reveals new overmap tiles.
    std::queue<tripoint_abs_omt> q;
    std::unordered_set<tripoint_abs_omt> seen;
    tripoint_abs_omt loc = who.pos_abs_omt();
    q.push( loc );
    seen.insert( loc );
    const std::function<bool( const oter_id & )> filter = []( const oter_id & ter ) {
        // FIXME: this is terrible and should be a property instead of a name check...
        return ter.obj().is_wooded() || ter.obj().get_name( om_vision_level::full ) == _( "field" );
    };
    if( who.world() == nullptr || who.world()->overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *who.world()->overmaps();
    while( !q.empty() ) {
        tripoint_abs_omt tpt = q.front();
        if( omb.reveal( tpt, 3, filter ) ) {
            if( who.has_trait( trait_SPIRITUAL ) ) {
                who.add_morale( morale_tree_communion, 2, 30, 8_hours, 6_hours );
            } else {
                who.add_morale( morale_tree_communion, 1, 15, 2_hours, 1_hours );
            }
            if( ccb::sim::random::chance( who.world(),  128 ) ) {
                if( ccb::sim::random::chance( who.world(),  256 ) ) {
                    if( who.has_effect( effect_social_dissatisfied ) ) {
                        who.remove_effect( effect_social_dissatisfied );
                    }
                    if( ( who.has_flag( json_flag_SOCIAL1 ) || who.has_flag( json_flag_SOCIAL2 ) ) &&
                        !who.has_effect( effect_social_satisfied ) && !who.has_flag( json_flag_PSYCHOPATH ) ) {
                        who.add_effect( effect_social_satisfied, 3_hours, false, 1 );
                    }
                    if( ( who.has_flag( json_flag_ASOCIAL1 ) || who.has_flag( json_flag_ASOCIAL2 ) ) &&
                        !who.has_effect( effect_asocial_dissatisfied ) ) {
                        who.add_effect( effect_asocial_dissatisfied, 3_hours, false, 1 );
                    }
                }
                who.add_msg_if_player( "%s", SNIPPET.random_from_category( "tree_communion", who.world() ).value_or(
                                           translation() ) );
            }
            return;
        }
        for( const tripoint_abs_omt &neighbor : points_in_radius( tpt, 1 ) ) {
            if( seen.find( neighbor ) != seen.end() ) {
                continue;
            }
            seen.insert( neighbor );
            if( !omb.ter( neighbor ).obj().is_wooded() ) {
                continue;
            }
            q.push( neighbor );
        }
        q.pop();
    }
    who.add_msg_if_player( m_info, _( "The trees have shown you what they will." ) );
    act.set_to_null();
}

void tree_communion_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "root_stage_turns", root_stage_turns );
    jsout.end_object();
}

std::unique_ptr<activity_actor> tree_communion_activity_actor::deserialize( JsonValue &jsin )
{
    tree_communion_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "root_stage_turns", actor.root_stage_turns );
    return actor.clone();
}

void socialize_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;
}

void socialize_activity_actor::finish( player_activity &act, Character &who )
{
    if( who.world() != nullptr && &who == who.world()->primary_character() ) {
        npc *valid_socialize_partner = who.world()->creatures() != nullptr ?
                                       who.world()->creatures()->critter_by_id<npc>( socialize_partner ) : nullptr;
        if( valid_socialize_partner ) {
            if( ccb::sim::random::chance( who.world(),  3 ) ) {
                valid_socialize_partner->say( SNIPPET.random_from_category( "npc_socialize", who.world() ).value_or(
                                                  translation() ).translated() );
            }
            ccb::sim::messages::push( who.world(),  m_good, _( "That was a pleasant conversation with %s." ),
                                      valid_socialize_partner->disp_name() );
            // 50% chance of increasing 1 npc opinion value each social chat after 6hr
            if( !valid_socialize_partner->has_effect( effect_socialized_recently ) &&
                valid_socialize_partner->opinion_values_raised <= 10 ) {
                // Contextual mood modifier: location comfort and NPC state affect bonding.
                float mood_modifier = 1.0f;
                const tripoint_bub_ms partner_pos = valid_socialize_partner->pos_bub();
                const map &here = target_map( *valid_socialize_partner );

                // Comfortable, safe locations improve the conversation.
                if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_INDOORS, partner_pos ) ) {
                    mood_modifier += 0.3f;
                    if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_CAN_SIT, partner_pos ) ) {
                        mood_modifier += 0.2f;
                    }
                } else {
                    mood_modifier -= 0.2f;
                }

                // Danger nearby makes it hard to relax.
                if( valid_socialize_partner->has_effect( effect_npc_run_away ) ||
                    valid_socialize_partner->has_effect( effect_npc_flee_player ) ) {
                    mood_modifier -= 0.4f;
                }
                for( const tripoint_bub_ms &p : here.points_in_radius( partner_pos, 2 ) ) {
                    if( here.get_field( p, fd_fire ) || here.get_field( p, fd_smoke ) ||
                        here.get_field( p, fd_tear_gas ) || here.get_field( p, fd_toxic_gas ) ) {
                        mood_modifier -= 0.3f;
                        break;
                    }
                }

                // NPC physical discomfort reduces the benefit.
                if( valid_socialize_partner->get_hunger() > 100 ) {
                    mood_modifier -= 0.15f;
                }
                if( valid_socialize_partner->get_thirst() > 100 ) {
                    mood_modifier -= 0.15f;
                }
                if( valid_socialize_partner->get_sleepiness() >=
                    static_cast<int>( sleepiness_levels::TIRED ) ) {
                    mood_modifier -= 0.2f;
                }
                if( valid_socialize_partner->get_pain() > 20 ) {
                    mood_modifier -= 0.2f;
                }

                int value_change = 0;
                switch( ccb::sim::random::range( who.world(),  1, 3 ) ) {
                    case 1: {
                        const int base = ccb::sim::random::range( who.world(),  0, 1 );
                        value_change = static_cast<int>( std::round( base * mood_modifier ) );
                        valid_socialize_partner->op_of_u.trust += value_change;
                        break;
                    }
                    case 2: {
                        const int base = ccb::sim::random::range( who.world(),  0, 1 );
                        value_change = static_cast<int>( std::round( base * mood_modifier ) );
                        valid_socialize_partner->op_of_u.value += value_change;
                        break;
                    }
                    case 3:
                        if( valid_socialize_partner->op_of_u.anger > 0 ) {
                            const int base = ccb::sim::random::range( who.world(),  -1, 0 );
                            value_change = static_cast<int>( std::round( base * mood_modifier ) );
                            valid_socialize_partner->op_of_u.anger += value_change;
                        }
                        break;
                }
                // we need to check for any non-zero value, e.g. anger change might be negative
                if( value_change != 0 ) {
                    valid_socialize_partner->opinion_values_raised++;
                }
                // Surface notable context to the player.
                if( mood_modifier >= 1.5f && value_change > 0 ) {
                    ccb::sim::messages::push( who.world(),  m_good,
                                              _( "The comfortable surroundings make the conversation especially pleasant." ) );
                } else if( mood_modifier <= 0.5f && value_change > 0 ) {
                    ccb::sim::messages::push( who.world(),  m_warning,
                                              _( "The difficult circumstances make it hard to bond." ) );
                }
                valid_socialize_partner->add_effect( effect_socialized_recently, 6_hours );
            }
            who.add_msg_if_player( _( "%s finishes chatting with you." ),
                                   valid_socialize_partner->disp_name() );
        }
        who.add_morale( morale_chat, ccb::sim::random::range( who.world(),  3, 10 ), 10, 200_minutes,
                        5_minutes / 2 );
    }
    act.set_to_null();
}

void socialize_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "socialize_partner", socialize_partner );
    jsout.end_object();
}

std::unique_ptr<activity_actor> socialize_activity_actor::deserialize( JsonValue &jsin )
{
    socialize_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "socialize_partner", actor.socialize_partner );
    return actor.clone();
}

void training_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;
}

void training_activity_actor::train_skill( Character &who, skill_id trained_skill )
{
    const Skill &skill = trained_skill.obj();
    std::string skill_name = skill.name();
    int old_skill_level = who.get_knowledge_level( trained_skill );
    Character *teacher_valid = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                               who.world()->creatures()->critter_by_id<Character>( teacher ) : nullptr;
    int teacher_quality = 0;
    if( teacher_valid ) {
        // Teacher intelligence, subject matter knowledge, and social skill matters most.
        teacher_quality = ( teacher_valid->get_int() +
                            ( teacher_valid->get_skill_level( skill_speech ) +
                              teacher_valid->get_knowledge_level( trained_skill ) ) ) * 4;
    }
    // Student intelligence and social skill is secondary.
    int student_quality = ( who.get_int() + ( who.get_skill_level( skill_speech ) * 2 ) ) * 4;
    int teaching_effectiveness = std::min( 200, std::max( 10,
                                           ( teacher_quality * 2 + student_quality ) / 2 ) );
    who.practice( trained_skill, teaching_effectiveness, old_skill_level + 2 );
    int new_skill_level = who.get_knowledge_level( trained_skill );
    if( old_skill_level != new_skill_level ) {
        who.add_msg_if_player( m_good, _( "You finish training %s to level %d." ),
                               skill_name, new_skill_level );
        if( who.world() != nullptr && who.world()->events() != nullptr ) {
            who.world()->events()->send<event_type::gains_skill_level>( who.getID(), trained_skill,
                    new_skill_level );
        }
    } else {
        who.add_msg_if_player( m_good, _( "You get some training in %s." ), skill_name );
    }
}

void training_activity_actor::train_proficiency( Character &who,
        proficiency_id trained_proficiency )
{
    who.practice_proficiency( trained_proficiency, 15_minutes );
    who.add_msg_if_player( m_good, _( "You get some training in %s." ), trained_proficiency->name() );
}

void training_activity_actor::train_martial_art( Character &who, matype_id trained_martial_art )
{
    if( who.world() != nullptr && who.world()->events() != nullptr ) {
        who.world()->events()->send<event_type::learns_martial_art>( who.getID(), trained_martial_art );
    }
    who.progression().martial_arts_data->learn_style(
        trained_martial_art,
        who.world() != nullptr && &who == who.world()->primary_character(),
        who.world() );
}

void training_activity_actor::train_spell( Character &who, spell_id trained_spell )
{

    const spell_id &sp_id = trained_spell;
    const bool knows = who.progression().magic->knows_spell( sp_id );
    if( knows ) {
        spell &studying = who.progression().magic->get_spell( sp_id );

        Character *teacher_valid = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                                   who.world()->creatures()->critter_by_id<Character>( teacher ) : nullptr;
        int expert_multiplier = 0;
        if( teacher_valid ) {
            const spell &temp_spell = teacher_valid->progression().magic->get_spell( sp_id );
            expert_multiplier = knows ? temp_spell.get_level( who.world() ) -
                                who.progression().magic->get_spell( sp_id ).get_level( who.world() ) : 1;
        }
        const int xp = roll_remainder( who.world(),  studying.exp_modifier( who ) * expert_multiplier );
        studying.gain_exp( who, xp );
        who.add_msg_player_or_npc( m_good, _( "You learn a little about the spell: %s" ),
                                   _( "<npcname> learns a little about the spell: %s" ), sp_id->name );
    } else {
        who.progression().magic->learn_spell( trained_spell, who );
        // the learned spell from the above line may be cancelled, as it may lock you out of other magic.
        // therefore, re-evaluate knows_spell
        if( who.progression().magic->knows_spell( sp_id ) ) {
            who.add_msg_player_or_npc( m_good, _( "You learn %s." ),
                                       _( "<npcname> learns %s." ), sp_id->name.translated() );
        }
    }
}

void training_activity_actor::canceled( player_activity &act, Character &who )
{
    if( teaching ) {
        for( const character_id trainee : trainees ) {
            Character *trainee_valid = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                                       who.world()->creatures()->critter_by_id<Character>( trainee ) : nullptr;
            if( trainee_valid && trainee_valid->mind().activity.id() == ACT_TRAIN ) {
                trainee_valid->cancel_activity();
            }
        }
    }
    act.set_to_null();
}

void training_activity_actor::do_turn( player_activity &, Character &who )
{
    if( teaching ) {
        bool all_students_done = true;
        for( const character_id trainee : trainees ) {
            Character *trainee_valid = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                                       who.world()->creatures()->critter_by_id<Character>( trainee ) : nullptr;
            /*
            because activities handled by NPCs are not continuous like the avatar's,
            this activity check isn't useful for an avatar teaching.
            The NPC may still have ACT_TRAIN but could be e.g. running away from a monster.
            */
            if( trainee_valid && trainee_valid->mind().activity.id() == ACT_TRAIN ) {
                all_students_done = false;
                break;
            }
        }

        if( all_students_done ) {
            who.cancel_activity();
            return;
        }
    }
}

void training_activity_actor::finish( player_activity &act, Character &who )
{
    if( !teaching ) {

        if( subject.skill.is_valid() ) {
            train_skill( who, subject.skill );
        } else if( subject.prof.is_valid() ) {
            train_proficiency( who, subject.prof );
        } else if( subject.style.is_valid() ) {
            train_martial_art( who, subject.style );
        } else if( subject.spell.is_valid() ) {
            train_spell( who, subject.spell );
        }
    } else {
        const std::string subject_name = subject.to_string();
        if( who.world() != nullptr && &who == who.world()->primary_character() ) {
            ccb::sim::messages::push( who.world(),  m_good, _( "You finish teaching %s." ), subject_name );
        } else {
            ccb::sim::messages::push( who.world(),  m_good, _( "%s finishes teaching %s." ), who.disp_name(),
                                      subject_name );
        }
    }
    act.set_to_null();
}

void training_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "subject", subject );
    jsout.member( "teaching", teaching );
    jsout.member( "teacher", teacher );
    jsout.member( "trainees", trainees );
    jsout.end_object();
}

std::unique_ptr<activity_actor> training_activity_actor::deserialize( JsonValue &jsin )
{
    training_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "subject", actor.subject );
    data.read( "teaching", actor.teaching );
    data.read( "teacher", actor.teacher );
    data.read( "trainees", actor.trainees );
    return actor.clone();
}

void generic_entertainment_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( entertain_duration );
    act.moves_left = act.moves_total;
}

void generic_entertainment_activity_actor::do_turn( player_activity &act, Character &who )
{
    // Consume battery charges for every minute spent playing
    if( calendar::once_every( who.world(), 1_minutes ) ) {
        if( !!entertain_item ) {
            item &game_item = *entertain_item;
            const bool needs_power = ccb::domains::items::needs_charges_to_use( game_item );
            const bool fail = needs_power
                              && ccb::domains::items::consume_tool_uses( game_item,  1, target_map( who ),
                                      tripoint_bub_ms::zero, &who ) == 0;
            if( fail ) {
                act.moves_left = 0;
                who.add_msg_if_player( m_info, _( "The %s runs out of batteries." ), game_item.tname() );
                return;
            }
        }

        int morale_bonus = get_morale_bonus();
        int morale_bonus_max = get_morale_bonus_max();
        const int entertain_player_count = entertain_players.size();
        if( entertain_player_count > 1 ) {
            // 1 friend -> x1.2,  2 friends -> x1.4,  3 friends -> x1.6  ...
            float mod = std::sqrt( ( entertain_player_count * 0.5f ) + 0.5f ) + 0.2f;
            morale_bonus = std::ceil( morale_bonus * mod );
            // half mult for max bonus
            mod = 1.f + ( mod - 1.f ) * 0.5f;
            morale_bonus_max *= mod;
        }
        // Playing alone - 1 points/min, almost 2 hours to fill
        who.add_morale( morale_game, morale_bonus, morale_bonus_max );
    }
}

void generic_entertainment_activity_actor::finish( player_activity &act, Character &who )
{
    if( winner_index > -1 ) {

        const Character *winner_character =
            ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
            who.world()->creatures()->critter_by_id<Character>( entertain_players[winner_index] ) : nullptr;
        const int entertain_player_count = entertain_players.size();
        // Apply small morale bonus with diminishing returns for playing with friends
        float mod = 1.f;
        float acc = 0.4f;
        for( int i = entertain_player_count; i > 0; i-- ) {
            mod += acc;
            acc *= acc;
        }
        if( winner_character != nullptr ) {
            who.add_msg_if_player( m_good, _( "%s won!" ), winner_character->disp_name() );
            // Extra for the winning player
            if( winner_character->getID() == who.getID() ) {
                mod *= 1.5f;
            }
        }

        who.add_morale( morale_game, 4 * mod );
    }
    act.set_to_null();
}

void generic_entertainment_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "entertain_duration", entertain_duration );
    jsout.member( "entertain_players", entertain_players );
    jsout.member( "entertain_item", entertain_item );
    jsout.member( "winner_index", winner_index );
    jsout.end_object();
}


JsonObject generic_entertainment_activity_actor::deserialize_base( JsonValue &jsin )
{
    JsonObject data = jsin.get_object();
    data.read( "entertain_duration", entertain_duration );
    data.read( "entertain_players", entertain_players );
    data.read( "entertain_item", entertain_item );
    data.read( "winner_index", winner_index );
    return data;
}

std::unique_ptr<activity_actor> tabletop_game_activity_actor::deserialize( JsonValue &jsin )
{
    tabletop_game_activity_actor actor;
    actor.deserialize_base( jsin );
    return actor.clone();
}

std::unique_ptr<activity_actor> portable_game_activity_actor::deserialize( JsonValue &jsin )
{
    portable_game_activity_actor actor;
    actor.deserialize_base( jsin );
    return actor.clone();
}

std::string generic_entertainment_activity_actor::get_name() const
{
    if( entertain_players.size() > 1 ) {
        return "gaming with friends";
    }
    return "gaming";
}

void vibe_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( vibe_duration );
    act.moves_left = act.moves_total;
}

void vibe_activity_actor::do_turn( player_activity &act, Character &who )
{
    //Using a vibrator takes time (10 minutes), not speed
    //Linear increase in morale during action with a small boost at end
    //Deduct 1 battery charge for every minute in use, or vibrator is much less effective
    item &vibrator_item = *vibe_item;
    Character *who_ptr = &who;

    if( ccb::domains::character::encumb( who,  bodypart_id( "mouth" ) ) >= 30 ) {
        act.moves_left = 0;
        ccb::sim::messages::push( who.world(),  m_bad, _( "You have trouble breathing, and stop." ) );
    }

    if( calendar::once_every( who.world(), 1_minutes ) ) {
        if( vibrator_item.ammo_remaining( who_ptr ) > 0 ) {
            ccb::domains::items::consume_tool_uses( vibrator_item,  1, target_map( who ), who.pos_bub(),
                                                    who_ptr );
            who.add_morale( morale_feeling_good, 3, 40 );
            if( vibrator_item.ammo_remaining( who_ptr ) == 0 ) {
                ccb::sim::messages::push( who.world(),  m_info, _( "The %s runs out of batteries." ),
                                          vibrator_item.tname() );
            }
        } else {
            //twenty minutes to fill
            who.add_morale( morale_feeling_good, 1, 40 );
        }
    }
    // Dead Tired: different kind of relaxation needed
    if( who.get_sleepiness() >= sleepiness_levels::DEAD_TIRED ) {
        act.moves_left = 0;
        ccb::sim::messages::push( who.world(),  m_info, _( "You're too tired to continue." ) );
    }

    // Vibrator requires that you be able to move around, stretch, etc, so doesn't play
    // well with roots.  Sorry.  :-(
}

void vibe_activity_actor::finish( player_activity &act, Character &who )
{
    who.add_msg_if_player( m_good, _( "You feel much better." ) );
    who.add_morale( morale_feeling_good, 10, 40 );
    act.set_to_null();
}

void vibe_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "vibe_item", vibe_item );
    jsout.end_object();
}

std::unique_ptr<activity_actor> vibe_activity_actor::deserialize( JsonValue &jsin )
{
    vibe_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "vibe_item", actor.vibe_item );
    return actor.clone();
}

void wait_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( initial_wait_time );
    act.moves_left = act.moves_total;
}

void wait_activity_actor::finish( player_activity &act, Character &who )
{
    who.add_msg_if_player( _( "You finish waiting." ) );
    act.set_to_null();
}

void wait_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.end_object();
}

std::unique_ptr<activity_actor> wait_activity_actor::deserialize( JsonValue & )
{
    return wait_activity_actor().clone();
}

void wait_stamina_activity_actor::do_turn( player_activity &act, Character &you )
{
    if( stamina_threshold != -1 ) {
        // Record intial stamina only when waiting until a given threshold.
        initial_stamina = you.get_stamina();
    }

    int stamina_max = stamina_threshold == -1 ? you.get_stamina_max() : stamina_threshold;
    if( you.get_stamina() >= stamina_max ) {
        finish( act, you );
    }
}

void wait_stamina_activity_actor::finish( player_activity &act, Character &you )
{
    if( stamina_threshold != -1 ) {
        const int stamina_initial = initial_stamina != -1 ? initial_stamina : you.get_stamina();
        if( you.get_stamina() < stamina_threshold && you.get_stamina() <= stamina_initial ) {
            debugmsg( "Failed to wait until stamina threshold %d reached, only at %d. You may not be regaining stamina.",
                      act.values.front(), you.get_stamina() );
        }
    } else if( you.get_stamina() < you.get_stamina_max() ) {
        you.add_msg_if_player( _( "You are bored of waiting, so you stop." ) );
    } else {
        you.add_msg_if_player( _( "You finish waiting and feel refreshed." ) );
    }
    act.set_to_null();
}

std::unique_ptr<activity_actor> wait_stamina_activity_actor::deserialize( JsonValue & )
{
    return wait_stamina_activity_actor().clone();
}

void wait_weather_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( who.world() != nullptr && who.world()->weather() != nullptr &&
        who.world()->weather()->weather_changed ) {
        finish( act, who );
    }
}

void wait_weather_activity_actor::finish( player_activity &act, Character &who )
{
    if( who.world() != nullptr && who.world()->weather() != nullptr ) {
        who.add_msg_if_player( string_format( _( "The weather changed to %s!" ),
                                              who.world()->weather()->weather_id->name ) );
    }
    wait_activity_actor::finish( act, who );
}

std::unique_ptr<activity_actor> wait_weather_activity_actor::deserialize( JsonValue & )
{
    return wait_weather_activity_actor().clone();
}

std::vector<npc *> wait_followers_activity_actor::get_absent_followers( Character &you )
{
    if( you.world() == nullptr || you.world()->creatures() == nullptr ) {
        return {};
    }
    return you.world()->creatures()->get_npcs_if( [&you]( const npc & n ) -> bool {
        const npc_attitude att = n.get_attitude();
        return &n != &you && !is_player_proxy_npc( n ) &&
        ( att == NPCATT_FOLLOW || att == NPCATT_ACTIVITY ) &&
        rl_dist( n.pos_bub(), you.pos_bub() ) > n.follow_distance();
    } );
}

void wait_followers_activity_actor::do_turn( player_activity &act, Character &you )
{
    if( get_absent_followers( you ).empty() ) {
        finish( act, you );
    }
}

void wait_followers_activity_actor::finish( player_activity &act, Character &you )
{
    if( !get_absent_followers( you ).empty() ) {
        you.add_msg_if_player( _( "You are bored of waiting, so you stop." ) );
    } else {
        you.add_msg_if_player( _( "All present and accounted for." ) );
    }
    act.set_to_null();
}

std::unique_ptr<activity_actor> wait_followers_activity_actor::deserialize( JsonValue & )
{
    return wait_followers_activity_actor().clone();
}

void wait_npc_activity_actor::finish( player_activity &act, Character &who )
{
    who.add_msg_if_player( _( "%s finishes with you…" ), waiting_for_npc_name );
    act.set_to_null();
}

void wait_npc_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "waiting_for_npc_name", waiting_for_npc_name );
    jsout.end_object();
}

std::unique_ptr<activity_actor> wait_npc_activity_actor::deserialize( JsonValue &jsin )
{
    wait_npc_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "waiting_for_npc_name", actor.waiting_for_npc_name );
    return actor.clone();
}

