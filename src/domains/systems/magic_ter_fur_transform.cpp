#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/iexamine/iexamine.h"
#include "item.h"
#include "domains/items/itype.h"
#include "domains/systems/magic_ter_furn_transform.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/options.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/systems/translation.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "sim/world/world_runtime.h"

template<typename T> struct weighted_int_list;

namespace
{
generic_factory<ter_furn_transform> ter_furn_transform_factory( "ter_furn_transform" );

// When a transform changes plant furniture (e.g. a spell matures a crop in one
// cast), the seed's effective growth time must be brought in line with the new
// furniture stage.  Otherwise map::grow_plant sees a mature-looking plant whose
// internal timer still claims it is a seedling and never advances it further.
void sync_plant_seed_after_furniture_transform( map &m, const tripoint_bub_ms &location )
{
    const furn_t &new_furn = m.furn( location ).obj();
    if( !new_furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        return;
    }

    item *seed = iexamine::get_seed_at( m, location );
    if( seed == nullptr || seed->type == nullptr || seed->type->seed == nullptr ||
        !new_furn.plant ) {
        return;
    }

    const std::vector<std::pair<flag_id, time_duration>> &growth_stages =
                seed->type->seed->get_growth_stages();
    const int new_stage_idx = iexamine::get_plant_current_stage_idx( m, location, growth_stages );
    if( new_stage_idx < 0 ) {
        return;
    }

    const float growth_multiplier = new_furn.plant->growth_multiplier;
    if( growth_multiplier <= 0.0f ) {
        return;
    }
    const float crop_growth_speed = ::options_manager::get_option<float>(
                                        m.world() != nullptr ? m.world()->options() : nullptr,
                                        "CROP_GROWTH_SPEED" );
    const time_duration threshold = iexamine::get_plant_stage_threshold( *seed->type->seed,
                                    new_stage_idx );
    const time_duration current_effective = iexamine::get_plant_effective_growth_time( *seed,
                                            growth_multiplier, calendar::now( m.world() ) );

    // Effective growth time is stored in base growth units.  CROP_GROWTH_SPEED only
    // affects how fast those units accumulate during natural growth, so the
    // threshold for a given furniture stage is the base threshold.
    const time_duration new_effective = std::max( current_effective, threshold );
    iexamine::set_plant_effective_growth_time( *seed, new_effective, growth_multiplier,
            crop_growth_speed );
}

} // namespace

generic_factory<ter_furn_transform> &
ccb::domains::registries::ter_furn_transform_registry()
{
    return ter_furn_transform_factory;
}

template<>
const ter_furn_transform &string_id<ter_furn_transform>::obj() const
{
    return ter_furn_transform_factory.obj( *this );
}

template<>
bool string_id<ter_furn_transform>::is_valid() const
{
    return ter_furn_transform_factory.is_valid( *this );
}

void ter_furn_transform::load_transform( const JsonObject &jo, const std::string &src )
{
    ter_furn_transform_factory.load( jo, src );
}

void ter_furn_transform::finalize_all()
{
    ter_furn_transform_factory.finalize();
}

void ter_furn_transform::reset_all()
{
    ter_furn_transform_factory.reset();
}

bool ter_furn_transform::is_valid() const
{
    return ter_furn_transform_factory.is_valid( this->id );
}

const std::vector<ter_furn_transform> &ter_furn_transform::get_all()
{
    return ter_furn_transform_factory.get_all();
}

template<class T>
static void load_transform_results( const JsonObject &jsi, const std::string &json_key,
                                    weighted_int_list<T> &list )
{
    if( jsi.has_string( json_key ) ) {
        list.add( T( jsi.get_string( json_key ) ), 1 );
        return;
    }
    list.deserialize( jsi.get_member( json_key ) );
}

void ter_furn_transform::reset()
{
    ter_furn_transform_factory.reset();
}

template<class T>
void ter_furn_data<T>::load( const JsonObject &jo )
{
    load_transform_results( jo, "result", list );
    jo.read( "message", message, false );
    message_good = jo.get_bool( "message_good", true );
}

