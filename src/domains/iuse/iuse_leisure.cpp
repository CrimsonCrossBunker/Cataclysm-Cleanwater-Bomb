#include "radio_car_control.h"
#include "talker.h"
#include "dialogue.h"
#include "iuse.h"
#include "vehicle_heating.h"

#include "item_activation.h"
#include "remote_vehicle_activity.h"
#include "tool_activity_target.h"

#include <clone_ptr.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "chopping_activity.h"
#include "character_action_guard.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "city.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "sim/world/choice_session.h"
#include "crafting.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "damage.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "flexbuffer_json.h"
#include "hacksaw_activity.h"
#include "vehicle_tool_use.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "input_enums.h"
#include "inventory.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "memory_fast.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "speech.h"
#include "stomach.h"
#include "string_formatter.h"
#include "teleport.h"
#include "temp_crafting_inventory.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "iuse_software.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"
#include "character.h"
#include "player_control.h"

namespace
{
map &target_map( const Character *who )
{
    if( who != nullptr && who->world() != nullptr && who->world()->active_map_context() != nullptr ) {
        return who->world()->current_map();
    }
    throw std::logic_error( "iuse character has no bound WorldRuntime map context" );
}
} // namespace

static const efftype_id effect_earphones( "earphones" );
static const efftype_id effect_music( "music" );
static const itype_id itype_arcade_machine( "arcade_machine" );
static const itype_id itype_cow_bell( "cow_bell" );
static const itype_id itype_mask_h20survivor_on( "mask_h20survivor_on" );
static const itype_id itype_rebreather_on( "rebreather_on" );
static const itype_id itype_rebreather_xl_on( "rebreather_xl_on" );
static const morale_type morale_game( "morale_game" );
static const morale_type morale_game_found_kitten( "morale_game_found_kitten" );
static const morale_type morale_music( "morale_music" );
static const mutation_category_id mutation_category_CATTLE( "CATTLE" );
static const trait_id trait_GILLS( "GILLS" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );


static std::string get_music_description( const ccb::sim::WorldRuntime *world )
{
    const std::array<std::string, 5> descriptions = {{
            translate_marker( "a sweet guitar solo!" ),
            translate_marker( "a funky bassline." ),
            translate_marker( "some amazing vocals." ),
            translate_marker( "some pumping bass." ),
            translate_marker( "dramatic classical music." )
        }
    };

    if( ccb::sim::random::chance( world,  50 ) ) {
        return _( "some bass-heavy post-glam speed polka." );
    }

    size_t i = static_cast<size_t>( ccb::sim::random::range( world,  0, descriptions.size() * 2 ) );
    if( i < descriptions.size() ) {
        return _( descriptions[i] );
    }
    // Not one of the hard-coded versions, let's apply a random string made up
    // of snippets {a, b, c}, but only a 50% chance
    // Actual chance = 24.5% of being selected
    if( ccb::sim::random::chance( world,  2 ) ) {
        return SNIPPET.expand( SNIPPET.random_from_category( "<music_description>", world ).value_or(
                                   translation() ).translated(), world );
    }

    return _( "a sweet guitar solo!" );
}

