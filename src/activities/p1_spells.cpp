#include "activity_actor.h"
#include <activity_type.h>
#include <mounted_charge.h>
#include <spell_casting_choice.h>
#include <tool_activity_target.h>
#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "activity_actor_definitions.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "character_action_guard.h"
#include "construction.h"
#include "coordinates.h"
#include "creature.h"
#include "dialogue.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "fault.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game_inventory.h"
#include "gates.h"
#include "gunmod_ui.h"
#include "item_factory.h"
#include "item_location.h"
#include "itype.h"
#include "iuse_actor.h"
#include "json.h"
#include "line.h"
#include "magic.h"
#include "mapdata.h"
#include "martialarts.h"
#include "mtype.h"
#include "omdata.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "pickup.h"
#include "player_activity.h"
#include "point.h"
#include "proficiency.h"
#include "requirements.h"
#include "rng.h"
#include "sounds.h"
#include "type_id.h"
#include "veh_type.h"
#include "vpart_range.h"
#include "weather_type.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"

static const efftype_id effect_magic_channeling( "magic_channeling" );
static const json_character_flag json_flag_SILENT_SPELL( "SILENT_SPELL" );

void study_spell_activity_actor::start( player_activity &act, Character &who )
{
    if( learning ) {
        initial_moves = who.progression().magic->time_to_learn_spell( who, selected_spell );
    }
    if( until_level_gained ) {
        initial_moves = calendar::INDEFINITELY_LONG_DURATION;
    }
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;
}

void study_spell_activity_actor::do_turn( player_activity &act, Character &who )
{
    // Stop if there is not enough light to study
    if( who.fine_detail_vision_mod() > 4 ) {
        cancelled = true;
        act.moves_left = 0;
        return;
    }
    // "study" if we already know the spell, and want to study it more
    if( !learning ) {
        spell &studying = who.progression().magic->get_spell( selected_spell );
        // If we are studying to gain a level, keep studying until level changes
        if( until_level_gained ) {
            if( studying.get_level() < next_spell_level ) {
                act.moves_left = calendar::INDEFINITELY_LONG;
            } else {
                act.moves_left = 0;
                return;
            }
        }
        const int old_level = studying.get_level();
        // Gain some experience from studying
        const float base_xp_per_tick = studying.exp_modifier( who ) / to_turns<float>( 6_seconds );

        float xp_multiplier = 1.0f;
        if( old_level >= 9 ) {
            xp_multiplier = 0.25f; // halved at 3, halved again at 9 -> 0.5 * 0.5 = 0.25
        } else if( old_level >= 3 ) {
            xp_multiplier = 0.5f;
        }

        const int xp = roll_remainder( base_xp_per_tick * xp_multiplier );

        xp_gained += xp;
        studying.gain_exp( who, xp );
        bool leveled_up = who.practice( studying.skill(), xp, studying.get_difficulty( who ), true );
        if( leveled_up &&
            studying.get_difficulty( who ) < static_cast<int>( who.get_skill_level( studying.skill() ) ) ) {
            ccb::domains::character::handle_skill_warning( who,  studying.skill(),
                                      true ); // show the skill warning on level up, since we suppress it in practice() above
        }
        // Notify player if the spell leveled up
        if( studying.get_level() > old_level ) {
            who.add_msg_if_player( m_good, _( "You gained a level in %s!" ), studying.name() );
        }
    }
}

void study_spell_activity_actor::finish( player_activity &act, Character &who )
{
    act.set_to_null();
    const int total_exp_gained = xp_gained;

    if( !learning ) {
        who.add_msg_if_player( m_good, _( "You gained %i experience from your study session." ),
                               total_exp_gained );
    } else if( learning && !cancelled ) {
        who.progression().magic->learn_spell( selected_spell, who );
    }
    if( cancelled ) {
        who.add_msg_if_player( m_bad, _( "It's too dark to read." ) );
    }
}

void study_spell_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "initial_moves", initial_moves );
    jsout.member( "selected_spell", selected_spell );
    jsout.member( "next_spell_level", next_spell_level );
    jsout.member( "learning", learning );
    jsout.member( "until_level_gained", until_level_gained );
    jsout.member( "xp_gained", xp_gained );
    jsout.member( "cancelled", cancelled );
    jsout.end_object();
}

