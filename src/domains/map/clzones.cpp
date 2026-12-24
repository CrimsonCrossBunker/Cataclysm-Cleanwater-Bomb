#include "domains/map/clzones.h"

#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/translation.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_sort_mount.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_group.h"
#include "domains/systems/debug.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/identity_random.h"
#include "domains/items/item_category.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/map/map_selector.h"
#include "domains/systems/messages.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/path_info.h"
#include "domains/character/player_control.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_zone.h"
#include "domains/systems/translations.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/map/clzones_internal.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const zone_type_id zone_type_AUTO_DRINK( "AUTO_DRINK" );
static const zone_type_id zone_type_AUTO_EAT( "AUTO_EAT" );
static const zone_type_id zone_type_DISASSEMBLE( "DISASSEMBLE" );
static const zone_type_id zone_type_SOURCE_FIREWOOD( "SOURCE_FIREWOOD" );
static const zone_type_id zone_type_STRIP_CORPSES( "STRIP_CORPSES" );
static const zone_type_id zone_type_UNLOAD_ALL( "UNLOAD_ALL" );

namespace ccb::internal::clzones_split
{

map *zone_map( const zone_manager &mgr )
{
    if( mgr.world() != nullptr && mgr.world()->active_map_context() != nullptr ) {
        return &mgr.world()->current_map();
    }
    return nullptr;
}

} // namespace ccb::internal::clzones_split


const std::vector<zone_type_id> ignorable_zone_types = {
    zone_type_AUTO_EAT,
    zone_type_AUTO_DRINK,
    zone_type_DISASSEMBLE,
    zone_type_SOURCE_FIREWOOD,
};

static const std::unordered_map< std::string, zone_type_id> legacy_zone_types = {
    {"zone_disassemble", zone_type_DISASSEMBLE},
    {"zone_strip", zone_type_STRIP_CORPSES},
    {"zone_unload_all", zone_type_UNLOAD_ALL}
};

namespace
{
std::uint64_t &zone_type_revision_counter() noexcept
{
    return DynamicDataLoader::get_instance().zone_type_revision();
}
} // namespace

zone_manager::zone_manager()
{
    refresh_types();
}

void zone_manager::ensure_types_synced() const
{
    const std::uint64_t rev = zone_type::revision();
    if( types_revision_ == rev ) {
        return;
    }
    types.clear();
    for( const zone_type &zone : zone_type::get_all() ) {
        types.emplace( zone.id, zone );
    }
    types_revision_ = rev;
}

void zone_manager::refresh_types()
{
    types_revision_ = 0;
    ensure_types_synced();
}

void zone_manager::clear()
{
    invalidate_zone_queries();
    zones.clear();
    added_vzones.clear();
    changed_vzones.clear();
    removed_vzones.clear();
    // Reset personal zone counter, else it accumulates across in-place reloads
    // (quickload / snapshot restore) since deserialize() only ever increments it.
    num_personal_zones = 0;
    // Reset shift freeze so a fresh game/test does not inherit stale state.
    personal_shift_frozen = false;
    // Do not clear types since it is needed for the next games.
    area_cache.clear();
    vzone_cache.clear();
    vzones_dirty_ = true;
    cached_vzones_abs_sub_ = tripoint_abs_sm::invalid;
    filter_cache.clear();
}

const std::function<bool( const item & )> &zone_manager::cached_item_filter(
    const std::string &filter ) const
{
    if( const int cur_lang_ver = detail::get_current_language_version();
        cur_lang_ver != filter_cache_lang_version ) {
        filter_cache_lang_version = cur_lang_ver;
        filter_cache.clear();
    }
    auto iter = filter_cache.find( filter );
    if( iter == filter_cache.end() ) {
        iter = filter_cache.emplace( filter, item_filter_from_string( filter, world() ) ).first;
    }
    return iter->second;
}

std::string zone_type::name() const
{
    return name_.translated();
}

std::string zone_type::desc() const
{
    return desc_.translated();
}

field_type_str_id zone_type::get_field() const
{
    return field_;
}

namespace
{
generic_factory<zone_type> zone_type_factory( "zone_type" );
} // namespace

generic_factory<zone_type> &ccb::domains::registries::zone_type_registry()
{
    return zone_type_factory;
}

