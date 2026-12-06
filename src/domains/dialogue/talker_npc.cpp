#include "domains/systems/type_id.h"
#include "sim/prompts/inventory_prompt_port.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/items/auto_pickup.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/systems/debug.h"
#include "domains/systems/cata_assert.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/game/world_ops.h"
#include "domains/npc/faction.h"
#include "domains/items/game_inventory.h"
#include "domains/dialogue/talker_npc_split_internal.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/itype.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_companion.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_opinion.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_npc.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"

class map;

static const efftype_id effect_lying_down( "lying_down" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_npc_suspend( "npc_suspend" );
static const efftype_id effect_sleep( "sleep" );
static const itype_id itype_foodperson_mask( "foodperson_mask" );
static const itype_id itype_foodperson_mask_on( "foodperson_mask_on" );
static const trait_id trait_PROF_CHURL( "PROF_CHURL" );
static const trait_id trait_PROF_FOODP( "PROF_FOODP" );

void talker_npc_const::bind_interlocutor( const character_id who, Character *const who_char )
{
    interlocutor = who;
    has_bound_interlocutor_ = true;
    interlocutor_lifetime_.reset();
    if( who_char && who_char->getID() == who ) {
        interlocutor_lifetime_.emplace( *who_char );
    }
}

character_id talker_npc_const::interlocutor_id() const
{
    Character *who = interlocutor_character();
    return who ? who->getID() : character_id();
}

Character *talker_npc_const::interlocutor_character() const
{
    if( !has_bound_interlocutor_ ) {
        // Explicit local compatibility for talkers created outside a dialogue.
        ccb::sim::WorldRuntime *const wr = me_npc != nullptr ? me_npc->world() : nullptr;
        return ( wr != nullptr && wr->primary_character() != nullptr ) ? &wr->player() : nullptr;
    }
    return interlocutor_lifetime_ ? interlocutor_lifetime_->get() : nullptr;
}

const npc_opinion &talker_npc_const::opinion() const
{
    return me_npc->opinion_of( interlocutor_id() );
}

npc_opinion *talker_npc::mutable_opinion()
{
    if( !is_valid() ) {
        return nullptr;
    }
    // Event dialogues can bind a monster, or outlive their Character interlocutor.
    // Neither owns a character opinion, and neither may inherit the avatar's.
    const character_id who = interlocutor_id();
    return who.is_valid() ? &me_npc->opinion_of( who ) : nullptr;
}

std::string talker_npc_const::distance_to_goal() const
{
    // TODO: this ignores the z-component
    int dist = rl_dist( me_npc->pos_abs_omt(), me_npc->goal );
    std::string response;
    dist *= 100;
    if( dist >= 1300 ) {
        int miles = dist / 25; // *100, e.g. quarter mile is "25"
        miles -= miles % 25; // Round to nearest quarter-mile
        int fullmiles = ( miles - miles % 100 ) / 100; // Left of the decimal point
        if( fullmiles < 0 ) {
            fullmiles = 0;
        }
        response = string_format( _( "%d.%d miles." ), fullmiles, miles );
    } else {
        response = string_format( n_gettext( "%d foot.", "%d feet.", dist ), dist );
    }
    return response;
}

bool talker_npc::will_talk_to_u( const Character &you, bool force ) const
{
    if( you.is_dead_state() ) {
        me_npc->set_attitude( NPCATT_NULL );
        return false;
    }
    if( ccb::sim::WorldRuntime *const wr = you.world();
        wr != nullptr && wr->primary_character() != nullptr && wr->player().getID() == you.getID() ) {
        if( me_npc->get_faction() ) {
            me_npc->get_faction()->known_by_u = true;
        }
        me_npc->set_known_to_u( true );
    }
    // This is necessary so that we don't bug the player over and over
    if( me_npc->get_attitude() == NPCATT_TALK ) {
        me_npc->set_attitude( NPCATT_NULL );
    } else if( !force && ( me_npc->get_attitude() == NPCATT_FLEE ||
                           me_npc-> get_attitude() == NPCATT_FLEE_TEMP ) ) {
        ccb::sim::messages::push( you.world(),  _( "%s is fleeing from you!" ), disp_name() );
        return false;
    } else if( !force && me_npc->get_attitude() == NPCATT_KILL ) {
        ccb::sim::messages::push( you.world(),  _( "%s is hostile!" ), disp_name() );
        return false;
    }
    return true;
}

std::vector<std::string> talker_npc::get_topics( bool radio_contact ) const
{
    if( !is_valid() || !interlocutor_character() ) {
        return { "TALK_DONE" };
    }
    Character *interlocutor_char = interlocutor_character();
    const character_id current_interlocutor_id = interlocutor_id();
    std::vector<std::string> add_topics;
    // For each active mission we have, let the mission know we talked to this NPC.
    if( interlocutor_char != nullptr ) {
        for( mission *&mission : interlocutor_char->get_active_missions() ) {
            if( mission_dialogue::is_live_mission( mission ) ) {
                mission->on_talk_with_npc( me_npc->getID() );
            }
        }
    }

    add_topics.push_back( me_npc->chatbin.first_topic );
    if( radio_contact ) {
        add_topics.emplace_back( me_npc->chatbin.talk_radio );
    } else if( me_npc->is_leader() ) {
        add_topics.emplace_back( me_npc->chatbin.talk_leader );
    } else if( me_npc->is_player_ally() && ( me_npc->is_walking_with() || me_npc->has_activity() ) ) {
        add_topics.emplace_back( me_npc->chatbin.talk_friend );
    } else if( me_npc->get_attitude() == NPCATT_RECOVER_GOODS ) {
        add_topics.emplace_back( me_npc->chatbin.talk_stole_item );
    }
    int most_difficult_mission = 0;
    for( mission *mission : mission_dialogue::filter_available_missions( *me_npc ) ) {
        const mission_type &type = mission->get_type();
        if( type.urgent && type.difficulty > most_difficult_mission ) {
            add_topics.emplace_back( me_npc->chatbin.talk_mission_describe_urgent );
            selected_mission_ = mission_dialogue::identify_mission( mission );
            most_difficult_mission = type.difficulty;
        }
    }
    most_difficult_mission = 0;
    bool chosen_urgent = false;
    for( mission *mission : mission_dialogue::filter_assigned_missions_for( *me_npc,
            current_interlocutor_id ) ) {
        const mission_type &type = mission->get_type();
        if( ( type.urgent && !chosen_urgent ) || ( type.difficulty > most_difficult_mission &&
                ( type.urgent || !chosen_urgent ) ) ) {
            chosen_urgent = type.urgent;
            add_topics.emplace_back( me_npc->chatbin.talk_mission_inquire );
            selected_mission_ = mission_dialogue::identify_mission( mission );
            most_difficult_mission = type.difficulty;
        }
    }

    // Needs
    if( me_npc->has_effect( effect_npc_suspend ) ) {
        add_topics.emplace_back( "TALK_REBOOT" );
    }
    if( me_npc->has_effect( effect_sleep ) || me_npc->has_effect( effect_lying_down ) ) {
        if( me_npc->has_effect( effect_narcosis ) ) {
            add_topics.emplace_back( "TALK_SEDATED" );
        } else {
            add_topics.emplace_back( me_npc->chatbin.talk_wake_up );
        }
    }

    if( add_topics.back() == "TALK_NONE" && interlocutor_char != nullptr ) {
        add_topics.back() = me_npc->pick_talk_topic( *interlocutor_char );
    }
    me_npc->mod_moves( -to_moves<int>( 1_seconds ) );

    if( interlocutor_char != nullptr && interlocutor_char->is_deaf() ) {
        if( add_topics.back() == me_npc->chatbin.talk_mug ||
            add_topics.back() == me_npc->chatbin.talk_stranger_aggressive ) {
            me_npc->make_angry();
            add_topics.emplace_back( "TALK_DEAF_ANGRY" );
        } else {
            add_topics.emplace_back( "TALK_DEAF" );
        }
    }
    if( interlocutor_char != nullptr && ccb::domains::character::is_mute( *(interlocutor_char) ) ) {
        if( add_topics.back() == me_npc->chatbin.talk_mug ||
            add_topics.back() == me_npc->chatbin.talk_stranger_aggressive ) {
            me_npc->make_angry();
            add_topics.emplace_back( "TALK_MUTE_ANGRY" );
        } else {
            add_topics.emplace_back( "TALK_MUTE" );
        }
    }
    if( interlocutor_char != nullptr && interlocutor_char->has_trait( trait_PROF_CHURL ) ) {
        if( add_topics.back() == me_npc->chatbin.talk_mug ||
            add_topics.back() == me_npc->chatbin.talk_stranger_aggressive ) {
            me_npc->make_angry();
            add_topics.emplace_back( "TALK_CHURL_ANGRY" );
        } else if( ( opinion().trust >= 0 ) && ( opinion().anger <= 0 ) &&
                   ( me_npc->get_int() >= 9 ) ) {
            add_topics.emplace_back( "TALK_CHURL_TRADE" );
        } else {
            add_topics.emplace_back( "TALK_CHURL" );
        }
    }

    if( me_npc->has_trait( trait_PROF_FOODP ) &&
        !( me_npc->is_wearing( itype_foodperson_mask_on ) ||
           me_npc->is_wearing( itype_foodperson_mask ) ) ) {
        add_topics.emplace_back( "TALK_NPC_NOFACE" );
    }
    me_npc->decide_needs();

    return add_topics;
}

void talker_npc::check_missions()
{
    me_npc->chatbin.check_missions();
}

void talker_npc::update_missions( const std::vector<mission *> &missions_assigned )
{
    if( selected_mission() == nullptr ) {
        // if possible, select a mission to talk about
        const std::vector<mission *> available = available_missions();
        if( !available.empty() ) {
            select_mission( available.front() );
        } else {
            for( mission *miss : missions_assigned ) {
                if( mission_dialogue::is_assigned_chatbin_mission_for(
                        *me_npc, interlocutor_id(), miss ) ) {
                    select_mission( miss );
                    break;
                }
            }
        }
    }
}

bool talker_npc_const::check_hostile_response( const int anger ) const
{
    return opinion().anger + anger > me_npc->hostile_anger_level( interlocutor_id() );
}

// Every OWED_VAL that the NPC owes you counts as +1 towards convincing
static constexpr int OWED_VAL = 1000;
int talker_npc_const::parse_mod( const std::string &attribute, const int factor ) const
{
    int modifier = 0;
    if( attribute == "ANGER" ) {
        modifier = opinion().anger;
    } else if( attribute == "FEAR" ) {
        modifier = opinion().fear;
    } else if( attribute == "TRUST" ) {
        modifier = opinion().trust;
    } else if( attribute == "VALUE" ) {
        modifier = opinion().value;
    } else if( attribute == "POS_FEAR" ) {
        modifier = std::max( 0, opinion().fear );
    } else if( attribute == "AGGRESSION" ) {
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        modifier = me_npc->personality.aggression;
    } else if( attribute == "ALTRUISM" ) {
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        modifier = me_npc->personality.altruism;
    } else if( attribute == "BRAVERY" ) {
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        modifier = me_npc->personality.bravery;
    } else if( attribute == "COLLECTOR" ) {
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        modifier = me_npc->personality.collector;
    } else if( attribute == "MISSIONS" ) {
        modifier = me_npc->assigned_missions_value() / OWED_VAL;
    } else if( attribute == "NPC_INTIMIDATE" ) {
        modifier = me_npc->intimidation();
    } else if( attribute.find( "npc_has_trait" ) != std::string::npos ) {
        // shim/hack, reusing the syntax from EOCs

        // Nasty string handling.
        const std::string after = "npc_has_trait: ";
        trait_id checked_trait = trait_id( attribute.substr( after.size() ) );
        modifier = me_npc->has_trait( checked_trait ) ? 1 : 0;
    }

    modifier *= factor;
    return modifier;
}

int talker_npc_const::trial_chance_mod( const std::string &trial_type ) const
{
    int chance = 0;
    if( trial_type == "lie" ) {
        chance += - ccb::domains::character::lie_skill( *(me_npc) ) + opinion().trust * 3;
    } else if( trial_type == "persuade" ) {
        chance += - static_cast<int>( ccb::domains::character::persuade_skill( *(me_npc) ) * 0.5 ) +
                  opinion().trust * 2 + opinion().value;
    } else if( trial_type == "intimidate" ) {
        chance += - me_npc->intimidation() + opinion().fear * 2 -
                  me_npc->personality.bravery * 2;
    }
    return chance;
}

void talker_npc::store_chosen_training( const skill_id &c_skill, const matype_id &c_style,
                                        const spell_id &c_spell, const proficiency_id &c_proficiency )
{
    if( c_skill == skill_id() && c_style == matype_id() &&
        c_spell == spell_id() && c_proficiency == proficiency_id() ) {
        return;
    }
    has_chosen_training_ = true;
    chosen_skill_ = skill_id();
    chosen_style_ = matype_id();
    chosen_spell_ = spell_id();
    chosen_proficiency_ = proficiency_id();
    if( c_skill != skill_id() ) {
        chosen_skill_ = c_skill;
    } else if( c_style != matype_id() ) {
        chosen_style_ = c_style;
    } else if( c_spell != spell_id() ) {
        chosen_spell_ = c_spell;
    } else if( c_proficiency != proficiency_id() ) {
        chosen_proficiency_ = c_proficiency;
    }
    if( is_valid() ) {
        ccb::sim::WorldRuntime *const wr = me_npc != nullptr ? me_npc->world() : nullptr;
        if( wr != nullptr && wr->primary_avatar() != nullptr &&
            interlocutor_character() == &wr->u() ) {
            me_npc->chatbin.store_chosen_training( c_skill, c_style, c_spell, c_proficiency );
        }
    }
}

int talker_npc_const::debt() const
{
    return opinion().owed;
}

void talker_npc::add_debt( const int cost )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->owed += cost;
    }
}

