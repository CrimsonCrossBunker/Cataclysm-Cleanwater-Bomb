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
#include "character.h"
#include "chopping_activity.h"
#include "character_action_guard.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "city.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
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
#include "game.h"
#include "hacksaw_activity.h"
#include "vehicle_tool_use.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "input_context.h"
#include "input_enums.h"
#include "inventory.h"
#include "inventory_ui.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "line.h"
#include "lua_platform_runtime.h"
#include "magic_enchantment.h"
#include "map.h"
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
#include "npc.h"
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
#include "popup.h" // For play_game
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
#include "uilist.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_interact.h"
#include "vehicle.h"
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


static std::string get_music_description()
{
    const std::array<std::string, 5> descriptions = {{
            translate_marker( "a sweet guitar solo!" ),
            translate_marker( "a funky bassline." ),
            translate_marker( "some amazing vocals." ),
            translate_marker( "some pumping bass." ),
            translate_marker( "dramatic classical music." )
        }
    };

    if( one_in( 50 ) ) {
        return _( "some bass-heavy post-glam speed polka." );
    }

    size_t i = static_cast<size_t>( rng( 0, descriptions.size() * 2 ) );
    if( i < descriptions.size() ) {
        return _( descriptions[i] );
    }
    // Not one of the hard-coded versions, let's apply a random string made up
    // of snippets {a, b, c}, but only a 50% chance
    // Actual chance = 24.5% of being selected
    if( one_in( 2 ) ) {
        return SNIPPET.expand( SNIPPET.random_from_category( "<music_description>" ).value_or(
                                   translation() ).translated() );
    }

    return _( "a sweet guitar solo!" );
}