void iuse::play_music( Character *p, const tripoint_bub_ms &source, const int volume,
                       const int max_morale, bool play_sounds )
{
    std::string sound = "music";

    auto lambda_should_do_effects = [&source, &volume]( Character * p ) {
        return p && ccb::domains::character::can_hear( *(p),  source, volume ) && !p->in_sleep_state();
    };

    auto lambda_add_music_effects = [&max_morale, &volume]( Character & guy ) {
        guy.add_effect( effect_music, 1_turns );
        guy.add_morale( morale_music, 1, max_morale, 5_minutes, 2_minutes, true );
        // mp3 player reduces hearing
        if( volume == 0 ) {
            guy.add_effect( effect_earphones, 1_turns );
        }
    };

    // check NPCs that can hear the source of the music
    ccb::sim::WorldRuntime *const rt = p != nullptr ? p->world() : nullptr;
    if( rt == nullptr || rt->creatures() == nullptr ) {
        throw std::logic_error( "iuse::play_music requires bound WorldRuntime creatures" );
    }
    for( npc &guy : rt->creatures()->all_npcs() ) {
        if( guy.is_active() && lambda_should_do_effects( &guy ) ) {
            lambda_add_music_effects( guy );
        }
    }

    // player is not a NPC so they need to check separately
    Character &player_character = rt->player();
    if( lambda_should_do_effects( &player_character ) ) {
        lambda_add_music_effects( player_character );
    }

    if( calendar::once_every( rt, time_duration::from_minutes(
                                  options_manager::get_option<int>( rt != nullptr ? rt->options() :
                                          nullptr,  "DESCRIBE_MUSIC_FREQUENCY" ) ) ) ) {
        // Every X minutes, describe the music
        const std::string music = get_music_description( p->world() );
        if( !music.empty() ) {
            sound = music;
            // descriptions aren't printed for sounds at our position
            if( lambda_should_do_effects( p ) && p->pos_bub() == source ) {
                p->add_msg_if_player( _( "You listen to %s" ), music );
            }
        }
    }

    if( volume != 0 && play_sounds ) {
        sounds::ambient_sound( rt, source, volume, sounds::sound_t::music, sound );
    }
}

void iuse::make_music( Character *p, const tripoint_bub_ms &source, int volume, int max_morale,
                       bool play_sounds )
{
    //I've mirrored playing music which is really more like listening to music.  Studies show that satisfaction from playing musical instruments outlasts emotional impact of listening to music.
    if( play_sounds ) {
        sounds::sound( p != nullptr ? p->world() : nullptr, source, volume, sounds::sound_t::music,
                       _( "music" ), false, "music", "music" );
    }
    if( ! p || !ccb::domains::character::can_hear( *(p),  source, volume ) ) {
        return;
    }
    p->add_effect( effect_music, 1_turns );
    if( max_morale > 0 ) {
        p->add_morale( morale_music, 1, max_morale, 2_hours, 30_minutes, true );
    } else if( max_morale < 0 ) {
        p->add_morale( morale_music, -1, max_morale, 2_hours, 30_minutes, true );
    }
}

std::optional<int> iuse::mp3_on( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        if( p ) {
            p->add_msg_if_player( m_bad, _( "Your %s goes silent for a moment." ), it->tname() );
        }
        return std::nullopt;
    }

    // mp3 player in inventory, we can listen
    play_music( p, pos, 0, 20 );
    music::activate_music_id( music::music_id::mp3 );
    return 0;
}

std::optional<int> iuse::rpgdie( Character *you, item *die, const tripoint_bub_ms & )
{
    if( ccb::domains::character::cant_do_mounted( *(you) ) ) {
        return std::nullopt;
    }
    // A stack of dice (count_by_charges) is a single item object; setting the
    // side count on `die` directly would lock every die in the stack to the
    // same value. Split the one die being rolled off an as-yet-undetermined
    // stack so only it gets determined, leaving the rest free to roll later.
    item split_die;
    item *rolled = die;
    if( die->get_var( "die_num_sides", 0 ) == 0 && die->count_by_charges() && die->charges > 1 ) {
        split_die = die->split( 1 );
        rolled = &split_die;
    }
    int num_sides = rolled->get_var( "die_num_sides", 0 );
    if( num_sides == 0 ) {
        const std::vector<int> sides_options = { 4, 6, 8, 10, 12, 20, 50 };
        num_sides = sides_options[ ccb::sim::random::range( ( you != nullptr ? you->world() : nullptr ),  0,
                                                            sides_options.size() - 1 ) ];
        rolled->set_var( "die_num_sides", num_sides );
    }
    const int roll = ccb::sim::random::range( ( you != nullptr ? you->world() : nullptr ),  1,
                     num_sides );
    //~ %1$d: roll number, %2$d: side number of a die, %3$s: die item name
    you->add_msg_if_player( pgettext( "dice", "You roll a %1$d on your %2$d sided %3$s" ), roll,
                            num_sides, rolled->tname() );
    if( roll == num_sides ) {
        ccb::sim::messages::push( ( you != nullptr ? you->world() : nullptr ),  m_good, _( "Critical!" ) );
    }
    if( rolled == &split_die ) {
        you->i_add_or_drop( split_die );
    }
    return roll;
}

