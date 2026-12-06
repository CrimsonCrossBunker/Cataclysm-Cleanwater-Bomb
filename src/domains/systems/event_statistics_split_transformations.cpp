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
struct value_constraint {
    enum comparator { lt, lteq, gteq, gt };
    std::vector<cata_variant> equals_any_;
    std::optional<string_id<event_statistic>> equals_statistic_;
    std::optional<std::pair<comparator, cata_variant>> val_comp_;

    void deserialize( const JsonObject &jo ) {
        cata_variant single_val;
        const auto check_comp_int = [&]( const std::string & comp ) -> bool {
            bool ret = single_val.type() == cata_variant_type::int_;
            if( !ret ) {
                jo.throw_error( string_format( "The value constraint \"%s\" may only be used with int type!",
                                               comp ) );
            }
            return ret;
        };
        if( jo.read( "equals", single_val, false ) ) {
            equals_any_ = { single_val };
        } else if( jo.read( "lt", single_val, false ) && check_comp_int( "lt" ) ) {
            val_comp_ = std::pair<comparator, cata_variant>( comparator::lt, single_val );
        } else if( jo.read( "lteq", single_val, false ) && check_comp_int( "lteq" ) ) {
            val_comp_ = std::pair<comparator, cata_variant>( comparator::lteq, single_val );
        } else if( jo.read( "gteq", single_val, false ) && check_comp_int( "gteq" ) ) {
            val_comp_ = std::pair<comparator, cata_variant>( comparator::gteq, single_val );
        } else if( jo.read( "gt", single_val, false ) && check_comp_int( "gt" ) ) {
            val_comp_ = std::pair<comparator, cata_variant>( comparator::gt, single_val );
        }

        std::pair<cata_variant_type, std::vector<std::string>> equals_any;
        if( jo.read( "equals_any", equals_any ) ) {
            equals_any_.reserve( equals_any.second.size() );
            for( std::string &s : equals_any.second ) {
                equals_any_.push_back(
                    cata_variant::from_string( equals_any.first, std::move( s ) ) );
            }
        }

        string_id<event_statistic> stat;
        if( jo.read( "equals_statistic", stat ) ) {
            equals_statistic_ = stat;
        }

        if( equals_any_.empty() && !equals_statistic_ && !val_comp_ ) {
            jo.throw_error( "No valid value constraint found" );
        }
    }

    void check( const std::string &name, const cata_variant_type input_type ) const {
        if( equals_statistic_ ) {
            if( !equals_statistic_->is_valid() ) {
                debugmsg( "constraint for event_transformation %s refers to invalid statistic %s",
                          name, equals_statistic_->str() );
                return;
            }

            cata_variant_type stat_type = ( *equals_statistic_ )->type();
            if( stat_type != input_type ) {
                debugmsg( "constraint for event_transformation %s matches statistic %s of "
                          "different type.  Statistic has type %s but value compared with it has "
                          "type %s",
                          name, equals_statistic_->str(), io::enum_to_string( stat_type ),
                          io::enum_to_string( input_type ) );
            }
        }

        const auto check_one = [&]( const cata_variant & e ) -> void {
            if( input_type != e.type() ) {
                debugmsg( "constraint for event_transformation %s matches constant of type %s "
                          "but value compared with it has type %s",
                          name, io::enum_to_string( e.type() ),
                          io::enum_to_string( input_type ) );
            }
            if( !e.is_valid() ) {
                debugmsg( "constraint for event_transformation %s matches constant %s of type %s "
                          "but that is not a valid value of that type",
                          name, e.get_string(), io::enum_to_string( e.type() ) );
            }
        };

        for( const cata_variant &e : equals_any_ ) {
            check_one( e );
        }

        if( val_comp_ ) {
            check_one( ( *val_comp_ ).second );
        }
    }

    bool is_constant() const {
        return !equals_statistic_ ||
               ( *equals_statistic_ )->monotonicity() == monotonically::constant;
    }
};

struct new_field {
    event_field_transformation transformation;
    std::string input_field;

    void deserialize( const JsonObject &jo ) {
        if( jo.size() != 1 ) {
            jo.throw_error( "new field specifications must have exactly one entry" );
        }
        for( const JsonMember m : jo ) {
            const std::string &transformation_name = m.name();
            auto it = event_field_transformations.find( transformation_name );
            if( it == event_field_transformations.end() ) {
                m.throw_error(
                    string_format( "unknown event field transformation '%s'", transformation_name )
                );
            }
            transformation = it->second;
            input_field = m.get_string();
        }
    }