void iuse::play_music( Character *p, const tripoint_bub_ms &source, const int volume,
                       const int max_morale, bool play_sounds )
{
    std::string sound = "music";

    auto lambda_should_do_effects = [&source, &volume]( Character * p ) {
        return p && p->can_hear( source, volume ) && !p->in_sleep_state();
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
    for( npc &guy : g->all_npcs() ) {
        if( guy.is_active() && lambda_should_do_effects( &guy ) ) {
            lambda_add_music_effects( guy );
        }
    }

    // player is not a NPC so they need to check separately
    Character &player_character = get_player_character();
    if( lambda_should_do_effects( &player_character ) ) {
        lambda_add_music_effects( player_character );
    }

    if( calendar::once_every( time_duration::from_minutes(
                                  get_option<int>( "DESCRIBE_MUSIC_FREQUENCY" ) ) ) ) {
        // Every X minutes, describe the music
        const std::string music = get_music_description();
        if( !music.empty() ) {
            sound = music;
            // descriptions aren't printed for sounds at our position
            if( lambda_should_do_effects( p ) && p->pos_bub() == source ) {
                p->add_msg_if_player( _( "You listen to %s" ), music );
            }
        }
    }

    if( volume != 0 && play_sounds ) {
        sounds::ambient_sound( source, volume, sounds::sound_t::music, sound );
    }
}

void iuse::make_music( Character *p, const tripoint_bub_ms &source, int volume, int max_morale,
                       bool play_sounds )
{
    //I've mirrored playing music which is really more like listening to music.  Studies show that satisfaction from playing musical instruments outlasts emotional impact of listening to music.
    if( play_sounds ) {
        sounds::sound( source, volume, sounds::sound_t::music, _( "music" ), false, "music", "music" );
    }
    if( ! p || !p->can_hear( source, volume ) ) {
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
    if( !it->activation_success() ) {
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
    if( you->cant_do_mounted() ) {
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
        num_sides = sides_options[ rng( 0, sides_options.size() - 1 ) ];
        rolled->set_var( "die_num_sides", num_sides );
    }
    const int roll = rng( 1, num_sides );
    //~ %1$d: roll number, %2$d: side number of a die, %3$s: die item name
    you->add_msg_if_player( pgettext( "dice", "You roll a %1$d on your %2$d sided %3$s" ), roll,
                            num_sides, rolled->tname() );
    if( roll == num_sides ) {
        add_msg( m_good, _( "Critical!" ) );
    }
    if( rolled == &split_die ) {
        you->i_add_or_drop( split_die );
    }
    return roll;
}

std::optional<int> iuse::portable_game( Character *p, item *it, const tripoint_bub_ms & )
{
    const map &here = get_map();

    if( p->is_npc() ) {
        // Long action
        return std::nullopt;
    }
    if( p->cant_do_mounted() ) {
        return std::nullopt;
    }
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }
    if( p->has_trait( trait_ILLITERATE ) ) {
        p->add_msg_if_player( m_info, _( "You can't make sense of the text." ) );
        return std::nullopt;
    } else if( it->typeId() != itype_arcade_machine && !it->ammo_sufficient( p ) ) {
        p->add_msg_if_player( m_info, _( "The %s's batteries are dead." ), it->tname() );
        return std::nullopt;
    } else {
        std::string loaded_software = "robot_finds_kitten";
        // number of nearby friends with gaming devices
        std::vector<npc *> friends_w_game = g->get_npcs_if( [&it, p, &here]( const npc & n ) {
            return n.is_player_ally() && p->sees( here,  n ) &&
                   n.can_hear( p->pos_bub(), p->get_shout_volume() ) &&
            n.has_item_with( [&it]( const item & i ) {
                return i.typeId() == it->typeId() && i.ammo_sufficient( nullptr );
            } );
        } );

        int game_choice = UILIST_CANCEL;
        const std::string menu_title = _( "What do you want to play?" );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options = {
                { 1, "robotfindskitten", _( "robotfindskitten" ), true },
                { 2, "snake", _( "S N A K E" ), true },
                { 3, "sokoban", _( "Sokoban" ), true },
                { 4, "minesweeper", _( "Minesweeper" ), true },
                { 5, "lightson", _( "Lights on!" ), true },
            };
            if( friends_w_game.empty() ) {
                options.push_back( { 6, "play_anything", _( "Play anything for a while" ), true } );
            } else {
                options.push_back( { 6, "play_friends", _( "Play something with friends" ), true } );
                options.push_back( { 7, "play_alone", _( "Play something alone" ), true } );
            }
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "iuse::portable_game", menu_title, options, true ) ) {
                game_choice = *chosen;
            }
        } else {
            uilist as_m;
            as_m.text = menu_title;
            as_m.entries.emplace_back( 1, true, '1', _( "robotfindskitten" ) );
            as_m.entries.emplace_back( 2, true, '2', _( "S N A K E" ) );
            as_m.entries.emplace_back( 3, true, '3', _( "Sokoban" ) );
            as_m.entries.emplace_back( 4, true, '4', _( "Minesweeper" ) );
            as_m.entries.emplace_back( 5, true, '5', _( "Lights on!" ) );
            if( friends_w_game.empty() ) {
                as_m.entries.emplace_back( 6, true, '6', _( "Play anything for a while" ) );
            } else {
                as_m.entries.emplace_back( 6, true, '6', _( "Play something with friends" ) );
                as_m.entries.emplace_back( 7, true, '7', _( "Play something alone" ) );
            }
            as_m.query();
            game_choice = as_m.ret;
        }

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
            winner = rng( 0, num_friends );
            for( npc *n : friends_w_game ) {
                entertain_players.emplace_back( n->getID() );
            }
            for( npc *n : friends_w_game ) {
                // this vector may be empty, so a nullptr would be passed
                std::vector<item_location> nit = n->cache_get_items_with( it->typeId(), [](
                const item_location & i ) {
                    return i->ammo_sufficient( nullptr );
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
        // actually play game in the terminal
        // the activity is just simluating the avatar playing the game
        std::map<std::string, std::string> game_data;
        game_data.clear();
        int game_score = 0;

        play_videogame( loaded_software, game_data, game_score );

        if( game_data.find( "end_message" ) != game_data.end() ) {
            p->add_msg_if_player( game_data["end_message"] );
        }

        if( game_score != 0 ) {
            if( game_data.find( "moraletype" ) != game_data.end() ) {
                std::string moraletype = game_data.find( "moraletype" )->second;
                if( moraletype == "morale_game_found_kitten" ) {
                    p->add_morale( morale_game_found_kitten, game_score, 110 );
                } /*else if ( ...*/
            } else {
                p->add_morale( morale_game, game_score, 110 );
            }
        }

    }
    return 0;
}

std::optional<int> iuse::fitness_check( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p->has_trait( trait_ILLITERATE ) ) {
        p->add_msg_if_player( m_info, _( "You don't know what you're looking at." ) );
        return std::nullopt;
    } else if( !it->activation_success() ) {
        p->add_msg_if_player( m_bad, _( "Your %s fails to display anything." ), it->tname() );
        return std::nullopt;

    } else {
        //What else should block using f-band?
        std::string msg;
        msg.append( "***  " );
        msg.append( string_format( _( "You check your health metrics on your %s." ), it->tname( 1,
                false ) ) );
        msg.append( "  ***\n\n" );
        const int bpm = p->heartrate_bpm();
        msg.append( "-> " );
        msg.append( string_format( _( "Your heart rate is %i bpm." ), bpm ) );
        if( bpm > 179 ) {
            msg.append( "\n" );
            msg.append( "-> " );
            msg.append( _( "WARNING!  Slow down!  Your pulse is getting too high, champion!" ) );
        }
        const std::string exercise = p->activity_level_str();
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
                                   p->as_avatar()->get_daily_ingested_kcal( false ),
                                   p->as_avatar()->get_daily_ingested_kcal( true ) ) );
        msg.append( "\n" );
        msg.append( "-> " );
        msg.append( string_format( _( "You burned %d kcal today and %d kcal yesterday." ),
                                   p->as_avatar()->get_daily_spent_kcal( false ),
                                   p->as_avatar()->get_daily_spent_kcal( true ) ) );
        //TODO add whatever else makes sense (steps, sleep quality, health level approximation?)
        p->add_msg_if_player( m_neutral, msg );
        if( !ccb::core::try_headless_notify_popup( "iuse::fitness_check", msg ) ) {
            popup( msg );
        }
    }
    return 1;
}