std::optional<int> iuse::portable_game( Character *p, item *it, const tripoint_bub_ms & )
{
    const map &here = target_map( p );
    ccb::sim::WorldRuntime *const world = here.world();
    if( world->creatures() == nullptr ) {
        throw std::logic_error( "iuse::portable_game requires WorldRuntime creatures" );
    }

    if( !( p == &world->player() ) ) {
        // Long action
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }
    if( p->has_trait( trait_ILLITERATE ) ) {
        p->add_msg_if_player( m_info, _( "You can't make sense of the text." ) );
        return std::nullopt;
    } else if( it->typeId() != itype_arcade_machine && !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        p->add_msg_if_player( m_info, _( "The %s's batteries are dead." ), it->tname() );
        return std::nullopt;
    } else {
        std::string loaded_software = "robot_finds_kitten";
        // number of nearby friends with gaming devices
        std::vector<npc *> friends_w_game = world->creatures()->get_npcs_if( [&it, p, &here]( const npc & n ) {
            return n.is_player_ally() && p->sees( here,  n ) &&
                   ccb::domains::character::can_hear( n,  p->pos_bub(), ccb::domains::character::get_shout_volume( *(p) ) ) &&
            n.has_item_with( [&it]( const item & i ) {
                return i.typeId() == it->typeId() && ccb::domains::items::ammo_sufficient( i,  nullptr );
            } );
        } );

        std::vector<ccb::protocol::ChoiceOption> game_options = {
            { "robotfindskitten", _( "robotfindskitten" ), true },
            { "snake", _( "S N A K E" ), true },
            { "sokoban", _( "Sokoban" ), true },
            { "minesweeper", _( "Minesweeper" ), true },
            { "lightson", _( "Lights on!" ), true },
        };
        if( friends_w_game.empty() ) {
            game_options.push_back( { "play_anything", _( "Play anything for a while" ), true } );
        } else {
            game_options.push_back( { "play_friends", _( "Play something with friends" ), true } );
            game_options.push_back( { "play_alone", _( "Play something alone" ), true } );
        }
        const ccb::protocol::ChoiceAnswer *const game_ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::select_one(
                "iuse::portable_game", _( "What do you want to play?" ),
                std::move( game_options ) ) );
        const int game_choice = ( game_ans && !game_ans->cancelled && game_ans->selected_index )
                                ? ( *game_ans->selected_index + 1 ) : -1;

        bool w_friends = false;
        switch( game_choice ) {
            case 1:
                loaded_software = "robot_finds_kitten";
                break;
            case 2:
                loaded_software = "snake_game";
                break;
            case 3:
                loaded_software = "sokoban_game";
                break;
            case 4:
                loaded_software = "minesweeper_game";
                break;
            case 5:
                loaded_software = "lightson_game";
                break;
            case 6:
                loaded_software = "null";
                w_friends = !friends_w_game.empty();
                break;
            case 7: {
                if( friends_w_game.empty() ) {
                    return std::nullopt;
                }
                loaded_software = "null";
            }
            break;
            default:
                //Cancel
                return std::nullopt;
        }
        size_t num_friends = w_friends ? friends_w_game.size() : 0;
        std::vector<character_id> entertain_players = { p->getID() };
        int winner = -1;
        if( w_friends ) {
            winner = ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  0, num_friends );
            for( npc *n : friends_w_game ) {
                entertain_players.emplace_back( n->getID() );
            }
            for( npc *n : friends_w_game ) {
                // this vector may be empty, so a nullptr would be passed
                std::vector<item_location> nit = ccb::domains::character::cache_get_items_with( *(n),  it->typeId(), [](
                const item_location & i ) {
                    return ccb::domains::items::ammo_sufficient( *(i),  nullptr );
                } );
                portable_game_activity_actor portable_game_act( 15_minutes, nit.front(), entertain_players,
                        winner );
                n->assign_activity( portable_game_act );
            }
        }
        portable_game_activity_actor portable_game_act( 15_minutes, item_location( *p, it ),
                entertain_players, winner );
        p->assign_activity( portable_game_act );

        if( w_friends ) {
            std::string it_name = it->type_name( num_friends + 1 );
            if( num_friends > 1 ) {
                p->add_msg_if_player( _( "You and your %1$u friends play on your %2$s for a while." ), num_friends,
                                      it_name );
            } else {
                p->add_msg_if_player( _( "You and your friend play on your %s for a while." ), it_name );
            }
        } else {
            p->add_msg_if_player( _( "You play on your %s for a while." ), it->tname() );
        }

        if( loaded_software == "null" ) {
            return 0;
        }
        // Activity simulates playing the portable game without blocking SIM on a TUI minigame.
        ( void )loaded_software;

    }
    return 0;
}

