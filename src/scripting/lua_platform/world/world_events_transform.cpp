#include "scripting/lua_platform/world/world_internal.h"
#include "domains/items/item_reload.h"
#include "sim/world/world_sim_ops.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/calendar.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_detail
{

namespace
{

const std::string eoc_cable_relocation_turn_var(
    "eoc_cable_relocation_turn" );

struct transform_radius_options {
    time_duration delay = 0_turns;
    std::string key;
};

struct world_location_event_key {
    std::string fixed;
    sol::protected_function provider;
};

int checked_world_radius_axis(
    const int coordinate, const int offset,
    const std::string_view api_name )
{
    const std::int64_t adjusted = static_cast<std::int64_t>( coordinate ) + offset;
    if( adjusted < std::numeric_limits<int>::min() ||
        adjusted > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " radius exceeds the native map-square coordinate range" );
    }
    return static_cast<int>( adjusted );
}

void require_world_event_key(
    const std::string_view key, const std::string_view api_name )
{
    if( key.size() > maximum_world_event_key_bytes ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " key exceeds 256 bytes" );
    }
}

time_duration require_world_change_delay(
    const script_time_duration &requested,
    const std::string_view api_name, const bool allow_zero )
{
    const time_duration delay = requested.to_native();
    if( delay < 0_turns || ( !allow_zero && delay == 0_turns ) ||
        delay > maximum_world_change_delay ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            ( allow_zero ?
              " delay must be within 0 turns..10000 days" :
              " delay must be within 1 turn..10000 days" ) );
    }
    return delay;
}

transform_radius_options read_transform_radius_options(
    const sol::optional<sol::table> &requested )
{
    constexpr std::string_view api_name =
        "services.world.transform_radius";
    transform_radius_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        const sol::object value = entry.second;
        if( key == "delay" ) {
            if( !value.is<script_time_duration>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " delay must be a TimeDuration" );
            }
            result.delay = require_world_change_delay(
                               value.as<script_time_duration>(),
                               api_name, true );
        } else if( key == "key" ) {
            if( !value.is<std::string>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " key must be a string" );
            }
            result.key = value.as<std::string>();
            require_world_event_key( result.key, api_name );
        } else {
            throw std::invalid_argument(
                std::string( api_name ) +
                " received unknown option '" + key + "'" );
        }
    }
    return result;
}

void require_transform_radius_native_footprint(
    const tripoint_abs_ms &lower, const std::string_view api_name )
{
    const tripoint_abs_sm submap_origin = project_to<coords::sm>( lower );
    const int map_square_factor = coords::map_squares_per( coords::scale::submap );
    const int native_map_square_max_offset = MAPSIZE * map_square_factor - 1;
    checked_scale_up_axis(
        submap_origin.x(), map_square_factor, native_map_square_max_offset, api_name );
    checked_scale_up_axis(
        submap_origin.y(), map_square_factor, native_map_square_max_offset, api_name );
}

void require_world_linked_item_offsets_fit(
    visitable &items, const tripoint_rel_ms &offset,
    const std::string_view api_name )
{
    items.visit_items( [&]( item * value, item * ) {
        if( ccb::domains::items::has_link_data( *( value ) ) &&
            !ccb::domains::items::has_no_links( *( value ) ) &&
            ccb::domains::items::link( *( value ) ).t_abs_pos != tripoint_abs_ms::invalid ) {
            const tripoint_abs_ms &target = ccb::domains::items::link( *( value ) ).t_abs_pos;
            // Wide coordinate calculations must retain all 64 bits before native conversion.
            // NOLINTNEXTLINE(cata-combine-locals-into-point)
            const std::int64_t x = static_cast<std::int64_t>( target.x() ) + offset.x();
            const std::int64_t y = static_cast<std::int64_t>( target.y() ) + offset.y();
            const std::int64_t z = static_cast<std::int64_t>( target.z() ) + offset.z();
            if( x < std::numeric_limits<int>::min() || x > std::numeric_limits<int>::max() ||
                y < std::numeric_limits<int>::min() || y > std::numeric_limits<int>::max() ||
                z < std::numeric_limits<int>::min() || z > std::numeric_limits<int>::max() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " linked item target exceeds the native map-square coordinate range" );
            }
        }
        return VisitResponse::NEXT;
    } );
}

