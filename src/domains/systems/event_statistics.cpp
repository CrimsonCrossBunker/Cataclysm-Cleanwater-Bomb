#include "domains/systems/event_statistics.h"

#include "domains/systems/clone_ptr.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_field_transformations.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hash_utils.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/output_text.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"

#include "domains/systems/event_statistics_split_internal.h"

// event_transformation and event_statistic are both objects defined in json
// and managed via generic_factory.
// They both use the pimpl idiom and dynamic polymorphism to support their
// implementation.
// Their values can be calculated directly, or watched for updates.
// To register something that watches for updates, call
// stats_tracker::add_watcher.
//
// The way watching works is as follows:
// - Each event_transformation and event_statistic has a corresponding state
//   object, which can be stored in the stats_tracker to hold the current
//   state of that transformation or statistic.
// - Also, the stats_tracker stores all the watchers; any object watching any
//   event type or the value of any transformation or statistic.
// - Each stat object will also register itself as a watcher for any event
//   type, transformation, or statistic it depends on.
// - When an event occurs, watchers of that event_type will be informed.
// - When stats are thus informed, they update their value if appropriate, and
//   inform the stats_tracker of the new value.
// - The stats_tracker then notifies watchers again in turn.
//
// In this way, the updates cascade to all relevant objects and ultimately the
// end-users (also in the form of watchers) are informed.  For example, an
// achievement might watch in this way so that it can trigger itself when its
// conditions become true.

namespace
{

generic_factory<event_transformation> event_transformation_factory( "event_transformation" );
generic_factory<event_statistic> event_statistic_factory( "event_statistic" );
generic_factory<score> score_factory( "score" );

} // namespace

generic_factory<score> &ccb::domains::registries::score_registry()
{
    return score_factory;
}

generic_factory<event_transformation> &
ccb::domains::registries::event_transformation_registry()
{
    return event_transformation_factory;
}

generic_factory<event_statistic> &ccb::domains::registries::event_statistic_registry()
{
    return event_statistic_factory;
}

template<>
const event_transformation &string_id<event_transformation>::obj() const
{
    return event_transformation_factory.obj( *this );
}

template<>
bool string_id<event_transformation>::is_valid() const
{
    return event_transformation_factory.is_valid( *this );
}

void event_transformation::load_transformation( const JsonObject &jo, const std::string &src )
{
    event_transformation_factory.load( jo, src );
}

void event_transformation::finalize_all()
{
    event_transformation_factory.finalize();
}

void event_transformation::check_consistency()
{
    event_transformation_factory.check();
}

const std::vector<event_transformation> &event_transformation::get_all()
{
    return event_transformation_factory.get_all();
}

void event_transformation::reset()
{
    event_transformation_factory.reset();
}

template<>
const event_statistic &string_id<event_statistic>::obj() const
{
    return event_statistic_factory.obj( *this );
}

template<>
bool string_id<event_statistic>::is_valid() const
{
    return event_statistic_factory.is_valid( *this );
}

void event_statistic::load_statistic( const JsonObject &jo, const std::string &src )
{
    event_statistic_factory.load( jo, src );
}

void event_statistic::finalize_all()
{
    event_statistic_factory.finalize();
}

void event_statistic::check_consistency()
{
    event_statistic_factory.check();
}

const std::vector<event_statistic> &event_statistic::get_all()
{
    return event_statistic_factory.get_all();
}

void event_statistic::reset()
{
    event_statistic_factory.reset();
}

template<>
const score &string_id<score>::obj() const
{
    return score_factory.obj( *this );
}

template<>
bool string_id<score>::is_valid() const
{
    return score_factory.is_valid( *this );
}

void score::finalize_all()
{
    score_factory.finalize();
}

void score::load_score( const JsonObject &jo, const std::string &src )
{
    score_factory.load( jo, src );
}

void score::check_consistency()
{
    score_factory.check();
}

const std::vector<score> &score::get_all()
{
    return score_factory.get_all();
}

void score::reset()
{
    score_factory.reset();
}

namespace
{
struct event_type_event_source : ccb::internal::event_statistics_split::event_source {
    explicit event_type_event_source( event_type t ) : type( t ) {}

    event_type type;

    event_multiset get( stats_tracker &stats ) const override {
        return stats.get_events( type );
    }

    std::string debug_description() const override {
        return "event type " + io::enum_to_string( type );
    }

    bool is_game_start() const override {
        return type == event_type::game_start;
    }

    void add_watcher( stats_tracker &stats, event_multiset_watcher *watcher ) const override {
        stats.add_watcher( type, watcher );
    }

    cata::event::fields_type fields() const override {
        return cata::event::get_fields( type );
    }

    monotonically monotonicity() const override {
        return monotonically::increasing;
    }

    std::unique_ptr<ccb::internal::event_statistics_split::event_source> clone() const override {
        return std::make_unique<event_type_event_source>( *this );
    }
};

struct event_transformation_event_source : ccb::internal::event_statistics_split::event_source {
    explicit event_transformation_event_source( const string_id<event_transformation> &t ) :
        transformation( t ) {}

    string_id<event_transformation> transformation;

    event_multiset get( stats_tracker &stats ) const override {
        return stats.get_events( transformation );
    }

    std::string debug_description() const override {
        return "event_transformation " + transformation->id.str();
    }

