#include "messages.h"
#include "message_routing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <functional>
#include <iterator>
#include <memory>
#include <limits>
#include <random>
#include <ostream>
#include <string>
#include <type_traits>
#include <unordered_set>

#include "cached_options.h"
#include "calendar.h"
#include "catacharset.h"
#include "cata_utility.h"
#include "character.h"
#include "color.h"
#include "debug.h"
#include "enums.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "json.h"
#include "map.h"
#include "options.h"
#include "output.h"
#include "point.h"
#include "rng.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "string_formatter.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "viewer.h"

static const efftype_id effect_weed_high( "weed_high" );

namespace
{

struct game_message {
    std::string       message;
    time_point timestamp_in_turns = calendar::turn_zero;
    int               timestamp_in_user_actions = 0; // NOLINT(cata-serialize)
    int               count = 1;
    // number of times this message has been seen while it was in cooldown.
    unsigned cooldown_seen = 1; // NOLINT(cata-serialize)
    // hide the message, because at some point it was in cooldown period.
    bool cooldown_hidden = false; // NOLINT(cata-serialize)
    game_message_type type = m_neutral;
    std::optional<player_id> exclude_forward_to; // NOLINT(cata-serialize)

    game_message() = default;
    game_message( std::string &&msg, game_message_type const t,
                  const time_point &when = calendar::turn_zero,
                  const int user_actions = 0 ) :
        message( std::move( msg ) ),
        timestamp_in_turns( when ),
        timestamp_in_user_actions( user_actions ),
        type( t ) {
    }

    const time_point &turn() const {
        return timestamp_in_turns;
    }

    std::string get_with_count() const {
        if( count <= 1 ) {
            return message;
        }
        //~ Message %s on the message log was repeated %d times, e.g. "You hear a whack! x 12"
        return string_format( _( "%s x %d" ), message, count );
    }

    /** Get whether or not a message should not be displayed (hidden) in the side bar because it's in a cooldown period.
     * @returns `true` if the message should **not** be displayed, `false` otherwise.
     */
    bool is_in_cooldown() const {
        return cooldown_hidden;
    }

    bool is_new( const time_point &current ) const {
        return turn() >= current;
    }

    bool is_recent( const time_point &current ) const {
        return turn() + 5_turns >= current;
    }

    nc_color get_color( const time_point &current ) const {
        if( is_new( current ) ) {
            // color for new messages
            return msgtype_to_color( type, false );

        } else if( is_recent( current ) ) {
            // color for slightly old messages
            return msgtype_to_color( type, true );
        }

        // color for old messages
        return c_dark_gray;
    }

    void deserialize( const JsonObject &obj ) {
        obj.read( "turn", timestamp_in_turns );
        message = obj.get_string( "message" );
        count = obj.get_int( "count" );
        type = static_cast<game_message_type>( obj.get_int( "type" ) );
    }

    void serialize( JsonOut &jsout ) const {
        jsout.start_object();
        jsout.member( "turn", timestamp_in_turns );
        jsout.member( "message", message );
        jsout.member( "count", count );
        jsout.member( "type", static_cast<int>( type ) );
        jsout.end_object();
    }
};

class messages_impl final : public ccb::sim::IWorldMessageBackend
{
    public:
        std::deque<game_message> messages;   // Messages to be printed
        std::vector<game_message> cooldown_templates; // Message cooldown
        time_point curmes = calendar::turn_zero; // The last-seen message.
        bool active = true;
        const ccb::sim::WorldRuntime *world = nullptr;

        void push( std::string text, const int type, const int flags,
                   const std::string *const exclude_player_id ) override {
            std::optional<player_id> exclude;
            if( exclude_player_id != nullptr && !exclude_player_id->empty() ) {
                exclude.emplace( *exclude_player_id );
            }
            add_msg_string( std::move( text ), static_cast<game_message_type>( type ),
                            static_cast<game_message_flags>( flags ), exclude );
        }

        void clear() override {
            messages.clear();
            active = true;
        }

        void deactivate() override {
            active = false;
        }

        std::size_t size() const override {
            return messages.size();
        }

        std::vector<std::pair<std::string, std::string>> recent(
                    const std::size_t count, const bool formatted,
        const std::string *const recipient_player_id ) const override {
            std::optional<player_id> recipient;
            if( recipient_player_id != nullptr && !recipient_player_id->empty() ) {
                recipient.emplace( *recipient_player_id );
            }
            return recent_messages( count, formatted, recipient );
        }