template<>
const zone_type &string_id<zone_type>::obj() const
{
    return zone_type_factory.obj( *this );
}

template<>
bool string_id<zone_type>::is_valid() const
{
    return zone_type_factory.is_valid( *this );
}

const std::vector<zone_type> &zone_type::get_all()
{
    return zone_type_factory.get_all();
}

void zone_type::load_zones( const JsonObject &jo, const std::string &src )
{
    zone_type_factory.load( jo, src );
}

void zone_type::finalize_all()
{
    zone_type_factory.finalize();
    ++zone_type_revision_counter();
}

void zone_type::reset()
{
    zone_type_factory.reset();
    ++zone_type_revision_counter();
}

std::uint64_t zone_type::revision() noexcept
{
    return zone_type_revision_counter();
}

void zone_type::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "name", name_ );
    mandatory( jo, was_loaded, "id", id );
    mandatory( jo, was_loaded, "display_field", field_ );
    optional( jo, was_loaded, "description", desc_, translation() );
    optional( jo, was_loaded, "can_be_personal", can_be_personal );
    optional( jo, was_loaded, "hidden", hidden );
}

std::string zone_data::new_identity()
{
    return random_identity_hex( 16 );
}

bool zone_data::valid_identity( const std::string &value )
{
    return value.size() == 32 && std::all_of( value.begin(), value.end(), []( char c ) {
        return ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'f' );
    } );
}

zone_data zone_data::make_edit_draft() const
{
    zone_data result = *this;
    result.editing_draft = true;
    // A shared options pointer would leak edits even when the menu is cancelled.
    std::ostringstream stream;
    JsonOut out( stream );
    out.start_object();
    options_->serialize( out );
    out.end_object();
    result.options_ = zone_options::create( type );
    result.options_->deserialize( json_loader::from_string( stream.str() ).get_object() );
    result.lifetime_identity = std::make_shared<unsigned char>( 0 );
    result.vehicle_owner = safe_reference<vehicle>();
    return result;
}

bool zone_data::set_name( zone_manager &mgr )
{
    const auto maybe_name = mgr.query_name( name );
    if( maybe_name.has_value() ) {
        auto new_name = maybe_name.value();
        if( new_name.empty() ) {
            new_name = _( "<no name>" );
        }
        return set_name( mgr, new_name );
    }
    return false;
}

bool zone_data::set_name( zone_manager &mgr, const std::string &new_name )
{
    if( name == new_name ) {
        return false;
    }
    if( !mgr.zone_edited( *this ) ) {
        return false;
    }
    name = new_name;
    return true;
}

bool zone_data::set_type( zone_manager &mgr, Character &player_character )
{
    const auto maybe_type = mgr.query_type( is_personal );
    if( maybe_type.has_value() && maybe_type.value() != type ) {
        shared_ptr_fast<zone_options> new_options = zone_options::create( maybe_type.value() );
        if( new_options->query_at_creation( mgr, player_character ) ) {
            if( !mgr.zone_edited( *this ) ) {
                return false;
            }
            type = maybe_type.value();
            options_ = new_options;
            if( !editing_draft ) {
                mgr.cache_data();
            }
            return true;
        }
    }
    // False positive from memory leak detection on shared_ptr_fast
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks)
    return false;
}

void zone_data::set_position( zone_manager &mgr,
                              const std::pair<tripoint_abs_ms, tripoint_abs_ms> &position,
                              const bool manual, bool update_avatar, bool skip_cache_update,
                              bool suppress_display_update )
{
    if( is_vehicle && manual ) {
        debugmsg( "Tried moving a lootzone bound to a vehicle part" );
        return;
    }

    if( is_personal ) {
        debugmsg( "Tried moving a personal lootzone to absolute location" );
        return;
    }

    bool adjust_display = is_displayed && !suppress_display_update;

    if( adjust_display ) {
        toggle_display( mgr );
    }

    start = position.first;
    end = position.second;

    if( adjust_display ) {
        toggle_display( mgr );
    }

    if( !editing_draft && !skip_cache_update ) {
        mgr.cache_data( update_avatar );
    }
}

