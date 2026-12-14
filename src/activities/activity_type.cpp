#include "activities/activity_type.h"
#include "sim/scripting/domain_content_registries.h" // IWYU pragma: keep

#include "domains/systems/translation.h"
#include <map>
#include <string>
#include <unordered_map>
#include <utility>

#include "activities/activity_actor.h"
#include "domains/game/init.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"

// activity_type functions
struct ccb::domains::registries::activity_type_catalog_state {
    std::map< activity_id, activity_type > all;
};

namespace
{
std::map< activity_id, activity_type > &activity_type_all()
{
    return DynamicDataLoader::get_instance()
           .domain_state<ccb::domains::registries::activity_type_catalog_state>().all;
}
} // namespace

std::optional<activity_type> ccb::domains::registries::activity_type_registry_get(
    const activity_id &id )
{
    const auto &all = activity_type_all();
    const auto found = all.find( id );
    return found == all.end() ? std::nullopt :
           std::optional<activity_type>( found->second );
}

void ccb::domains::registries::activity_type_registry_set( const activity_type &value )
{
    activity_type_all()[value.id()] = value;
}

void ccb::domains::registries::activity_type_registry_erase( const activity_id &id )
{
    activity_type_all().erase( id );
}

/** @relates string_id */
template<>
const activity_type &string_id<activity_type>::obj() const
{
    const auto &all = activity_type_all();
    const auto found = all.find( *this );
    if( found == all.end() ) {
        debugmsg( "Tried to get invalid activity_type: %s", c_str() );
        static const activity_type null_activity_type {};
        return null_activity_type;
    }
    return found->second;
}

template<>
bool string_id<activity_type>::is_valid() const
{
    const auto &all = activity_type_all();
    return all.find( *this ) != all.end();
}

namespace io
{
template<>
std::string enum_to_string<based_on_type>( based_on_type data )
{
    switch( data ) {
        // *INDENT-OFF*
        case based_on_type::TIME: return "time";
        case based_on_type::SPEED: return "speed";
        case based_on_type::NEITHER: return "neither";
        // *INDENT-ON*
        default:
            cata_fatal( "Invalid based_on_type in enum_to_string" );
    }
}

template<>
std::string enum_to_string<distraction_type>( distraction_type data )
{
    switch( data ) {
        // *INDENT-OFF*
        case distraction_type::noise: return "noise";
        case distraction_type::pain: return "pain";
        case distraction_type::attacked: return "attacked";
        case distraction_type::hostile_spotted_far: return "hostile_spotted_far";
        case distraction_type::hostile_spotted_near: return "hostile_spotted_near";
        case distraction_type::talked_to: return "talked_to";
        case distraction_type::asthma: return "asthma";
        case distraction_type::motion_alarm: return "motion_alarm";
        case distraction_type::weather_change: return "weather_change";
        case distraction_type::portal_storm_popup: return "portal_storm_popup";
        case distraction_type::eoc: return "eoc";
        case distraction_type::dangerous_field: return "dangerous_field";
        case distraction_type::hunger: return "hunger";
        case distraction_type::thirst: return "thirst";
        case distraction_type::temperature: return "temperature";
        case distraction_type::mutation: return "mutation";
        case distraction_type::oxygen: return "oxygen";
        case distraction_type::withdrawal: return "withdrawal";
        case distraction_type::craft_step_complete: return "craft_step_complete";
        // *INDENT-ON*
        default:
            cata_fatal( "Invalid distraction_type in enum_to_string" );
    }
}
}  // namespace io

void activity_type::load( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "id", id_ );
    optional( jo, was_loaded, "rooted", rooted_, false );
    optional( jo, was_loaded, "verb", verb_, to_translation( "THIS IS A BUG" ) );
    optional( jo, was_loaded, "interruptable", interruptable_, true );
    optional( jo, was_loaded, "interruptable_with_kb", interruptable_with_kb_, true );
    optional( jo, was_loaded, "can_resume", can_resume_, true );
    optional( jo, was_loaded, "multi_activity", multi_activity_, false );
    optional( jo, was_loaded, "fetch_items_to_zone", fetch_items_to_zone_, true );
    optional( jo, was_loaded, "refuel_fires", refuel_fires, false );
    optional( jo, was_loaded, "auto_needs", auto_needs, false );
    optional( jo, was_loaded, "mute_npc_completion", mute_npc_completion, false );
    optional( jo, was_loaded, "ignored_distractions", default_ignored_distractions_ );
    optional( jo, was_loaded, "based_on", based_on_ );
    mandatory( jo, was_loaded, "activity_level", activity_level, activity_level_reader{} );
}

void activity_type::load_all( const JsonObject &jo )
{
    activity_type result;
    result.load( jo );
    // FIXME: use generic factory
    result.was_loaded = true;

    auto &all = activity_type_all();
    if( all.count( result.id_ ) ) {
        debugmsg( "Redefinition of %s", result.id_.c_str() );
    } else {
        all.emplace( result.id_, result );
    }
}

void activity_type::check_consistency()
{
    for( const auto &pair : activity_type_all() ) {
        if( pair.second.verb_.empty() ) {
            debugmsg( "%s doesn't have a verb", pair.first.c_str() );
        }
        const bool has_actor = activity_actors::deserialize_functions.find( pair.second.id_ ) !=
                               activity_actors::deserialize_functions.end();

        if( pair.second.based_on_ == based_on_type::NEITHER &&
            !has_actor && !pair.second.has_lua_turn_handler() ) {
            debugmsg( "%s needs an activity actor or Lua turn handler if it's not based on time or speed.",
                      pair.second.id_.c_str() );
        }
    }
}

void activity_type::reset()
{
    if( auto *state = DynamicDataLoader::get_instance()
                      .find_domain_state<ccb::domains::registries::activity_type_catalog_state>() ) {
        state->all.clear();
    }
}

std::string activity_type::stop_phrase() const
{
    return string_format( _( "Stop %s?" ), verb_ );
}