std::unique_ptr<activity_actor> study_spell_activity_actor::deserialize( JsonValue &jsin )
{
    study_spell_activity_actor actor;
    JsonObject data = jsin.get_object();

    data.read( "initial_moves", actor.initial_moves );
    data.read( "selected_spell", actor.selected_spell );
    data.read( "next_spell_level", actor.next_spell_level );
    data.read( "learning", actor.learning );
    data.read( "until_level_gained", actor.until_level_gained );
    data.read( "xp_gained", actor.xp_gained );
    data.read( "cancelled", actor.cancelled );

    return actor.clone();
}

void spellcasting_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;

    if( who.progression().magic->casting_ignore ) {
        const std::vector<distraction_type> ignored_distractions = {
            distraction_type::noise,
            distraction_type::pain,
            distraction_type::attacked,
            distraction_type::hostile_spotted_near,
            distraction_type::hostile_spotted_far,
            distraction_type::talked_to,
            distraction_type::asthma,
            distraction_type::motion_alarm,
            distraction_type::weather_change,
            distraction_type::mutation
        };
        for( const distraction_type ignored : ignored_distractions ) {
            act.ignore_distraction( ignored );
        }
    }
}

namespace
{
spell casting_spell_snapshot( Character &who, const spell_id &id, const std::optional<int> &level )
{
    if( !level ) {
        return who.progression().magic->get_spell( id );
    }
    spell result( id );
    const int capped = std::max( 0, std::min( *level, result.get_max_level( who ) ) );
    result.set_exp( result.exp_for_level( capped ) );
    return result;
}
} // namespace

bool spellcasting_activity_actor::valid_casting_item( const Character &who ) const
{
    if( !casting_item_required ) {
        return true;
    }
    if( !spell_item_casting || !spell_item_casting->is_owned_by( who, true ) ) {
        return false;
    }
    if( !spell_item_casting.held_by( who ) ) {
        const map &here = get_map();
        if( spell_item_casting.carrier() || !spell_item_casting->has_flag( flag_ALLOWS_REMOTE_USE ) ||
            !here.inbounds( spell_item_casting.pos_abs() ) ||
            rl_dist( who.pos_abs(), spell_item_casting.pos_abs() ) > 1 ) {
            return false;
        }
    }
    return ccb::domains::items::ammo_sufficient( *(spell_item_casting),  &who );
}

void spellcasting_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( act.execution() != activity_execution::authoritative || act.moves_left > 0 ) {
        return;
    }
    if( !valid_casting_item( who ) || !spell_selected.is_valid() || ( !fake_spell_level &&
            !who.progression().magic->knows_spell( spell_selected ) ) ) {
        act.set_to_null();
        return;
    }
    const spell selected = casting_spell_snapshot( who, spell_selected, fake_spell_level );
    if( owned_choice && !valid_spell_casting_choice( who, selected, *owned_choice,
            owned_target, selected.has_components() ) ) {
        owned_choice.reset();
        if( owned_target ) {
            spell_target.reset();
        }
        owned_target = false;
    }
    const bool target = !spell_target && spell_needs_target_choice( selected, who );
    if( !owned_choice && ( target || selected.has_components() ) ) {
        prompt = spell_casting_prompt{ selected, target, selected.has_components() };
    }
}

bool spellcasting_activity_actor::apply_choice( Character &who, spell_casting_choice choice )
{
    if( !prompt || who.mind().activity.execution() != activity_execution::authoritative ||
        who.mind().activity.actor.get() != this || who.get_moves() <= 0 ||
        ( !fake_spell_level && !who.progression().magic->knows_spell( spell_selected ) ) ) {
        return false;
    }
    const character_action_guard lifetime( who );
    if( !valid_casting_item( who ) ) {
        who.cancel_activity();
        return false;
    }
    // This preview is made from server state, never from client-supplied levels.
    const spell selected = casting_spell_snapshot( who, spell_selected, fake_spell_level );
    if( !valid_spell_casting_choice( who, selected, choice, prompt->target, prompt->components ) ||
        !lifetime ) {
        return false;
    }
    owned_target = prompt->target;
    if( owned_target ) {
        spell_target = choice.target;
    }
    owned_choice = std::move( choice );
    // player_activity owns actor lifetime while invoking finish and propagating
    // cancellation/replacement. Resume through that same native entry point.
    prompt.reset();
    who.mind().activity.do_turn( who );
    return true;
}

