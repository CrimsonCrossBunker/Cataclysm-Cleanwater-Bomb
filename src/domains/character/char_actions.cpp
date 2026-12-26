#include "domains/character/character_actions.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_study_loot.h"
#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/help.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/world/choice_session.h"
#include "domains/systems/magic.h"
#include "domains/map/map_query_ops.h"
#include "domains/character/martialarts.h"
#include "domains/movement/move_mode.h"
#include "sim/world/world_session_hooks.h"
#include "domains/character/mutation.h"
#include "domains/systems/output_text.h"
#include "activities/player_activity.h"
#include "domains/combat/ranged.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/systems/messages.h"

static const itype_id itype_guidebook( "guidebook" );
static const itype_id itype_mut_longpull( "mut_longpull" );

static const json_character_flag json_flag_CANNOT_READ_SPELLBOOKS( "CANNOT_READ_SPELLBOOKS" );

static const move_mode_id move_mode_crouch( "crouch" );
static const move_mode_id move_mode_prone( "prone" );
static const move_mode_id move_mode_run( "run" );
static const move_mode_id move_mode_walk( "walk" );

static const trait_id trait_PROF_DICEMASTER( "PROF_DICEMASTER" );

static constexpr std::string_view k_mutation_chars =
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ\"#&()*+./:;@[\\]^_{|}";