int talker_npc_const::sold() const
{
    return opinion().sold;
}

void talker_npc::add_sold( const int value )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->sold += value;
    }
}

int talker_npc_const::cash_to_favor( const int value ) const
{
    return npc_trading::cash_to_favor( *me_npc, value );
}

int talker_npc_const::value( const item &it ) const
{
    return me_npc->value( it );
}

std::string talker_npc_const::get_job_description() const
{
    return me_npc->describe_mission();
}

std::string talker_npc_const::view_personality_traits() const
{
    // Special starting char so it doesn't appear as though the NPC is talking to us
    std::string assessment = "&";
    assessment += _( "<npc_name> seems to be:" );
    bool found_personality_trait = false;
    for( const auto &trait_data_pairs : me_npc->body_state().cached_mutations ) {
        const mutation_branch &mdata = trait_data_pairs.first.obj();
        if( mdata.personality_score ) {
            found_personality_trait = true;
            assessment += "\n";
            assessment += me_npc->mutation_name( mdata.id );
            assessment += " - ";
            assessment += me_npc->mutation_desc( mdata.id );
            // Example output:
            // John Doe seems to be:
            // Coward - John Doe flinches at the thought of fighting, whether it be other people or the undead.
            // Nice - John Doe has a higher than average altruism.
            // TRAIT NAME - TRAIT DESCRIPTION
        }
    }
    // Fallback
    if( !found_personality_trait ) {
        assessment += _( "\nNormal person - <npc_name> seems to be pretty normal." );
    }
    return assessment;
}

