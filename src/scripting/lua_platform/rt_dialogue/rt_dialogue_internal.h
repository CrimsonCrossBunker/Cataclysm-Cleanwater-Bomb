#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_DIALOGUE_RT_DIALOGUE_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_DIALOGUE_RT_DIALOGUE_INTERNAL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/dialogue/dialogue.h" // IWYU pragma: export
#include "domains/dialogue/dialogue_helpers.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_dialogue.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_npc_services.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_runtime_internal.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/missions/mission_dialogue.h" // IWYU pragma: export
#include "domains/npc/npc_opinion.h" // IWYU pragma: export
#include "sim/prompts/scripting_prompt_port.h" // IWYU pragma: export

namespace cata::lua_platform
{
talk_topic invoke_platform_dialogue_response_callback(
    const std::weak_ptr<runtime> &weak_owner, const std::string &topic_id,
    const sol::protected_function &callback, ::dialogue &d, const talk_topic &fallback,
    bool trial_success );
void invoke_platform_dialogue_action_callback(
    const std::weak_ptr<runtime> &weak_owner, const std::string &topic_id,
    const cata::lua_platform::dialogue::dialogue_session_ptr &session,
    const sol::protected_function &callback, ::dialogue &d, bool trial_success );

namespace rt_dialogue_detail
{
using detail::callback_scope;
using detail::platform_callback_payload;
using detail::platform_callback_talker_to_lua;
using detail::platform_talker_to_lua;

constexpr std::size_t maximum_platform_dialogue_extensions = 8192;

constexpr std::size_t maximum_platform_dialogue_responses_per_topic = 1024;

constexpr std::size_t maximum_platform_dialogue_repeat_responses_per_topic = 1024;

using detail::callback_scope;

using detail::platform_callback_payload;

using detail::platform_callback_talker_to_lua;

using detail::platform_talker_to_lua;

using platform_dialogue_context = cata::lua_platform::dialogue::context;

struct declarative_platform_dialogue_topic_registration {
    std::shared_ptr<runtime> owner;
    const runtime::declarative_dialogue_topic *definition = nullptr;
};

struct declarative_platform_dialogue_response {
    talk_response response;
    bool condition_exists = false;
    bool condition_result = true;
    bool switch_response = false;
    bool default_response = false;
};

struct platform_dialogue_handler {
    std::shared_ptr<runtime> owner;
    std::string handler_id;
};

class scoped_ordered_dialogue_session
{
    public:
        explicit scoped_ordered_dialogue_session( ::dialogue &d )
            : dialogue_( d ),
              started_( !cata::lua_platform::dialogue::has_active_dialogue( d ) ) {
            if( started_ ) {
                cata::lua_platform::dialogue::begin_dialogue( dialogue_ );
            }
        }

        ~scoped_ordered_dialogue_session() {
            if( started_ ) {
                cata::lua_platform::dialogue::end_session( dialogue_ );
            }
        }

        scoped_ordered_dialogue_session( const scoped_ordered_dialogue_session & ) = delete;
        scoped_ordered_dialogue_session &operator=( const scoped_ordered_dialogue_session & ) = delete;

