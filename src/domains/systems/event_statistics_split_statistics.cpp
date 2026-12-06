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

namespace
{
struct event_statistic_count : event_statistic::impl {
    event_statistic_count( const string_id<event_statistic> &i, std::unique_ptr<ccb::internal::event_statistics_split::event_source> s ) :
        id( i ),
        source( std::move( s ) )
    {}

    string_id<event_statistic> id;
    cata::clone_ptr<ccb::internal::event_statistics_split::event_source> source;

    cata_variant value( stats_tracker &stats ) const override {
        int count = source->get( stats ).count();
        return cata_variant::make<cata_variant_type::int_>( count );
    }

    struct state : stats_tracker_value_state, event_multiset_watcher {
        state( const event_statistic_count *s, stats_tracker &stats ) :
            stat( s ),
            value( s->value( stats ) ),
            value_int( value.get<int>() ) {
            stat->source->add_watcher( stats, this );
        }

        void event_added( const cata::event &, stats_tracker &stats ) override {
            ++value_int;
            value = cata_variant( value_int );
            stats.stat_value_changed( stat->id, value );
        }

        void events_reset( const event_multiset &new_set, stats_tracker &stats ) override {
            value_int = new_set.count();
            value = cata_variant( value_int );
            stats.stat_value_changed( stat->id, value );
        }

        const cata_variant &get_value() const override {
            return value;
        }

        const event_statistic_count *stat;
        cata_variant value;
        int value_int;
    };

    std::unique_ptr<stats_tracker_state> watch( stats_tracker &stats ) const override {
        return std::make_unique<state>( this, stats );
    }

    cata_variant_type type() const override {
        return cata_variant_type::int_;
    }

    monotonically monotonicity() const override {
        return monotonically::increasing;
    }

    std::unique_ptr<impl> clone() const override {
        return std::make_unique<event_statistic_count>( *this );
    }
};

// A bunch of the event_statistic derived classes below share in common that
// they operate on a single field of some ccb::internal::event_statistics_split::event_source.  Use this intermediate
// derived class to contain the common code from those
template<bool IntField>
struct event_statistic_field_summary : event_statistic::impl {
    event_statistic_field_summary(
        const string_id<event_statistic> &i, std::unique_ptr<ccb::internal::event_statistics_split::event_source> s,
        const std::string &f
    ) : id( i ), source( std::move( s ) ), field( f )
    {}

    string_id<event_statistic> id;
    cata::clone_ptr<ccb::internal::event_statistics_split::event_source> source;
    std::string field;

    void check( const std::string &name ) const override {
        cata::event::fields_type event_fields = source->fields();
        auto it = event_fields.find( field );
        if( it == event_fields.end() ) {
            auto get_first = []( const std::pair<const std::string, cata_variant_type> &p ) {
                return p.first;
            };
            debugmsg( "event_statistic %s refers to field %s in event source %s, but that source "
                      "has no such field.  Its fields are %s.",
                      name, field, source->debug_description(),
                      enumerate_as_string( event_fields, get_first ) );
        } else if( IntField && it->second != cata_variant_type::int_ ) {
            debugmsg( "event_statistic %s refers to field %s in event source %s, and uses that "
                      "field as if it were an int, but in fact that field has type %s.",
                      name, field, source->debug_description(),
                      io::enum_to_string( it->second ) );
        }
    }

    cata_variant_type type() const override {
        if( IntField ) {
            return cata_variant_type::int_;
        } else {
            cata::event::fields_type source_fields = source->fields();
            auto it = source_fields.find( field );
            if( it == source_fields.end() ) {
                return cata_variant_type::void_;
            } else {
                return it->second;
            }
        }
    }
};

struct event_statistic_total : event_statistic_field_summary<true> {
    using event_statistic_field_summary::event_statistic_field_summary;

    cata_variant value( stats_tracker &stats ) const override {
        int total = source->get( stats ).total( field );
        return cata_variant::make<cata_variant_type::int_>( total );
    }

    struct state : stats_tracker_value_state, event_multiset_watcher {
        state( const event_statistic_total *s, stats_tracker &stats ) :
            stat( s ),
            value( s->value( stats ) ),
            value_int( value.get<int>() ) {
            stat->source->add_watcher( stats, this );
        }

        void event_added( const cata::event &e, stats_tracker &stats ) override {
            value_int += e.get<int>( stat->field );
            value = cata_variant( value_int );
            stats.stat_value_changed( stat->id, cata_variant( value ) );
        }

        void events_reset( const event_multiset &new_set, stats_tracker &stats ) override {
            value_int = new_set.total( stat->field );
            value = cata_variant( value_int );
            stats.stat_value_changed( stat->id, cata_variant( value ) );
        }