void zone_data::set_position( zone_manager &mgr,
                              const std::pair<tripoint_rel_ms, tripoint_rel_ms> &position,
                              const bool manual, bool update_avatar, bool skip_cache_update,
                              bool suppress_display_update )
{
    if( is_vehicle && manual ) {
        debugmsg( "Tried moving a lootzone bound to a vehicle part" );
        return;
    }

    if( !is_personal ) {
        debugmsg( "Tried moving a normal lootzone to relative location" );
        return;
    }

    bool adjust_display = is_displayed && !suppress_display_update;

    if( adjust_display ) {
        toggle_display( mgr );
    }

    personal_start = position.first;
    personal_end = position.second;

    if( adjust_display ) {
        toggle_display( mgr );
    }

    if( !editing_draft && !skip_cache_update ) {
        mgr.cache_data( update_avatar );
    }
}

void zone_data::set_enabled( zone_manager &mgr, const bool enabled_arg )
{
    if( !mgr.zone_edited( *this ) ) {
        return;
    }
    enabled = enabled_arg;
}

void zone_data::set_temporary_disabled( zone_manager &mgr, const bool enabled_arg )
{
    if( temporarily_disabled != enabled_arg && !editing_draft ) {
        mgr.invalidate_zone_queries();
    }
    temporarily_disabled = enabled_arg;
}

// This operations can presumably be defined using templates. It should also already exist somewhere else.
static std::pair<tripoint_abs_ms, tripoint_abs_ms> get_corners( tripoint_abs_ms a,
        tripoint_abs_ms b )
{
    const tripoint_abs_ms start = tripoint_abs_ms( std::min( a.x(), b.x() ), std::min( a.y(), b.y() ),
                                  std::min( a.z(), b.z() ) );
    const tripoint_abs_ms end = tripoint_abs_ms( std::max( a.x(), b.x() ), std::max( a.y(), b.y() ),
                                std::max( a.z(), b.z() ) );
    return { start, end };
}

void zone_data::refresh_display( ccb::sim::WorldRuntime *const world ) const
{
    if( editing_draft || world == nullptr ) {
        return;
    }
    if( this->is_vehicle ) {
        ccb::sim::messages::push(
            world, m_info, "%s",
            colorize( _( "Zones tied to vehicles cannot be displayed" ), c_magenta ) );
        return;
    }

    std::unique_ptr<tinymap> p_update_tmap = std::make_unique<tinymap>( world );
    tinymap &update_tmap = *p_update_tmap;

    std::pair<tripoint_abs_ms, tripoint_abs_ms> bounds = get_corners( get_start_point(),
            get_end_point() );
    const tripoint_abs_ms start = bounds.first;
    const tripoint_abs_ms end = bounds.second;

    const tripoint_abs_omt omt_start_pos = coords::project_to<coords::omt>( start );
    const tripoint_abs_omt omt_end_pos = coords::project_to<coords::omt>( end );
    const tripoint_omt_ms start_remainder = tripoint_omt_ms( ( get_start_point() - coords::project_to
                                            < coords::ms >
                                            ( omt_start_pos ) ).raw() );
    const tripoint_omt_ms end_remainder = tripoint_omt_ms( ( get_end_point() - coords::project_to
                                          < coords::ms >
                                          ( omt_end_pos ) ).raw() );

    zone_type_id type = this->get_type();

    field_type_str_id field = fd_null;
    static const std::vector<zone_type> &all_zone_types = zone_type::get_all();
    for( const zone_type &zone : all_zone_types ) {
        if( zone.id == type ) {
            field = zone.get_field();
            break;
        }
    }

    if( field != fd_null ) {
        tripoint_omt_ms start_ms;
        tripoint_omt_ms end_ms;

        for( int i = omt_start_pos.x(); i <= omt_end_pos.x(); i++ ) {
            for( int k = omt_start_pos.y(); k <= omt_end_pos.y(); k++ ) {
                //  We assume the Z coordinate will remain fixed
                update_tmap.load( tripoint_abs_omt{ i, k, omt_start_pos.z() }, false );

                start_ms = tripoint_omt_ms( i > omt_start_pos.x() ? 0 : start_remainder.x(),
                                            k > omt_start_pos.y() ? 0 : start_remainder.y(), start_remainder.z() );
                end_ms = tripoint_omt_ms( i < omt_end_pos.x() ? SEEX * 2 - 1 : end_remainder.x(),
                                          k < omt_end_pos.y() ? SEEY * 2 - 1 : end_remainder.y(), end_remainder.z() );

                for( tripoint_omt_ms pt : update_tmap.points_in_rectangle( start_ms, end_ms ) ) {
                    if( is_displayed ) {
                        update_tmap.add_field( pt, field, 1, time_duration::from_turns( 0 ), false );
                    } else {
                        update_tmap.delete_field( pt, field );
                    }
                }
            }
        }
    }
}