std::string talker_npc_const::evaluation_by( const_talker const &alpha ) const
{
    if( !alpha.can_see() ) {
        return _( "&You're blind and can't make anything out." );
    }

    ///\EFFECT_PER affects whether player can size up NPCs

    ///\EFFECT_INT slightly affects whether player can size up NPCs
    int ability = alpha.per_cur() * 3 + alpha.int_cur();
    if( ability <= 10 ) {
        return _( "&You can't make anything out." );
    }

    if( is_player_ally() || ability > 100 ) {
        ability = 100;
    }

    std::string info = "&";
    int str_range = static_cast<int>( 100 / ability );
    int str_min = static_cast<int>( me_npc->get_str_base() / str_range ) * str_range;
    info += string_format( _( "Str %d - %d" ), str_min, str_min + str_range );

    if( ability >= 40 ) {
        int dex_range = static_cast<int>( 160 / ability );
        int dex_min = static_cast<int>( me_npc->get_dex_base() / dex_range ) * dex_range;
        info += string_format( _( "  Dex %d - %d" ), dex_min, dex_min + dex_range );
    }

    if( ability >= 50 ) {
        int int_range = static_cast<int>( 200 / ability );
        int int_min = static_cast<int>( me_npc->get_int_base() / int_range ) * int_range;
        info += string_format( _( "  Int %d - %d" ), int_min, int_min + int_range );
    }

    if( ability >= 60 ) {
        int per_range = static_cast<int>( 240 / ability );
        int per_min = static_cast<int>( me_npc->get_per_base() / per_range ) * per_range;
        info += string_format( _( "  Per %d - %d" ), per_min, per_min + per_range );
    }
    needs_rates rates = ccb::domains::character::calc_needs_rates( *(me_npc) );
    if( ability >= 100 - ( get_sleepiness() / 10 ) ) {
        std::string how_tired;
        if( get_sleepiness() > sleepiness_levels::EXHAUSTED ) {
            how_tired = _( "Exhausted" );
        } else if( get_sleepiness() > sleepiness_levels::DEAD_TIRED ) {
            how_tired = _( "Dead tired" );
        } else if( get_sleepiness() > sleepiness_levels::TIRED ) {
            how_tired = _( "Tired" );
        } else {
            how_tired = _( "Not tired" );
            if( ability >= 100 ) {
                time_duration sleep_at = 5_minutes * ( sleepiness_levels::TIRED -
                                                       get_sleepiness() ) / rates.sleepiness;
                how_tired += _( ".  Will need sleep in " ) + to_string_approx( me_npc->world(), sleep_at );
            }
        }
        info += "\n" + how_tired;
    }
    if( ability >= 100 ) {
        if( get_thirst() < 100 ) {
            time_duration thirst_at = 5_minutes * ( 100 - get_thirst() ) / rates.thirst;
            if( thirst_at > 1_hours ) {
                info += _( "\nWill need water in " ) + to_string_approx( me_npc->world(), thirst_at );
            }
        } else {
            info += _( "\nThirsty" );
        }
        if( get_hunger() < 100 ) {
            time_duration hunger_at = 5_minutes * ( 100 - get_hunger() ) / rates.hunger;
            if( hunger_at > 1_hours ) {
                info += _( "\nWill need food in " ) + to_string_approx( me_npc->world(), hunger_at );
            }
        } else {
            info += _( "\nHungry" );
        }
    }
    return info;

}

