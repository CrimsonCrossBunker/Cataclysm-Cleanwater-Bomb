#pragma once
#ifndef CATA_SRC_DIALOGUE_H
#define CATA_SRC_DIALOGUE_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "domains/systems/cata_lazy.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "core/world_services_fwd.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/dialogue_tags.h"
#include "domains/systems/global_vars.h"
#include "domains/npc/npc_opinion.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"

/**
* A brief overview of how dialogues work:
* json_talk_topic loads talk_topic JSON fields (e.g. from data/json/npcs) into:
* 1) field-specific containers in json_talk_topic, such as json_talk_response or dynamic_line_t
* 2) the static map json_talk_topics, keyed by the "id" field
*
* dialogue::gen_responses() will call down to json_talk_response::gen_responses to fill dialogue::responses
* dialogue::dynamic_line() will construct the current talk_topic dynamic line
* dialogue::responses and dialogue::dynamic_line together are drawn in the dialogue window
* dialogue::opt will load the data into a dialogue_window UI
*/

class JsonArray;
class JsonObject;
class dialogue_window;
class martialart;
class mission;
class npc;
struct dialogue;

struct dialogue_option_line {
    nc_color color;
    std::string hotkey_desc;
    std::string text;
};

struct dialogue_debug_flags {
    bool show_dynamic_line_conditionals = true;
    bool show_dynamic_line_effects = true;
    bool show_response_conditionals = true;
    bool show_response_effects = true;
};

enum game_message_type : int;

enum talk_trial_type : unsigned char {
    TALK_TRIAL_NONE, // No challenge here!
    TALK_TRIAL_LIE, // Straight up lying
    TALK_TRIAL_PERSUADE, // Convince them
    TALK_TRIAL_INTIMIDATE, // Physical intimidation
    TALK_TRIAL_SKILL_CHECK, // Check a skill's current level against the difficulty
    TALK_TRIAL_CONDITION, // Some other condition
    NUM_TALK_TRIALS
};

enum dialogue_consequence : unsigned char {
    none = 0,
    hostile,
    helpless,
    action
};

using talkfunction_ptr = std::add_pointer_t<void ( npc & )>;
using dialogue_fun_ptr = std::add_pointer_t<void( npc & )>;

using trial_mod = std::pair<std::string, int>;

/**
 * If not TALK_TRIAL_NONE, it defines how to decide whether the responses succeeds (e.g. the
 * NPC believes the lie). The difficulty is a 0...100 percent chance of success (!), 100 means
 * always success, 0 means never. It is however affected by mutations/traits/bionics/etc. of
 * the player character.
 */
struct talk_trial {
    talk_trial_type type = TALK_TRIAL_NONE;
    int difficulty = 0;
    std::function<bool( const_dialogue const & )> condition;

    // If this talk_trial is skill check, this is the string ID of the skill that we check the level of.
    std::string skill_required;

    int calc_chance( const_dialogue const &d ) const;
    /**
     * Returns a user-friendly representation of @ref type
     */
    std::string name() const;
    std::vector<trial_mod> modifiers;
    explicit operator bool() const {
        return type != TALK_TRIAL_NONE;
    }
    /**
     * Roll for success or failure of this trial.
     */
    bool roll( dialogue &d ) const;

    talk_trial() = default;
    explicit talk_trial( const JsonObject & );
};
/**
* Holds talk_topic id, with optional item data.
* See json_talk_topic for JSON parsing.
*/
struct talk_topic {
    explicit talk_topic( std::string i, itype_id const &it = itype_id::NULL_ID(),
                         std::string r = {} )
        : id( std::move( i ) ), item_type( it ), reason( std::move( r ) ) {
    }

    std::string id;
    /** If we're talking about an item, this should be its type. */
    itype_id item_type = itype_id::NULL_ID();
    /** Reason for denying a request. */
    std::string reason;
};

/**
 * Defines what happens when the trial succeeds or fails. If trial is
 * TALK_TRIAL_NONE it always succeeds.
 */
struct talk_effect_t {
        /**
          * How (if at all) the NPCs opinion of the player character (@ref npc::op_of_u)
          * will change.
          */
        npc_opinion opinion;
        /**
          * How (if at all) the NPCs opinion of the player character (@ref npc::op_of_u)
          * will change.  These values are divisors of the mission value.
          */
        npc_opinion mission_opinion;
        /**
          * Topic to switch to. TALK_DONE ends the talking, TALK_NONE keeps the current topic.
          */
        talk_topic next_topic = talk_topic( "TALK_NONE" );