void ter_furn_transform::load( const JsonObject &jo, std::string_view )
{
    std::string input;
    mandatory( jo, was_loaded, "id", input );
    id = ter_furn_transform_id( input );

    if( jo.has_member( "terrain" ) ) {
        for( JsonObject ter_obj : jo.get_array( "terrain" ) ) {
            ter_furn_data<ter_str_id> cur_results = ter_furn_data<ter_str_id>();
            cur_results.load( ter_obj );

            for( const std::string valid_terrain : ter_obj.get_array( "valid_terrain" ) ) {
                ter_transform.emplace( ter_str_id( valid_terrain ), cur_results );
            }

            for( const std::string valid_terrain : ter_obj.get_array( "valid_flags" ) ) {
                ter_flag_transform.emplace( valid_terrain, cur_results );
            }
        }
    }

    if( jo.has_member( "furniture" ) ) {
        for( JsonObject furn_obj : jo.get_array( "furniture" ) ) {
            ter_furn_data<furn_str_id> cur_results = ter_furn_data<furn_str_id>();
            cur_results.load( furn_obj );

            for( const std::string valid_furn : furn_obj.get_array( "valid_furniture" ) ) {
                furn_transform.emplace( furn_str_id( valid_furn ), cur_results );
            }

            for( const std::string valid_terrain : furn_obj.get_array( "valid_flags" ) ) {
                furn_flag_transform.emplace( valid_terrain, cur_results );
            }
        }
    }

    if( jo.has_member( "field" ) ) {
        for( JsonObject field_obj : jo.get_array( "field" ) ) {
            ter_furn_data<field_type_id> cur_results = ter_furn_data<field_type_id>();
            cur_results.load( field_obj );

            for( const std::string valid_field : field_obj.get_array( "valid_field" ) ) {
                field_transform.emplace( field_type_id( valid_field ), cur_results );
            }
        }
    }

    if( jo.has_member( "trap" ) ) {
        for( JsonObject trap_obj : jo.get_array( "trap" ) ) {
            ter_furn_data<trap_str_id> cur_results = ter_furn_data<trap_str_id>();
            cur_results.load( trap_obj );

            for( const std::string valid_trap : trap_obj.get_array( "valid_trap" ) ) {
                trap_transform.emplace( trap_str_id( valid_trap ), cur_results );
            }

            for( const std::string valid_trap : trap_obj.get_array( "valid_flags" ) ) {
                trap_flag_transform.emplace( valid_trap, cur_results );
            }
        }
    }
}

template<class T, class K>
std::optional<ter_furn_data<T>> ter_furn_transform::find_transform( const
                             std::map<K, ter_furn_data<T>> &list, const K &key ) const
{
    const auto result_iter = list.find( key );
    if( result_iter == list.cend() ) {
        return std::nullopt;
    }
    return result_iter->second;
}

template<class T, class K>
std::optional<std::pair<T, std::pair<translation, bool>>> ter_furn_transform::next( const
        std::map<K, ter_furn_data<T>> &list,
        const K &key, const ccb::sim::WorldRuntime *world ) const
{
    const std::optional<ter_furn_data<T>> result = find_transform( list, key );
    if( result.has_value() ) {
        return std::make_pair( result.value().pick( world ).value(), std::make_pair( result->message,
                               result->message_good ) );
    }
    return std::nullopt;
}

std::optional<std::pair<ter_str_id, std::pair<translation, bool>>> ter_furn_transform::next_ter(
    const ter_str_id &ter, const ccb::sim::WorldRuntime *world ) const
{
    return next( ter_transform, ter, world );
}

std::optional<std::pair<ter_str_id, std::pair<translation, bool>>> ter_furn_transform::next_ter(
    const std::string &flag, const ccb::sim::WorldRuntime *world ) const
{
    return next( ter_flag_transform, flag, world );
}

std::optional<std::pair<furn_str_id, std::pair<translation, bool>>> ter_furn_transform::next_furn(
    const furn_str_id &furn, const ccb::sim::WorldRuntime *world ) const
{
    return next( furn_transform, furn, world );
}

std::optional<std::pair<furn_str_id, std::pair<translation, bool>>> ter_furn_transform::next_furn(
    const std::string &flag, const ccb::sim::WorldRuntime *world ) const
{
    return next( furn_flag_transform, flag, world );
}

std::optional<std::pair<field_type_id, std::pair<translation, bool>>>
ter_furn_transform::next_field(
    const field_type_id &field, const ccb::sim::WorldRuntime *world ) const
{
    return next( field_transform, field, world );
}

std::optional<std::pair<trap_str_id, std::pair<translation, bool>>> ter_furn_transform::next_trap(
    const trap_str_id &trap, const ccb::sim::WorldRuntime *world ) const
{
    return next( trap_transform, trap, world );
}