void translate_world_linked_items(
    visitable &items, const tripoint_rel_ms &offset )
{
    items.visit_items( [&]( item * value, item * ) {
        if( ccb::domains::items::has_link_data( *( value ) ) &&
            !ccb::domains::items::has_no_links( *( value ) ) &&
            ccb::domains::items::link( *( value ) ).t_abs_pos != tripoint_abs_ms::invalid ) {
            ccb::domains::items::link( *( value ) ).t_abs_pos += offset;
            ccb::domains::items::link( *( value ) ).s_bub_pos = tripoint_bub_ms::invalid;
            value->set_var( eoc_cable_relocation_turn_var, -1 );
        }
        return VisitResponse::NEXT;
    } );
}

void translate_submap_linked_items(
    submap &value, const tripoint_rel_ms &offset )
{
    if( value.is_uniform() ) {
        return;
    }
    for( int x = 0; x < SEEX; ++x ) {
        for( int y = 0; y < SEEY; ++y ) {
            for( item &entry :
                 value.get_items( point_sm_ms( x, y ) ) ) {
                translate_world_linked_items( entry, offset );
            }
        }
    }
}

void require_submap_linked_item_offsets_fit(
    submap &value, const tripoint_rel_ms &offset,
    const std::string_view api_name )
{
    if( value.is_uniform() ) {
        return;
    }
    for( int x = 0; x < SEEX; ++x ) {
        for( int y = 0; y < SEEY; ++y ) {
            for( item &entry : value.get_items( point_sm_ms( x, y ) ) ) {
                require_world_linked_item_offsets_fit( entry, offset, api_name );
            }
        }
    }
}

tripoint_abs_sm checked_omt_to_sm_base(
    const tripoint_abs_omt &position, const std::string_view api_name )
{
    const int factor = coords::map_squares_per( coords::scale::overmap_terrain ) /
                       coords::map_squares_per( coords::scale::submap );
    return tripoint_abs_sm(
               checked_scale_up_axis( position.x(), factor, 1, api_name ),
               checked_scale_up_axis( position.y(), factor, 1, api_name ),
               position.z() );
}

tripoint_abs_ms checked_omt_to_ms(
    const tripoint_abs_omt &position, const std::string_view api_name )
{
    const int factor = coords::map_squares_per( coords::scale::overmap_terrain );
    const int maximum_offset = factor - 1;
    return tripoint_abs_ms(
               checked_scale_up_axis( position.x(), factor, maximum_offset, api_name ),
               checked_scale_up_axis( position.y(), factor, maximum_offset, api_name ),
               position.z() );
}

tripoint_abs_ms checked_sm_to_ms(
    const tripoint_abs_sm &position, const std::string_view api_name )
{
    const int factor = coords::map_squares_per( coords::scale::submap );
    const int maximum_offset = factor - 1;
    return tripoint_abs_ms(
               checked_scale_up_axis( position.x(), factor, maximum_offset, api_name ),
               checked_scale_up_axis( position.y(), factor, maximum_offset, api_name ),
               position.z() );
}

tripoint_rel_ms checked_world_location_offset(
    const tripoint_abs_ms &destination, const tripoint_abs_ms &source,
    const std::string_view api_name )
{
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t x = static_cast<std::int64_t>( destination.x() ) - source.x();
    const std::int64_t y = static_cast<std::int64_t>( destination.y() ) - source.y();
    const std::int64_t z = static_cast<std::int64_t>( destination.z() ) - source.z();
    if( x < std::numeric_limits<int>::min() || x > std::numeric_limits<int>::max() ||
        y < std::numeric_limits<int>::min() || y > std::numeric_limits<int>::max() ||
        z < std::numeric_limits<int>::min() || z > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " source and destination exceed the native coordinate delta range" );
    }
    return tripoint_rel_ms( static_cast<int>( x ), static_cast<int>( y ),
                            static_cast<int>( z ) );
}