        talk_topic apply( dialogue &d )
        const;
        static void update_missions( dialogue &d );
        dialogue_consequence get_consequence( dialogue const &d ) const;

        /**
          * Sets an effect and consequence based on function pointer.
          */
        void set_effect( talkfunction_ptr );
        void set_effect( const talk_effect_fun_t & );
        void append_actions( const talk_effect_t &actions );
        /**
          * Sets an effect to a function object and consequence to explicitly given one.
          */
        void set_effect_consequence( const talk_effect_fun_t &fun, dialogue_consequence con );
        void set_effect_consequence( const std::function<void( npc &p )> &ptr, dialogue_consequence con );

        void load_effect( const JsonObject &jo, const std::string &member_name,
                          std::string_view src );
        void parse_sub_effect( const JsonObject &jo, std::string_view src );
        void parse_string_effect( const std::string &effect_id, const JsonObject &jo,
                                  std::string_view src );

        talk_effect_t() = default;
        explicit talk_effect_t( const JsonObject &, const std::string &, std::string_view src );

        /**
         * Functions that are called when the response is chosen.
         */
        std::vector<talk_effect_fun_t> effects;
    private:
        dialogue_consequence guaranteed_consequence = dialogue_consequence::none;
};

namespace dialogue_action
{
talk_effect_fun_t mission_item_reward( const std::string &id, int count,
                                       const std::string &container, bool group, bool preview );
talk_effect_fun_t::func remove_effects( bool is_npc, std::vector<str_or_var> old_effects,
                                        str_or_var target );
talk_effect_fun_t::func replace_mutation( bool is_npc, str_or_var new_trait,
        str_or_var new_variant );
talk_effect_fun_t::func remove_items( bool is_npc, str_or_var item_name );
talk_effect_fun_t::func set_ally_rule( str_or_var rule, bool enabled );
std::function<bool( dialogue & )> purchase_pet( str_or_var monster_type, dbl_or_var cost,
        dbl_or_var count, bool pacified, translation_or_var name );
std::function<bool( dialogue & )> transfer_items( str_or_var item_name, dbl_or_var count,
        dbl_or_var cost );
talk_effect_fun_t::func update_map( str_or_var update_id, str_or_var terrain );
talk_effect_fun_t::func record_time( var_info target );
talk_effect_fun_t::func notify_player( translation_or_var message, game_message_type severity );
std::function<bool( const dialogue & )> open_conversation( str_or_var topic );
talk_effect_fun_t::func set_actor_value( bool is_npc, std::string key,
        std::vector<std::string> choices );
talk_effect_fun_t::func record_turn( bool is_npc, std::string key );
talk_effect_fun_t::func clear_actor_value( bool is_npc, std::string key );
talk_effect_fun_t::func set_string( var_info target, std::vector<str_or_var> values,
                                    bool expand_tags );
talk_effect_fun_t::func set_translated_string( var_info target,
        std::vector<translation_or_var> values, bool expand_tags );
talk_effect_fun_t::func assign_mission( str_or_var mission, dbl_or_var deadline );
talk_effect_fun_t::func offer_mission( str_or_var mission_id );
talk_effect_fun_t::func finish_mission( str_or_var mission, bool success, std::optional<int> step );
talk_effect_fun_t::func set_first_topic( str_or_var topic );
talk_effect_fun_t::func adjust_faction_trust( dbl_or_var amount );
talk_effect_fun_t::func add_effect( bool is_npc, str_or_var effect, duration_or_var duration,
                                    str_or_var part, bool permanent, bool force, dbl_or_var intensity );
} // namespace dialogue_action

/**
 * Represents a response for a talk_topic.
 * The parametered constructor is not called directly, but rather from
 * json_talk_response to read response JSON
 */
struct talk_response {
    /**
     * What the player character says (literally). Should already be translated and will be
     * displayed.
     */
    std::string text;
    /*
     * Optional responses from a true/false test that defaults to true.
     */
    translation truetext;
    translation falsetext;
    std::function<bool( const_dialogue const & )> truefalse_condition;
    // Optional Platform selector evaluated when the response line is created.
    std::function<bool( dialogue & )> deferred_text_condition;

    talk_trial trial;
    /**
     * The following values are forwarded to the chatbin of the NPC (see @ref npc_chatbin).
     */