void zone_data::toggle_display( zone_manager &mgr )
{
    if( this->is_vehicle ) {
        ccb::sim::messages::push(
            mgr.world(), m_info, "%s",
            colorize( _( "Zones tied to vehicles cannot be displayed" ), c_magenta ) );
        return;
    }

    is_displayed = !is_displayed;
    if( editing_draft ) {
        return;
    }

    this->refresh_display( mgr.world() );

    // Take care of the situation where parts of overlapping zones were erased by the toggling.
    if( !is_displayed ) {

        const point_abs_ms start = { std::min( this->start.x(), this->end.x() ),
                                     std::min( this->start.y(), this->end.y() )
                                   };

        const point_abs_ms end = { std::max( this->start.x(), this->end.x() ),
                                   std::max( this->start.y(), this->end.y() )
                                 };

        const inclusive_rectangle<point_abs_ms> zone_rectangle( start, end );

        for( zone_manager::ref_zone_data zone : mgr.get_zones() ) {
            // Assumes zones are a single Z level only. Also, inclusive_cuboid doesn't have an overlap function...
            if( zone.get().get_is_displayed() && zone.get().get_type() == this->get_type() &&
                this->start.z() == zone.get().get_start_point().z() ) {
                const point_abs_ms candidate_begin = zone.get().get_start_point().xy();
                const point_abs_ms candidate_stop = zone.get().get_end_point().xy();

                const point_abs_ms candidate_start = { std::min( candidate_begin.x(),
                                                       candidate_stop.x() ),
                                                       std::min( candidate_begin.y(), candidate_stop.y() )
                                                     };

                const point_abs_ms candidate_end = { std::max( candidate_begin.x(),
                                                     candidate_stop.x() ),
                                                     std::max( candidate_begin.y(), candidate_stop.y() )
                                                   };

                const inclusive_rectangle<point_abs_ms> candidate_rectangle( candidate_start, candidate_end );

                if( zone_rectangle.overlaps( candidate_rectangle ) ) {
                    zone.get().refresh_display( mgr.world() );
                }
            }
        }
    }
}

void zone_data::set_is_vehicle( const bool is_vehicle_arg )
{
    is_vehicle = is_vehicle_arg;
    if( !is_vehicle ) {
        vehicle_owner = safe_reference<vehicle>();
    }
}

void zone_data::set_vehicle_owner( vehicle &owner )
{
    vehicle_owner = owner.get_safe_reference();
}

safe_reference<vehicle> zone_data::get_vehicle_owner() const
{
    return vehicle_owner;
}

tripoint_abs_ms zone_data::get_center_point() const
{
    return midpoint( get_start_point(), get_end_point() );
}

std::string zone_manager::get_name_from_type( const zone_type_id &type ) const
{
    ensure_types_synced();
    const auto &iter = types.find( type );
    if( iter != types.end() ) {
        return iter->second.name();
    }

    return "Unknown Type";
}

bool zone_manager::has_type( const zone_type_id &type ) const
{
    ensure_types_synced();
    return types.count( type ) > 0;
}

bool start_owned_zone_sort( Character &who, zone_scope scope )
{
    if( who.is_dead_state() || who.mind().activity || who.get_moves() <= 0 ||
        ( scope != zone_scope::all && scope != zone_scope::static_only &&
          scope != zone_scope::personal_only ) ) {
        return false;
    }
    zone_manager *const mgr = who.world() != nullptr ? who.world()->zones() : nullptr;
    if( mgr == nullptr ) {
        return false;
    }
    mgr->cache_vzones();
    player_activity activity{ zone_sort_activity_actor( scope ) };
    activity.set_execution( activity_execution::authoritative );
    const character_action_guard lifetime( who );
    who.assign_activity( activity );
    return lifetime && who.mind().activity.id() == activity_id( "ACT_MOVE_LOOT" );
}

