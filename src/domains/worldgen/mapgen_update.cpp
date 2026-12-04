#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "coordinates.h"
#include "debug.h"
#include "field_type.h"
#include "game.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapgen_functions.h"
#include "north_america.h"
#include "overmap.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "submap.h"
#include "translations.h"
#include "weighted_dbl_or_var_list.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_world_ops.h"

static const std::string missing_update_operation =
    "missing update operation (not vehicle/appliance)";

namespace
{

class rotation_guard
{
    public:
        explicit rotation_guard( const mapgendata &md )
            : md( md ), rotation( oter_get_rotation( md.terrain_type() ) ) {
            if( rotation != 0 && !md.has_flag( jmapgen_flags::no_underlying_rotate ) ) {
                ccb::domains::maps::rotate( md.m,  rotation );
            }
        }

        ~rotation_guard() {
            if( rotation != 0 && !md.has_flag( jmapgen_flags::no_underlying_rotate ) ) {
                ccb::domains::maps::rotate( md.m,  4 - rotation );
            }
        }
    private:
        const mapgendata &md;
        const int rotation;
};

class jmapgen_patch_stamp final : public jmapgen_piece
{
    public:
        jmapgen_patch_stamp( jmapgen_objects placements, std::vector<jmapgen_setmap> setmap,
                             const enum_bitset<jmapgen_flags> &flags, int chance )
            : placements_( std::move( placements ) ), setmap_( std::move( setmap ) ), flags_( flags ) {
            placements_.finalize();
            selection_.add( true, dbl_or_var( chance ) );
            selection_.add( false, dbl_or_var( 100 - chance ) );
            selection_.precalc();
        }

        mapgen_phase phase() const override {
            return mapgen_phase::nested_mapgen;
        }

        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y,
                    const jmapgen_int &z, const std::string &context ) const override {
            const bool *selected = selection_.pick( ccb::sim::random::bits( dat.m.world() ), dat.m.world() );
            if( !selected || !*selected ) {
                return;
            }
            static_cast<void>( ccb::sim::random::bits( dat.m.world() ) );
            const tripoint_rel_ms offset( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                          z.get( dat.m.world() ) );
            const mapgendata nested( dat, {}, flags_ );
            ccb::internal::mapgen_split::apply_mapgen_in_phases(
                nested, setmap_, placements_, offset, context );
        }

        ret_val<void> has_vehicle_collision( const mapgendata &dat,
                                             const tripoint_rel_ms &offset ) const override {
            for( const jmapgen_setmap &piece : setmap_ ) {
                const ret_val<void> collision = piece.has_vehicle_collision( dat, offset );
                if( !collision.success() ) {
                    return collision;
                }
            }
            return placements_.has_vehicle_collision( dat, offset );
        }

    private:
        jmapgen_objects placements_;
        std::vector<jmapgen_setmap> setmap_;
        enum_bitset<jmapgen_flags> flags_;
        weighted_dbl_or_var_list<bool> selection_;
};

} // namespace

update_mapgen_function_json::update_mapgen_function_json(
    JsonObject &&jsobj, const std::string &context ) :
    mapgen_function_json_base( std::move( jsobj ), context )
{
}

update_mapgen_function_json::update_mapgen_function_json( const update_mapgen_function_json & ) =
    default;
update_mapgen_function_json::update_mapgen_function_json( update_mapgen_function_json && ) =
    default;
update_mapgen_function_json &update_mapgen_function_json::operator=(
    const update_mapgen_function_json & ) = default;
update_mapgen_function_json &update_mapgen_function_json::operator=(
    update_mapgen_function_json && ) = default;
update_mapgen_function_json::~update_mapgen_function_json() = default;

void update_mapgen_function_json::setup()
{
    setup_common();
}

void update_mapgen_function_json::finalize_parameters()
{
    finalize_parameters_common();
}

void update_mapgen_function_json::check() const
{
    check_common();
}

bool update_mapgen_function_json::setup_update( const JsonObject &jo )
{
    return setup_common( jo );
}

bool update_mapgen_function_json::setup_internal( const JsonObject &/*jo*/ )
{
    return true;
}