        bool has_undisplayed_messages() const {
            return !messages.empty() && messages.back().turn() > curmes;
        }

        const game_message &history( const int i ) const {
            return messages[messages.size() - i - 1];
        }

        // coalesce recent like messages
        bool coalesce_messages( const game_message &m ) {
            if( messages.empty() ) {
                return false;
            }

            auto &last_msg = messages.back();
            const time_point now = calendar::now( world );
            if( last_msg.turn() + 3_turns < now ) {
                return false;
            }

            if( m.type != last_msg.type || m.message != last_msg.message ||
                !( m.exclude_forward_to == last_msg.exclude_forward_to ) ) {
                return false;
            }

            // update the cooldown message timer due to coalescing
            const auto cooldown_it = std::find_if( cooldown_templates.begin(), cooldown_templates.end(),
            [&m]( game_message & am ) -> bool {
                return m.message == am.message;
            } );
            if( cooldown_it != cooldown_templates.end() ) {
                cooldown_it->timestamp_in_turns = now;
            }

            // coalesce messages
            last_msg.count++;
            last_msg.timestamp_in_turns = now;
            last_msg.timestamp_in_user_actions = world != nullptr ? world->user_action_counter() : 0;
            last_msg.type = m.type;

            return true;
        }

        void add_msg_string( std::string &&msg ) {
            add_msg_string( std::move( msg ), m_neutral, gmf_none );
        }

        void add_msg_string( std::string &&msg, const game_message_params &params ) {
            add_msg_string( std::move( msg ), params.type, params.flags );
        }

        void add_msg_string( std::string &&msg, game_message_type const type,
                             const game_message_flags flags,
                             const std::optional<player_id> &exclude = std::nullopt ) {
            if( msg.empty() || !active ) {
                return;
            }

            if( type == m_debug && !debug_mode ) {
                return;
            }

            modify_msg_with_exclamations( msg, type );

            game_message m = game_message( std::move( msg ), type, calendar::now( world ),
                                           world != nullptr ? world->user_action_counter() : 0 );
            m.exclude_forward_to = exclude;

            refresh_cooldown( m, flags );
            hide_message_in_cooldown( m );

            if( coalesce_messages( m ) ) {
                return;
            }

            unsigned int message_limit = options_manager::get_option<int>(
                                             world != nullptr ? world->options() : nullptr, "MESSAGE_LIMIT" );
            while( messages.size() > message_limit ) {
                messages.pop_front();
            }

            messages.emplace_back( m );
        }

        /** Check if the current message needs to be prevented (hidden) or not from being displayed in the side bar.
         * @param message The message to be checked.
         */
        void hide_message_in_cooldown( game_message &message ) {
            message.cooldown_hidden = false;

            if( message_cooldown <= 0 || message.turn() <= calendar::turn_zero ) {
                return;
            }

            // We look for **exactly the same** message string in the cooldown templates
            // If there is one, this means the same message was already displayed.
            const auto cooldown_it = std::find_if( cooldown_templates.begin(), cooldown_templates.end(),
            [&message]( game_message & m_cooldown ) -> bool {
                return m_cooldown.message == message.message;
            } );
            if( cooldown_it == cooldown_templates.end() ) {
                // nothing found, not in cooldown.
                return;
            }

            // note: from this point the current message (`message`) has the same string than one of the active cooldown template messages (`cooldown_it`).

            // check how much times this message has been seen during its cooldown.
            // If it's only one time, then no need to hide it.
            if( cooldown_it->cooldown_seen == 1 ) {
                return;
            }

            // check if it's the message that started the cooldown timer.
            if( message.turn() == cooldown_it->turn() ) {
                return;
            }

            // current message turn.
            const int cm_turn = to_turn<int>( message.turn() );
            // maximum range of the cooldown timer.
            const int max_cooldown_range = to_turn<int>( cooldown_it->turn() ) + message_cooldown;
            // If the current message is in the cooldown range then hide it.
            if( cm_turn <= max_cooldown_range ) {
                message.cooldown_hidden = true;
            }
        }