namespace ccb::domains::character
{

namespace
{

struct study_participants {
    std::map<Character *, std::string> learners;
    std::map<Character *, std::string> fun_learners;
    std::map<Character *, std::string> nonlearners;
};

study_participants gather_study_participants( Character &actor, const item &book,
        const Character *reader, const islot_book &book_slot, const std::string &skill_name )
{
    study_participants participants;
    for( Character *elem : ccb::domains::character::get_crafting_helpers( actor ) ) {
        const book_mastery mastery = ccb::domains::character::get_book_mastery( *elem, book );
        const bool morale_req = ccb::domains::character::fun_to_read( *elem, book ) ||
                                ccb::domains::character::has_morale_to_read( *elem );

        if( elem->is_deaf() && elem != reader ) {
            participants.nonlearners.insert( { elem, _( " (deaf)" ) } );
        } else if( mastery == book_mastery::MASTERED &&
                   ccb::domains::character::fun_to_read( *elem, book ) ) {
            participants.fun_learners.insert( { elem, elem == reader ? _( " (reading aloud to you)" ) : "" } );
        } else if( mastery == book_mastery::LEARNING && morale_req ) {
            participants.learners.insert( { elem, elem == reader ? _( " (reading aloud to you)" ) : "" } );
        } else {
            std::string reason = _( " (uninterested)" );
            if( !morale_req ) {
                reason = _( " (too sad)" );
            } else if( mastery == book_mastery::CANT_UNDERSTAND ) {
                reason = string_format( _( " (needs %d %s)" ), book_slot.req, skill_name );
            } else if( mastery == book_mastery::MASTERED ) {
                reason = string_format( _( " (already has %d %s)" ), book_slot.level, skill_name );
            }
            participants.nonlearners.insert( { elem, reason } );
        }
    }
    return participants;
}

bool prompt_book_reading_choice( Character &actor, const item &book, const islot_book &book_slot,
                                 const skill_id &skill, const std::string &skill_name,
                                 const study_participants &participants,
                                 bool &continuous, int &learner_id )
{
    const std::string title = !skill ? string_format( _( "Reading %s" ), book.type_name() ) :
                              //~ %1$s: book name, %2$s: skill name, %3$d and %4$d: skill levels
                              string_format( _( "Reading %1$s (can train %2$s from %3$d to %4$d)" ), book.type_name(),
                                      skill_name, book_slot.req, book_slot.level );
    const int lvl = actor.get_knowledge_level( skill );
    std::vector<ccb::protocol::ChoiceOption> options;
    std::vector<int> retvals;
    auto push_opt = [&]( int retval, std::string id, std::string label, bool enabled ) {
        options.push_back( { std::move( id ), std::move( label ), enabled } );
        retvals.push_back( retval );
    };
    push_opt( 0, "read_once", _( "Read once" ), true );
    push_opt(
        2 + actor.getID().get_value(),
        "read_self_level",
        string_format( _( "Read until you gain a level | current level: %d" ), lvl ),
        lvl < book_slot.level );
    auto length = []( const std::pair<Character *, std::string> &elem ) {
        return utf8_width( elem.first->disp_name() ) + utf8_width( elem.second );
    };
    auto max_length = [&length]( const std::map<Character *, std::string> &m ) {
        auto max_ele = std::max_element( m.begin(),
                                         m.end(), [&length]( const std::pair<Character *, std::string> &left,
        const std::pair<Character *, std::string> &right ) {
            return length( left ) < length( right );
        } );
        return max_ele == m.end() ? 0 : length( *max_ele );
    };
    auto get_text = [&]( const std::map<Character *, std::string> &m,
                         const std::pair<Character *, std::string> &elem
    ) {
        const int elvl = elem.first->get_knowledge_level( skill );
        const std::string lvl_text = skill ? string_format( _( " | current level: %d" ), elvl ) : "";
        const std::string name_text = elem.first->disp_name() + elem.second;
        return string_format( "%s%s", left_justify( name_text, max_length( m ) ), lvl_text );
    };
    auto add_header = [&]( const std::string & str ) {
        push_opt( -1, "", str, false );
    };
    if( !participants.learners.empty() ) {
        add_header( _( "Read until this character gains a level:" ) );
        for( const std::pair<Character *const, std::string> &elem : participants.learners ) {
            push_opt(
                2 + elem.first->getID().get_value(),
                std::to_string( elem.first->getID().get_value() ),
                get_text( participants.learners, elem ),
                true );
        }
    }
    if( !participants.fun_learners.empty() ) {
        add_header( _( "Reading for fun:" ) );
        for( const std::pair<Character *const, std::string> &elem : participants.fun_learners ) {
            push_opt( -1, "", get_text( participants.fun_learners, elem ), false );
        }
    }
    if( !participants.nonlearners.empty() ) {
        add_header( _( "Not participating:" ) );
        for( const std::pair<Character *const, std::string> &elem : participants.nonlearners ) {
            push_opt( -1, "", get_text( participants.nonlearners, elem ), false );
        }
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                actor.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "character::read_book", title, std::move( options ) ) );
    int choice = -1;
    if( ans != nullptr && !ans->cancelled && ans->selected_index &&
        *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < retvals.size() ) {
        choice = retvals[*ans->selected_index];
    }
    if( choice < 0 ) {
        if( ans != nullptr ) {
            actor.add_msg_if_player( m_info, _( "Never mind." ) );
        }
        return false;
    }
    if( choice >= 2 ) {
        continuous = true;
        learner_id = choice - 2;
    }
    return true;
}

bool prompt_martial_arts_reading_choice( Character &actor, const item &book, bool &continuous )
{
    if( actor.progression().martial_arts_data->has_martialart( martial_art_learned_from(
                *book.type ) ) ) {
        actor.add_msg_if_player( m_info, _( "You already know all this book has to teach." ) );
        return false;
    }

    const std::string title = string_format( _( "Train %s from manual:" ),
                              martial_art_learned_from( *book.type )->name );
    const std::vector<ccb::protocol::ChoiceOption> options = {
        { "train_once", _( "Train once" ), true },
        { "train_until_tired", _( "Train until tired or success" ), true }
    };
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                actor.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "character::read_martial_arts", title, options ) );
    if( ans == nullptr || ans->cancelled ||
        ( ans->selected_id != "train_once" && ans->selected_id != "train_until_tired" ) ) {
        if( ans != nullptr ) {
            actor.add_msg_if_player( m_info, _( "Never mind." ) );
        }
        return false;
    }
    continuous = ans->selected_id == "train_until_tired";
    return true;
}