std::optional<std::pair<trap_str_id, std::pair<translation, bool>>> ter_furn_transform::next_trap(
    const std::string &flag, const ccb::sim::WorldRuntime *world ) const
{
    return next( trap_flag_transform, flag, world );
}

void ter_furn_transform::transform( map &m, const tripoint_bub_ms &location ) const
{
    ccb::sim::WorldRuntime *const wr = m.world();
    cata_assert( wr != nullptr && wr->primary_avatar() != nullptr );
    Character &you = wr->u();
    const ter_id &ter_at_loc = m.ter( location );
    std::optional<std::pair<ter_str_id, std::pair<translation, bool>>> ter_potential = next_ter(
                ter_at_loc->id, m.world() );
    const furn_id &furn_at_loc = m.furn( location );
    std::optional<std::pair<furn_str_id, std::pair<translation, bool>>> furn_potential = next_furn(
                furn_at_loc->id, m.world() );
    const trap_str_id trap_at_loc = m.maptile_at( location ).get_trap().id();
    std::optional<std::pair<trap_str_id, std::pair<translation, bool>>> trap_potential = next_trap(
                trap_at_loc, m.world() );

    const field &field_at_loc = m.field_at( location );
    for( const auto &fld : field_at_loc ) {
        std::optional<std::pair<field_type_id, std::pair<translation, bool>>> field_potential = next_field(
                    fld.first, m.world() );
        if( field_potential ) {
            m.add_field( location, field_potential->first, fld.second.get_field_intensity(),
                         fld.second.get_field_age(), true );
            m.remove_field( location, fld.first );
            if( you.sees( m, location ) && !field_potential->second.first.empty() ) {
                you.add_msg_if_player( field_potential->second.first.translated(),
                                       field_potential->second.second ? m_good : m_bad );
            }
        }
    }

    if( !ter_potential ) {
        for( const std::pair<const std::string, ter_furn_data<ter_str_id>> &flag_result :
             ter_flag_transform )             {
            if( ter_at_loc->has_flag( flag_result.first ) ) {
                ter_potential = next_ter( flag_result.first, m.world() );
                if( ter_potential ) {
                    break;
                }
            }
        }
    }

    if( !furn_potential ) {
        for( const std::pair<const std::string, ter_furn_data<furn_str_id>> &flag_result :
             furn_flag_transform ) {
            if( furn_at_loc->has_flag( flag_result.first ) ) {
                furn_potential = next_furn( flag_result.first, m.world() );
                if( furn_potential ) {
                    break;
                }
            }
        }
    }

    if( !trap_potential ) {
        for( const std::pair<const std::string, ter_furn_data<trap_str_id>> &flag_result :
             trap_flag_transform ) {
            if( trap_at_loc->has_flag( flag_id( flag_result.first ) ) ) {
                trap_potential = next_trap( flag_result.first, m.world() );
                if( trap_potential ) {
                    break;
                }
            }
        }
    }

    if( ter_potential ) {
        m.ter_set( location, ter_potential->first );
        if( you.sees( m, location ) && !ter_potential->second.first.empty() ) {
            you.add_msg_if_player( ter_potential->second.first.translated(),
                                   ter_potential->second.second ? m_good : m_bad );
        }
    }
    if( furn_potential ) {
        m.furn_set( location, furn_potential->first );
        sync_plant_seed_after_furniture_transform( m, location );
        if( you.sees( m, location ) && !furn_potential->second.first.empty() ) {
            you.add_msg_if_player( furn_potential->second.first.translated(),
                                   furn_potential->second.second ? m_good : m_bad );
        }
    }
    if( trap_potential ) {
        m.trap_set( location, trap_potential->first );
        if( you.sees( m, location ) && !trap_potential->second.first.empty() ) {
            you.add_msg_if_player( trap_potential->second.first.translated(),
                                   trap_potential->second.second ? m_good : m_bad );
        }
    }
}

template<class T>
std::optional<T> ter_furn_data<T>::pick( const ccb::sim::WorldRuntime *world ) const
{
    const T *picked = list.pick( ccb::sim::random::bits( world ) );
    if( picked == nullptr ) {
        return std::nullopt;
    }
    return *picked;
}

template<class T>
bool ter_furn_data<T>::has_msg() const
{
    return !message.empty();
}