zone_query_context zone_query_context::for_character( const Character &who,
        const tripoint_abs_ms &origin, zone_scope scope )
{
    const bool is_controlled = who.world() != nullptr && who.world()->controls() != nullptr ?
                               who.world()->controls()->controlled( who ) : who.has_native_player_control();
    const bool is_avatar = who.world() != nullptr && &who == &who.world()->u();
    return { who.getID(), origin, scope, is_controlled, is_avatar };
}

bool zone_data::matches_query( const zone_query_context &query ) const
{
    if( !is_personal ) {
        return query.scope != zone_scope::personal_only;
    }
    return query.scope != zone_scope::static_only && query.personal_allowed &&
           ( personal_owner.is_valid() ? personal_owner == query.owner : query.legacy_personal );
}

std::pair<tripoint_abs_ms, tripoint_abs_ms> zone_data::query_bounds(
    const zone_query_context &query ) const
{
    return is_personal ? std::make_pair( query.origin + personal_start, query.origin + personal_end ) :
           std::make_pair( start, end );
}

void zone_data::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "identity", identity );
    json.member( "name", name );
    json.member( "type", type );
    json.member( "faction", faction );
    json.member( "invert", invert );
    json.member( "enabled", enabled );
    json.member( "temporarily_disabled", temporarily_disabled );
    json.member( "is_vehicle", is_vehicle );
    json.member( "is_personal", is_personal );
    json.member( "personal_owner", personal_owner );
    json.member( "cached_shift", cached_shift );
    if( is_personal ) {
        json.member( "start", personal_start );
        json.member( "end", personal_end );
    } else {
        json.member( "start", start );
        json.member( "end", end );
    }
    json.member( "is_displayed", is_displayed );
    options_->serialize( json );
    json.end_object();
}

void zone_data::deserialize( const JsonObject &data )
{
    editing_draft = false;
    identity = data.get_string( "identity", "" );
    if( !valid_identity( identity ) ) {
        identity = new_identity();
    }
    lifetime_identity = std::make_shared<unsigned char>( 0 );
    vehicle_owner = safe_reference<vehicle>();
    data.allow_omitted_members();
    data.read( "name", name );
    // handle legacy zone types
    zone_type_id temp_type;
    data.read( "type", temp_type );
    const auto find_result = legacy_zone_types.find( temp_type.str() );
    if( find_result != legacy_zone_types.end() ) {
        type =  find_result->second;
    } else {
        type = temp_type;
    }
    if( data.has_member( "faction" ) ) {
        data.read( "faction", faction );
    } else {
        faction = your_fac;
    }
    data.read( "invert", invert );
    data.read( "enabled", enabled );
    data.read( "temporarily_disabled", temporarily_disabled );
    //Legacy support
    if( data.has_member( "is_vehicle" ) ) {
        data.read( "is_vehicle", is_vehicle );
    } else {
        is_vehicle = false;
    }
    if( data.has_member( "is_personal" ) ) {
        data.read( "is_personal", is_personal );
        data.read( "cached_shift", cached_shift );
    } else {
        is_personal = false;
        cached_shift = tripoint_abs_ms{};
    }
    personal_owner = character_id();
    data.read( "personal_owner", personal_owner );
    //Legacy support
    if( data.has_member( "start_x" ) ) {
        tripoint_abs_ms s;
        tripoint_abs_ms e;
        data.read( "start_x", s.x() );
        data.read( "start_y", s.y() );
        data.read( "start_z", s.z() );
        data.read( "end_x", e.x() );
        data.read( "end_y", e.y() );
        data.read( "end_z", e.z() );
        if( is_personal ) {
            personal_start = tripoint_rel_ms( s.raw() );
            personal_end = tripoint_rel_ms( e.raw() );
        } else {
            start = s;
            end = e;
        }
    } else {
        if( is_personal ) {
            data.read( "start", personal_start );
            data.read( "end", personal_end );
        } else {
            data.read( "start", start );
            data.read( "end", end );
        }
    }
    if( data.has_member( "is_displayed" ) ) {
        data.read( "is_displayed", is_displayed );
    } else {
        is_displayed = false;
    }
    auto new_options = zone_options::create( type );
    new_options->deserialize( data );
    options_ = new_options;
}
