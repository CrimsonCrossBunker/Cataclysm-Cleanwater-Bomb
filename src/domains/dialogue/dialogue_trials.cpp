#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "dialogue_internal.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

static const skill_id skill_speech( "speech" );
static const trait_id trait_DEBUG_MIND_CONTROL( "DEBUG_MIND_CONTROL" );

namespace ccb::internal::dialogue_split
{

bool friendly_teacher( const Character &student, const Character &teacher )
{
    const npc *teacher_npc = teacher.as_npc();
    return ( !( student.world() != nullptr &&
                student.world()->controls() != nullptr ? student.world()->controls()->controlled(
                    student ) : student.has_native_player_control() ) && ( teacher.world() != nullptr &&
                            teacher.world()->controls() != nullptr ? teacher.world()->controls()->controlled(
                                teacher ) : teacher.has_native_player_control() ) ) ||
           ( teacher_npc != nullptr && teacher_npc->is_player_ally() );
}

int total_price( const_talker const &seller, const itype_id &item_type )
{
    int price = 0;
    item tmp( item_type );

    if( tmp.count_by_charges() ) {
        tmp.charges =  seller.charges_of( item_type );
        price = ccb::domains::items::price( tmp,  true );
    } else {
        std::vector < const item * > items = seller.const_items_with( [&item_type]( const item & e ) {
            return item_type == e.type->get_id();
        } );
        for( const item *it : items ) {
            price += ccb::domains::items::price( *( it ),  true );
        }
    }
    return price;
}

int topic_category( const talk_topic &the_topic )
{
    const std::string &topic = the_topic.id;
    // TODO: ideally, this would be a property of the topic itself.
    // How this works: each category has a set of topics that belong to it, each set is checked
    // for the given topic and if a set contains, the category number is returned.
    static const std::unordered_set < std::string > topic_1 = { {
            "TALK_MISSION_START", "TALK_MISSION_DESCRIBE", "TALK_MISSION_OFFER",
            "TALK_MISSION_ACCEPTED", "TALK_MISSION_REJECTED", "TALK_MISSION_ADVICE",
            "TALK_MISSION_INQUIRE", "TALK_MISSION_SUCCESS", "TALK_MISSION_SUCCESS_LIE",
            "TALK_MISSION_FAILURE", "TALK_MISSION_REWARD", "TALK_MISSION_END",
            "TALK_MISSION_DESCRIBE_URGENT"
        }
    };
    if( topic_1.count( topic ) > 0 ) {
        return 1;
    }
    static const std::unordered_set < std::string > topic_2 = { {
            "TALK_SHARE_EQUIPMENT", "TALK_GIVE_EQUIPMENT", "TALK_DENY_EQUIPMENT"
        }
    };
    if( topic_2.count( topic ) > 0 ) {
        return 2;
    }
    static const std::unordered_set < std::string > topic_3 = { {
            "TALK_SUGGEST_FOLLOW", "TALK_AGREE_FOLLOW", "TALK_DENY_FOLLOW",
        }
    };
    if( topic_3.count( topic ) > 0 ) {
        return 3;
    }
    static const std::unordered_set < std::string > topic_4 = { {
            "TALK_COMBAT_ENGAGEMENT",
        }
    };
    if( topic_4.count( topic ) > 0 ) {
        return 4;
    }
    static const std::unordered_set < std::string > topic_5 = { {
            "TALK_COMBAT_COMMANDS",
        }
    };
    if( topic_5.count( topic ) > 0 ) {
        return 5;
    }
    static const std::unordered_set < std::string > topic_6 = { {
            "TALK_TRAIN", "TALK_TRAIN_START", "TALK_TRAIN_FORCE",
            "TALK_TRAIN_NPC_START", "TALK_TRAIN_NPC_FORCE"
        }
    };
    if( topic_6.count( topic ) > 0 ) {
        return 6;
    }
    static const std::unordered_set < std::string > topic_7 = { {
            "TALK_MISC_RULES",
        }
    };
    if( topic_7.count( topic ) > 0 ) {
        return 7;
    }
    static const std::unordered_set < std::string > topic_8 = { {
            "TALK_AIM_RULES",
        }
    };
    if( topic_8.count( topic ) > 0 ) {
        return 8;
    }
    static const std::unordered_set < std::string > topic_9 = { {
            "TALK_FRIEND", "TALK_GIVE_ITEM", "TALK_USE_ITEM",
        }
    };
    if( topic_9.count( topic ) > 0 ) {
        return 9;
    }
    static const std::unordered_set < std::string > topic_99 = { {
            "TALK_SIZE_UP", "TALK_ASSESS_PERSON", "TALK_LOOK_AT", "TALK_OPINION", "TALK_SHOUT"
        }
    };
    if( topic_99.count( topic ) > 0 ) {
        return 99;
    }
    return -1; // Not grouped with other topics
}

const talk_topic &special_talk( const std::string &action )
{
    static const std::map < std::string, talk_topic > key_map = {{
            { "LOOK_AT", talk_topic( "TALK_LOOK_AT" ) },
            { "SIZE_UP_STATS", talk_topic( "TALK_SIZE_UP" ) },
            { "ASSESS_PERSONALITY", talk_topic( "TALK_ASSESS_PERSON" ) },
            { "CHECK_OPINION", talk_topic( "TALK_OPINION" ) },
            { "YELL", talk_topic( "TALK_SHOUT" ) },
        }
    };

    const auto iter = key_map.find( action );
    if( iter != key_map.end() ) {
        return iter->second;
    }

    static const talk_topic no_topic = talk_topic( "TALK_NONE" );
    return no_topic;
}

void map_add_item( map &here, item &it, tripoint_abs_ms target_pos )
{
    if( here.inbounds( target_pos ) ) {
        here.add_item_or_charges( here.get_bub( target_pos ), it );
    } else {
        tinymap target_bay( here.world() );
        target_bay.load( project_to < coords::omt > ( target_pos ), false );
        // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
        swap_map swap( *target_bay.cast_to_map() );
        target_bay.add_item_or_charges( target_bay.get_omt( target_pos ), it );
    }
}

void receive_item( const itype_id &item_id, int count, const itype_id &container_id,
                   const dialogue &d, bool suppress_message,
                   const std::vector < std::string > &flags,
                   bool add_talker,
                   const tripoint_abs_ms &p, bool force_equip )
{
    item new_item = item( item_id, calendar::now( d.world() ) );
    if( new_item.has_flag( flag_PRESERVE_SPAWN_LOC ) ) {
        ccb::domains::items::preserve_location( new_item,  p );
    }
    for( const std::string &flag : flags ) {
        new_item.set_flag( flag_id( flag ) );
    }

    auto resolve_map = [&d]() -> map & {
        ccb::sim::WorldRuntime *const rt = d.world();
        cata_assert( rt != nullptr &&rt->active_map_context() != nullptr );
        return rt->current_map();
    };

    if( !container_id.is_valid() ) {
        if( new_item.count_by_charges() ) {
            new_item.charges = count;
            if( add_talker ) {
                d.actor( false )->i_add_or_drop( new_item, force_equip );
            } else {
                map_add_item( resolve_map(), new_item, p );
            }
        } else {
            for( int i_cnt = 0; i_cnt < count; i_cnt++ ) {
                if( !new_item.ammo_default().is_null() ) {
                    new_item.ammo_set( new_item.ammo_default() );
                }
                if( add_talker ) {
                    d.actor( false )->i_add_or_drop( new_item, force_equip );
                } else {
                    map_add_item( resolve_map(), new_item, p );
                }
            }
        }
        if( add_talker && !suppress_message && d.has_beta && !d.actor( true )->disp_name().empty() ) {
            if( count == 1 ) {
                //~ %1%s is the NPC name, %2$s is an item
                notify_or_popup_dialogue( d.world(), "npctalk::receive_item",
                                          string_format( _( "%1$s gives you a %2$s." ), d.actor( true )->disp_name(),
                                                  new_item.tname() ) );
            } else {
                //~ %1%s is the NPC name, %2$d is a number of items, %3$s are items
                notify_or_popup_dialogue( d.world(), "npctalk::receive_item",
                                          string_format( _( "%1$s gives you %2$d %3$s." ), d.actor( true )->disp_name(), count,
                                                  new_item.tname() ) );
            }
        }
    } else {
        item container( container_id, calendar::now( d.world() ) );
        new_item.charges = count;
        container.put_in( new_item,
                          pocket_type::CONTAINER );
        if( add_talker ) {
            d.actor( false )->i_add_or_drop( container, force_equip );
        } else {
            map_add_item( resolve_map(), container, p );
        }
        if( add_talker && !suppress_message && d.has_beta && !d.actor( true )->disp_name().empty() ) {
            //~ %1%s is the NPC name, %2$s is an item
            notify_or_popup_dialogue( d.world(), "npctalk::receive_item",
                                      string_format( _( "%1$s gives you a %2$s." ), d.actor( true )->disp_name(),
                                              container.tname() ) );
        }
    }
}

void receive_item_group( const item_group_id &group_id, const dialogue &d, bool suppress_message,
                         const std::vector < std::string > &flags, bool add_talker,
                         const tripoint_abs_ms &p, bool force_equip )
{
    item_group::ItemList new_items;
    new_items = item_group::items_from( group_id, calendar::now( d.world() ) );
    auto resolve_map = [&d]() -> map & {
        ccb::sim::WorldRuntime *const rt = d.world();
        cata_assert( rt != nullptr &&rt->active_map_context() != nullptr );
        return rt->current_map();
    };
    std::string popup_message;
    for( item &new_item : new_items ) {
        for( const std::string &flag : flags ) {
            new_item.set_flag( flag_id( flag ) );
        }
        if( new_item.has_flag( flag_PRESERVE_SPAWN_LOC ) ) {
            ccb::domains::items::preserve_location( new_item,  p );
        }
        if( add_talker ) {
            d.actor( false )->i_add_or_drop( new_item, force_equip );
        } else {
            map_add_item( resolve_map(), new_item, p );
        }
        if( add_talker && !suppress_message && d.has_beta && !d.actor( true )->disp_name().empty() ) {
            if( new_item.count() == 1 ) {
                //~ %1%s is the NPC name, %2$s is an item
                popup_message += string_format( _( "%1$s gives you a %2$s." ), d.actor( true )->disp_name(),
                                                new_item.tname() ) + "\n";
            } else {
                //~ %1%s is the NPC name, %2$d is a number of items, %3$s are items
                popup_message += string_format( _( "%1$s gives you %2$d %3$s." ), d.actor( true )->disp_name(),
                                                new_item.count(), new_item.tname() ) + "\n";
            }
        }
    }
    if( !popup_message.empty() ) {
        notify_or_popup_dialogue( d.world(), "npctalk::receive_item_group", popup_message );
    }
}

} // namespace ccb::internal::dialogue_split