std::optional<int> iuse::fitness_check( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p->has_trait( trait_ILLITERATE ) ) {
        p->add_msg_if_player( m_info, _( "You don't know what you're looking at." ) );
        return std::nullopt;
    } else if( !ccb::domains::items::activation_success( *( it ),
               ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "Your %s fails to display anything." ), it->tname() );
        return std::nullopt;

    } else {
        //What else should block using f-band?
        std::string msg;
        msg.append( "***  " );
        msg.append( string_format( _( "You check your health metrics on your %s." ), it->tname( 1,
                false ) ) );
        msg.append( "  ***\n\n" );
        const int bpm = ccb::domains::character::heartrate_bpm( *(p) );
        msg.append( "-> " );
        msg.append( string_format( _( "Your heart rate is %i bpm." ), bpm ) );
        if( bpm > 179 ) {
            msg.append( "\n" );
            msg.append( "-> " );
            msg.append( _( "WARNING!  Slow down!  Your pulse is getting too high, champion!" ) );
        }
        const std::string exercise = ccb::domains::character::activity_level_str( *(p) );
        msg.append( "\n" );
        msg.append( "-> " );
        if( exercise == "NO_EXERCISE" ) {
            msg.append( _( "You haven't really been active today.  Try going for a walk!" ) );
        } else if( exercise == "LIGHT_EXERCISE" ) {
            msg.append( _( "Good start!  Keep it up and move more." ) );
        } else if( exercise == "MODERATE_EXERCISE" ) {
            msg.append( _( "Doing good!  Don't stop, push the limit!" ) );
        } else if( exercise == "ACTIVE_EXERCISE" ) {
            msg.append( _( "Great job!  Take a break and don't forget about hydration!" ) );
        } else {
            msg.append( _( "You are too active!  Avoid overexertion for your safety and health." ) );
        }
        msg.append( "\n" );
        msg.append( "-> " );
        msg.append( string_format( _( "You consumed %d kcal today and %d kcal yesterday." ),
                                   p->get_daily_ingested_kcal( false ),
                                   p->get_daily_ingested_kcal( true ) ) );
        msg.append( "\n" );
        msg.append( "-> " );
        msg.append( string_format( _( "You burned %d kcal today and %d kcal yesterday." ),
                                   p->get_daily_spent_kcal( false ),
                                   p->get_daily_spent_kcal( true ) ) );
        //TODO add whatever else makes sense (steps, sleep quality, health level approximation?)
        p->add_msg_if_player( m_neutral, msg );
    }
    return 1;
}