void ensure_omt_submaps( const tripoint_abs_omt &position,
                         const tripoint_abs_sm &base,
                         ccb::sim::WorldRuntime *rt )
{
    cata_assert( rt != nullptr && rt->submaps() != nullptr );
    if( !rt->submaps()->submap_exists( base ) ) {
        tinymap generated( rt );
        generated.load( position, true );
    }
}

map *resolve_bubble_map( ccb::sim::WorldRuntime *rt )
{
    if( rt != nullptr ) {
        if( rt->active_map_context() != nullptr ) {
            return &rt->current_map().bubble_map();
        }
        return rt->primary_map();
    }
    return nullptr;
}

world_location_event_key read_world_location_event_key(
    const sol::object &requested, const std::string_view api_name )
{
    world_location_event_key result;
    if( requested.valid() && requested.get_type() != sol::type::nil ) {
        if( requested.get_type() == sol::type::string ) {
            result.fixed = requested.as<std::string>();
        } else if( requested.get_type() == sol::type::function ) {
            result.provider = requested.as<sol::protected_function>();
        } else {
            throw std::invalid_argument( std::string( api_name ) +
                                         " key must be a string or synchronous string provider" );
        }
    }
    return result;
}

std::string evaluate_world_location_event_key(
    world_location_event_key &key, const std::string_view api_name )
{
    if( !key.provider.valid() ) {
        return key.fixed;
    }
    const sol::protected_function_result result = key.provider();
    if( !result.valid() ) {
        const sol::error error = result;
        throw std::runtime_error( std::string( api_name ) +
                                  " key provider failed: " + error.what() );
    }
    if( result.return_count() == 0 || result.get<sol::object>().get_type() != sol::type::string ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " key provider must return a string" );
    }
    return result.get<std::string>();
}

} // namespace