        void modify_msg_with_exclamations( std::string &msg, game_message_type const type ) {
            // add smileys to messages if the player is high on weed
            Character *p_char = world != nullptr ? world->primary_character() : nullptr;
            if( p_char == nullptr || !p_char->has_effect( effect_weed_high ) ) {
                return;
            }

            const time_duration weed_dur = p_char->get_effect_dur( effect_weed_high );
            const float in_minutes = to_minutes<float>( weed_dur );
            // we will now calculate how often smiley faces should appear in messages.
            // Slowly rises. 0 at 0, 1 at 22.5, 2 at 45 mins. Asymptote at 3.
            const float max_per_msg = 3 - 3 / ( 1 + 0.001 * in_minutes * in_minutes );
            //possible values for smiles_for_this_msg are 0,1,2,3.
            static thread_local std::mt19937 display_rng( rng_visual( 0, std::numeric_limits<int>::max() ) );
            const auto one_in_visual = [&]( int chance ) {
                return std::uniform_int_distribution<int>( 1, std::max( 1, chance ) )( display_rng ) == 1;
            };
            const double normal = max_per_msg > 0 ?
                                  std::normal_distribution<double>( max_per_msg / 2, max_per_msg / 4 )( display_rng ) : 0;
            int smiles_for_this_msg = static_cast<int>( round( std::clamp( normal, 0.0,
                static_cast<double>( max_per_msg ) ) ) );

            // now insert the smiley face somewhere in the msg string. We want to avoid breaking up words, so we will only replace spaces.
            // find all suitable locations for smiley. That is, end of message + all spaces (except after certain words)
            std::vector<size_t> smiley_locations;
            // we also need to track space locations to extract words properly. Annoying but necessary.
            std::vector<size_t> space_locations;

            // end of msg
            smiley_locations.push_back( msg.size() );
            // now all spaces
            for( size_t j = 0; j < msg.size(); j++ ) {
                if( msg[j] == ' ' ) {
                    bool wordskip = false;
                    // fancy logic. It's weird if the smiley comes after "to" or "that" or "a". Let's try and skip words like those.
                    // We skip all short words (<=3 letters), and all words in the forbidden_words array.
                    if( !space_locations.empty() ) {
                        const size_t prev_space = space_locations.back();
                        // if prev_space is the previous char, skip
                        if( prev_space == j - 1 ) {
                            wordskip = true;
                        }
                        // check that smiley_locations.back() did not return none
                        if( prev_space != std::string::npos ) {
                            const std::string word = msg.substr( prev_space, j - prev_space );
                            const std::array<std::string, 6> forbidden_words = { " that", " with", " this", " over", " your", " onto" };
                            for( const std::string &forbidden_word : forbidden_words ) {
                                if( word == forbidden_word ) {
                                    wordskip = true;
                                    break;
                                }
                            }
                            if( word.size() > 1 && word.size() <= 4 ) {
                                wordskip = true;
                            }
                        }
                    } else {
                        // skip very first word
                        wordskip = true;
                    }
                    space_locations.push_back( j );
                    if( !wordskip ) {
                        smiley_locations.push_back( j );
                    }
                }
            }
            // first, check if smiles_for_this_msg == len(smiley_locations)
            if( smiles_for_this_msg >= static_cast<int>( smiley_locations.size() ) ) {
                smiles_for_this_msg = static_cast<int>( smiley_locations.size() ) - 1;
            }
            // then pick one at random
            for( int i = 0; i < smiles_for_this_msg; i++ ) {
                const size_t index = std::uniform_int_distribution<size_t>( 0,
                    smiley_locations.size() - 1 )( display_rng );
                const size_t smiley_location = smiley_locations[index];
                smiley_locations.erase( smiley_locations.begin() + index );
                std::string smiley_string = " :)";
                if( type == m_good || type == m_critical ) {
                    if( one_in_visual( 5 ) ) {
                        smiley_string = " :D";
                    }
                }
                msg.insert( smiley_location, smiley_string );
                //for( size_t j = 0; j < smiley_locations.size(); j++ ) {
                // modernize-loop-convert. Use range-based for loop instead.
                for( size_t &smil_loc : smiley_locations ) {
                    if( smil_loc > smiley_location ) {
                        // we increment to account for the insertion of the smiley string
                        smil_loc += 3;
                    }
                }
            }

            // if we are *very* high, there will be a chance to finish a long message with an exclamation
            if( smiles_for_this_msg > 1 ) {
                int woah_chance = static_cast<int>( 10 / smiles_for_this_msg );
                if( msg.size() > 16 && one_in_visual( woah_chance ) ) {
                    std::vector<std::string> exclamations = {
                        "Woah.", "Dude."
                    };
                    std::vector<std::string> good_exclamations = {
                        "Cool!", "Wicked!", "Awesome!"
                    };
                    std::vector<std::string> bad_exclamations = {
                        "Not cool.", "Oof.", "Bummer."
                    };
                    if( type == m_good || type == m_critical || type == m_headshot ) {
                        msg += " " + good_exclamations[std::uniform_int_distribution<size_t>( 0,
                            good_exclamations.size() - 1 )( display_rng )];
                    } else if( type == m_bad || type == m_grazing ) {
                        msg += " " + bad_exclamations[std::uniform_int_distribution<size_t>( 0,
                            bad_exclamations.size() - 1 )( display_rng )];
                    } else {
                        msg += " " + exclamations[std::uniform_int_distribution<size_t>( 0,
                            exclamations.size() - 1 )( display_rng )];
                    }
                }
            }
        }

