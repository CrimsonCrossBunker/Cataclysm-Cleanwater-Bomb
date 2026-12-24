#include "activities/activity_actor.h"
#include "activities/activity_type.h"
#include "domains/systems/clone_ptr.h"
#include "domains/creatures/mounted_charge.h"
#include "activities/tool_activity_target.h"
#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_study_loot.h"
#include "activities/actor_defs_zone_multi.h"
#include "activities/activity_helpers.h"
#include "activities/activity_liquid_handling.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/butchery_requirements.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/clzones.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "sim/map/map_world_access.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/crafting/shearing.h"
#include "domains/character/skill.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/wound.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"

static const activity_id ACT_MULTIPLE_STUDY( "ACT_MULTIPLE_STUDY" );
static const faction_id faction_your_followers( "your_followers" );
static const json_character_flag json_flag_READ_IN_DARKNESS( "READ_IN_DARKNESS" );
static const morale_type morale_book( "morale_book" );

static bool is_valid_book( const item_location &book )
{
    // If book is invalid, perhaps we lost it during the activity
    // If book is valid but not a book, it's probably due to a bug where
    // `item_location` points to the wrong item after a save/load cycle.
    // In both cases cancel activity to avoid segfault.
    return book && book->is_book();
}

bool read_activity_actor::cancel_if_invalid( player_activity &act, Character &who )
{
    if( !operator_id.is_valid() ) {
        // Existing saves bind to their owning character on first use.
        operator_id = who.getID();
    }
    const map &here = target_map( who );
    const auto accessible = [&]( const item_location & source ) {
        return source && !activity_helpers::activity_item_reserved_for_other( *source, who ) &&
               ( source.carrier() ? source.carrier() == &who :
                 rl_dist( source.pos_bub( here ), who.pos_bub() ) <= 1 );
    };
    if( operator_id != who.getID() || !is_valid_book( book ) || !accessible( book ) ||
        ( using_ereader && !accessible( ereader ) ) ) {
        who.add_msg_player_or_npc(
            _( "You no longer have the book!" ),
            _( "<npcname> no longer has the book!" ) );
        act.set_to_null();
        return true;
    }
    return false;
}

static bool handle_study_zone_resume( player_activity &act, Character &who )
{
    if( who.mind().backlog.empty() || who.mind().backlog.front().id() != ACT_MULTIPLE_STUDY ) {
        return false;
    }
    // Set auto_resume so the backlog will automatically restart
    who.mind().backlog.front().auto_resume = true;
    // Set activity to null so the backlog will restart the multi-activity
    act.set_to_null();
    return true;
}

void read_activity_actor::start( player_activity &act, Character &who )
{
    using_ereader = !!ereader;
    if( cancel_if_invalid( act, who ) ) {
        return;
    }

    bktype = book->type->use_methods.count( "MA_MANUAL" ) ?
             book_type::martial_art : book_type::normal;

    // push copy of book for focus calculation
    // avatar::update_mental_focus and avatar::calc_focus_equilibrium
    act.targets.push_back( book );

    add_msg_debug( debugmode::DF_ACT_READ, "reading time = %s",
                   to_string_writable( time_duration::from_moves( moves_total ) ) );

    act.moves_total = moves_total;
    act.moves_left = moves_total;

    // Keep no references to activity state after tool-use callbacks.
    if( using_ereader ) {
        ccb::domains::items::consume_tool_uses( *( ereader ),  1, target_map( who ), who.pos_bub(), &who );
    }
}