std::optional<int> iuse::vibe( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !( p->world() != nullptr &&
           p->world()->controls() != nullptr ? p->world()->controls()->controlled(
               *p ) : p->has_native_player_control() ) ) {
        // Long action
        // Also, that would be creepy as fuck, seriously
        return std::nullopt;
    }
    if( p->is_mounted() ) {
        p->add_msg_if_player( m_info, _( "You can't do… that while mounted." ) );
        return std::nullopt;
    }
    if( p->is_underwater() && ( !( p->has_trait( trait_GILLS ) ||
                                   ( p->worn_with_flag( flag_SCBA ) && p->has_item_with_flag( flag_SCBA_TANK_ON ) ) ||
                                   p->is_wearing( itype_rebreather_on ) ||
                                   p->is_wearing( itype_rebreather_xl_on ) ||
                                   p->is_wearing( itype_mask_h20survivor_on ) ) ) ) {
        p->add_msg_if_player( m_info, _( "It might be waterproof, but your lungs aren't." ) );
        return std::nullopt;
    }
    if( ccb::domains::items::uses_energy( *(it) ) && !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        p->add_msg_if_player( m_info, _( "The %s's batteries are dead." ), it->tname() );
        return std::nullopt;
    }
    if( p->get_sleepiness() >= sleepiness_levels::DEAD_TIRED ) {
        p->add_msg_if_player( m_info, _( "*Your* batteries are dead." ) );
        return std::nullopt;
    } else if( !ccb::domains::items::activation_success( *( it ),
               ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "You try to activate your %s, but nothing happens." ),
                              it->tname() );
        return std::nullopt;

    } else {
        if( it->ammo_remaining( ) > 0 ) {
            p->add_msg_if_player( _( "You fire up your %s and start getting the tension out." ),
                                  it->tname() );
        } else {
            p->add_msg_if_player( _( "You whip out your %s and start getting the tension out." ),
                                  it->tname() );
        }
        p->assign_activity( vibe_activity_actor( 20_minutes, item_location( *p, it ) ) );
    }
    return 1;
}

std::optional<int> iuse::talking_doll( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        p->add_msg_if_player( m_info, _( "The %s's batteries are dead." ), it->tname() );
        return std::nullopt;
    }
    if( ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_neutral, _( "You press a button on the doll to make it talk." ) );
        const SpeechBubble speech = get_speech( it->typeId().str(),
                                                ( p != nullptr ? p->world() : nullptr ) );

        sounds::sound( p->world(), p->pos_bub(), speech.volume, sounds::sound_t::electronic_speech,
                       speech.text.translated(), true, "speech", it->typeId().str() );

        return 1;
    } else {
        p->add_msg_if_player( m_bad,
                              _( "You press a button on the %s to make it talk, but nothing happens." ), it->tname() );
        return std::nullopt;
    }
}

std::optional<int> iuse::bell( Character *p, item *it, const tripoint_bub_ms & )
{
    if( it->typeId() == itype_cow_bell ) {
        sounds::sound( p->world(), p->pos_bub(), 12, sounds::sound_t::music, _( "Clank!  Clank!" ), true,
                       "misc", "cow_bell" );
        if( !p->is_deaf() ) {
            auto cattle_level =
                p->body_state().mutation_category_level.find( mutation_category_CATTLE );
            const int cow_factor = 1 + ( cattle_level == p->body_state().mutation_category_level.end() ?
                                         0 : cattle_level->second );
            if( ccb::sim::random::ratio( ( p != nullptr ? p->world() : nullptr ),  cow_factor,
                                         1 + cow_factor ) ) {
                p->add_morale( morale_music, 1, std::min( cow_factor, 100 ) );
            }
        }
    } else {
        sounds::sound( p->world(), p->pos_bub(), 4, sounds::sound_t::music, _( "Ring!  Ring!" ), true,
                       "misc", "bell" );
    }
    return 1;
}

std::optional<int> iuse::coin_flip( Character *p, item *it, const tripoint_bub_ms & )
{
    p->add_msg_if_player( m_info, _( "You flip a %s." ), it->tname() );
    p->add_msg_if_player( m_info, ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),
                          2 ) ? _( "Heads!" ) : _( "Tails!" ) );
    return 0;
}