void report_book_reading_messages( Character &actor, const item &book, const Character *reader,
                                   const islot_book &book_slot,
                                   const std::vector<std::string> &fail_messages,
                                   const study_participants &participants )
{
    actor.add_msg_if_player( m_info, _( "Now reading %s, %s to stop early." ),
                             book.type_name(), press_x( ACTION_PAUSE ) );

    // Print some informational messages
    if( reader != &actor ) {
        actor.add_msg_if_player( m_info, fail_messages[0] );
        actor.add_msg_if_player( m_info, _( "%s reads aloud…" ), reader->disp_name() );
    } else if( !participants.learners.empty() || !participants.fun_learners.empty() ) {
        actor.add_msg_if_player( m_info, _( "You read aloud…" ) );
    }

    if( participants.learners.size() == 1 ) {
        actor.add_msg_if_player( m_info, _( "%s studies with you." ),
                                 participants.learners.begin()->first->disp_name() );
    } else if( !participants.learners.empty() ) {
        const std::string them = enumerate_as_string( participants.learners.begin(),
        participants.learners.end(), [&]( const std::pair<Character *, std::string> &elem ) {
            return elem.first->disp_name();
        } );
        actor.add_msg_if_player( m_info, _( "%s study with you." ), them );
    }

    // Don't include the reader as it would be too redundant.
    std::set<std::string> readers;
    for( const std::pair<Character *const, std::string> &elem : participants.fun_learners ) {
        if( elem.first != reader ) {
            readers.insert( elem.first->disp_name() );
        }
    }

    if( readers.size() == 1 ) {
        actor.add_msg_if_player( m_info, _( "%s reads with you for fun." ), readers.begin()->c_str() );
    } else if( !readers.empty() ) {
        const std::string them = enumerate_as_string( readers );
        actor.add_msg_if_player( m_info, _( "%s read with you for fun." ), them );
    }

    const bool ignore_light = book.has_flag( flag_CAN_USE_IN_DARK );
    if( std::min( actor.fine_detail_vision_mod( tripoint_bub_ms::invalid, ignore_light ),
                  reader->fine_detail_vision_mod( tripoint_bub_ms::invalid, ignore_light ) ) > 1.0 ) {
        actor.add_msg_if_player( m_warning,
                                 _( "It's difficult for %s to see fine details right now.  Reading will take longer than usual." ),
                                 reader->disp_name() );
    }

    const int intelligence = actor.get_int();
    const bool complex_penalty = book_slot.intel > std::min( intelligence, reader->get_int() ) &&
                                 !reader->has_trait( trait_PROF_DICEMASTER );
    const Character *complex_player = reader->get_int() < intelligence ? reader : &actor;
    if( complex_penalty ) {
        actor.add_msg_if_player( m_warning,
                                 _( "This book is too complex for %s to easily understand.  It will take longer to read." ),
                                 complex_player->disp_name() );
    }
}

} // namespace

bool read_book( Character &actor, item_location &book )
{
    return read_book( actor, book, item_location{} );
}

bool read_book( Character &actor, item_location &book, item_location ereader )
{
    if( !book ) {
        actor.add_msg_if_player( m_info, _( "Never mind." ) );
        return false;
    }

    std::vector<std::string> fail_messages;
    const Character *reader = ccb::domains::character::get_book_reader( actor, *book, fail_messages );
    if( reader == nullptr ) {
        // We can't read, and neither can our followers
        for( const std::string &reason : fail_messages ) {
            actor.add_msg_if_player( m_bad, reason );
        }
        return false;
    }

    // spells are handled in a different place
    // src/iuse_actor.cpp -> learn_spell_actor::use
    if( book->get_use( "learn_spell" ) ) {
        if( actor.has_flag( json_flag_CANNOT_READ_SPELLBOOKS ) ) {
            return false;
        }

        book->get_use( "learn_spell" )->call( &actor, *book, actor.pos_bub() );
        return true;
    }
    bool continuous = false;
    const time_duration time_taken = ccb::domains::character::time_to_read( actor,  *book, *reader );
    add_msg_debug( debugmode::DF_ACT_READ, "Character::read time_taken = %s",
                   to_string_writable( time_taken ) );

    const bool is_local_avatar = actor.world() != nullptr &&
                                 actor.world()->primary_avatar() == &actor;

    // If the player hasn't read this book before, skim it to get an idea of what's in it.
    if( !actor.has_identified( book->typeId() ) ) {
        if( reader != &actor ) {
            actor.add_msg_if_player( m_info, fail_messages[0] );
            actor.add_msg_if_player( m_info, _( "%s reads aloud…" ), reader->disp_name() );
        }

        if( !( is_local_avatar && actor.world()->mp_hooks() != nullptr &&
               actor.world()->mp_hooks()->client_start_read( *actor.world(), book, ereader, false, -1 ) ) ) {
            actor.assign_activity( read_activity_actor( time_taken, book, ereader, false ) );
        }
        return true;
    }

    if( book->typeId() == itype_guidebook ) {
        if( is_local_avatar && actor.world()->mp_hooks() != nullptr &&
            actor.world()->mp_hooks()->client_start_read( *actor.world(), book, ereader, false, -1 ) ) {
            return true;
        }
        // special guidebook effect: print a misc. hint when read
        if( reader != &actor ) {
            actor.add_msg_if_player( m_info, fail_messages[0] );
            reader->say_line( get_hint() );
        } else {
            actor.add_msg_if_player( m_info, get_hint() );
        }
        if( actor.world() != nullptr && actor.world()->events() != nullptr ) {
            actor.world()->events()->send<event_type::reads_book>( actor.getID(), book->typeId() );
        }
        actor.mod_moves( -100 );
        return false;
    }

    const cata::value_ptr<islot_book> &type = book->type->book;
    const skill_id &skill = type->skill;
    const std::string skill_name = skill ? skill.obj().name() : "";

    const study_participants participants = gather_study_participants(
            actor, *book, reader, *type, skill_name );

    int learner_id = -1;
    const bool is_martialarts = book->type->use_methods.count( "MA_MANUAL" );

    // only show the menu if there's useful information or multiple options
    if( ( skill || !participants.nonlearners.empty() || !participants.fun_learners.empty() ) &&
        !is_martialarts ) {
        if( !prompt_book_reading_choice( actor, *book, *type, skill, skill_name, participants,
                                         continuous, learner_id ) ) {
            return false;
        }
    }

    if( is_martialarts && !prompt_martial_arts_reading_choice( actor, *book, continuous ) ) {
        return false;
    }

    report_book_reading_messages( actor, *book, reader, *type, fail_messages, participants );

    // push an identifier of martial art book to the action handling
    if( is_martialarts &&
        actor.get_stamina() < actor.get_stamina_max() / 10 ) {
        actor.add_msg_if_player( m_info, _( "You are too exhausted to train martial arts." ) );
        return false;
    }

    if( !( is_local_avatar && actor.world()->mp_hooks() != nullptr &&
           actor.world()->mp_hooks()->client_start_read(
               *actor.world(), book, ereader, continuous, learner_id ) ) ) {
        actor.assign_activity( read_activity_actor( time_taken, book, ereader, continuous, learner_id ) );
    }

    return true;
}