void read_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( cancel_if_invalid( act, who ) ) {
        return;
    }

    if( !bktype.has_value() ) {
        bktype = book->type->use_methods.count( "MA_MANUAL" ) ?
                 book_type::martial_art : book_type::normal;
    }

    if( who.fine_detail_vision_mod() > 4 && !who.has_flag( json_flag_READ_IN_DARKNESS ) &&
        !book->has_flag( flag_CAN_USE_IN_DARK ) ) {
        // It got too dark during the process of reading, bail out.
        act.set_to_null();
        who.add_msg_if_player( m_bad, _( "It's too dark to read!" ) );
        return;
    }

    if( bktype.value() == book_type::martial_art && ccb::sim::random::chance( who.world(),  3 ) ) {
        ccb::domains::character::burn_energy_all( who,  -1 );
    }

    // do not spam the message log
    if( calendar::once_every( who.world(), 5_minutes ) ) {
        add_msg_debug( debugmode::DF_ACT_READ, "%s reading time = %s",
                       who.identity().name, to_string_writable( time_duration::from_moves( act.moves_left ) ) );
    }

    if( using_ereader && !ereader ) {
        who.add_msg_player_or_npc(
            _( "You no longer have the e-book!" ),
            _( "<npcname> no longer has the e-book!" ) );
        who.cancel_activity();
        return;
    }

    if( using_ereader && !ccb::domains::items::ammo_sufficient( *( ereader ),  &who ) ) {
        add_msg_if_player_sees(
            who,
            _( "%1$s %2$s ran out of batteries." ),
            who.disp_name( true, true ),
            item::nname( ereader->typeId() ) );
        who.cancel_activity();
        return;
    }

    if( using_ereader && calendar::once_every( who.world(), 5_minutes ) ) {
        /** Expected battery life while reading with common ereaders:
                integrated_ar       - implant                                         = potentially infinite
                ar_glasses_advanced - max 300 charges from disposable light battery   = 25 hours of reading
                eink_tablet_pc      - max 300 charges from disposable light battery   = 25 hours of reading
                laptop              - max 1200 charges from disposable medium battery = 100 hours of reading
                smart_phone         - 120 UPS charges                                 = 10 hours of reading
        */
        ccb::domains::items::consume_tool_uses( *( ereader ),  1, target_map( who ), who.pos_bub(), &who );
    }
}

void read_activity_actor::read_book( Character &learner,
                                     const cata::value_ptr<islot_book> &islotbook,
                                     SkillLevel &skill_level, double penalty )
{
    const int originalSkillLevel = skill_level.knowledgeLevel();

    // Calculate experience gained
    /** @EFFECT_INT increases reading comprehension */
    // Enhanced Memory Banks modestly boosts experience
    int min_ex = std::max( 1, to_minutes<int>( islotbook->time ) / 10 + learner.get_int() / 4 );
    int max_ex = to_minutes<int>( islotbook->time ) / 5 + learner.get_int() / 2 - originalSkillLevel;

    min_ex = learner.enchantment_cache->modify_value( enchant_vals::mod::READING_EXP, min_ex );

    min_ex = std::lround( ccb::domains::character::adjust_for_focus( learner,  min_ex ) );
    max_ex = std::lround( ccb::domains::character::adjust_for_focus( learner,  max_ex ) );

    max_ex = clamp( max_ex, 2, 10 );
    max_ex = std::max( min_ex, max_ex );

    min_ex *= ( originalSkillLevel + 1 ) * penalty;
    min_ex = std::max( min_ex, 1 );

    max_ex *= ( originalSkillLevel + 1 ) * penalty;
    max_ex = std::max( min_ex, max_ex );

    add_msg_debug( debugmode::DF_ACT_READ, "%s read exp: min_ex %d; max_ex %d",
                   learner.disp_name(), min_ex, max_ex );
    skill_level.readBook( min_ex, max_ex, calendar::now( learner.world() ), islotbook->level );
}