ret_val<void> update_mapgen_function_json::update_map(
    ccb::sim::WorldRuntime *const rt,
    const tripoint_abs_omt &omt_pos, const mapgen_arguments &args, const tripoint_rel_ms &offset,
    mission *miss, bool verify, bool mirror_horizontal, bool mirror_vertical, int rotation ) const
{
    return update_map_internal( rt, omt_pos, args, offset, miss, verify, mirror_horizontal,
                                mirror_vertical, rotation, false );
}

ret_val<void> update_mapgen_function_json::update_map(
    const tripoint_abs_omt &omt_pos, const mapgen_arguments &args, const tripoint_rel_ms &offset,
    mission *miss, bool verify, bool mirror_horizontal, bool mirror_vertical, int rotation ) const
{
    // WAVE2-CROSS-SHARD
    return update_map( g != nullptr ? &g->runtime() : nullptr, omt_pos, args, offset, miss, verify,
                       mirror_horizontal, mirror_vertical, rotation );
}

ret_val<void> update_mapgen_function_json::update_map_platform_transaction(
    ccb::sim::WorldRuntime *const rt,
    const tripoint_abs_omt &omt_pos, const mapgen_arguments &args,
    const tripoint_rel_ms &offset, mission *miss, bool verify, bool mirror_horizontal,
    bool mirror_vertical, int rotation ) const
{
    return update_map_internal( rt, omt_pos, args, offset, miss, verify, mirror_horizontal,
                                mirror_vertical, rotation, true );
}

ret_val<void> update_mapgen_function_json::update_map_platform_transaction(
    const tripoint_abs_omt &omt_pos, const mapgen_arguments &args,
    const tripoint_rel_ms &offset, mission *miss, bool verify, bool mirror_horizontal,
    bool mirror_vertical, int rotation ) const
{
    // WAVE2-CROSS-SHARD
    return update_map_platform_transaction( g != nullptr ? &g->runtime() : nullptr, omt_pos, args,
                                            offset, miss, verify, mirror_horizontal,
                                            mirror_vertical, rotation );
}

ret_val<void> update_mapgen_function_json::update_map_internal(
    ccb::sim::WorldRuntime *const rt,
    const tripoint_abs_omt &omt_pos, const mapgen_arguments &args,
    const tripoint_rel_ms &offset, mission *miss, bool verify, bool mirror_horizontal,
    bool mirror_vertical, int rotation, const bool platform_transaction ) const
{
    if( omt_pos.is_invalid() ) {
        debugmsg( "Mapgen update function called with invalid tripoint" );
        return ret_val<void>::make_failure( _( "invalid position (not vehicle/appliance)" ) );
    }

    std::unique_ptr<smallmap> p_update_smap = std::make_unique<smallmap>( rt );
    smallmap &update_smap = *p_update_smap;

    update_smap.load( omt_pos, true );
    update_smap.rotate( 4 - rotation );
    update_smap.mirror( mirror_horizontal, mirror_vertical );

    mapgendata md_base( omt_pos, *update_smap.cast_to_map(), 0.0f, calendar::start_of_cataclysm, miss );
    mapgendata md( md_base, args );

    ret_val<void> const u = update_map( md, offset, verify );
    update_smap.mirror( mirror_horizontal, mirror_vertical );
    update_smap.rotate( rotation );

    map *const primary = !platform_transaction && rt != nullptr ? rt->primary_map() : nullptr;
    if( primary != nullptr && primary->inbounds( project_to<coords::ms>( omt_pos ) ) ) {
        p_update_smap.reset();
        if( rt->primary_avatar() != nullptr ) {
            ccb::domains::game::place_player( *rt, rt->primary_avatar()->pos_bub(), true );
        }
    }

    if( !platform_transaction && omt_pos.z() < OVERMAP_HEIGHT ) {
        std::unique_ptr<smallmap> p_roof_smap = std::make_unique<smallmap>( rt );
        smallmap &roof_smap = *p_roof_smap;
        const tripoint_abs_omt omt_above = { omt_pos.x(), omt_pos.y(), omt_pos.z() + 1 };
        roof_smap.load( omt_above, false );
    }

    bool is_original_furn_removed = flags_.test( jmapgen_flags::dismantle_all_before_placing_terrain )
                                    ||
                                    flags_.test( jmapgen_flags::erase_all_before_placing_terrain ) ||
                                    flags_.test( jmapgen_flags::dismantle_furniture_before_placing_terrain ) ||
                                    flags_.test( jmapgen_flags::erase_furniture_before_placing_terrain );
    if( !platform_transaction && is_original_furn_removed && rt != nullptr &&
        rt->primary_avatar() != nullptr ) {
        rt->primary_avatar()->translocators.remove_translocator( omt_pos );
    }

    return u;
}