void longpull_interactive( Character &actor, const std::string &name )
{
    if( actor.world() == nullptr || actor.world()->primary_avatar() != &actor ) {
        const std::optional<tripoint_abs_ms> &last_target = actor.mind().last_target_pos;
        if( last_target ) {
            const map &here = actor.active_map();
            actor.longpull( name, ccb::domains::maps::get_bub( here, *last_target ) );
        }
        return;
    }
    item wtmp( itype_mut_longpull );
    ccb::sim::session::temp_exit_fullscreen();
    target_handler::trajectory traj = target_handler::mode_throw( actor, wtmp );
    ccb::sim::session::reenter_fullscreen();
    if( traj.empty() ) {
        return; // cancel
    }

    actor.longpull( name, traj.back() );
}

bool is_walk_mode_desired( const Character &actor )
{
    return ccb::domains::character::get_desired_move_mode( actor )->type() == move_mode_type::WALKING;
}

void set_walk_mode_desired( Character &actor )
{
    if( !is_walk_mode_desired( actor ) ) {
        ccb::domains::character::set_desired_movement_mode( actor,  move_mode_walk );
    }
}

bool is_run_mode_desired( const Character &actor )
{
    return ccb::domains::character::get_desired_move_mode( actor )->type() == move_mode_type::RUNNING;
}

void toggle_run_mode_desired( Character &actor )
{
    if( is_run_mode_desired( actor ) ) {
        ccb::domains::character::set_desired_movement_mode( actor,  move_mode_walk );
    } else {
        ccb::domains::character::set_desired_movement_mode( actor,  move_mode_run );
    }
}

bool is_crouch_mode_desired( const Character &actor )
{
    return ccb::domains::character::get_desired_move_mode( actor )->type() == move_mode_type::CROUCHING;
}

void toggle_crouch_mode_desired( Character &actor )
{
    if( actor.is_crouching() ) {
        ccb::domains::character::set_desired_movement_mode( actor,  move_mode_walk );
    } else {
        ccb::domains::character::set_desired_movement_mode( actor,  move_mode_crouch );
    }
}

bool is_prone_mode_desired( const Character &actor )
{
    return ccb::domains::character::get_desired_move_mode( actor )->type() == move_mode_type::PRONE;
}