std::optional<int> iuse::play_game( Character *p, item *it, const tripoint_bub_ms & )
{
    const map &here = target_map( p );
    ccb::sim::WorldRuntime *const world = here.world();
    if( world->creatures() == nullptr ) {
        throw std::logic_error( "iuse::play_game requires WorldRuntime creatures" );
    }
    if( !( p == &world->player() ) ) {
        return std::nullopt;
    }

    std::vector<npc *> followers = world->creatures()->get_npcs_if( [p, &here]( const npc & n ) {
        return n.is_ally( *p ) && p->sees( here, n ) && ccb::domains::character::can_hear( n,  p->pos_bub(), ccb::domains::character::get_shout_volume( *(p) ) );
    } );
    int fcount = followers.size();
    const bool w_friends = fcount > 0;
    std::vector<character_id> entertain_players = { p->getID() };
    const time_duration play_time = 1_hours;
    const item_location entertain_item( *p, it );
    int winner_index = -1;

    auto assign_game_activity = [&play_time, &entertain_item, &entertain_players,
    &winner_index]( Character * p ) {
        tabletop_game_activity_actor tabletop_game_act( play_time, entertain_item, entertain_players,
            winner_index );
        p->assign_activity( tabletop_game_act );
    };

    if( w_friends ) {
        const char *qstr = fcount > 1 ? _( "Play the %s with your friends?" ) :
                           _( "Play the %s with your friend?" );
        std::vector<ccb::protocol::ChoiceOption> friend_opts = {
            { "FRIENDS", _( "Play with friends" ), true },
            { "ME", _( "Play alone" ), true },
        };
        const ccb::protocol::ChoiceAnswer *const f_ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::select_one(
                "iuse::entertain_friends", string_format( qstr, it->tname() ),
                std::move( friend_opts ) ) );
        const std::string res = ( f_ans && !f_ans->cancelled ) ? f_ans->selected_id : "";
        if( res == "FRIENDS" ) {
            if( fcount > 1 ) {
                ccb::sim::messages::push( world,
                                          n_gettext( "You and your %d friend start playing.",
                                                     "You and your %d friends start playing.", fcount ), fcount );
            } else {
                ccb::sim::messages::push( world,
                                          _( "You and your friend start playing." ) );
            }
            for( npc *n : followers ) {
                entertain_players.emplace_back( n->getID() );
            }
            winner_index = ccb::sim::random::range( world, 0, fcount );
            assign_game_activity( p );
            for( npc *n : followers ) {
                assign_game_activity( n );
            }
        } else if( res == "ME" ) {
            p->add_msg_if_player( _( "You start playing." ) );
            assign_game_activity( p );
        } else {
            return std::nullopt;
        }
        return 0;
    } // else, fall through to playing alone

    const std::string play_prompt = string_format( _( "Play a game with the %s?" ), it->tname() );
    const ccb::protocol::ChoiceAnswer *const alone_ans = ccb::sim::ChoiceSession::query_active(
        world,
        ccb::protocol::ChoiceSpec::confirm( "iuse::entertain_alone", play_prompt ) );
    if( alone_ans && !alone_ans->cancelled && alone_ans->confirmed ) {
        p->add_msg_if_player( _( "You start playing." ) );
        assign_game_activity( p );
    } else {
        return std::nullopt;
    }
    return 0;
}

std::optional<int> iuse::magic_8_ball( Character *p, item *it, const tripoint_bub_ms & )
{
    p->add_msg_if_player( m_info, _( "You ask the %s, then flip it." ), it->tname() );
    int rn = ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  0, 3 );
    std::string msg_category;
    game_message_type color;
    if( rn == 0 ) {
        msg_category = "magic_8ball_bad";
        color = m_bad;
    } else if( rn == 1 ) {
        msg_category = "magic_8ball_unknown";
        color = m_info;
    } else {
        msg_category = "magic_8ball_good";
        color = m_good;
    }
    p->add_msg_if_player( color, _( "The %s says: %s" ), it->tname(),
                          SNIPPET.random_from_category( msg_category,
                                  ( p != nullptr ? p->world() : nullptr ) ).value_or( translation() ) );
    return 0;
}