std::optional<int> iuse::vibe( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p->is_npc() ) {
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
    if( it->uses_energy() && !it->ammo_sufficient( p ) ) {
        p->add_msg_if_player( m_info, _( "The %s's batteries are dead." ), it->tname() );
        return std::nullopt;
    }
    if( p->get_sleepiness() >= sleepiness_levels::DEAD_TIRED ) {
        p->add_msg_if_player( m_info, _( "*Your* batteries are dead." ) );
        return std::nullopt;
    } else if( !it->activation_success() ) {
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
    if( !it->ammo_sufficient( p ) ) {
        p->add_msg_if_player( m_info, _( "The %s's batteries are dead." ), it->tname() );
        return std::nullopt;
    }
    if( it->activation_success() ) {
        p->add_msg_if_player( m_neutral, _( "You press a button on the doll to make it talk." ) );
        const SpeechBubble speech = get_speech( it->typeId().str() );

        sounds::sound( p->pos_bub(), speech.volume, sounds::sound_t::electronic_speech,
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
        sounds::sound( p->pos_bub(), 12, sounds::sound_t::music, _( "Clank!  Clank!" ), true, "misc",
                       "cow_bell" );
        if( !p->is_deaf() ) {
            auto cattle_level =
                p->mutation_category_level.find( mutation_category_CATTLE );
            const int cow_factor = 1 + ( cattle_level == p->mutation_category_level.end() ?
                                         0 : cattle_level->second );
            if( x_in_y( cow_factor, 1 + cow_factor ) ) {
                p->add_morale( morale_music, 1, std::min( cow_factor, 100 ) );
            }
        }
    } else {
        sounds::sound( p->pos_bub(), 4, sounds::sound_t::music, _( "Ring!  Ring!" ), true, "misc", "bell" );
    }
    return 1;
}

std::optional<int> iuse::coin_flip( Character *p, item *it, const tripoint_bub_ms & )
{
    p->add_msg_if_player( m_info, _( "You flip a %s." ), it->tname() );
    p->add_msg_if_player( m_info, one_in( 2 ) ? _( "Heads!" ) : _( "Tails!" ) );
    return 0;
}

std::optional<int> iuse::play_game( Character *p, item *it, const tripoint_bub_ms & )
{
    const map &here = get_map();
    if( p->is_npc() ) {
        return std::nullopt;
    }

    std::vector<npc *> followers = g->get_npcs_if( [p, &here]( const npc & n ) {
        return n.is_ally( *p ) && p->sees( here, n ) && n.can_hear( p->pos_bub(), p->get_shout_volume() );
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
        std::string res;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::string prompt_msg = string_format( qstr, it->tname() );
            const std::vector<ccb::core::ui_prompt_option> options = {
                { 0, "FRIENDS", _( "Friends" ), true },
                { 1, "ME", _( "Me" ), true },
                { 2, "CANCEL", _( "Cancel" ), true },
            };
            const int chosen = ccb::core::try_headless_choose(
                                   "iuse::entertain_friends", prompt_msg, options, true ).value_or( 2 );
            if( chosen == 0 ) {
                res = "FRIENDS";
            } else if( chosen == 1 ) {
                res = "ME";
            } else {
                res = "CANCEL";
            }
        } else {
            res = query_popup()
                  .context( "FRIENDS_ME_CANCEL" )
                  .message( qstr, it->tname() )
                  .option( "FRIENDS" ).option( "ME" ).option( "CANCEL" )
                  .query().action;
        }
        if( res == "FRIENDS" ) {
            if( fcount > 1 ) {
                add_msg( n_gettext( "You and your %d friend start playing.",
                                    "You and your %d friends start playing.", fcount ), fcount );
            } else {
                add_msg( _( "You and your friend start playing." ) );
            }
            for( npc *n : followers ) {
                entertain_players.emplace_back( n->getID() );
            }
            winner_index = rng( 0, fcount );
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
    const std::optional<bool> play_ans = ccb::core::try_headless_confirm_yn(
            "iuse::entertain_alone", play_prompt );
    if( play_ans ? *play_ans : query_yn( play_prompt ) ) {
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
    int rn = rng( 0, 3 );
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
                          SNIPPET.random_from_category( msg_category ).value_or( translation() ) );
    return 0;
}