namespace
{

template<typename CheckFn>
bool apply_learner_book_skill_and_proficiencies(
    Character &you, Character &learner, const character_action_guard &learner_lifetime,
    item_location &book, const cata::value_ptr<islot_book> &islotbook, const skill_id &skill,
    double penalty, int learner_id, bool &continuous, std::vector<std::string> &little_learned,
    std::vector<std::string> &cant_learn, const CheckFn &activity_current )
{
    if( skill &&
        learner.get_knowledge_level( skill ) < islotbook->level &&
        learner.get_skill_level_object( skill ).can_train() ) {

        SkillLevel &skill_level = learner.get_skill_level_object( skill );
        std::string skill_name = skill.obj().name();
        const int originalSkillLevel = skill_level.knowledgeLevel();

        read_activity_actor::read_book( learner, islotbook, skill_level, penalty );
        const int newSkillLevel = skill_level.knowledgeLevel();

        // levels up the skill
        if( newSkillLevel != originalSkillLevel ) {
            if( you.world() != nullptr && you.world()->events() != nullptr ) {
                you.world()->events()->send<event_type::gains_skill_level>(
                    learner.getID(), skill, skill_level.knowledgeLevel() );
            }
            if( !activity_current() ) {
                return true;
            }
            if( !learner_lifetime ) {
                return false;
            }

            if( &learner == &you ) {
                you.add_msg_if_player( m_good, _( "Your theoretical knowledge of %s increases to level %d." ),
                                       skill.obj().name(), originalSkillLevel + 1 );
            } else {
                you.add_msg_if_player( m_good, _( "%s increases their %s knowledge." ), learner.disp_name(),
                                       skill.obj().name() );
            }

            if( learner.getID().get_value() == learner_id ) {
                continuous = false;
            }

        } else {
            if( &learner == &you ) {
                you.add_msg_if_player( m_info, _( "You learn a little about %s!  (%d%%)" ), skill_name,
                                       skill_level.knowledgeExperience() );
            } else {
                little_learned.push_back( learner.disp_name() );
            }
        }

        const SkillLevel &current_skill_level = learner.get_skill_level_object( skill );
        if( current_skill_level == islotbook->level || !current_skill_level.can_train() ||
            ccb::domains::character::schizo_symptoms( learner, 25 ) ) {
            if( &learner == &you ) {
                you.add_msg_if_player( m_info, _( "You can no longer learn from %s." ), book->type_name() );
            } else {
                cant_learn.push_back( learner.disp_name() );
            }
        }
    }

    for( const book_proficiency_bonus &bonus : islotbook->proficiencies ) {
        const time_duration cap_time = bonus.id->time_to_learn() * bonus.cap;
        const time_duration practiced = ccb::domains::character::get_proficiency_practiced_time( learner,
                                        bonus.id );
        if( practiced >= cap_time ) {
            if( &learner == &you && !learner.has_proficiency( bonus.id ) ) {
                you.add_msg_if_player( m_info,
                                       _( "You have learned all you can from books; further improvement requires hands-on practice." ) );
            }
            continue;
        }
        learner.practice_proficiency( bonus.id,
                                      std::min( islotbook->time * bonus.time_factor * penalty,
                                                cap_time - practiced ) );
        if( !activity_current() ) {
            return true;
        }
        if( !learner_lifetime ) {
            break;
        }
    }
    return false;
}

} // namespace

bool read_activity_actor::player_read( Character &you )
{
    if( !you.has_identified( book->typeId() ) ) {
        you.identify( *book );
        return true;
    }

    std::vector<std::string> fail_messages;
    const Character *reader = ccb::domains::character::get_book_reader( you,  *book, fail_messages );
    if( reader == nullptr ) {
        // We can't read, and neither can our followers
        for( const std::string &reason : fail_messages ) {
            you.add_msg_if_player( m_bad, reason );
        }
        return true;
    }

    const cata::value_ptr<islot_book> &islotbook = book->type->book;
    const skill_id &skill = islotbook->skill;

    std::vector<std::string> little_learned;
    std::vector<std::string> cant_learn;

    const character_action_guard owner_lifetime( you );
    const character_action_guard reader_lifetime( *const_cast<Character *>( reader ) );
    const auto activity_current = [&]() {
        return owner_lifetime && reader_lifetime && you.mind().activity.actor.get() == this &&
               is_valid_book( book );
    };
    std::vector<character_action_guard> learners;
    for( Character *learner : ccb::domains::character::get_crafting_helpers( you ) ) {
        const book_mastery mastery = ccb::domains::character::get_book_mastery( *( learner ),  *book );
        const bool morale_req = ccb::domains::character::fun_to_read( *( learner ),  *book ) ||
                                ccb::domains::character::has_morale_to_read( *( learner ) );

        if( learner->is_deaf() && learner != reader ) {
            continue;
        }

        if( // fun readers
            ( mastery == book_mastery::MASTERED &&
              ccb::domains::character::fun_to_read( *( learner ),  *book ) )
            // reading for experience
            || ( mastery == book_mastery::LEARNING && morale_req )
        ) {
            learners.emplace_back( *learner );
        }
    }

    // caller should check if player
    // can understand the book
    learners.emplace_back( you );

    // Characters can move while learning from a book
    // Check ID of all learners to avoid
    // getting stuck in an infinite loop
    bool learner_left = true;
    for( const character_action_guard &learner_lifetime : learners ) {
        Character *learner = learner_lifetime.get();
        if( !learner ) {
            continue;
        }
        if( !activity_current() ) {
            return true;
        }

        double penalty = 1.0;

        const bool reading_for_skill =
            ccb::domains::character::get_book_mastery( *( learner ),  *book ) == book_mastery::LEARNING;

        const int book_fun = ccb::domains::character::book_fun_for( *( learner ),  *book, *learner );
        if( book_fun != 0 ) {
            // Fun bonus is no longer calculated here.
            learner->add_morale( morale_book,
                                 book_fun * 5, book_fun * 15,
                                 1_hours, 30_minutes, true,
                                 book->type );
        }

        ccb::domains::items::mark_chapter_as_read( *( book ),  *learner );
        if( reading_for_skill ) {
            if( learner != &you ) {
                const time_duration read_time = ccb::domains::character::time_to_read( you,  *book, *reader,
                                                learner );
                penalty = static_cast<double>( moves_total ) / to_moves<int>( read_time );
            }
        } else {
            continue;   // reading for fun
        }

        if( apply_learner_book_skill_and_proficiencies(
                you, *learner, learner_lifetime, book, islotbook, skill, penalty, learner_id,
                continuous, little_learned, cant_learn, activity_current ) ) {
            return true;
        }
        if( !learner_lifetime ) {
            continue;
        }

        if( learner_left && learner->getID().get_value() == learner_id ) {
            learner_left = false;
        }
    }   // end for all learners

    if( little_learned.size() == 1 ) {
        you.add_msg_if_player( m_info, _( "%s learns a little about %s!" ), little_learned.begin()->c_str(),
                               skill.obj().name() );

    } else if( !little_learned.empty() ) {
        const std::string little_learned_msg = enumerate_as_string( little_learned );
        you.add_msg_if_player( m_info, _( "%s learn a little about %s!" ), little_learned_msg,
                               skill.obj().name() );
    }

    if( !cant_learn.empty() ) {
        const std::string names = enumerate_as_string( cant_learn );
        you.add_msg_if_player( m_info, _( "%s can no longer learn from %s." ), names, book->type_name() );
    }

    // read non-skill books only once
    if( learner_left || !skill ) {
        continuous = false;
    }

    return false;
}