        const cata_variant &get_value() const override {
            return value;
        }

        const event_statistic_total *stat;
        cata_variant value;
        int value_int;
    };

    std::unique_ptr<stats_tracker_state> watch( stats_tracker &stats ) const override {
        return std::make_unique<state>( this, stats );
    }

    monotonically monotonicity() const override {
        return source->monotonicity();
    }

    std::unique_ptr<impl> clone() const override {
        return std::make_unique<event_statistic_total>( *this );
    }
};

struct event_statistic_maximum : event_statistic_field_summary<true> {
    using event_statistic_field_summary::event_statistic_field_summary;

    cata_variant value( stats_tracker &stats ) const override {
        int maximum = source->get( stats ).maximum( field );
        return cata_variant::make<cata_variant_type::int_>( maximum );
    }

    struct state : stats_tracker_value_state, event_multiset_watcher {
        state( const event_statistic_maximum *s, stats_tracker &stats ) :
            stat( s ),
            value( s->value( stats ) ),
            value_int( value.get<int>() ) {
            stat->source->add_watcher( stats, this );
        }

        void event_added( const cata::event &e, stats_tracker &stats ) override {
            const int new_value = std::max( e.get<int>( stat->field ), value_int );
            if( new_value != value_int ) {
                value_int = new_value;
                value = cata_variant( value_int );
                stats.stat_value_changed( stat->id, cata_variant( value ) );
            }
        }

        void events_reset( const event_multiset &new_set, stats_tracker &stats ) override {
            value_int = new_set.maximum( stat->field );
            value = cata_variant( value_int );
            stats.stat_value_changed( stat->id, cata_variant( value ) );
        }

        const cata_variant &get_value() const override {
            return value;
        }

        const event_statistic_maximum *stat;
        cata_variant value;
        int value_int;
    };

    std::unique_ptr<stats_tracker_state> watch( stats_tracker &stats ) const override {
        return std::make_unique<state>( this, stats );
    }

    monotonically monotonicity() const override {
        return source->monotonicity();
    }

    std::unique_ptr<impl> clone() const override {
        return std::make_unique<event_statistic_maximum>( *this );
    }
};

struct event_statistic_minimum : event_statistic_field_summary<true> {
    using event_statistic_field_summary::event_statistic_field_summary;

    cata_variant value( stats_tracker &stats ) const override {
        int minimum = source->get( stats ).minimum( field );
        return cata_variant::make<cata_variant_type::int_>( minimum );
    }

    struct state : stats_tracker_value_state, event_multiset_watcher {
        state( const event_statistic_minimum *s, stats_tracker &stats ) :
            stat( s ),
            value( s->value( stats ) ),
            value_int( value.get<int>() ) {
            stat->source->add_watcher( stats, this );
        }

        void event_added( const cata::event &e, stats_tracker &stats ) override {
            const int new_value = std::min( e.get<int>( stat->field ), value_int );
            if( new_value != value_int ) {
                value_int = new_value;
                value = cata_variant( value_int );
                stats.stat_value_changed( stat->id, cata_variant( value ) );
            }
        }

        void events_reset( const event_multiset &new_set, stats_tracker &stats ) override {
            value_int = new_set.minimum( stat->field );
            value = cata_variant( value_int );
            stats.stat_value_changed( stat->id, cata_variant( value ) );
        }

        const cata_variant &get_value() const override {
            return value;
        }

        const event_statistic_minimum *stat;
        cata_variant value;
        int value_int;
    };

    std::unique_ptr<stats_tracker_state> watch( stats_tracker &stats ) const override {
        return std::make_unique<state>( this, stats );
    }

    monotonically monotonicity() const override {
        // If the source is increasing (adding more events)
        if( is_increasing( source->monotonicity() ) ) {
            // Then the minimum value will be decreasing
            return monotonically::decreasing;
        } else {
            return monotonically::unknown;
        }
    }

    std::unique_ptr<impl> clone() const override {
        return std::make_unique<event_statistic_minimum>( *this );
    }
};

struct event_statistic_unique_value : event_statistic_field_summary<false> {
    using event_statistic_field_summary::event_statistic_field_summary;

    cata_variant value( stats_tracker &stats ) const override {
        const event_multiset::summaries_type summaries = source->get( stats ).counts();
        if( summaries.size() != 1 ) {
            return cata_variant();
        }

        const cata::event::data_type &d = summaries.begin()->first;
        auto it = d.find( field );
        if( it == d.end() ) {
            return cata_variant();
        }
        return it->second;
    }