ret_val<void> update_mapgen_function_json::update_map( const mapgendata &md,
        const tripoint_rel_ms &offset,
        const bool verify ) const
{
    const north_america::scoped_regional_loot loot( project_to<coords::ms>(
                md.m.get_abs_sub().xy() ) + point( SEEX, SEEY ) );
    mapgendata md_with_params( md, get_args( md, mapgen_parameter_scope::omt ), flags_ );

    rotation_guard rot( md_with_params );

    return ccb::internal::mapgen_split::apply_mapgen_in_phases(
               md_with_params, setmap_points, objects, offset, context_, verify );
}

mapgen_patch::mapgen_patch() : update_mapgen_function_json( JsonObject(), "Lua mapgen patch" )
{
}

mapgen_patch::mapgen_patch( const mapgen_patch & ) = default;
mapgen_patch::mapgen_patch( mapgen_patch && ) = default;
mapgen_patch &mapgen_patch::operator=( const mapgen_patch & ) = default;
mapgen_patch &mapgen_patch::operator=( mapgen_patch && ) = default;
mapgen_patch::~mapgen_patch() = default;

void mapgen_patch::keep_orientation()
{
    flags_.set( jmapgen_flags::no_underlying_rotate );
}

void mapgen_patch::preserve_tile_contents()
{
    flags_.reset( jmapgen_flags::erase_all_before_placing_terrain );
    flags_.set( jmapgen_flags::allow_terrain_under_other_data );
}

void mapgen_patch::erase_before_terrain()
{
    flags_.reset( jmapgen_flags::allow_terrain_under_other_data );
    flags_.set( jmapgen_flags::erase_all_before_placing_terrain );
}

void mapgen_patch::add_terrain( const jmapgen_place &where, const ter_str_id &id )
{
    add_piece( where, ccb::internal::mapgen_split::make_jmapgen_terrain( id ) );
}

void mapgen_patch::add_terrain( const jmapgen_place &where,
                                const std::vector<std::pair<ter_str_id, int>> &choices )
{
    add_piece( where, ccb::internal::mapgen_split::make_jmapgen_terrain_choices( choices ) );
}

void mapgen_patch::add_furniture( const jmapgen_place &where, const furn_str_id &id )
{
    add_piece( where, ccb::internal::mapgen_split::make_jmapgen_furniture( id ) );
}

void mapgen_patch::add_furniture( const jmapgen_place &where,
                                  const std::vector<std::pair<furn_str_id, int>> &choices )
{
    add_piece( where, ccb::internal::mapgen_split::make_jmapgen_furniture_choices( choices ) );
}

void mapgen_patch::add_monster_group( const jmapgen_place &where, const mongroup_id &group,
                                      const jmapgen_int &pack_size, bool one_or_none,
                                      bool mission_target, const std::optional<translation> &name )
{
    add_piece( where, ccb::internal::mapgen_split::make_jmapgen_monster_group(
                   group, pack_size, one_or_none, mission_target, name ) );
}

void mapgen_patch::add_monster( const jmapgen_place &where, const mtype_id &monster,
                                const jmapgen_int &chance, bool one_or_none )
{
    add_piece( where, ccb::internal::mapgen_split::make_jmapgen_monster(
                   monster, chance, one_or_none ) );
}