std::string talk_trial::name() const
{
    static const std::array < std::string, NUM_TALK_TRIALS > texts = { {
            "", translate_marker( "LIE" ), translate_marker( "PERSUADE" ), translate_marker( "INTIMIDATE" ), ""
        }
    };
    if( static_cast < size_t >( type ) >= texts.size() ) {
        debugmsg( "invalid trial type %d", static_cast < int >( type ) );
        return std::string();
    }
    return texts[type].empty() ? std::string() : _( texts[type] );
}

/** Time (in turns) and cost (in cent) for training: */
time_duration calc_skill_training_time_char( const Character &teacher, const Character &student,
        const skill_id &skill )
{
    return 1_hours + 30_minutes * student.get_skill_level( skill ) -
           1_minutes * teacher.get_skill_level( skill );
}

int calc_skill_training_cost_char( const Character &teacher, const Character &student,
                                   const skill_id &skill )
{
    if( ccb::internal::dialogue_split::friendly_teacher( student, teacher ) ) {
        return 0;
    }
    int skill_level = student.get_knowledge_level( skill );
    return 1000 * ( 1 + skill_level ) * ( 1 + skill_level );
}

time_duration calc_proficiency_training_time( const Character &, const Character &student,
        const proficiency_id &proficiency )
{
    return std::min( 30_minutes, ccb::domains::character::proficiency_training_needed( student,
                     proficiency ) );
}