        std::vector<std::pair<std::string, std::string>> recent_messages( size_t count,
                const bool with_formatting = false,
                const std::optional<player_id> &recipient = std::nullopt ) const {
            count = std::min( count, messages.size() );
            std::vector<std::pair<std::string, std::string>> result;
            result.reserve( count );
            // Filter within the original window, never pull in older records.
            for( size_t i = messages.size() - count; i < messages.size(); ++i ) {
                const game_message &msg = messages[i];
                if( recipient && msg.exclude_forward_to == recipient ) {
                    continue;
                }
                std::string text = msg.get_with_count();
                if( with_formatting ) {
                    if( !msg.is_recent( curmes ) ) {
                        text = remove_color_tags( text );
                    }
                    text = colorize( text, msg.get_color( curmes ) );
                }
                result.emplace_back( to_string_time_of_day( msg.timestamp_in_turns ), std::move( text ) );
            }
            return result;
        }

        /** Refresh the cooldown timers, removing elapsed ones and making new ones if needed.
         * @param message The current message that needs to be checked.
         * @param flags Flags pertaining to the message.
         */
        void refresh_cooldown( const game_message &message, const game_message_flags flags ) {
            // is cooldown used? (also checks for messages arriving here at game initialization: we don't care about them).
            if( message_cooldown <= 0 || message.turn() <= calendar::turn_zero ) {
                return;
            }

            // housekeeping: remove any cooldown message with an expired cooldown time from the cooldown queue.
            const time_point now = calendar::now( world );
            for( auto it = cooldown_templates.begin(); it != cooldown_templates.end(); ) {
                // number of turns elapsed since the cooldown started.
                const int turns = to_turns<int>( now - it->turn() );
                if( turns >= message_cooldown ) {
                    // time elapsed! remove it.
                    it = cooldown_templates.erase( it );
                } else {
                    ++it;
                }
            }

            // do not hide messages which bypasses cooldown.
            if( ( flags & gmf_bypass_cooldown ) != 0 ) {
                return;
            }

            // Is the message string already in the cooldown queue?
            // If it's not we must put it in the cooldown queue now, otherwise just increment the number of times we have seen it.
            const auto cooldown_message_it = std::find_if( cooldown_templates.begin(),
            cooldown_templates.end(), [&message]( game_message & cooldown_message ) -> bool {
                return cooldown_message.message == message.message;
            } );
            if( cooldown_message_it == cooldown_templates.end() ) {
                // push current message to cooldown message templates.
                cooldown_templates.emplace_back( message );
            } else {
                // increment the number of time we have seen this message.
                cooldown_message_it->cooldown_seen++;
            }
        }
};

messages_impl *ensure_impl( const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    const std::shared_ptr<ccb::sim::IWorldMessageBackend> &existing = world->messages().backend();
    if( existing ) {
        return static_cast<messages_impl *>( existing.get() );
    }
    std::shared_ptr<messages_impl> created = std::make_shared<messages_impl>();
    created->world = world;
    world->messages().set_backend( created );
    return created.get();
}

const messages_impl *peek_impl( const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    return static_cast<const messages_impl *>( world->messages().backend().get() );
}

bool message_exceeds_ttl( const ccb::sim::WorldRuntime *const world, const game_message &message )
{
    return world != nullptr && message_ttl > 0 &&
           message.timestamp_in_user_actions + message_ttl <= world->user_action_counter();
}

// Returns pairs of message log type id and untranslated name
const std::vector<std::pair<game_message_type, const char *>> &msg_type_and_names()
{
    static const std::vector<std::pair<game_message_type, const char *>> type_n_names = {
        { m_good, translate_marker_context( "message type", "good" ) },
        { m_bad, translate_marker_context( "message type", "bad" ) },
        { m_mixed, translate_marker_context( "message type", "mixed" ) },
        { m_warning, translate_marker_context( "message type", "warning" ) },
        { m_info, translate_marker_context( "message type", "info" ) },
        { m_neutral, translate_marker_context( "message type", "neutral" ) },
        { m_debug, translate_marker_context( "message type", "debug" ) },
    };
    return type_n_names;
}

} // namespace