void mapgen_patch::add_npc( const jmapgen_place &where, const npc_template_id &id,
                            bool mission_target, const std::string &unique_id )
{
    add_piece( where, ccb::internal::mapgen_split::make_jmapgen_npc(
                   id, mission_target, unique_id ) );
}

void mapgen_patch::remove_npc( const npc_template_id &id, const std::string &unique_id )
{
    add_piece( jmapgen_place(), ccb::internal::mapgen_split::make_jmapgen_remove_npcs(
                   id, unique_id ) );
}

void mapgen_patch::clear_items( const point &first, const point &last )
{
    if( first.x < 0 || first.y < 0 || last.x < first.x || last.y < first.y ||
        last.x >= mapgensize.x() || last.y >= mapgensize.y() ) {
        throw std::invalid_argument( "Mapgen patch item rectangle must fit in one OMT" );
    }
    setmap_points.emplace_back( jmapgen_int( first.x ), jmapgen_int( first.y ), jmapgen_int( 0 ),
                                jmapgen_int( last.x ), jmapgen_int( last.y ), JMAPGEN_SETMAP_SQUARE_ITEM_REMOVE,
                                jmapgen_int( 0 ) );
    extent_ = point( std::max( extent_.x, last.x ), std::max( extent_.y, last.y ) );
}

void mapgen_patch::set_faction_owner( const jmapgen_place &where, const faction_id &owner )
{
    add_piece( where, ccb::internal::mapgen_split::make_jmapgen_faction( owner ) );
}

void mapgen_patch::add_item_group( const jmapgen_place &where, const item_group_id &group,
                                   const jmapgen_int &chance )
{
    add_piece( where, ccb::internal::mapgen_split::make_jmapgen_item_group( group, chance ) );
}

void mapgen_patch::add_named_stamp( const jmapgen_place &where,
                                    const std::vector<std::pair<nested_mapgen_id, int>> &choices )
{
    const int low = std::min<int>( min_z_offset_, where.z.val );
    const int high = std::max<int>( max_z_offset_, where.z.valmax );
    if( high - low > OVERMAP_DEPTH + OVERMAP_HEIGHT ) {
        throw std::invalid_argument( "Mapgen stamp spans more levels than the world contains" );
    }
    add_piece( where, ccb::internal::mapgen_split::make_jmapgen_nested( choices ) );
    min_z_offset_ = low;
    max_z_offset_ = high;
}

void mapgen_patch::add_stamp( const jmapgen_place &where, const mapgen_patch &layout, int chance )
{
    if( layout.objects.empty() && layout.setmap_points.empty() ) {
        throw std::invalid_argument( "Mapgen stamp layout must contain a placement" );
    }
    const int low = std::min( min_z_offset_, where.z.val + layout.min_z_offset_ );
    const int high = std::max( max_z_offset_, where.z.valmax + layout.max_z_offset_ );
    if( high - low > OVERMAP_DEPTH + OVERMAP_HEIGHT ) {
        throw std::invalid_argument( "Mapgen stamp spans more levels than the world contains" );
    }
    add_piece( where, make_shared_fast<jmapgen_patch_stamp>( layout.objects, layout.setmap_points,
            layout.flags_, chance ), layout.extent_ );
    min_z_offset_ = low;
    max_z_offset_ = high;
}

void mapgen_patch::add_piece( const jmapgen_place &where,
                              const shared_ptr_fast<const jmapgen_piece> &piece,
                              const point &local_extent )
{
    const point reach = point( where.x.valmax, where.y.valmax ) + local_extent;
    if( where.x.val < 0 || where.y.val < 0 || reach.x >= mapgensize.x() ||
        reach.y >= mapgensize.y() ) {
        throw std::invalid_argument( "Mapgen patch placement must fit in one OMT" );
    }
    objects.add( where, piece );
    extent_ = point( std::max( extent_.x, reach.x ), std::max( extent_.y, reach.y ) );
}

std::shared_ptr<mapgen_function_json_nested> mapgen_patch::freeze_nested(
    const int size, const std::string &context ) const
{
    if( size < 1 || size > mapgensize.x() || size > mapgensize.y() ||
        extent_.x >= size || extent_.y >= size ) {
        throw std::invalid_argument( "Nested mapgen placements must fit the declared square" );
    }
    return std::make_shared<mapgen_function_json_nested>( context, size, objects, setmap_points,
            flags_ );
}