bool read_activity_actor::player_readma( Character &you )
{
    // Human-controlled remote characters use the same manual rules as the local player.

    if( !you.has_identified( book->typeId() ) ) {
        you.identify( *book );
        return true;
    }

    // std::map<std::string, use_function>::const_iterator
    auto mart_iter = book->type->use_methods.find( "MA_MANUAL" );
    if( mart_iter == book->type->use_methods.end() ) {
        debugmsg( "ACT_READ MARTIAL ARTS BOOK HAS NO MARTIAL ART" );
        return true;
    }

    const matype_id style_to_learn = martial_art_learned_from( *book->type );
    skill_id skill_used = style_to_learn->primary_skill;

    int difficulty = std::max( 1, style_to_learn->learn_difficulty );
    difficulty = std::max( 1, 20 + difficulty * 2 - you.get_knowledge_level( skill_used ) * 2 );
    add_msg_debug( debugmode::DF_ACT_READ, "Chance to learn one in: %d", difficulty );

    if( ccb::sim::random::chance( you.world(),  difficulty ) ) {
        // learn martial art
        mart_iter->second.call( &you, *book, you.pos_bub() );
        return true;
    } else if( continuous ) {
        switch( ccb::sim::random::range( you.world(),  1, 5 ) ) {
            case 1:
                you.add_msg_if_player( m_info,
                                       _( "You train the moves according to the book, but can't get a grasp of the style, so you start from the beginning." ) );
                break;
            case 2:
                you.add_msg_if_player( m_info,
                                       _( "This martial art is not easy to grasp.  You start training the moves from the beginning." ) );
                break;
            case 3:
                you.add_msg_if_player( m_info,
                                       _( "You decide to read the manual and train even more.  In martial arts, patience leads to mastery." ) );
                break;
            case 4: // intentionally empty
            case 5:
                you.add_msg_if_player( m_info, _( "You try again.  This training will finally pay off." ) );
                break;
        }
    } else {
        you.add_msg_if_player( m_info, _( "You train for a while." ) );
    }
    return false;
}