    //copy of json_talk_response::condition, optional
    std::function<bool( const_dialogue const & )> condition;

    //whether to display this response in normal gameplay even if condition is false
    bool show_always = false;
    //appended to response if condition fails or show_always/show_condition
    std::string show_reason;
    //show_always, but on show_condition being true
    std::function<bool( const_dialogue const & )> show_condition;

    //flag to hold result of show_anyways (not read from JSON)
    bool ignore_conditionals = false;

    mission *mission_selected = nullptr;
    int mission_selected_uid = -1;
    std::size_t mission_selected_generation = 0;
    skill_id skill;
    matype_id style;
    spell_id dialogue_spell;
    proficiency_id proficiency;

    talk_effect_t success;
    talk_effect_t failure;
    std::optional<std::uint64_t> lua_response_id;

    dialogue_option_line create_option_line( dialogue &d, const std::string &hotkey_short_desc = {},
                                             bool is_computer = false );
    std::set<dialogue_consequence> get_consequences( dialogue &d ) const;
    // debug: conditional / effect
    std::map<std::string, std::string> debug_info;

    talk_response();
    explicit talk_response( const JsonObject &, std::string_view );
};

/**
* A collection of talk_topics and talk_responses that make up a conversation.
*/
struct const_dialogue {
        virtual const_talker *const_actor( bool is_beta ) const;
        bool has_actor( bool is_beta ) const;

        const_dialogue() = default;
        virtual ~const_dialogue() = default;
        const_dialogue( const const_dialogue & );
        const_dialogue( const_dialogue &&d ) noexcept;
        const_dialogue &operator=( const const_dialogue & ) = delete;
        const_dialogue &operator=( const_dialogue &&d ) noexcept;
        const_dialogue(
            std::unique_ptr<const_talker> alpha_in, std::unique_ptr<const_talker> beta_in,
            const std::unordered_map<std::string, std::function<bool( const_dialogue const & )>> &cond = {},
            global_variables::impl_t const &ctx = {} );

        bool has_beta{};
        bool has_alpha{};

        mutable itype_id cur_item;
        mutable std::string reason;
        /** Missions that have been assigned by this npc to the player they currently speak to. */
        std::vector<mission *> missions_assigned;
        /** This dialogue is happening over a radio */
        bool by_radio = false;

        // Methods for setting/getting misc key/value pairs.
        void set_value( const std::string &key, diag_value value );
        template <typename... Args>
        void set_value( const std::string &key, Args... args ) {
            set_value( key, diag_value{ std::forward<Args>( args )... } );
        }
        void remove_value( const std::string &key );

        void set_conditional( const std::string &key,
                              const std::function<bool( const_dialogue const & )> &value );
        diag_value const &get_value( const std::string &key ) const;
        diag_value const *maybe_get_value( const std::string &key ) const;

        bool evaluate_conditional( const std::string &key, const_dialogue const &d ) const;

        global_variables::impl_t const &get_context() const;
        const std::unordered_map<std::string, std::function<bool( const_dialogue const & )>>
        &get_conditionals() const;
        void amend_callstack( const std::string &value );
        std::string get_callstack() const;

        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }

    private:
        std::unique_ptr<const_talker> alpha, beta;

        lazy<global_variables::impl_t> context;
        mutable std::string callstack;

        lazy<std::unordered_map<std::string, std::function<bool( const_dialogue const & )>>> conditionals;
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
};

enum class dialogue_start_result {
    not_started,
    rejected,
    started
};

struct dialogue_trade_request {
    std::string title;
    bool use_delegate = false;
    int service_cost = 0;
    std::function<bool()> can_fulfill = {};
    std::function<void()> fulfill = {};
};

struct dialogue_seminar_request {
    std::function<std::vector<std::pair<character_id, std::string>>()> candidates;
    std::function<bool( dialogue &, const std::vector<character_id> & )> enroll;
};

struct dialogue_item_offer_request {
    bool use_item = false;
};

using dialogue_remote_request = std::variant<dialogue_trade_request, dialogue_seminar_request,
      dialogue_item_offer_request>;