    struct state : stats_tracker_value_state, event_multiset_watcher {
        state( const event_statistic_unique_value *s, stats_tracker &stats ) :
            stat( s ) {
            init( stats );
            stat->source->add_watcher( stats, this );
        }

        void init( stats_tracker &stats ) {
            count = stat->source->get( stats ).count();
            value = stat->value( stats );
        }

        void event_added( const cata::event &e, stats_tracker &stats ) override {
            ++count;
            if( count == 1 ) {
                value = e.get_variant_or_void( stat->field );
            } else if( count == 2 ) {
                value = cata_variant();
            } else {
                return;
            }
            stats.stat_value_changed( stat->id, value );
        }

        void events_reset( const event_multiset &, stats_tracker &stats ) override {
            init( stats );
            stats.stat_value_changed( stat->id, value );
        }

        const cata_variant &get_value() const override {
            return value;
        }

        const event_statistic_unique_value *stat;
        int count = 0;
        cata_variant value;
    };

    std::unique_ptr<stats_tracker_state> watch( stats_tracker &stats ) const override {
        return std::make_unique<state>( this, stats );
    }

    monotonically monotonicity() const override {
        if( source->is_game_start() ) {
            return monotonically::constant;
        } else {
            return monotonically::unknown;
        }
    }

    std::unique_ptr<impl> clone() const override {
        return std::make_unique<event_statistic_unique_value>( *this );
    }
};

struct event_statistic_first_value : event_statistic_field_summary<false> {
    using event_statistic_field_summary::event_statistic_field_summary;

    cata_variant value( stats_tracker &stats ) const override {
        const event_multiset &events = source->get( stats );
        const std::optional<event_multiset::summaries_type::value_type> d = events.first();
        if( d ) {
            auto it = d->first.find( field );
            if( it == d->first.end() ) {
                return cata_variant();
            }
            return it->second;
        }
        return cata_variant();
    }

    struct state : stats_tracker_value_state, event_multiset_watcher {
        state( const event_statistic_first_value *s, stats_tracker &stats ) :
            stat( s ) {
            init( stats );
            stat->source->add_watcher( stats, this );
        }

        void init( stats_tracker &stats ) {
            count = stat->source->get( stats ).count();
            value = stat->value( stats );
        }

        void event_added( const cata::event &e, stats_tracker &stats ) override {
            ++count;
            if( count == 1 ) {
                value = e.get_variant_or_void( stat->field );
                stats.stat_value_changed( stat->id, value );
            } else {
                return;
            }
        }

        void events_reset( const event_multiset &, stats_tracker &stats ) override {
            init( stats );
            stats.stat_value_changed( stat->id, value );
        }

        const cata_variant &get_value() const override {
            return value;
        }

        const event_statistic_first_value *stat;
        int count = 0;
        cata_variant value;
    };

    std::unique_ptr<stats_tracker_state> watch( stats_tracker &stats ) const override {
        return std::make_unique<state>( this, stats );
    }

    monotonically monotonicity() const override {
        if( source->is_game_start() ) {
            return monotonically::constant;
        } else {
            return monotonically::unknown;
        }
    }

    std::unique_ptr<impl> clone() const override {
        return std::make_unique<event_statistic_first_value>( *this );
    }
};

struct event_statistic_last_value : event_statistic_field_summary<false> {
    using event_statistic_field_summary::event_statistic_field_summary;

    cata_variant value( stats_tracker &stats ) const override {
        const event_multiset &events = source->get( stats );
        const std::optional<event_multiset::summaries_type::value_type> d = events.last();
        if( d ) {
            auto it = d->first.find( field );
            if( it == d->first.end() ) {
                return cata_variant();
            }
            return it->second;
        }
        return cata_variant();
    }

    struct state : stats_tracker_value_state, event_multiset_watcher {
        state( const event_statistic_last_value *s, stats_tracker &stats ) :
            stat( s ) {
            init( stats );
            stat->source->add_watcher( stats, this );
        }

        void init( stats_tracker &stats ) {
            value = stat->value( stats );
        }

        void event_added( const cata::event &e, stats_tracker &stats ) override {
            value = e.get_variant_or_void( stat->field );
            stats.stat_value_changed( stat->id, value );
        }

        void events_reset( const event_multiset &, stats_tracker &stats ) override {
            init( stats );
            stats.stat_value_changed( stat->id, value );
        }

        const cata_variant &get_value() const override {
            return value;
        }

        const event_statistic_last_value *stat;
        cata_variant value;
    };

    std::unique_ptr<stats_tracker_state> watch( stats_tracker &stats ) const override {
        return std::make_unique<state>( this, stats );
    }

    monotonically monotonicity() const override {
        if( source->is_game_start() ) {
            return monotonically::constant;
        } else {
            return monotonically::unknown;
        }
    }