bool read_activity_actor::npc_read( npc &learner )
{
    map &here = target_map( learner );

    const cata::value_ptr<islot_book> &islotbook = book->type->book;
    const skill_id &skill = islotbook->skill;

    // NPCs don't need to identify the book or learn recipes yet.
    // NPCs don't read to other NPCs yet.
    const bool display_messages = learner.get_fac_id() == faction_your_followers &&
                                  learner.world() != nullptr &&
                                  learner.world()->primary_character() != nullptr &&
                                  learner.world()->primary_character()->sees( here, learner );

    const int book_fun = ccb::domains::character::book_fun_for( learner,  *book, learner );
    if( book_fun != 0 ) {
        // Fun bonus is no longer calculated here.
        learner.add_morale( morale_book, book_fun * 5, book_fun * 15, 1_hours, 30_minutes, true,
                            book->type );
    }

    ccb::domains::items::mark_chapter_as_read( *( book ),  learner );

    if( skill &&
        learner.get_knowledge_level( skill ) < islotbook->level &&
        learner.get_skill_level_object( skill ).can_train() ) {

        SkillLevel &skill_level = learner.get_skill_level_object( skill );
        std::string skill_name = skill.obj().name();
        const int originalSkillLevel = skill_level.knowledgeLevel();

        read_book( learner, islotbook, skill_level, 1.0 );

        const int newSkillLevel = skill_level.knowledgeLevel();
        if( newSkillLevel != originalSkillLevel ) {
            if( learner.world() != nullptr && learner.world()->events() != nullptr ) {
                learner.world()->events()->send<event_type::gains_skill_level>(
                    learner.getID(), skill, skill_level.knowledgeLevel() );
            }

            if( display_messages ) {
                ccb::sim::messages::push( ccb::sim::map_world( here ), m_good, _( "%s increases their %s level." ),
                                          learner.disp_name(), skill_name );
            }

            // For study zone activity, we want to continue to the next book, not restart the same one
            // So we set continuous to false, but the finish() function will handle restarting the multi-activity
            continuous = false;

        } else if( display_messages ) {
            ccb::sim::messages::push( ccb::sim::map_world( here ), m_info, _( "%s learns a little about %s!" ),
                                      learner.disp_name(), skill_name );
        }

        if( display_messages &&
            ( skill_level == islotbook->level || !skill_level.can_train() ||
              ccb::domains::character::schizo_symptoms( learner,  25 ) ) ) {
            ccb::sim::messages::push( ccb::sim::map_world( here ), m_info,
                                      _( "%s can no longer learn from %s." ),
                                      learner.disp_name(), book->type_name() );
        }

    } else if( display_messages && skill ) {
        ccb::sim::messages::push( ccb::sim::map_world( here ), m_info,
                                  _( "%s can no longer learn from %s." ),
                                  learner.disp_name(), book->type_name() );
        continuous = false;
        // read non-skill books only once
    } else if( !skill ) {
        continuous = false;
    }

    return false;
}