mapgen_function_json_nested::mapgen_function_json_nested(
    const std::string &context, const int size, jmapgen_objects placements,
    std::vector<jmapgen_setmap> setmap, const enum_bitset<jmapgen_flags> &flags )
    : mapgen_function_json_nested( JsonObject(), context )
{
    mapgensize = point_rel_ms( size, size );
    total_size = mapgensize;
    flags_ = flags;
    objects = std::move( placements );
    objects.finalize();
    setmap_points = std::move( setmap );
    std::stable_sort( setmap_points.begin(), setmap_points.end(),
                      ccb::internal::mapgen_split::compare_phases );
    is_ready = true;
}

std::unique_ptr<update_mapgen_function_json> mapgen_patch::freeze_update(
    const std::string &context ) const
{
    auto prepared = std::make_unique<mapgen_patch>( *this );
    prepared->context_ = context;
    prepared->objects.finalize();
    std::stable_sort( prepared->setmap_points.begin(), prepared->setmap_points.end(),
                      ccb::internal::mapgen_split::compare_phases );
    prepared->is_ready = true;
    return std::unique_ptr<update_mapgen_function_json>( prepared.release() );
}

ret_val<void> mapgen_patch::run( ccb::sim::WorldRuntime *const rt, const tripoint_abs_omt &position,
                                 mission *const active_mission, const bool cancel_on_collision ) const
{
    if( position.z() + min_z_offset_ < -OVERMAP_DEPTH ||
        position.z() + max_z_offset_ > OVERMAP_HEIGHT ) {
        return ret_val<void>::make_failure( "Mapgen patch falls outside the world's z-levels" );
    }
    mapgen_patch prepared( *this );
    prepared.objects.finalize();
    const ret_val<void> result = prepared.update_map( rt, position, {}, tripoint_rel_ms::zero,
        active_mission,
        cancel_on_collision );
    if( map *const bubble = rt != nullptr ? rt->primary_map() : nullptr ) {
        for( int offset = min_z_offset_; offset <= max_z_offset_; ++offset ) {
            if( offset != 0 ) {
                bubble->invalidate_map_cache( position.z() + offset );
            }
        }
    }
    return result;
}

ret_val<void> mapgen_patch::run( const tripoint_abs_omt &position, mission *const active_mission,
                                 const bool cancel_on_collision ) const
{
    // WAVE2-CROSS-SHARD
    return run( g != nullptr ? &g->runtime() : nullptr, position, active_mission,
                cancel_on_collision );
}

mapgen_update_func add_mapgen_update_func( const JsonObject &jo, bool &defer )
{
    if( jo.has_string( "mapgen_update_id" ) ) {
        const update_mapgen_id mapgen_update_id{ jo.get_string( "mapgen_update_id" ) };
        const auto update_function = [mapgen_update_id]( const tripoint_abs_omt & omt_pos,
        mission * miss ) {
            run_mapgen_update_func( mapgen_update_id, omt_pos, {}, miss, false );
        };
        return update_function;
    }

    update_mapgen_function_json json_data( {},
                                           "unknown object in add_mapgen_update_func" );
    ccb::internal::mapgen_split::mapgen_defer::defer = defer;
    if( !json_data.setup_update( jo ) ) {
        const auto null_function = []( const tripoint_abs_omt &, mission * ) {
        };
        return null_function;
    }
    const auto update_function = [json_data]( const tripoint_abs_omt & omt_pos, mission * miss ) {
        json_data.update_map( omt_pos, {}, tripoint_rel_ms::zero, miss );
    };
    defer = ccb::internal::mapgen_split::mapgen_defer::defer;
    ccb::internal::mapgen_split::mapgen_defer::jsi = JsonObject();
    return update_function;
}

