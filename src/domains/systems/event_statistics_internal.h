#pragma once

#include <memory> // IWYU pragma: export
#include "sim/scripting/domain_content_registries.h" // IWYU pragma: export
#include <string> // IWYU pragma: export

#include "domains/systems/cata_variant.h" // IWYU pragma: export
#include "domains/systems/clone_ptr.h" // IWYU pragma: export
#include "domains/systems/event.h" // IWYU pragma: export
#include "domains/systems/event_statistics.h" // IWYU pragma: export
#include "domains/systems/stats_tracker.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

class JsonObject;
enum class monotonically : int;

class event_transformation::impl
{
    public:
        virtual ~impl() = default;
        virtual event_multiset initialize( stats_tracker & ) const = 0;
        virtual std::unique_ptr<stats_tracker_state> watch( stats_tracker & ) const = 0;
        virtual void check( const std::string &/*name*/ ) const {}
        virtual cata::event::fields_type fields() const = 0;
        virtual monotonically monotonicity() const = 0;
        virtual std::unique_ptr<impl> clone() const = 0;
};

class event_statistic::impl
{
    public:
        virtual ~impl() = default;
        virtual cata_variant value( stats_tracker & ) const = 0;
        virtual std::unique_ptr<stats_tracker_state> watch( stats_tracker & ) const = 0;
        virtual void check( const std::string &/*name*/ ) const {}
        virtual cata_variant_type type() const = 0;
        virtual monotonically monotonicity() const = 0;
        virtual std::unique_ptr<impl> clone() const = 0;
};

namespace ccb::internal::event_statistics_split
{
struct event_source {
    static std::unique_ptr<event_source> load( const JsonObject &jo );

    virtual ~event_source() = default;

    virtual event_multiset get( stats_tracker &stats ) const = 0;
    virtual std::string debug_description() const = 0;
    virtual bool is_game_start() const = 0;
    virtual void add_watcher( stats_tracker &stats, event_multiset_watcher *watcher ) const = 0;
    virtual cata::event::fields_type fields() const = 0;
    virtual monotonically monotonicity() const = 0;
    virtual std::unique_ptr<event_source> clone() const = 0;
};

std::unique_ptr<event_source> make_platform_event_source(
    const ccb::domains::registries::EventSourceNativeDefinition &definition );
} // namespace ccb::internal::event_statistics_split