sol::table transform_world_radius(
    sol::this_state lua, ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const int radius, const script_game_id &requested_transform,
    const sol::optional<sol::table> &requested_options )
{
    constexpr std::string_view api_name =
        "services.world.transform_radius";
    require_id_kind(
        requested_transform, "terrain_furniture_transform",
        std::string( api_name ) );
    if( radius < 0 || radius > maximum_transform_radius ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " radius must be within 0..60" );
    }
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    const tripoint_abs_ms center = require_absolute_ms(
                                       position,
                                       std::string( api_name ) );
    const transform_radius_options options =
        read_transform_radius_options( requested_options );
    const tripoint_abs_ms lower = tripoint_abs_ms(
                                      checked_world_radius_axis( center.x(), -radius, api_name ),
                                      checked_world_radius_axis( center.y(), -radius, api_name ),
                                      center.z() );
    const tripoint_abs_ms upper = tripoint_abs_ms(
                                      checked_world_radius_axis( center.x(), radius, api_name ),
                                      checked_world_radius_axis( center.y(), radius, api_name ),
                                      center.z() );
    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["position"] = position;
    value["radius"] = radius;
    value["transform"] = requested_transform;
    if( options.delay > 0_turns ) {
        require_transform_radius_native_footprint( lower, api_name );
        ccb::sim::WorldRuntime &rt = *world;
        const time_point when = timed_event_due_time(
                                    calendar::now( rt ), options.delay, 1_seconds );
        ( *rt.timed_events() ).add(
            timed_event_type::TRANSFORM_RADIUS,
            when, -1, center, radius,
            requested_transform.value(), options.key );
        value["scheduled"] = true;
        value["when"] = script_time_point::from_native( when );
        value["key"] = options.key;
    } else {
        ccb::sim::WorldRuntime *rt = world;
        map &bubble = *resolve_bubble_map( rt );
        std::unique_ptr<map> distant;
        map *target = &bubble;
        const std::optional<tripoint_bub_ms> local_lower =
            map_bubble_position_if_representable( bubble, lower );
        const std::optional<tripoint_bub_ms> local_upper =
            map_bubble_position_if_representable( bubble, upper );
        if( !local_lower || !local_upper ||
            !bubble.inbounds( *local_lower ) ||
            !bubble.inbounds( *local_upper ) ) {
            const tripoint_abs_sm detached_origin =
                project_to<coords::sm>( lower );
            require_transform_radius_native_footprint( lower, api_name );
            distant = std::make_unique<map>();
            distant->bind_world( bubble.world() ? bubble.world() : rt );
            distant->load( detached_origin, false );
            target = distant.get();
        }
        target->transform_radius(
            ter_furn_transform_id(
                requested_transform.value() ),
            radius, center );
        value["scheduled"] = false;
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table schedule_world_location_revert(
    sol::this_state lua, ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const script_time_duration &requested_delay,
    const sol::object &requested_key )
{
    constexpr std::string_view api_name =
        "services.world.schedule_location_revert";
    const tripoint_abs_omt omt = require_absolute_omt(
                                     position, api_name );
    const time_duration delay = requested_delay.to_native();
    world_location_event_key event_key = read_world_location_event_key( requested_key, api_name );
    ccb::sim::WorldRuntime *rt = world;
    if( rt == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    // Native fixes due time before generation and evaluates one key per submap.
    // Own each snapshot before calling a Lua provider; never retain providers.
    const time_point when = timed_event_due_time( calendar::now( rt ), delay, 1_seconds );
    const tripoint_abs_sm base = checked_omt_to_sm_base( omt, api_name );
    std::array<tripoint_abs_ms, 4> event_positions;
    std::size_t event_index = 0;
    for( int x = 0; x < 2; ++x ) {
        for( int y = 0; y < 2; ++y ) {
            event_positions[event_index++] = checked_sm_to_ms(
                                                 base + point( x, y ), api_name );
        }
    }
    ensure_omt_submaps( omt, base, rt );
    sol::state_view state( lua );
    sol::table keys = state.create_table();
    for( int x = 0; x < 2; ++x ) {
        for( int y = 0; y < 2; ++y ) {
            const tripoint_abs_sm source_position = base + point( x, y );
            submap *source = rt->submaps()->lookup_submap( source_position );
            if( source == nullptr ) {
                throw std::runtime_error( "world OMT snapshot could not load a source submap" );
            }
            submap snapshot = source->get_revert_submap();
            const std::string key = evaluate_world_location_event_key( event_key, api_name );
            // Native scheduling is incremental: a later provider failure
            // leaves the events queued by earlier successful providers.
            const std::size_t index = x * 2 + y;
            ( *rt->timed_events() ).add( timed_event_type::REVERT_SUBMAP, when, -1,
                                         event_positions[index], 0, "", std::move( snapshot ), key );
            keys[index + 1] = key;
        }
    }
    if( map *bubble = resolve_bubble_map( rt ) ) {
        bubble->invalidate_map_cache( omt.z() );
    }
    sol::table value = state.create_table();
    value["position"] = script_tripoint_coord::from_native(
                            coords::origin::abs,
                            coords::scale::overmap_terrain,
                            omt.raw() );
    value["when"] = script_time_point::from_native( when );
    if( !event_key.provider.valid() ) {
        value["key"] = event_key.fixed;
    }
    value["keys"] = keys;
    value["events"] = 4;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table schedule_world_location_copy(
    sol::this_state lua, ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &source_position,
    const script_tripoint_coord &destination_position,
    const script_time_duration &requested_delay,
    const sol::object &requested_key )
{
    constexpr std::string_view api_name =
        "services.world.schedule_location_copy";
    const tripoint_abs_omt source = require_absolute_omt(
                                        source_position, api_name );
    const tripoint_abs_omt destination = require_absolute_omt(
            destination_position,
            api_name );
    const time_duration delay = requested_delay.to_native();
    world_location_event_key event_key = read_world_location_event_key( requested_key, api_name );
    ccb::sim::WorldRuntime *rt = world;
    if( rt == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    const time_point when = timed_event_due_time( calendar::now( rt ), delay, 1_seconds );
    const tripoint_abs_sm source_base = checked_omt_to_sm_base( source, api_name );
    const tripoint_abs_sm destination_base = checked_omt_to_sm_base( destination, api_name );
    const tripoint_abs_ms source_ms = checked_omt_to_ms( source, api_name );
    const tripoint_abs_ms destination_ms = checked_omt_to_ms( destination, api_name );
    const tripoint_rel_ms offset = checked_world_location_offset(
                                       destination_ms, source_ms, api_name );
    std::array<tripoint_abs_ms, 4> event_positions;
    std::size_t event_index = 0;
    for( int x = 0; x < 2; ++x ) {
        for( int y = 0; y < 2; ++y ) {
            event_positions[event_index++] = checked_sm_to_ms(
                                                 destination_base + point( x, y ), api_name );
        }
    }
    // Match native f_copy_location's ordering: prepare the destination first,
    // then read existing source submaps without generating a missing source.
    ensure_omt_submaps( destination, destination_base, rt );
    sol::state_view state( lua );
    sol::table keys = state.create_table();
    for( int x = 0; x < 2; ++x ) {
        for( int y = 0; y < 2; ++y ) {
            submap *source_submap = rt->submaps()->lookup_submap( source_base + point( x, y ) );
            if( source_submap == nullptr ) {
                throw std::invalid_argument(
                    "services.world.schedule_location_copy source OMT "
                    "must already exist; source submaps are not generated" );
            }
            submap snapshot = source_submap->get_revert_submap();
            require_submap_linked_item_offsets_fit( snapshot, offset, api_name );
            translate_submap_linked_items( snapshot, offset );
            const std::string key = evaluate_world_location_event_key( event_key, api_name );
            const std::size_t index = x * 2 + y;
            ( *rt->timed_events() ).add( timed_event_type::REVERT_SUBMAP, when, -1,
                                         event_positions[index], 0, "", std::move( snapshot ), key );
            keys[index + 1] = key;
        }
    }
    if( rt->sim_ops() != nullptr ) {
        rt->sim_ops()->copy_translocator(
        { source.x(), source.y(), source.z() },
        { destination.x(), destination.y(), destination.z() } );
    }
    if( map *bubble = resolve_bubble_map( rt ) ) {
        bubble->invalidate_map_cache( destination.z() );
    }
    sol::table value = state.create_table();
    value["source"] = script_tripoint_coord::from_native(
                          coords::origin::abs,
                          coords::scale::overmap_terrain,
                          source.raw() );
    value["destination"] = script_tripoint_coord::from_native(
                               coords::origin::abs,
                               coords::scale::overmap_terrain,
                               destination.raw() );
    value["when"] = script_time_point::from_native( when );
    if( !event_key.provider.valid() ) {
        value["key"] = event_key.fixed;
    }
    value["keys"] = keys;
    value["events"] = 4;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table override_world_place_name(
    sol::this_state lua, ccb::sim::WorldRuntime *world,
    const std::string &name,
    const script_time_duration &requested_duration,
    const sol::optional<std::string> &requested_key )
{
    if( world == nullptr ) {
        throw std::runtime_error( "services.world.override_place_name requires an active game" );
    }
    const time_duration duration = requested_duration.to_native();
    const std::string key = requested_key.value_or( "" );
    ccb::sim::WorldRuntime &rt = *world;
    const time_point when = timed_event_due_time( calendar::now( rt ), duration, 1_seconds );
    ( *rt.timed_events() ).add(
        timed_event_type::OVERRIDE_PLACE,
        when, -1, tripoint_abs_ms::zero,
        -1, name, key );
    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["name"] = name;
    value["when"] = script_time_point::from_native( when );
    value["key"] = key;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table reschedule_world_events(
    sol::this_state lua, ccb::sim::WorldRuntime *world,
    const std::string &key,
    const script_time_duration &requested_delay )
{
    if( world == nullptr ) {
        throw std::runtime_error( "services.world.reschedule_events requires an active game" );
    }
    const time_duration delay = requested_delay.to_native();
    ccb::sim::WorldRuntime &rt = *world;
    std::size_t matched = 0;
    for( const timed_event &event :
         ( *rt.timed_events() ).get_all() ) {
        if( event.key == key ) {
            ++matched;
        }
    }
    ( *rt.timed_events() ).set_all( key, delay );
    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["key"] = key;
    value["matched"] = matched;
    value["when"] = script_time_point::from_native(
                        timed_event_due_time( calendar::now( rt ), delay, 0_seconds ) );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::world_detail

#endif // CATA_ENABLE_LUA_PLATFORM