    void check( const std::string &context_name,
                const cata::event::fields_type &input_fields ) const {
        auto it = input_fields.find( input_field );
        if( it == input_fields.end() ) {
            debugmsg( "event_transformation %s specifies transformation on field %s but no such "
                      "field exists on the input", context_name, input_field );
            return;
        }
        if( transformation.argument_types.size() != 1 ) {
            debugmsg( "event_field_transformations of arity not 1 not supported" );
            return;
        }
        if( it->second != transformation.argument_types[0] ) {
            debugmsg( "event_transformation %s specifies transformation on field %s of incorrect "
                      "type.  Transformation expects %s; field was %s.", context_name, input_field,
                      io::enum_to_string( transformation.argument_types[0] ),
                      io::enum_to_string( it->second ) );
        }
    }

    std::vector<cata::event::data_type> transform( const cata::event::data_type &data,
            const std::string &new_field_name, const ccb::sim::WorldRuntime *world ) const {
        std::vector<cata::event::data_type> result;
        auto it = data.find( input_field );
        if( it == data.end() ) {
            // Field missing, probably due to stale data.  Reporting an error
            // would spam, so we rely on the fact that it should already have
            // been reported at startup time.
            return result;
        }
        if( !it->second.get_string().empty() && !it->second.is_valid() ) {
            // Field value is non-empty and invalid; event_transformation_functions are not
            // required to handle invalid values, so just skip it
            return result;
        }
        for( const cata_variant &v : transformation.apply( it->second, world ) ) {
            result.push_back( data );
            result.back().emplace( new_field_name, v );
        }
        return result;
    }

    cata_variant_type type( const cata::event::fields_type &/*input*/ ) const {
        return transformation.return_type;
    }
};
} // namespace

namespace
{
struct event_transformation_impl : public event_transformation::impl {
    template<typename NewFields, typename Constraints, typename DropFields>
    event_transformation_impl( const string_id<event_transformation> &id,
                               std::unique_ptr<ccb::internal::event_statistics_split::event_source> source,
                               const NewFields &new_fields, const Constraints &constraints,
                               const DropFields &drop_fields ) :
        id_( id ),
        source_( std::move( source ) ),
        new_fields_( new_fields.begin(), new_fields.end() ),
        constraints_( constraints.begin(), constraints.end() ),
        drop_fields_( drop_fields.begin(), drop_fields.end() )
    {}

    string_id<event_transformation> id_;
    cata::clone_ptr<ccb::internal::event_statistics_split::event_source> source_;
    std::vector<std::pair<std::string, new_field>> new_fields_;
    std::vector<std::pair<std::string, value_constraint>> constraints_;
    std::vector<std::string> drop_fields_;

    struct updatable_value_constraint;

    struct state : stats_tracker_multiset_state, event_multiset_watcher {
        state( const event_transformation_impl *trans, stats_tracker &stats ) :
            transformation_( trans ),
            data_( trans->initialize( stats ) ),
            cached_value_constraints_( trans->make_cached_value_constraints( this, stats ) ) {
            cata_assert( cached_value_constraints_.size() == trans->constraints_.size() );
            trans->source_->add_watcher( stats, this );
        }

        void value_constraint_changed( stats_tracker &stats ) {
            data_ = transformation_->initialize( cached_value_constraints_, stats );
            stats.transformed_set_changed( transformation_->id_, data_ );
        }

        void event_added( const cata::event &e, stats_tracker &stats ) override {
            EventVector transformed =
                transformation_->match_and_transform( e.data(), cached_value_constraints_,
                                                      stats.world() );
            for( cata::event::data_type &d : transformed ) {
                cata::event new_event( e.type(), e.time(), std::move( d ) );
                data_.add( new_event );
                stats.transformed_set_changed( transformation_->id_, new_event );
            }
        }

        void events_reset( const event_multiset &new_value, stats_tracker &stats ) override {
            data_ = transformation_->initialize(
                        new_value.counts(), cached_value_constraints_, stats );
            stats.transformed_set_changed( transformation_->id_, data_ );
        }

        const event_transformation_impl *transformation_;
        event_multiset data_;
        std::list<updatable_value_constraint> cached_value_constraints_;
    };

    // This is a helper class that wraps a value_constraint but caches the
    // value of any target statistic and is notified whenever that statistic
    // value changes.  This allows us to avoid recomputing the value of that
    // target statistic.
    struct updatable_value_constraint : stat_watcher {
        updatable_value_constraint(
            const std::pair<std::string, value_constraint> &p,
            state *st,
            stats_tracker &stats
        )
            : parent_constraint_( &p.second )
            , parent_state_( st )
            , field_name_( p.first ) {
            const value_constraint &val = p.second;
            if( val.equals_statistic_ ) {
                cached_value_ = stats.value_of( *val.equals_statistic_ );
                stats.add_watcher( *val.equals_statistic_, this );
            }
        }

        const std::string &field_name() const {
            return field_name_;
        }

        void new_value( const cata_variant &new_val, stats_tracker &stats ) override {
            cached_value_ = new_val;
            parent_state_->value_constraint_changed( stats );
        }

