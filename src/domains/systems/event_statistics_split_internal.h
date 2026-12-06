#pragma once

#include <memory>
#include "sim/scripting/domain_content_registries.h"
#include <string>

#include "domains/systems/cata_variant.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/event.h"
#include "domains/systems/event_statistics.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/type_id.h"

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