ret_val<void> run_mapgen_update_func(
    ccb::sim::WorldRuntime *const rt,
    const update_mapgen_id &update_mapgen_id, const tripoint_abs_omt &omt_pos,
    const mapgen_arguments &args, mission *miss, bool cancel_on_collision, bool mirror_horizontal,
    bool mirror_vertical, int rotation )
{
    const auto update_function = update_mapgens.find( update_mapgen_id );

    if( update_function == update_mapgens.end() || update_function->second.funcs().empty() ) {
        return ret_val<void>::make_failure( _( missing_update_operation ) );
    }
    return update_function->second.funcs()[0]->update_map(
               rt, omt_pos, args, tripoint_rel_ms::zero, miss, cancel_on_collision,
               mirror_horizontal, mirror_vertical, rotation );
}

// WAVE2-CROSS-SHARD
ret_val<void> run_mapgen_update_func(
    const update_mapgen_id &update_mapgen_id, const tripoint_abs_omt &omt_pos,
    const mapgen_arguments &args, mission *miss, bool cancel_on_collision, bool mirror_horizontal,
    bool mirror_vertical, int rotation )
{
    return run_mapgen_update_func(
               g != nullptr ? &g->runtime() : nullptr, update_mapgen_id, omt_pos, args, miss,
               cancel_on_collision, mirror_horizontal, mirror_vertical, rotation );
}

ret_val<void> run_mapgen_update_func( const update_mapgen_id &update_mapgen_id, mapgendata &dat,
                                      const bool cancel_on_collision )
{
    const auto update_function = update_mapgens.find( update_mapgen_id );
    if( update_function == update_mapgens.end() || update_function->second.funcs().empty() ) {
        return ret_val<void>::make_failure( _( missing_update_operation ) );
    }
    return update_function->second.funcs()[0]->update_map( dat, tripoint_rel_ms::zero,
            cancel_on_collision );
}

namespace
{

bool apply_construction_marker_in(
    ccb::sim::WorldRuntime *const rt, const update_mapgen_id &update_mapgen_id,
    const tripoint_abs_omt &omt_pos, const mapgen_arguments &args, bool mirror_horizontal,
    bool mirror_vertical, int rotation, bool apply )
{
    const auto update_function = update_mapgens.find( update_mapgen_id );

    if( update_function == update_mapgens.end() || update_function->second.funcs().empty() ) {
        return false;
    }

    small_fake_map tmp_map( ccb::internal::mapgen_split::ter_t_grass );
    tmp_map.bind_world( rt );

    mapgendata base_fake_md( *tmp_map.cast_to_map(), mapgendata::dummy_settings );
    mapgendata fake_md( base_fake_md, args );
    fake_md.skip = { mapgen_phase::zones };

    std::unique_ptr<tinymap> p_update_tmap = std::make_unique<tinymap>( rt );
    tinymap &update_tmap = *p_update_tmap;

    update_tmap.load( omt_pos, true );
    update_tmap.rotate( 4 - rotation );
    update_tmap.mirror( mirror_horizontal, mirror_vertical );

    {
        mapgendata md_base( omt_pos, *update_tmap.cast_to_map(), 0.0f, calendar::start_of_cataclysm,
                            nullptr );
        mapgendata md( md_base, args );

        rotation_guard rot( md );

        if( update_function->second.funcs()[0]->update_map( fake_md ).success() ) {
            for( const tripoint_omt_ms &pos : tmp_map.points_on_zlevel( omt_pos.z() ) ) {
                if( tmp_map.ter( pos ) != ccb::internal::mapgen_split::ter_t_grass ||
                    tmp_map.has_furn( pos ) ) {
                    if( apply ) {
                        update_tmap.add_field( pos, fd_construction_site, 1, time_duration::from_turns( 0 ), false );
                    } else {
                        update_tmap.delete_field( pos, fd_construction_site );
                    }
                }
            }
        }
    }

    update_tmap.mirror( mirror_horizontal, mirror_vertical );
    update_tmap.rotate( rotation );

    return true;
}

} // namespace