namespace ccb::sim::messages
{

std::vector<std::pair<std::string, std::string>> recent(
            const WorldRuntime *const world, const size_t count, const bool formatted )
{
    const messages_impl *const impl = peek_impl( world );
    return impl != nullptr ? impl->recent_messages( count, formatted ) :
           std::vector<std::pair<std::string, std::string>>();
}

bool filter( debugmode::debug_filter type )
{
    return debug_mode && debugmode::enabled_filters.count( type ) == 1;
}

void serialize( const WorldRuntime *const world, JsonOut &json )
{
    const messages_impl *const impl = peek_impl( world );
    json.member( "player_messages" );
    json.start_object();
    if( impl != nullptr ) {
        json.member( "messages", impl->messages );
        json.member( "curmes", impl->curmes );
    } else {
        json.member( "messages", std::deque<game_message>() );
        json.member( "curmes", calendar::turn_zero );
    }
    json.end_object();
}

void deserialize( const WorldRuntime *const world, const JsonObject &json )
{
    messages_impl *const impl = ensure_impl( world );
    if( impl == nullptr || !json.has_member( "player_messages" ) ) {
        return;
    }

    JsonObject obj = json.get_object( "player_messages" );
    obj.read( "messages", impl->messages );
    obj.read( "curmes", impl->curmes );
}

void bind_world( const WorldRuntime *const world ) noexcept
{
    if( messages_impl *const impl = ensure_impl( world ) ) {
        impl->world = world;
    }
}

void push( const WorldRuntime *const world, std::string msg )
{
    if( messages_impl *const impl = ensure_impl( world ) ) {
        impl->add_msg_string( std::move( msg ) );
    }
}

void push( const WorldRuntime *const world, const game_message_params &params, std::string msg )
{
    if( messages_impl *const impl = ensure_impl( world ) ) {
        impl->add_msg_string( std::move( msg ), params );
    }
}

void emit_debug( const WorldRuntime *const world, const debugmode::debug_filter,
                 const std::string &msg )
{
    if( messages_impl *const impl = ensure_impl( world ) ) {
        impl->add_msg_string( std::string( msg ), m_debug, gmf_none );
    }
}

void observer( const WorldRuntime *const world, const game_message_params &params,
               std::string message, const std::optional<player_id> &owner )
{
    if( messages_impl *const impl = ensure_impl( world ) ) {
        impl->add_msg_string( std::move( message ), params.type, params.flags, owner );
    }
}

std::vector<std::pair<std::string, std::string>> recent_for_player(
            const WorldRuntime *const world, const size_t count, const player_id &recipient )
{
    const messages_impl *const impl = peek_impl( world );
    return impl != nullptr ? impl->recent_messages( count, false, recipient ) :
           std::vector<std::pair<std::string, std::string>>();
}

void clear( const WorldRuntime *const world )
{
    if( messages_impl *const impl = ensure_impl( world ) ) {
        impl->clear();
    }
}

void deactivate( const WorldRuntime *const world )
{
    if( messages_impl *const impl = ensure_impl( world ) ) {
        impl->deactivate();
    }
}

size_t size( const WorldRuntime *const world )
{
    const messages_impl *const impl = peek_impl( world );
    return impl != nullptr ? impl->size() : 0;
}

bool has_undisplayed( const WorldRuntime *const world )
{
    const messages_impl *const impl = peek_impl( world );
    return impl != nullptr && impl->has_undisplayed_messages();
}

void display( const WorldRuntime *const world )
{
    messages_impl *const impl = ensure_impl( world );
    if( impl == nullptr ) {
        return;
    }
    const time_point now = calendar::now( impl->world );
    std::vector<ccb::sim::prompts::GameplayMessageView> entries;
    const size_t msg_count = impl->messages.size();
    entries.reserve( msg_count );
    for( size_t i = 0; i < msg_count; ++i ) {
        const game_message &msg = impl->history( static_cast<int>( i ) );
        ccb::sim::prompts::GameplayMessageView entry;
        entry.text_with_count = msg.get_with_count();
        entry.elapsed_clipped = to_string_clipped(
                                    now - msg.timestamp_in_turns, clipped_align::right );
        entry.type = static_cast<int>( msg.type );
        entries.push_back( std::move( entry ) );
    }
    std::vector<std::pair<int, const char *>> msg_types;
    for( const auto &p : msg_type_and_names() ) {
        msg_types.emplace_back( static_cast<int>( p.first ), p.second );
    }
    ccb::sim::prompts::show_messages_dialog_view( entries, msg_types, log_from_top );
    impl->curmes = now;
}

std::vector<display_message_snapshot> snapshot(
    const WorldRuntime *const world, bool &out_log_from_top )
{
    out_log_from_top = log_from_top;
    messages_impl *const impl = ensure_impl( world );
    if( impl == nullptr || impl->messages.empty() ) {
        return {};
    }

    const time_point now = calendar::now( impl->world );
    std::vector<display_message_snapshot> entries;
    entries.reserve( impl->messages.size() );
    for( int i = static_cast<int>( impl->messages.size() ) - 1; i >= 0; --i ) {
        const game_message &m = impl->messages[i];
        if( message_exceeds_ttl( impl->world, m ) ) {
            break;
        }
        display_message_snapshot entry;
        entry.text_with_count = m.get_with_count();
        entry.color = m.get_color( impl->curmes );
        entry.is_recent = m.is_recent( impl->curmes );
        entry.in_cooldown = m.is_in_cooldown();
        entries.push_back( std::move( entry ) );
    }

    impl->curmes = now;
    return entries;
}

} // namespace ccb::sim::messages