        bool permits( const cata_variant &v ) const {
            const value_constraint &p = *parent_constraint_;
            if( std::find( p.equals_any_.begin(), p.equals_any_.end(), v ) != p.equals_any_.end() ) {
                return true;
            }
            // NOLINTNEXTLINE(readability-simplify-boolean-expr)
            if( cached_value_ ) {
                return *cached_value_ == v;
            }
            if( p.val_comp_ ) {
                const int v_int = v.get<int>();
                const int c_int = p.val_comp_->second.get<int>();
                using comparator = value_constraint::comparator;
                switch( p.val_comp_->first ) {
                    case comparator::lt:
                        return v_int < c_int;
                    case comparator::lteq:
                        return v_int <= c_int;
                    case comparator::gteq:
                        return v_int >= c_int;
                    case comparator::gt:
                        return v_int > c_int;
                }
            }
            return false;
        }

        std::optional<cata_variant> cached_value_;
        const value_constraint *parent_constraint_;
        state *parent_state_;
        std::string field_name_;
    };

    using EventVector = std::vector<cata::event::data_type>;

    EventVector match_and_transform(
        const cata::event::data_type &input_data,
        const std::list<updatable_value_constraint> &cached_value_constraints,
        const ccb::sim::WorldRuntime *world ) const {
        cata_assert( cached_value_constraints.size() == constraints_.size() );

        EventVector result = { input_data };
        for( const std::pair<std::string, new_field> &p : new_fields_ ) {
            EventVector before_this_pass = std::move( result );
            result.clear();
            for( const cata::event::data_type &data : before_this_pass ) {
                EventVector from_this_event = p.second.transform( data, p.first, world );
                result.insert( result.end(), from_this_event.begin(), from_this_event.end() );
            }
        }

        auto violates_constraints = [&]( const cata::event::data_type & data ) {
            for( const updatable_value_constraint &constraint : cached_value_constraints ) {
                const std::string &field = constraint.field_name();
                const auto it = data.find( field );
                if( it == data.end() || !constraint.permits( it->second ) ) {
                    return true;
                }
            }
            return false;
        };

        result.erase( std::remove_if( result.begin(), result.end(), violates_constraints ),
                      result.end() );

        for( cata::event::data_type &data : result ) {
            for( const std::string &drop_field_name : drop_fields_ ) {
                data.erase( drop_field_name );
            }
        }

        return result;
    }

    std::list<updatable_value_constraint> make_cached_value_constraints(
        state *st, stats_tracker &stats ) const {
        // Need to use list here rather than vector because
        // updatable_value_constraint is not movable.
        std::list<updatable_value_constraint> result;
        for( const auto &p : constraints_ ) {
            result.emplace_back( p, st, stats );
        }
        return result;
    }

    event_multiset initialize(
        const event_multiset::summaries_type &input,
        const std::list<updatable_value_constraint> &cached_value_constraints,
        stats_tracker &stats ) const {
        event_multiset result;

        for( const std::pair<const cata::event::data_type, event_summary> &p : input ) {
            cata::event::data_type event_data = p.first;
            EventVector transformed = match_and_transform( event_data, cached_value_constraints,
                                                           stats.world() );
            for( cata::event::data_type &d : transformed ) {
                result.add( { d, p.second } );
            }
        }
        return result;
    }

    event_multiset initialize(
        const std::list<updatable_value_constraint> &cached_value_constraints,
        stats_tracker &stats ) const {
        return initialize( source_->get( stats ).counts(), cached_value_constraints, stats );
    }

    event_multiset initialize( stats_tracker &stats ) const override {
        return initialize( make_cached_value_constraints( nullptr, stats ), stats );
    }

    void check( const std::string &name ) const override {
        const cata::event::fields_type input_fields = source_->fields();

        for( const std::pair<std::string, new_field> &p : new_fields_ ) {
            if( input_fields.count( p.first ) ) {
                debugmsg( "event_transformation %s tries to add field with name %s but a field "
                          "with that name already exists", name, p.first );
            }
            p.second.check( name, input_fields );
        }

        for( const std::pair<std::string, value_constraint> &p : constraints_ ) {
            auto it = input_fields.find( p.first );
            if( it == input_fields.end() ) {
                debugmsg( "event_transformation %s applies constraint to field %s, but no field "
                          "with that name exists in the input", name, p.first );
            } else {
                p.second.check( name, it->second );
            }
        }

        for( const std::string &drop_field_name : drop_fields_ ) {
            if( input_fields.find( drop_field_name ) == input_fields.end() ) {
                debugmsg( "event_transformation %s lists field %s to be dropped, but no field "
                          "with that name exists in the input", name, drop_field_name );
            }
        }
    }

    std::unique_ptr<stats_tracker_state> watch( stats_tracker &stats ) const override {
        return std::make_unique<state>( this, stats );
    }