int calc_proficiency_training_cost( const Character &teacher, const Character &student,
                                    const proficiency_id &proficiency )
{
    if( ccb::internal::dialogue_split::friendly_teacher( student, teacher ) ) {
        return 0;
    }
    return to_seconds < int > ( calc_proficiency_training_time( teacher, student, proficiency ) );
}

// TODO: all styles cost the same and take the same time to train,
// maybe add values to the ma_style class to makes this variable
// TODO: maybe move this function into the ma_style class? Or into the NPC class?
time_duration calc_ma_style_training_time( const Character &, const Character &,
        const matype_id & )
{
    return 30_minutes;
}

int calc_ma_style_training_cost( const Character &teacher, const Character &student,
                                 const matype_id & )
{
    if( ccb::internal::dialogue_split::friendly_teacher( student, teacher ) ) {
        return 0;
    }
    return 800;
}

// quicker to learn with instruction as opposed to books.
// if this is a known spell, then there is a set time to gain some exp.
// if player doesn't know this spell, then the NPC will teach all of it
// which takes max 6 hours, min 3 hours.
// TODO: a system for NPCs to train new stuff in bits and pieces
// and remember the progress.
time_duration calc_spell_training_time( const Character &, const Character &student,
                                        const spell_id &id )
{
    if( student.progression().magic->knows_spell( id ) ) {
        return 1_hours;
    } else {
        const int learn_moves = to_moves < int > ( student.progression().magic->time_to_learn_spell(
                                    student, id ) ) / 50;
        return time_duration::from_seconds( clamp( learn_moves, 7200, 21600 ) );
    }
}