// msg argument will not expand name place holders
void add_msg_if_player_sees( const ccb::sim::WorldRuntime *const world,
                             const tripoint_bub_ms &target, std::string msg )
{
    if( world == nullptr || world->active_map_context() == nullptr ||
        world->player_view() == nullptr ) {
        return;
    }
    const map &here = world->current_map();
    if( world->player_view()->sees( here, target ) ) {
        ccb::sim::messages::push( world, std::move( msg ) );
    }
}

void add_msg_if_player_sees( const tripoint_bub_ms &target, std::string msg )
{
    // WAVE2-CROSS-SHARD
    add_msg_if_player_sees( g != nullptr ? &g->runtime() : nullptr, target, std::move( msg ) );
}

void add_msg_if_player_sees( const Creature &target, std::string msg )
{
    const ccb::sim::WorldRuntime *const world = target.world();
    if( world == nullptr || world->active_map_context() == nullptr ||
        world->player_view() == nullptr ) {
        return;
    }
    const map &here = world->current_map();
    if( world->player_view()->sees( here, target ) ) {
        ccb::sim::messages::push( world, std::move( msg ) );
    }
}

void add_msg_if_player_sees( const ccb::sim::WorldRuntime *const world,
                             const tripoint_bub_ms &target,
                             const game_message_params &params, std::string msg )
{
    if( world == nullptr || world->active_map_context() == nullptr ||
        world->player_view() == nullptr ) {
        return;
    }
    const map &here = world->current_map();
    if( world->player_view()->sees( here, target ) ) {
        ccb::sim::messages::push( world, params, std::move( msg ) );
    }
}

void add_msg_if_player_sees( const tripoint_bub_ms &target, const game_message_params &params,
                             std::string msg )
{
    // WAVE2-CROSS-SHARD
    add_msg_if_player_sees( g != nullptr ? &g->runtime() : nullptr, target, params,
                            std::move( msg ) );
}

void add_msg_if_player_sees( const Creature &target, const game_message_params &params,
                             std::string msg )
{
    const ccb::sim::WorldRuntime *const world = target.world();
    if( world == nullptr || world->active_map_context() == nullptr ||
        world->player_view() == nullptr ) {
        return;
    }
    const map &here = world->current_map();
    if( world->player_view()->sees( here, target ) ) {
        ccb::sim::messages::push( world, params, std::move( msg ) );
    }
}