void spellcasting_activity_actor::finish( player_activity &act, Character &who )
{
    const character_action_guard lifetime( who );
    if( !lifetime || !valid_casting_item( who ) || !spell_selected.is_valid() ||
        ( !fake_spell_level && !who.progression().magic->knows_spell( spell_selected ) ) ) {
        act.set_to_null();
        return;
    }
    const bool owned = act.execution() == activity_execution::authoritative;
    const int mana_override = mana_cost_override;
    const spell_id sp = spell_selected;
    bool is_fake_spell = !!fake_spell_level;

    spell spell_being_cast = casting_spell_snapshot( who, sp, fake_spell_level );
    // A completion callback may have invalidated the accepted choices. Stop
    // without spending materials or rerunning that callback on another prompt.
    if( owned && owned_choice && !valid_spell_casting_choice( who, spell_being_cast,
            *owned_choice, owned_target, spell_being_cast.has_components() ) ) {
        act.set_to_null();
        return;
    }
    prompt.reset();
    act.set_to_null();
    if( is_fake_spell ) {
        // Preserve native cast-time level callbacks. Preview construction above
        // deliberately does not emit them while waiting for player input.
        spell_being_cast.set_level( who, *fake_spell_level );
        if( !lifetime || ( owned && who.mind().activity ) ) {
            return;
        }
    }

    // choose target for spell before continuing
    const std::optional<tripoint_bub_ms> target = !spell_target ? spell_being_cast.select_target(
            &who ) : get_map().get_bub( *spell_target );
    if( target ) {
        // npcs check for target viability
        if( owned || who.capabilities().requires_prompts || spell_being_cast.is_valid_target( who, *target ) ) {
            // no turning back now. it's all said and done.
            bool success = always_succeeds ||
                           rng_float( 0.0f, 1.0f ) >= spell_being_cast.spell_fail( who );
            int exp_gained = spell_being_cast.casting_exp( who );
            if( !success ) {
                who.add_msg_if_player( game_message_params{ m_bad, gmf_bypass_cooldown },
                                       _( "You lose your concentration!" ) );
                if( !spell_being_cast.is_max_level( who ) && !is_fake_spell ) {
                    // still get some experience for trying
                    exp_gained *= spell_being_cast.get_failure_exp_percent( who );
                    who.progression().magic->get_spell( sp ).gain_exp( who, exp_gained );
                    if( !lifetime ) {
                        return;
                    }
                    if( who.progression().magic->knows_spell( sp ) ) {
                        spell_being_cast = who.progression().magic->get_spell( sp );
                    }
                }
                if( !mana_override ) {
                    spell_being_cast.consume_spell_cost( who, false );
                    if( !lifetime ) {
                        return;
                    }
                }
                spell_being_cast.invoke_magic_type_failure( who );
                if( !lifetime ) {
                    return;
                }
                get_event_bus().send<event_type::spellcasting_finish>( who.getID(), false, sp,
                        spell_being_cast.spell_class(), spell_being_cast.get_difficulty( who ),
                        spell_being_cast.energy_cost( who ), spell_being_cast.casting_time( who ),
                        spell_being_cast.damage( who ) );
                return;
            }

            // Components are normally checked when casting starts.  Check
            // again before consuming them so an interrupted or restored
            // activity can never cast without materials or reach the item
            // selection code with no valid choice.
            if( spell_being_cast.has_components() ) {
                who.invalidate_crafting_inventory();
            }
            if( !spell_being_cast.has_required_components( who ) ) {
                who.add_msg_if_player( game_message_params{ m_bad, gmf_bypass_cooldown },
                                       _( "You no longer have the components to cast %s." ),
                                       spell_being_cast.name() );
                get_event_bus().send<event_type::spellcasting_finish>( who.getID(), false, sp,
                        spell_being_cast.spell_class(), spell_being_cast.get_difficulty( who ),
                        spell_being_cast.energy_cost( who ), spell_being_cast.casting_time( who ),
                        spell_being_cast.damage( who ) );
                return;
            }

            if( spell_being_cast.has_flag( spell_flag::VERBAL ) && !who.has_flag( json_flag_SILENT_SPELL ) ) {
                sounds::sound( who.pos_bub(), ccb::domains::character::get_shout_volume( who ) / 2, sounds::sound_t::speech,
                               _( "cast a spell" ),
                               false );
            }

            who.add_msg_if_player( spell_being_cast.message(), spell_being_cast.name() );

            // this is here now so that the spell first consume its components then casts its effects, necessary to cast
            // spells with the components in hand.
            if( owned_choice ) {
                consume_spell_casting_components( who, *owned_choice );
            } else {
                spell_being_cast.use_components( who );
            }
            if( !lifetime ) {
                return;
            }

            if( !mana_override ) {
                spell_being_cast.consume_spell_cost( who, true );
                if( !lifetime ) {
                    return;
                }
            }

            if( spell_item_casting ) {
                item *it = spell_item_casting.get_item();
                if( it != nullptr && it->has_flag( flag_SINGLE_USE ) ) {
                    // A stackable (count_by_charges) single-use item spends a
                    // single unit per cast; removing the whole item object would
                    // destroy the entire stack. Mirrors the firstaid fix.
                    if( it->count_by_charges() && it->charges > 1 ) {
                        it->charges -= 1;
                    } else {
                        who.i_rem( it );
                        spell_item_casting = item_location::nowhere;
                    }
                } else if( it && !it->has_flag( flag_USE_PLAYER_ENERGY ) ) {
                    ccb::domains::items::consume_tool_uses( *(it),  1, get_map(), who.pos_bub(), &who );
                }
            }

            if( !lifetime ) {
                return;
            }
            spell_being_cast.cast_all_effects( who, *target );
            if( !lifetime ) {
                return;
            }

            if( !is_fake_spell && who.progression().magic->knows_spell( sp ) ) {
                spell &learned = who.progression().magic->get_spell( sp );
                if( !learned.is_max_level( who ) ) {
                    // reap the reward
                    int old_level = learned.get_level();
                    if( old_level == 0 ) {
                        learned.gain_level( who );
                        if( !lifetime ) {
                            return;
                        }
                        who.add_msg_if_player( m_good,
                                               _( "Something about how this spell works just clicked!  You gained a level!" ) );
                    } else {
                        learned.gain_exp( who, exp_gained );
                    }
                    if( !lifetime ) {
                        return;
                    }
                    if( who.progression().magic->knows_spell( sp ) && who.progression().magic->get_spell( sp ).get_level() != old_level ) {
                        // Level 0-1 message is printed above - notify player when leveling up further
                        if( old_level > 0 ) {
                            who.add_msg_if_player( m_good, _( "You gained a level in %s!" ), spell_being_cast.name() );
                        }
                    }
                }
            }
            if( !is_fake_spell && who.progression().magic->knows_spell( sp ) ) {
                spell_being_cast = who.progression().magic->get_spell( sp );
            }
            get_event_bus().send<event_type::spellcasting_finish>( who.getID(), true, sp,
                    spell_being_cast.spell_class(), spell_being_cast.get_difficulty( who ),
                    spell_being_cast.energy_cost( who ), spell_being_cast.casting_time( who ),
                    spell_being_cast.damage( who ) );
        }
        if( !lifetime ) {
            return;
        }
        who.mind().last_magic_target_pos = get_map().get_abs( *target );
        if( spell_being_cast.is_channeling_spell() ) {
            who.add_effect( effect_magic_channeling, calendar::INDEFINITELY_LONG_DURATION );
        }
    }
}