    std::unique_ptr<impl> clone() const override {
        return std::make_unique<event_statistic_last_value>( *this );
    }
};
} // namespace

cata_variant event_statistic::value( stats_tracker &stats ) const
{
    return impl_->value( stats );
}

std::unique_ptr<stats_tracker_state> event_statistic::watch( stats_tracker &stats ) const
{
    return impl_->watch( stats );
}

void event_statistic::load( const JsonObject &jo, std::string_view )
{
    std::string type;
    mandatory( jo, was_loaded, "stat_type", type );

    description_.make_plural();
    optional( jo, was_loaded, "description", description_ );

    if( type == "count" ) {
        impl_ = std::make_unique<event_statistic_count>( id, ccb::internal::event_statistics_split::event_source::load( jo ) );
    } else if( type == "total" ) {
        std::string field;
        mandatory( jo, was_loaded, "field", field );
        impl_ = std::make_unique<event_statistic_total>( id, ccb::internal::event_statistics_split::event_source::load( jo ), field );
    } else if( type == "minimum" ) {
        std::string field;
        mandatory( jo, was_loaded, "field", field );
        impl_ = std::make_unique<event_statistic_minimum>( id, ccb::internal::event_statistics_split::event_source::load( jo ), field );
    } else if( type == "maximum" ) {
        std::string field;
        mandatory( jo, was_loaded, "field", field );
        impl_ = std::make_unique<event_statistic_maximum>( id, ccb::internal::event_statistics_split::event_source::load( jo ), field );
    } else if( type == "unique_value" ) {
        std::string field;
        mandatory( jo, was_loaded, "field", field );
        impl_ = std::make_unique<event_statistic_unique_value>(
                    id, ccb::internal::event_statistics_split::event_source::load( jo ), field );
    } else if( type == "first_value" ) {
        std::string field;
        mandatory( jo, was_loaded, "field", field );
        impl_ = std::make_unique<event_statistic_first_value>(
                    id, ccb::internal::event_statistics_split::event_source::load( jo ), field );
    } else if( type == "last_value" ) {
        std::string field;
        mandatory( jo, was_loaded, "field", field );
        impl_ = std::make_unique<event_statistic_last_value>(
                    id, ccb::internal::event_statistics_split::event_source::load( jo ), field );
    } else {
        jo.throw_error( "Invalid stat_type '" + type + "'" );
    }
}

void event_statistic::check() const
{
    impl_->check( id.str() );
}

cata_variant_type event_statistic::type() const
{
    return impl_->type();
}

monotonically event_statistic::monotonicity() const
{
    return impl_->monotonicity();
}

event_statistic ccb::domains::registries::make_event_statistic(
    const EventStatisticNativeDefinition &definition )
{
    event_statistic result;
    result.id = event_statistic_id( definition.id );
    result.src.emplace_back( result.id, mod_id( "lua_platform" ) );
    result.was_loaded = true;
    if( !definition.description.empty() || !definition.description_plural.empty() ) {
        const std::string plural = definition.description_plural.empty() ?
                                   definition.description : definition.description_plural;
        result.description_ = pl_translation( definition.description, plural );
    } else {
        result.description_.make_plural();
    }

    std::unique_ptr<ccb::internal::event_statistics_split::event_source> source = ccb::internal::event_statistics_split::make_platform_event_source( definition.source );
    if( definition.statistic_type == "count" ) {
        result.impl_ = std::make_unique<event_statistic_count>( result.id, std::move( source ) );
    } else if( definition.statistic_type == "total" ) {
        result.impl_ = std::make_unique<event_statistic_total>(
                           result.id, std::move( source ), definition.field );
    } else if( definition.statistic_type == "minimum" ) {
        result.impl_ = std::make_unique<event_statistic_minimum>(
                           result.id, std::move( source ), definition.field );
    } else if( definition.statistic_type == "maximum" ) {
        result.impl_ = std::make_unique<event_statistic_maximum>(
                           result.id, std::move( source ), definition.field );
    } else if( definition.statistic_type == "unique_value" ) {
        result.impl_ = std::make_unique<event_statistic_unique_value>(
                           result.id, std::move( source ), definition.field );
    } else if( definition.statistic_type == "first_value" ) {
        result.impl_ = std::make_unique<event_statistic_first_value>(
                           result.id, std::move( source ), definition.field );
    } else if( definition.statistic_type == "last_value" ) {
        result.impl_ = std::make_unique<event_statistic_last_value>(
                           result.id, std::move( source ), definition.field );
    } else {
        throw std::runtime_error( "unknown event statistic type '" +
                                  definition.statistic_type + "'" );
    }
    return result;
}