    cata::event::fields_type fields() const override {
        cata::event::fields_type result = source_->fields();

        for( const std::pair<std::string, new_field> &p : new_fields_ ) {
            result.emplace( p.first, p.second.type( result ) );
        }

        for( const std::string &drop_field_name : drop_fields_ ) {
            result.erase( drop_field_name );
        }

        return result;
    }

    monotonically monotonicity() const override {
        for( const std::pair<std::string, value_constraint> &constraint : constraints_ ) {
            if( !constraint.second.is_constant() ) {
                return monotonically::unknown;
            }
        }
        return monotonically::increasing;
    }

    std::unique_ptr<impl> clone() const override {
        return std::make_unique<event_transformation_impl>( *this );
    }
};
} // namespace

event_multiset event_transformation::value( stats_tracker &stats ) const
{
    return impl_->initialize( stats );
}

std::unique_ptr<stats_tracker_state> event_transformation::watch( stats_tracker &stats ) const
{
    return impl_->watch( stats );
}

void event_transformation::load( const JsonObject &jo, std::string_view )
{
    std::map<std::string, new_field> new_fields;
    optional( jo, was_loaded, "new_fields", new_fields );
    std::map<std::string, value_constraint> constraints;
    optional( jo, was_loaded, "value_constraints", constraints );
    std::vector<std::string> drop_fields;
    optional( jo, was_loaded, "drop_fields", drop_fields );

    if( new_fields.empty() && constraints.empty() && drop_fields.empty() ) {
        jo.throw_error( "Event transformation is a no-op." );
    }

    impl_ = std::make_unique<event_transformation_impl>(
                id, ccb::internal::event_statistics_split::event_source::load( jo ), new_fields, constraints, drop_fields );
}

void event_transformation::check() const
{
    impl_->check( id.str() );
}

cata::event::fields_type event_transformation::fields() const
{
    return impl_->fields();
}

monotonically event_transformation::monotonicity() const
{
    return impl_->monotonicity();
}

event_transformation ccb::domains::registries::make_event_transformation(
    const EventTransformationNativeDefinition &definition )
{
    std::map<std::string, new_field> new_fields;
    for( const EventNewFieldNativeDefinition &source : definition.new_fields ) {
        const auto found = event_field_transformations.find( source.transformation );
        if( found == event_field_transformations.end() ) {
            throw std::runtime_error( "unknown event field transformation '" +
                                      source.transformation + "'" );
        }
        new_field field;
        field.transformation = found->second;
        field.input_field = source.input_field;
        if( !new_fields.emplace( source.field, std::move( field ) ).second ) {
            throw std::runtime_error( "duplicate transformed event field '" + source.field + "'" );
        }
    }

    std::map<std::string, value_constraint> constraints;
    for( const EventValueConstraintNativeDefinition &source : definition.constraints ) {
        value_constraint constraint;
        if( source.kind == "equals_statistic" ) {
            constraint.equals_statistic_ = event_statistic_id( source.statistic );
        } else if( source.kind == "equals" || source.kind == "equals_any" ) {
            const cata_variant_type value_type =
                io::string_to_enum<cata_variant_type>( source.value_type );
            for( const std::string &value : source.values ) {
                constraint.equals_any_.push_back(
                    cata_variant::from_string( value_type, std::string( value ) ) );
            }
        } else {
            value_constraint::comparator comparator;
            if( source.kind == "lt" ) {
                comparator = value_constraint::comparator::lt;
            } else if( source.kind == "lteq" ) {
                comparator = value_constraint::comparator::lteq;
            } else if( source.kind == "gteq" ) {
                comparator = value_constraint::comparator::gteq;
            } else if( source.kind == "gt" ) {
                comparator = value_constraint::comparator::gt;
            } else {
                throw std::runtime_error( "unknown event value constraint '" + source.kind + "'" );
            }
            if( source.values.size() != 1 ) {
                throw std::runtime_error( "ordered event value constraints require one integer" );
            }
            constraint.val_comp_ = std::make_pair(
                                       comparator,
                                       cata_variant::from_string(
                                           cata_variant_type::int_,
                                           std::string( source.values.front() ) ) );
        }
        if( !constraints.emplace( source.field, std::move( constraint ) ).second ) {
            throw std::runtime_error( "duplicate event value constraint for field '" +
                                      source.field + "'" );
        }
    }

    event_transformation result;
    result.id = string_id<event_transformation>( definition.id );
    result.src.emplace_back( result.id, mod_id( "lua_platform" ) );
    result.was_loaded = true;
    result.impl_ = std::make_unique<event_transformation_impl>(
                       result.id, ccb::internal::event_statistics_split::make_platform_event_source( definition.source ),
                       new_fields, constraints, definition.drop_fields );
    return result;
}