static int calc_spell_training_cost_gen( const bool knows, int difficulty, int level )
{
    int ret = ( 100 * std::max( 1, difficulty ) * std::max( 1, level ) );
    if( !knows ) {
        ret = ret * 2;
    }
    return ret;
}

int calc_spell_training_cost( const Character &teacher, const Character &student,
                              const spell_id &id )
{
    if( ccb::internal::dialogue_split::friendly_teacher( student, teacher ) ) {
        return 0;
    }
    const spell &temp_spell = teacher.progression().magic->get_spell( id );
    const bool knows = student.progression().magic->knows_spell( id );
    return calc_spell_training_cost_gen( knows, temp_spell.get_difficulty( student ),
                                         temp_spell.get_level( teacher.world() != nullptr ? teacher.world() :
                                                 student.world() ) );
}

int ccb::domains::character::calc_spell_training_cost( const Character &char_self,
        const bool knows, int difficulty, int level )
{
    if( char_self.is_player_ally_character() ) {
        return 0;
    }
    return calc_spell_training_cost_gen( knows, difficulty, level );
}

// Rescale values from "mission scale" to "opinion scale"
int npc_trading::cash_to_favor( const npc &np, int cash )
{
    // TODO: It should affect different NPCs to a different degree
    // Square root of mission value in dollars
    // ~31 for zed mom, 50 for horde master, ~63 for plutonium cells
    double scaled_mission_val = std::sqrt( cash / 100.0 );
    return roll_remainder( np.world(), scaled_mission_val );
}

namespace ccb::internal::dialogue_split
{
int parse_mod( const_dialogue const &d, const std::string &attribute, const int factor )
{
    const int alpha_mod = d.const_actor( true )->parse_mod( attribute, factor );
    const int beta_mod = d.const_actor( false )->parse_mod( attribute, factor );
    add_msg_debug( debugmode::DF_NPC, "Parsed %d and %d", alpha_mod, beta_mod );
    return alpha_mod + beta_mod;
}
} // namespace ccb::internal::dialogue_split