    private:
        ::dialogue &dialogue_;
        bool started_ = false;
};

struct ordered_dialogue_handler_lookup {
    std::shared_ptr<runtime> owner;
    sol::protected_function callback;
};


void require_canvas_color( const float r, const float g, const float b, const float a );
void require_canvas_string( const std::string_view value, const std::size_t maximum );
void require_presentation_text( const std::string_view value,
                                const std::string_view field,
                                const std::size_t maximum = maximum_presentation_text_bytes );
int canvas_dimension( const sol::table &options, const char *key, const int fallback );
int canvas_fps( const sol::table &options, const char *key, const int fallback );
std::string presentation_asset_path( const runtime &owner, const std::string &file );
std::vector<ccb::sim::prompts::ScriptingPresentationChoice> presentation_choices_from_lua(
    const sol::table &entries,
    const ccb::sim::WorldRuntime *world );
bool fits_native_int( const std::int64_t value );
bool valid_platform_dialogue_id( const std::string_view value );
void require_platform_dialogue_text( const std::string_view value,
                                     const std::string_view field );
std::shared_ptr<platform_dialogue_context> make_platform_dialogue_context(
    runtime &owner, ::dialogue &d, const std::string &topic_id,
    const bool allow_write = true,
    const bool response_action_phase = false );
scoped_npc_service_dialogue npc_services_for_callback( runtime &owner, ::dialogue &d,
        const std::string &topic_id );
void validate_platform_dialogue_descriptor_keys( const sol::table &descriptor,
        const std::set<std::string> &allowed, const std::string_view operation );
std::uint64_t next_platform_dialogue_registration_id( runtime &owner );
std::uint64_t register_platform_dialogue_topic( runtime &owner,
        const sol::table &descriptor );
std::uint64_t extend_platform_dialogue_topic( runtime &owner,
        const sol::table &descriptor );
std::optional<declarative_platform_dialogue_topic_registration>
find_declarative_platform_dialogue_topic( const std::string_view topic_id );
void report_declarative_platform_dialogue_error(
    const declarative_platform_dialogue_topic_registration &registration,
    const std::string_view topic_id, const std::string &error );
std::string evaluate_declarative_platform_dialogue_line(
    const declarative_platform_dialogue_topic_registration &registration,
    ::dialogue &d, const talk_topic &topic );
sol::object evaluate_declarative_platform_dialogue_responses(
    const std::shared_ptr<runtime> &owner, const sol::object &source,
    ::dialogue &d, const std::string &topic_id );
bool evaluate_platform_dialogue_boolean(
    const std::shared_ptr<runtime> &owner, ::dialogue &d,
    const std::string &topic_id, const sol::object &source,
    const std::string_view field );
dialogue_consequence platform_dialogue_consequence( const std::string &value );
npc_opinion platform_dialogue_opinion( const sol::object &source,
                                       const std::string_view field );
declarative_platform_dialogue_response declarative_platform_dialogue_response_from_table(
    const std::shared_ptr<runtime> &owner, const std::string &topic_id,
    ::dialogue &d, const sol::table &descriptor,
    const bool debug_ignore_conditionals, const bool repeat_response );
void add_declarative_platform_dialogue_response(
    ::dialogue &d, const std::shared_ptr<runtime> &owner,
    const std::string &topic_id, const sol::table &descriptor,
    const bool insert_before_standard_exits, const bool insert_front,
    const std::optional<itype_id> &repeat_item, bool &switch_done );
void add_declarative_platform_dialogue_responses(
    ::dialogue &d, const std::shared_ptr<runtime> &owner,
    const std::string &topic_id, const sol::object &responses_object,
    const bool insert_before_standard_exits, bool &switch_done );
void append_platform_dialogue_repeat_ids(
    const sol::table &descriptor, const char *singular_field,
    const char *plural_field, const std::string_view label,
    std::vector<std::string> &ids );
void add_declarative_platform_dialogue_repeat_responses(
    ::dialogue &d, const std::shared_ptr<runtime> &owner,
    const std::string &topic_id, const sol::object &source,
    const bool insert_before_standard_exits, bool &switch_done );
std::optional<platform_dialogue_handler> find_platform_dialogue_handler(
    const std::string_view topic_id );
sol::protected_function_result invoke_platform_dialogue_handler(
    const platform_dialogue_handler &registration, ::dialogue &d,
    const talk_topic &topic, const std::string_view phase );
void report_platform_dialogue_error( const platform_dialogue_handler &registration,
                                     const std::string_view topic_id,
                                     const std::string &error );
void add_platform_dialogue_response( ::dialogue &d, const std::string &text,
                                     const std::string &next_topic );
std::optional<ordered_dialogue_handler_lookup> lookup_ordered_dialogue_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const std::string_view kind );
template <typename OnResult>
bool invoke_ordered_live_dialogue_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const std::string_view kind, ::dialogue &d, const bool allow_write,
    OnResult &&on_result );
sol::table make_const_dialogue_predicate_context(
    runtime &owner, const const_dialogue &d,
    const std::shared_ptr<bool> &alive );
} // namespace rt_dialogue_detail
} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_DIALOGUE_RT_DIALOGUE_INTERNAL_H
