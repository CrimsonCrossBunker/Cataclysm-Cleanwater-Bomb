#pragma once
#ifndef CATA_SRC_DOMAINS_DIALOGUE_TALK_TOPIC_H
#define CATA_SRC_DOMAINS_DIALOGUE_TALK_TOPIC_H

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/flat_set.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

class JsonArray;
class JsonObject;
struct dialogue;
struct talk_effect_t;
struct talk_response;

using talk_predicate = std::function<bool( const struct const_dialogue & )>;

/**
 * A dynamically generated line, spoken by the NPC.
 * Invoking the function operator with a dialogue reference returns the line.
 */
struct dynamic_line_t {
    private:
        std::function<std::string( dialogue & )> function;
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
 * An extended response containing the response and its gating condition.
 */
class json_talk_response
{
    private:
        talk_response actual_response;
        std::function<bool( const const_dialogue & )> condition;
        bool has_condition_ = false;
        bool is_switch = false;
        bool is_default = false;

        translation failure_explanation;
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
        bool gen_responses( dialogue &d, bool switch_done );
        bool gen_repeat_response( dialogue &d, const itype_id &item_id, bool switch_done ) const;
};

/**
 * A structure for generating repeated responses.
 */
class json_talk_repeat_response
{
    public:
        json_talk_repeat_response() = default;
        explicit json_talk_repeat_response( const JsonObject &jo, std::string_view src );
        bool is_npc = false;
        bool include_containers = false;
        std::vector<itype_id> for_item;
        std::vector<item_category_id> for_category;
        json_talk_response response;
};

class json_dynamic_line_effect
{
    private:
        std::function<bool( dialogue & )> condition;
        talk_effect_t effect;
        void configure( talk_predicate test, const std::string &id,
                        const std::optional<std::string> &sentinel );
    public:
        json_dynamic_line_effect( const JsonObject &jo, const std::string &id, std::string_view src );
        json_dynamic_line_effect( const talk_entry_rules &rules, const std::string &id );
        bool test_condition( dialogue &d ) const;
        void apply( dialogue &d ) const;
        std::map<std::string, std::string> debug_info;
};

/**
 * Loads talk_topic definitions and their contents.
 */
class json_talk_topic
{
    private:
        bool replace_built_in_responses = false;
        std::vector<json_talk_response> responses;
        dynamic_line_t dynamic_line;
        std::vector<json_dynamic_line_effect> speaker_effects;
        std::vector<json_talk_repeat_response> repeat_responses;

    public:
        json_talk_topic() = default;
        void load( const JsonObject &jo, std::string_view src, const talk_topic_rules *rules = nullptr );

        std::string get_dynamic_line( dialogue &d ) const;
        std::vector<json_dynamic_line_effect> get_speaker_effects() const;

        void check_consistency() const;
        bool gen_responses( dialogue &d );

        cata::flat_set<std::string> get_directly_reachable_topics( bool only_unconditional ) const;

        std::vector<json_talk_response> get_responses();
};

void unload_talk_topics();
void load_talk_topic( const JsonObject &jo, std::string_view src );
void load_ordered_talk_topic( const JsonObject &jo, std::string_view src,
                              const talk_topic_rules *rules );
void get_raw_debug_fields( const JsonObject &jo, std::map<std::string, std::string> &debug_info );

#endif // CATA_SRC_DOMAINS_DIALOGUE_TALK_TOPIC_H