std::string spellcasting_activity_actor::get_progress_message( const player_activity & ) const
{
    return spell_selected->name.translated();
}

void spellcasting_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "initial_moves", initial_moves );
    jsout.member( "spell_selected", spell_selected );
    jsout.member( "fake_spell_level", fake_spell_level );
    jsout.member( "always_succeeds", always_succeeds );
    jsout.member( "mana_cost_override", mana_cost_override );
    jsout.member( "spell_target", spell_target );
    jsout.member( "spell_item_casting", spell_item_casting );
    jsout.member( "casting_item_required", casting_item_required );
    jsout.member( "prompt", prompt );
    jsout.member( "owned_choice", owned_choice );
    jsout.member( "owned_target", owned_target );
    jsout.end_object();
}

std::unique_ptr<activity_actor> spellcasting_activity_actor::deserialize( JsonValue &jsin )
{
    spellcasting_activity_actor actor;
    JsonObject data = jsin.get_object();

    data.read( "initial_moves", actor.initial_moves );
    data.read( "spell_selected", actor.spell_selected );
    data.read( "fake_spell_level", actor.fake_spell_level );
    data.read( "always_succeeds", actor.always_succeeds );
    data.read( "mana_cost_override", actor.mana_cost_override );
    data.read( "spell_target", actor.spell_target );
    data.read( "spell_item_casting", actor.spell_item_casting );
    actor.casting_item_required = static_cast<bool>( actor.spell_item_casting );
    data.read( "casting_item_required", actor.casting_item_required );
    data.read( "prompt", actor.prompt );
    data.read( "owned_choice", actor.owned_choice );
    data.read( "owned_target", actor.owned_target );

    return actor.clone();
}