struct dialogue:
    public const_dialogue {
        /**
         * If true, we are done talking and the dialog ends.
         */
        bool done = false;
        std::vector<talk_topic> topic_stack;

        talk_topic opt( dialogue_window &d_win, const talk_topic &topic );
        dialogue() = default;
        ~dialogue() noexcept override;
        dialogue( const dialogue &d );
        dialogue( dialogue &&d ) noexcept;
        dialogue &operator = ( const dialogue & );
        dialogue &operator = ( dialogue &&d ) noexcept;
        dialogue( std::unique_ptr<talker> alpha_in, std::unique_ptr<talker> beta_in,
                  const std::unordered_map<std::string, std::function<bool( const_dialogue const & )>> &cond = {},
                  global_variables::impl_t const &ctx = {} );
        const_talker *const_actor( bool is_beta ) const override;
        talker *actor( bool is_beta ) const;

        // Native conversation lifecycle, shared by the local menu and server-owned
        // remote conversations. Topic/force overrides are trusted caller options.
        dialogue_start_result begin_conversation( bool radio_contact = false,
                const std::string &initial_topic = "", bool force_initial_topic = false );
        bool prepare_topic();
        const std::string &prepared_challenge() const {
            return prepared_challenge_;
        }
        bool advance_conversation( talk_topic next );
        void finish_conversation();

        void enable_remote_prompts() {
            remote_prompts_enabled_ = true;
        }
        bool request_remote_trade( dialogue_trade_request request );
        bool request_remote_seminar( dialogue_seminar_request request );
        std::optional<dialogue_remote_request> take_remote_request();
        std::string offer_item_to_interlocutor( bool use_item );

        std::string dynamic_line( const talk_topic &topic );
        void apply_speaker_effects( const talk_topic &the_topic );
        // Display name for the NPC in conversation history. Uses
        // remote_name from dialogue_window when set (intercom etc.),
        // falls back to NPC display name, empty if not a conversation.
        std::string speaker_name( bool is_not_conversation, const std::string &remote_name ) const;
        std::string speaker_name_headless() const;
        nc_color speaker_color() const;

        /**
         * Possible responses from the player character, filled in @ref gen_responses.
         */
        std::vector<talk_response> responses;
        void gen_responses( const talk_topic &topic );

        // A choice refers to one generated response list. Consumed, refreshed or copied
        // lists cannot execute an old choice. Transport must additionally bind its session.
        std::uint64_t response_revision() const {
            return response_revision_;
        }
        bool responses_pending() const {
            return responses_pending_;
        }
        bool conversation_active() const {
            return conversation_active_;
        }
        std::optional<talk_topic> select_response( std::size_t index, std::uint64_t revision,
                bool debug_allow_unavailable = false );
        std::optional<talk_topic> select_special_talk( const std::string &action,
                std::uint64_t revision, bool is_computer, bool is_not_conversation,
                bool is_remote );

        void set_session_retire_hook( std::function<void( dialogue & )> hook ) noexcept {
            session_retire_hook_ = std::move( hook );
        }

        // response conditional result cache
        std::vector<bool> response_condition_exists;
        std::vector<bool> response_condition_eval;

        // add an already-generated response to this dialogue's responses
        void add_gen_response( const talk_response &resp, bool insert_front, bool condition_exists = true,
                               bool condition_result = true, bool insert_before_standard_exits = false );

        void add_topic( const std::string &topic );
        void add_topic( const talk_topic &topic );

        bool debug_conditionals = true;
        bool debug_effects = true;
        bool debug_ignore_conditionals = false;

    private:
        void notify_session_retire() noexcept;
        std::function<void( dialogue & )> session_retire_hook_;
        std::uint64_t response_revision_ = 0;
        bool responses_pending_ = false;
        bool response_step_in_progress_ = false;
        bool conversation_active_ = false;
        bool conversation_step_in_progress_ = false;
        bool topic_prepared_ = false;
        bool remote_prompts_enabled_ = false;
        std::optional<dialogue_remote_request> remote_request_;
        bool queue_remote_request( dialogue_remote_request request );
        std::string prepared_challenge_;
        std::string last_topic_;
        // Reports whether the fallback native topic supplied the line, so overridden
        // Lua/JSON topics do not accidentally run a fallback topic's world action.
        std::string make_dynamic_line( const talk_topic &topic, bool &native_line );

        /**
         * The talker that speaks (almost certainly representing the avatar, ie get_avatar() )
         */
        std::unique_ptr<talker> alpha;
        /**
         * The talker responded to alpha, usually a talker_npc.
         */
        std::unique_ptr<talker> beta;

        /**
         * Add a simple response that switches the topic to the new one. If first == true, force
         * this topic to the front of the responses.
         */
        talk_response &add_response( const std::string &text, const std::string &r,
                                     bool first = false );
        /**
         * Add a response with the result TALK_DONE.
         */
        talk_response &add_response_done( const std::string &text );
        /**
         * Add a response with the result TALK_NONE.
         */
        talk_response &add_response_none( const std::string &text );
        /**
         * Add a simple response that switches the topic to the new one and executes the given
         * action. The response always succeeds. Consequence is based on function used.
         */
        talk_response &add_response( const std::string &text, const std::string &r,
                                     const dialogue_fun_ptr &effect_success, bool first = false );

        /**
         * Add a simple response that switches the topic to the new one and executes the given
         * action. The response always succeeds. Consequence must be explicitly specified.
         */
        talk_response &add_response( const std::string &text, const std::string &r,
                                     const std::function<void( npc & )> &effect_success,
                                     dialogue_consequence consequence, bool first = false );
        /**
         * Add a simple response that switches the topic to the new one and sets the currently
         * talked about mission to the given one. The mission pointer must be valid.
         */
        talk_response &add_response( const std::string &text, const std::string &r, mission *miss,
                                     bool first = false );
        /**
         * Add a simple response that switches the topic to the new one and sets the currently
         * talked about skill to the given one.
         */
        talk_response &add_response( const std::string &text, const std::string &r, const skill_id &skill,
                                     bool first = false );
        /**
         * Add a simple response that switches the topic to the new one and sets the currently
         * talked about proficiency to the given one.
         */
        talk_response &add_response( const std::string &text, const std::string &r,
                                     const proficiency_id &proficiency,
                                     bool first = false );
        /**
        * Add a simple response that switches the topic to the new one and sets the currently
        * talked about magic spell to the given one.
        */
        talk_response &add_response( const std::string &text, const std::string &r,
                                     const spell_id &sp, bool first = false );
        /**
         * Add a simple response that switches the topic to the new one and sets the currently
         * talked about martial art style to the given one.
         */
        talk_response &add_response( const std::string &text, const std::string &r,
                                     const martialart &style, bool first = false );
        /**
         * Add a simple response that switches the topic to the new one and sets the currently
         * talked about item type to the given one.
         */
        talk_response &add_response( const std::string &text, const std::string &r,
                                     const itype_id &item_type, bool first = false );

        int get_best_quit_response();

        /**
        * Outputs mildly formatted JSON data for either "dynamic_line" or "responses"
        * @param topic: the current talk_topic
        * @param responses: true = responses, false = dynamic line
        * @param do_response: if > -1, which response to get data for
        */
        std::vector<std::string> build_debug_info( const dialogue_debug_flags &flags,
                const talk_topic &topic, int do_response = -1 );
};