    bool is_game_start() const override {
        return false;
    }

    void add_watcher( stats_tracker &stats, event_multiset_watcher *watcher ) const override {
        stats.add_watcher( transformation, watcher );
    }

    cata::event::fields_type fields() const override {
        return transformation->fields();
    }

    monotonically monotonicity() const override {
        return transformation->monotonicity();
    }

    std::unique_ptr<ccb::internal::event_statistics_split::event_source> clone() const override {
        return std::make_unique<event_transformation_event_source>( *this );
    }
};
} // namespace

namespace ccb::internal::event_statistics_split
{
std::unique_ptr<event_source> event_source::load( const JsonObject &jo )
{
    if( jo.has_member( "event_type" ) == jo.has_member( "event_transformation" ) ) {
        jo.throw_error( "Must specify exactly one of 'event_type' or 'event_transformation'" );
    }
    if( jo.has_member( "event_type" ) ) {
        event_type type = event_type::num_event_types;
        jo.read( "event_type", type, true );
        return std::make_unique<event_type_event_source>( type );
    } else {
        string_id<event_transformation> transformation;
        jo.read( "event_transformation", transformation, true );
        return std::make_unique<event_transformation_event_source>( transformation );
    }
}

std::unique_ptr<event_source> make_platform_event_source(
    const ccb::domains::registries::EventSourceNativeDefinition &definition )
{
    if( definition.kind == "event_type" ) {
        return std::make_unique<event_type_event_source>(
                   io::string_to_enum<event_type>( definition.id ) );
    }
    if( definition.kind == "event_transformation" ) {
        return std::make_unique<event_transformation_event_source>(
                   string_id<event_transformation>( definition.id ) );
    }
    throw std::runtime_error( "event source must use event_type or event_transformation" );
}
} // namespace ccb::internal::event_statistics_split

namespace ccb::domains::registries
{

struct EventTransformationSnapshot {
    std::optional<event_transformation> value;
};

struct EventStatisticSnapshot {
    std::optional<event_statistic> value;
};

std::shared_ptr<EventTransformationSnapshot> snapshot_event_transformation(
    const std::string &id )
{
    auto snapshot = std::make_shared<EventTransformationSnapshot>();
    const string_id<event_transformation> native_id( id );
    if( native_id.is_valid() ) {
        snapshot->value = event_transformation_factory.obj( native_id );
    }
    return snapshot;
}

void register_event_transformation(
    const EventTransformationNativeDefinition &definition,
    const std::string &owner )
{
    event_transformation native = make_event_transformation( definition );
    const string_id<event_transformation> id( definition.id );
    native.src.clear();
    native.src.emplace_back( id, mod_id( owner ) );
    event_transformation_factory.insert( native );
}

void restore_event_transformation(
    const std::string &id,
    const std::shared_ptr<EventTransformationSnapshot> &snapshot )
{
    const string_id<event_transformation> native_id( id );
    if( snapshot != nullptr && snapshot->value ) {
        event_transformation_factory.restore( *snapshot->value );
    } else {
        event_transformation_factory.erase( native_id );
    }
}

void finalize_event_transformations()
{
    event_transformation_factory.finalize();
}

std::shared_ptr<EventStatisticSnapshot> snapshot_event_statistic(
    const std::string &id )
{
    auto snapshot = std::make_shared<EventStatisticSnapshot>();
    const event_statistic_id native_id( id );
    if( native_id.is_valid() ) {
        snapshot->value = event_statistic_factory.obj( native_id );
    }
    return snapshot;
}

void register_event_statistic(
    const EventStatisticNativeDefinition &definition,
    const std::string &owner )
{
    event_statistic native = make_event_statistic( definition );
    const event_statistic_id id( definition.id );
    native.src.clear();
    native.src.emplace_back( id, mod_id( owner ) );
    event_statistic_factory.insert( native );
}

void restore_event_statistic(
    const std::string &id,
    const std::shared_ptr<EventStatisticSnapshot> &snapshot )
{
    const event_statistic_id native_id( id );
    if( snapshot != nullptr && snapshot->value ) {
        event_statistic_factory.restore( *snapshot->value );
    } else {
        event_statistic_factory.erase( native_id );
    }
}

void finalize_event_statistics()
{
    event_statistic_factory.finalize();
}

} // namespace ccb::domains::registries

std::string score::description( stats_tracker &stats ) const
{
    cata_variant val = value( stats );
    std::string value_string = value( stats ).get_string();
    std::string desc;
    if( val.type() == cata_variant_type::int_ ) {
        desc = stat_->description().translated( val.get<int>() );
    } else {
        desc = stat_->description().translated();
    }
    if( description_.empty() ) {
        //~ Default format for scores.  %1$s is statistic description; %2$s is value.
        return string_format( _( "%2$s %1$s" ), desc, value_string );
    } else {
        return string_format( desc, value_string );
    }
}

cata_variant score::value( stats_tracker &stats ) const
{
    return stats.value_of( stat_ );
}

void score::load( const JsonObject &jo, std::string_view )
{
    optional( jo, was_loaded, "description", description_ );
    mandatory( jo, was_loaded, "statistic", stat_ );
}

void score::check() const
{
    if( !stat_.is_valid() ) {
        debugmsg( "score %s refers to invalid statistic %s", id.str(), stat_.str() );
    }
}