void read_activity_actor::finish( player_activity &act, Character &who )
{
    if( cancel_if_invalid( act, who ) ) {
        return;
    }

    const character_action_guard lifetime( who );
    const auto activity_current = [&]() {
        return lifetime && who.mind().activity.actor.get() == this;
    };
    const bool player_reader = who.world() != nullptr && who.world()->controls() != nullptr ?
                               who.world()->controls()->controlled( who ) : who.has_native_player_control();
    const bool is_mabook = book->type->use_methods.count( "MA_MANUAL" ) != 0;
    if( player_reader ) {
        if( who.world() != nullptr && who.world()->events() != nullptr ) {
            who.world()->events()->send<event_type::reads_book>( who.getID(), book->typeId() );
        }
        if( !activity_current() || cancel_if_invalid( act, who ) ) {
            return;
        }

        const bool should_null = is_mabook ? player_readma( who ) : player_read( who );

        if( !activity_current() ) {
            return;
        }
        if( should_null ) {
            act.set_to_null();
            return;
        }
        if( cancel_if_invalid( act, who ) ) {
            return;
        }
    } else { // who.is_npc()

        // npcs can't read martial arts books yet
        if( is_mabook ) {
            act.set_to_null();
            return;
        }

        if( npc_read( static_cast<npc &>( who ) ) ) {
            act.set_to_null();
            return;
        }
    }

    if( continuous ) {
        time_duration time_taken;

        // caller should check if npc can read first
        if( !player_reader ) {
            npc &n = static_cast<npc &>( who );
            time_taken = n.time_to_read( *book, n );

        } else {    // Local or remote human player

            // check if there can still be a reader before restarting
            // because npcs can move while reading for the player
            std::vector<std::string> fail_messages;
            const Character *reader = ccb::domains::character::get_book_reader( who,  *book, fail_messages );
            if( reader == nullptr ) {
                // We can't read, and neither can our followers
                for( const std::string &reason : fail_messages ) {
                    who.add_msg_if_player( m_bad, reason );
                }
                act.set_to_null();
                return;
            }

            time_taken = ccb::domains::character::time_to_read( who,  *book, *reader );
            add_msg_debug( debugmode::DF_ACT_READ, "reading time = %s",
                           to_string_writable( time_taken ) );
        }

        // For study zone activity, we want to go back to the multi-activity handler to find the next book
        // So we set activity to null to let the backlog restart ACT_MULTIPLE_STUDY
        if( handle_study_zone_resume( act, who ) ) {
            return;
        }

        // restart the activity (for non-study-zone activities that want to continue reading the same book)
        moves_total = to_moves<int>( time_taken );
        act.moves_total = to_moves<int>( time_taken );
        act.moves_left = to_moves<int>( time_taken );
        return;
    } else  {
        who.add_msg_if_player( m_info, _( "You finish reading." ) );
        // For study zone activity, we want to continue looking for more books
        // So we set activity to null to let the backlog restart the multi-activity handler
        if( handle_study_zone_resume( act, who ) ) {
            return;
        }
    }

    act.set_to_null();
}

bool read_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character & ) const
{
    const read_activity_actor &actor = static_cast<const read_activity_actor &>( other );

    // The ereader gets transformed into the _on version
    // which means the item_location of the book changes
    // this check is to prevent a segmentation fault
    if( !is_valid_book( book ) || !is_valid_book( actor.book ) ) {
        return false;
    }

    return ( !operator_id.is_valid() || !actor.operator_id.is_valid() ||
             operator_id == actor.operator_id ) && continuous == actor.continuous &&
           learner_id == actor.learner_id &&
           book->typeId() == actor.book->typeId();
}

std::string read_activity_actor::get_progress_message( const player_activity &,
        const Character &you ) const
{
    if( !is_valid_book( book ) ) {
        return std::string();
    }

    const cata::value_ptr<islot_book> &islotbook = book->type->book;
    const skill_id &skill = islotbook->skill;

    if( skill &&
        you.get_knowledge_level( skill ) < islotbook->level &&
        you.get_skill_level_object( skill ).can_train() &&
        you.has_identified( book->typeId() ) ) {
        const SkillLevel &skill_level = you.get_skill_level_object( skill );
        //~ skill_name current_skill_level  (% of next level) -> next_skill_level
        return string_format( pgettext( "reading progress", "%1$s %2$d (%4$d%%) -> %3$d" ),
                              skill.obj().name(), skill_level.knowledgeLevel(),
                              skill_level.knowledgeLevel() + 1,
                              skill_level.knowledgeExperience() );
    }

    return std::string();
}

void read_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves_total", moves_total );
    if( is_valid_book( book ) ) {
        jsout.member( "book", book );
    }
    if( ereader ) {
        jsout.member( "ereader", ereader );
    }
    jsout.member( "using_ereader", using_ereader );
    jsout.member( "continuous", continuous );
    jsout.member( "learner_id", learner_id );
    jsout.member( "operator_id", operator_id );

    jsout.end_object();
}

std::unique_ptr<activity_actor> read_activity_actor::deserialize( JsonValue &jsin )
{
    read_activity_actor actor;
    JsonObject data = jsin.get_object();

    data.read( "moves_total", actor.moves_total );
    data.read( "book", actor.book );
    data.read( "ereader", actor.ereader );
    data.read( "using_ereader", actor.using_ereader );
    data.read( "continuous", actor.continuous );
    data.read( "learner_id", actor.learner_id );
    data.read( "operator_id", actor.operator_id );

    return actor.clone();
}

std::unique_ptr<activity_actor> multi_read_activity_actor::deserialize( JsonValue &jsin )
{
    multi_read_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

std::unique_ptr<activity_actor> multi_study_activity_actor::deserialize( JsonValue &jsin )
{
    multi_study_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