int talk_trial::calc_chance( const_dialogue const &d ) const
{
    if( d.const_actor( false )->has_trait( trait_DEBUG_MIND_CONTROL ) ) {
        return 100;
    }
    int chance = difficulty;
    switch( type ) {
        case NUM_TALK_TRIALS:
            dbg( D_ERROR ) << "called calc_chance with invalid talk_trial value: "
                           << static_cast < unsigned int >( type );
            break;
        case TALK_TRIAL_NONE:
            chance = 100;
            break;
        case TALK_TRIAL_SKILL_CHECK:
            chance = d.const_actor( false )->get_skill_level( skill_id( skill_required ) ) >= difficulty ? 100 :
                     0;
            break;
        case TALK_TRIAL_CONDITION:
            if( condition ) {
                chance = condition( d ) ? 100 : 0;
            } else {
                chance = 0;
            }
            break;
        case TALK_TRIAL_LIE:
            chance += d.const_actor( false )->trial_chance_mod( "lie" ) + d.const_actor(
                          true )->trial_chance_mod( "lie" );
            break;
        case TALK_TRIAL_PERSUADE:
            chance += d.const_actor( false )->trial_chance_mod( "persuade" ) +
                      d.const_actor( true )->trial_chance_mod( "persuade" );
            break;
        case TALK_TRIAL_INTIMIDATE:
            chance += d.const_actor( false )->trial_chance_mod( "intimidate" ) +
                      d.const_actor( true )->trial_chance_mod( "intimidate" );
            break;
    }
    add_msg_debug( debugmode::DF_NPC, "\nBase trial chance %d", chance );
    for( const auto &this_mod : modifiers ) {
        const int trial_mod_int = ccb::internal::dialogue_split::parse_mod(
                                      d, this_mod.first, this_mod.second );
        chance += trial_mod_int;
        // Extra spaces at start for legibility.
        add_msg_debug( debugmode::DF_NPC, "    %s modified trial chance by %d, now %d",
                       this_mod.first, trial_mod_int, chance );
    }

    return std::max( 0, std::min( 100, chance ) );
}

bool talk_trial::roll( dialogue &d ) const
{
    if( type == TALK_TRIAL_NONE || d.actor( false )->has_trait( trait_DEBUG_MIND_CONTROL ) ) {
        return true;
    }
    const int chance = calc_chance( d );
    const bool success = ccb::sim::random::range( d.world(),  0, 99 ) < chance;
    const bool speech_trial = type == TALK_TRIAL_PERSUADE || type == TALK_TRIAL_INTIMIDATE ||
                              type == TALK_TRIAL_LIE;
    if( speech_trial && d.actor( false )->get_character() ) {
        Character &u = *d.actor( false )->get_character();
        if( success ) {
            u.practice( skill_speech, ( 100 - chance ) / 10 );
        } else {
            u.practice( skill_speech, ( 100 - chance ) / 7 );
        }
    }
    return success;
}

talk_trial::talk_trial( const JsonObject &jo )
{
    static const std::unordered_map < std::string, talk_trial_type > types_map = { {
#define WRAP(value) { #value, TALK_TRIAL_##value }
            WRAP( NONE ),
            WRAP( LIE ),
            WRAP( PERSUADE ),
            WRAP( INTIMIDATE ),
            WRAP( SKILL_CHECK ),
            WRAP( CONDITION )
#undef WRAP
        }
    };
    const auto iter = types_map.find( jo.get_string( "type", "NONE" ) );
    if( iter == types_map.end() ) {
        jo.throw_error_at( "type", "invalid talk trial type" );
    }
    type = iter->second;
    if( type != TALK_TRIAL_NONE && type != TALK_TRIAL_CONDITION ) {
        difficulty = jo.get_int( "difficulty" );
    }
    if( type == TALK_TRIAL_SKILL_CHECK ) {
        skill_required = jo.get_string( "skill_required" );
    }
    //condition remains empty instead of adding a default
    if( jo.has_member( "condition" ) ) {
        jo.throw_error_at( "condition", "JSON trial conditions are retired; use Lua dialogue predicates" );
    }
    if( jo.has_member( "mod" ) ) {
        for( JsonArray jmod : jo.get_array( "mod" ) ) {
            trial_mod this_modifier;
            this_modifier.first = jmod.next_string();
            this_modifier.second = jmod.next_int();
            modifiers.push_back( this_modifier );
        }
    }
}