/**
 * A dynamically generated line, spoken by the NPC.
 * This struct only adds the constructors which will load the data from json
 * into a lambda, stored in the std::function object.
 * Invoking the function operator with a dialog reference (so the function can access the NPC)
 * returns the actual line.
 */
using talk_predicate = std::function<bool( const const_dialogue & )>;

struct dynamic_line_t {
    private:
        std::function < std::string( dialogue & ) > function;
        explicit dynamic_line_t( std::function<std::string( dialogue & )> function )
            : function( std::move( function ) ) {}

    public:
        dynamic_line_t() = default;
        explicit dynamic_line_t( const translation &line );
        explicit dynamic_line_t( const JsonObject &jo );
        explicit dynamic_line_t( const JsonArray &ja );
        static dynamic_line_t from_member( const JsonObject &jo, std::string_view member_name );
        static dynamic_line_t choose( std::vector<dynamic_line_t> lines );
        static dynamic_line_t join( std::vector<dynamic_line_t> lines );
        static dynamic_line_t gendered( std::string line, std::vector<std::string> subjects );
        static dynamic_line_t branch( talk_predicate test, dynamic_line_t yes, dynamic_line_t no );
        static dynamic_line_t hint();
        static dynamic_line_t use_reason();
        static dynamic_line_t list_faction_camp_sites();
        static dynamic_line_t callback( std::function<std::string( dialogue & )> fn ) {
            return dynamic_line_t( std::move( fn ) );
        }

        std::string operator()( dialogue &d ) const {
            if( !function ) {
                return std::string{};
            }
            return function( d );
        }
};