void toggle_prone_mode_desired( Character &actor )
{
    if( actor.is_prone() ) {
        ccb::domains::character::set_desired_movement_mode( actor,  move_mode_walk );
    } else {
        ccb::domains::character::set_desired_movement_mode( actor,  move_mode_prone );
    }
}

void cycle_desired_move_mode( Character &actor )
{
    move_mode_id next = ccb::domains::character::get_desired_move_mode( actor )->cycle();
    while( next != ccb::domains::character::get_desired_move_mode( actor ) ) {
        if( ccb::domains::character::can_switch_to( actor,  next ) ) {
            ccb::domains::character::set_desired_movement_mode( actor,  next );
            return;
        }
        next = next->cycle();
    }
}

void cycle_desired_move_mode_reverse( Character &actor )
{
    move_mode_id prev = ccb::domains::character::get_desired_move_mode( actor )->cycle_reverse();
    while( prev != ccb::domains::character::get_desired_move_mode( actor ) ) {
        if( ccb::domains::character::can_switch_to( actor,  prev ) ) {
            ccb::domains::character::set_desired_movement_mode( actor,  prev );
            return;
        }
        prev = prev->cycle_reverse();
    }
}

void reassign_bionic_invlet( Character &actor, bionic &target, const int new_invlet )
{
    if( new_invlet == ' ' ) {
        target.invlet = ' ';
        return;
    }
    bionic *other = ccb::domains::character::bionic_by_invlet( actor,  new_invlet );
    if( other != nullptr ) {
        std::swap( target.invlet, other->invlet );
    } else {
        target.invlet = new_invlet;
    }
}

void assign_missing_mutation_invlets( Character &actor )
{
    for( std::pair<const trait_id, Character::trait_data> &mut : actor.body_state().cached_mutations ) {
        if( mut.second.corrupted > 0 || !mut.first->player_display || !mut.first->activated ) {
            continue;
        }
        if( mut.second.key == ' ' ) {
            for( const char letter : k_mutation_chars ) {
                if( ccb::domains::character::trait_by_invlet( actor,  letter ).is_null() ) {
                    mut.second.key = letter;
                    break;
                }
            }
        }
    }
}

void reassign_mutation_invlet( Character &actor, const trait_id &mut_id, const char new_invlet )
{
    if( new_invlet == ' ' ) {
        actor.body_state().cached_mutations[mut_id].key = ' ';
        return;
    }
    const trait_id other_mut_id = ccb::domains::character::trait_by_invlet( actor,  new_invlet );
    if( !other_mut_id.is_null() ) {
        std::swap( actor.body_state().cached_mutations[mut_id].key,
                   actor.body_state().cached_mutations[other_mut_id].key );
    } else {
        actor.body_state().cached_mutations[mut_id].key = new_invlet;
    }
}

bool can_activate_mutation_manually( const Character &actor, const trait_id &mut_id,
                                     const bool check_stamina )
{
    const mutation_branch &mut_data = mut_id.obj();
    return ( !mut_data.hunger || actor.get_kcal_percent() >= 0.8f ) &&
           ( !mut_data.thirst || actor.get_thirst() <= 400 ) &&
           ( !mut_data.sleepiness || actor.get_sleepiness() <= 400 ) &&
           ( !mut_data.mana || actor.progression().magic->available_mana() >= mut_data.cost ) &&
           ( !check_stamina || !mut_data.stamina || actor.get_stamina() >= mut_data.cost );
}

bool toggle_mutation_power( Character &actor, const trait_id &mut_id )
{
    const mutation_branch &mut_data = mut_id.obj();
    if( !mut_data.activated ) {
        return false;
    }
    if( actor.body_state().cached_mutations[mut_id].powered ) {
        actor.add_msg_if_player( m_neutral, _( "You stop using your %s." ),
                                 actor.mutation_name( mut_data.id ) );
        actor.deactivate_mutation( mut_id );
        return true;
    }
    if( !can_activate_mutation_manually( actor, mut_id, true ) ) {
        return false;
    }
    actor.add_msg_if_player( m_neutral,
                             string_format( mut_data.activation_msg.translated(),
                                            actor.mutation_name( mut_data.id ) ) );
    actor.activate_mutation( mut_id );
    return true;
}

void toggle_mutation_sprite( Character &actor, const trait_id &mut_id )
{
    actor.body_state().cached_mutations[mut_id].show_sprite =
        !actor.body_state().cached_mutations[mut_id].show_sprite;
}

} // namespace ccb::domains::character