bool talker_npc_const::has_activity() const
{
    return !me_npc->mind().activity.is_null();
}

bool talker_npc_const::is_myclass( const npc_class_id &class_to_check ) const
{
    return me_npc->myclass == class_to_check;
}

void talker_npc::set_class( const npc_class_id &new_class )
{
    me_npc->myclass = new_class;
}

void talker_npc::say( const std::string &speech )
{
    me_npc->say( speech );
}

std::string talker_npc_const::opinion_text() const
{
    return me_npc->opinion_text( interlocutor_id() );
}

void talker_npc::add_opinion( const npc_opinion &op )
{
    if( npc_opinion *const current = mutable_opinion() ) {
        *current += op;
    }
}

bool talker_npc::enslave_mind()
{
    if( !is_valid() ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = me_npc->world();
    bool not_following = wr != nullptr &&
                         ccb::domains::game::get_follower_list( *wr ).count( me_npc->getID() ) == 0;
    me_npc->companion_mission_role_id.clear();
    if( Character *master = interlocutor_character() ) {
        talk_function::follow( *me_npc, *master );
    } else {
        talk_function::follow( *me_npc );
    }
    return not_following;
}

void talker_npc::set_first_topic( const std::string &chat_topic )
{
    me_npc->chatbin.first_topic = chat_topic;
}

bool talker_npc_const::is_safe() const
{
    return me_npc->is_safe();
}

void talker_npc::die( map *here )
{
    me_npc->die( here, nullptr );
    ccb::sim::WorldRuntime *const wr = me_npc->world();
    if( wr == nullptr || wr->overmaps() == nullptr ) {
        return;
    }
    const shared_ptr_fast<npc> guy = wr->overmaps()->find_npc( me_npc->getID() );
    if( guy && !guy->is_dead() ) {
        guy->marked_for_death = true;
    }
}

void talker_npc::set_npc_trust( const int trust )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->trust = trust;
    }
}

int talker_npc_const::get_npc_trust() const
{
    return opinion().trust;
}

void talker_npc::set_npc_fear( const int fear )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->fear = fear;
    }
}

int talker_npc_const::get_npc_fear() const
{
    return opinion().fear;
}

void talker_npc::set_npc_value( const int value )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->value = value;
    }
}

int talker_npc_const::get_npc_value() const
{
    return opinion().value;
}

void talker_npc::set_npc_anger( const int anger )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->anger = anger;
    }
}

int talker_npc_const::get_npc_anger() const
{
    return opinion().anger;
}