struct talk_response_rules {
    talk_predicate condition;
    talk_predicate show_condition;
    talk_predicate trial_condition;
    talk_predicate text_condition;
    std::optional<translation> false_text;
    std::optional<talk_effect_t> success_actions;
    std::optional<talk_effect_t> failure_actions;
};

struct talk_entry_rules {
    talk_predicate condition;
    talk_effect_t actions;
    std::optional<std::string> once;
};

struct talk_topic_rules {
    std::optional<dynamic_line_t> line;
    std::vector<talk_response_rules> responses;
    std::vector<talk_response_rules> repeats;
    std::vector<talk_entry_rules> on_enter;
};

/**
 * An extended response. It contains the response itself and a condition, so we can include the
 * response if, and only if the condition is met.
 */
class json_talk_response
{
    private:
        talk_response actual_response;
        std::function < bool( const_dialogue const & ) > condition;
        bool has_condition_ = false;
        bool is_switch = false;
        bool is_default = false;

        // this text appears if the conditions fail explaining why
        translation failure_explanation;
        // the topic to move to on failure
        std::string failure_topic;

        void load_condition( const JsonObject &jo, std::string_view src );

    public:
        json_talk_response() = default;
        explicit json_talk_response( const JsonObject &jo, std::string_view src );

        void set_rules( const talk_response_rules &rules );
        const talk_response &get_actual_response() const;
        bool has_condition() const {
            return has_condition_;
        }
        bool test_condition( dialogue &d ) const;
        bool show_anyways( dialogue &d ) const;
        /**
         * Callback from @ref json_talk_topic::gen_responses, see there.
         */
        bool gen_responses( dialogue &d, bool switch_done );
        bool gen_repeat_response( dialogue &d, const itype_id &item_id, bool switch_done ) const;
};

/**
 * A structure for generating repeated responses
 */
class json_talk_repeat_response
{
    public:
        json_talk_repeat_response() = default;
        explicit json_talk_repeat_response( const JsonObject &jo, std::string_view src );
        bool is_npc = false;
        bool include_containers = false;
        std::vector < itype_id > for_item;
        std::vector < item_category_id > for_category;
        json_talk_response response;
};

class json_dynamic_line_effect
{
    private:
        std::function < bool( dialogue & ) > condition;
        talk_effect_t effect;
        void configure( talk_predicate test, const std::string &id,
                        const std::optional<std::string> &sentinel );
    public:
        json_dynamic_line_effect( const JsonObject &jo, const std::string &id, std::string_view src );
        json_dynamic_line_effect( const talk_entry_rules &rules, const std::string &id );
        bool test_condition( dialogue &d ) const;
        void apply( dialogue &d ) const;
        // debug: conditional / effect
        std::map < std::string, std::string > debug_info;

};

/**
 * Loads talk_topic JSON objects and their contents; see json_talk_topic::load
 */
class json_talk_topic
{
    private:
        bool replace_built_in_responses = false;
        std::vector < json_talk_response > responses;
        dynamic_line_t dynamic_line;
        std::vector < json_dynamic_line_effect > speaker_effects;
        std::vector < json_talk_repeat_response > repeat_responses;

    public:
        json_talk_topic() = default;
        /**
         * Load data from json.
         * This will append responses (not change existing ones).
         * It will override dynamic_line and replace_built_in_responses if those entries
         * exist in the input, otherwise they will not be changed at all.
         */
        void load( const JsonObject &jo, std::string_view src, const talk_topic_rules *rules = nullptr );

        std::string get_dynamic_line( dialogue &d ) const;
        std::vector < json_dynamic_line_effect > get_speaker_effects() const;

        void check_consistency() const;
        /**
         * Callback from @ref dialogue::gen_responses, it should add the response from here
         * into the list of possible responses (that will be presented to the player).
         * It may add an arbitrary number of responses (including none at all).
         * @return true if built in response should excluded (not added). If false, built in
         * responses will be added (behind those added here).
         */
        bool gen_responses( dialogue &d );

        cata::flat_set < std::string > get_directly_reachable_topics( bool only_unconditional ) const;

        std::vector < json_talk_response > get_responses();
};

void unload_talk_topics();
void load_talk_topic( const JsonObject &jo, std::string_view src );
void load_ordered_talk_topic( const JsonObject &jo, std::string_view src,
                              const talk_topic_rules *rules );
void get_raw_debug_fields( const JsonObject &jo, std::map < std::string,
                           std::string > &debug_info );

#endif // CATA_SRC_DIALOGUE_H