bool apply_construction_marker( ccb::sim::WorldRuntime *const rt,
                                const update_mapgen_id &update_mapgen_id,
                                const tripoint_abs_omt &omt_pos,
                                const mapgen_arguments &args, bool mirror_horizontal,
                                bool mirror_vertical, int rotation, bool apply )
{
    return apply_construction_marker_in(
               rt, update_mapgen_id, omt_pos, args, mirror_horizontal, mirror_vertical, rotation,
               apply );
}

// WAVE2-CROSS-SHARD
bool apply_construction_marker( const update_mapgen_id &update_mapgen_id,
                                const tripoint_abs_omt &omt_pos,
                                const mapgen_arguments &args, bool mirror_horizontal,
                                bool mirror_vertical, int rotation, bool apply )
{
    return apply_construction_marker_in(
               g != nullptr ? &g->runtime() : nullptr, update_mapgen_id, omt_pos, args,
               mirror_horizontal, mirror_vertical, rotation, apply );
}

namespace
{

std::pair<std::map<ter_id, int>, std::map<furn_id, int>> get_changed_ids_from_update_in(
    ccb::sim::WorldRuntime *const rt, const update_mapgen_id &update_mapgen_id,
    const mapgen_arguments &mapgen_args, ter_id const &base_ter )
{
    std::map<ter_id, int> terrains;
    std::map<furn_id, int> furnitures;

    const auto update_function = update_mapgens.find( update_mapgen_id );

    if( update_function == update_mapgens.end() || update_function->second.funcs().empty() ) {
        return std::make_pair( terrains, furnitures );
    }

    small_fake_map tmp_map( base_ter );
    tmp_map.bind_world( rt );

    mapgendata base_fake_md( *tmp_map.cast_to_map(), mapgendata::dummy_settings );
    mapgendata fake_md( base_fake_md, mapgen_args );
    fake_md.skip = { mapgen_phase::zones };

    if( update_function->second.funcs()[0]->update_map( fake_md ).success() ) {
        const furn_id furn_null = furn_str_id::NULL_ID();
        for( int z = -OVERMAP_DEPTH; z <= OVERMAP_DEPTH; z++ ) {
            for( int gx = 0; gx < 2; gx++ ) {
                for( int gy = 0; gy < 2; gy++ ) {
                    const submap *sm = tmp_map.maptile_at(
                                           tripoint_omt_ms{ gx * SEEX, gy * SEEY, z } ).wrapped_submap();
                    if( sm == nullptr ) {
                        continue;
                    }
                    if( sm->is_uniform() ) {
                        const ter_id ut = sm->get_ter( point_sm_ms::zero );
                        if( ut != base_ter ) {
                            terrains[ut] += SEEX * SEEY;
                        }
                        continue;
                    }
                    for( int x = 0; x < SEEX; x++ ) {
                        for( int y = 0; y < SEEY; y++ ) {
                            const point_sm_ms p{ x, y };
                            const ter_id ter_at_pos = sm->get_ter( p );
                            if( ter_at_pos != base_ter ) {
                                terrains[ter_at_pos] += 1;
                            }
                            const furn_id furn_at_pos = sm->get_furn( p );
                            if( furn_at_pos != furn_null ) {
                                furnitures[furn_at_pos] += 1;
                            }
                        }
                    }
                }
            }
        }
    }
    return std::make_pair( terrains, furnitures );
}

} // namespace

std::pair<std::map<ter_id, int>, std::map<furn_id, int>> get_changed_ids_from_update(
    ccb::sim::WorldRuntime *const rt, const update_mapgen_id &update_mapgen_id,
    const mapgen_arguments &mapgen_args, ter_id const &base_ter )
{
    return get_changed_ids_from_update_in( rt, update_mapgen_id, mapgen_args, base_ter );
}

std::pair<std::map<ter_id, int>, std::map<furn_id, int>> get_changed_ids_from_update(
    const update_mapgen_id &update_mapgen_id,
    const mapgen_arguments &mapgen_args, ter_id const &base_ter )
{
    // WAVE2-CROSS-SHARD: mapgen_functions.h lacks WorldRuntime*
    return get_changed_ids_from_update_in(
               g != nullptr ? &g->runtime() : nullptr, update_mapgen_id, mapgen_args, base_ter );
}
