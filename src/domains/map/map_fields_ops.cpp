#include "map_internal.h"
#include "domains/map/map_lazy_z.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

/*
 * Get wrapper for all fields at xyz
 */
const field &map::field_at( const tripoint_bub_ms &p ) const
{
    static const field empty_field;
    if( !inbounds( p ) ) {
        return empty_field;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get field at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return empty_field;
    }

    return current_submap->get_field( l );
}


/*
 * As above, except not const
 */
field &map::field_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return cache_state_.oob_field();
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get field at (%d,%d,%d) but the submap is not loaded", p.x(), p.y(), p.z() );
        return cache_state_.oob_field();
    }

    return current_submap->get_field( l );
}


time_duration ccb::domains::maps::mod_field_age( map &map_self,  const tripoint_bub_ms &p,
        const field_type_id &type,
        const time_duration &offset )
{
    return ccb::domains::maps::set_field_age( map_self,  p, type, offset, true );
}


int ccb::domains::maps::mod_field_intensity( map &map_self,  const tripoint_bub_ms &p,
        const field_type_id &type,
        const int offset )
{
    return ccb::domains::maps::set_field_intensity( map_self,  p, type, offset, true );
}


time_duration ccb::domains::maps::set_field_age( map &map_self,  const tripoint_bub_ms &p,
        const field_type_id &type,
        const time_duration &age, const bool isoffset )
{
    if( field_entry *const field_ptr = map_self.get_field( p, type ) ) {
        return field_ptr->set_field_age( ( isoffset ? field_ptr->get_field_age() : 0_turns ) + age );
    }
    return -1_turns;
}


/*
 * set intensity of field type at point, creating if not present, removing if intensity is 0
 * returns resulting intensity, or 0 for not present
 */
int ccb::domains::maps::set_field_intensity( map &map_self,  const tripoint_bub_ms &p,
        const field_type_id &type,
        const int new_intensity,
        bool isoffset )
{
    field_entry *field_ptr = map_self.get_field( p, type );
    if( field_ptr != nullptr ) {
        const int prev_intensity = field_ptr->is_field_alive() ? field_ptr->get_field_intensity() : 0;
        const int adj = ( isoffset && field_ptr->is_field_alive() ?
                          field_ptr->get_field_intensity() : 0 ) + new_intensity;
        field_ptr->set_field_intensity( adj );
        const int after_intensity = field_ptr->is_field_alive() ? field_ptr->get_field_intensity() : 0;
        ccb::domains::maps::on_field_intensity_changed(
            map_self, p, *type, prev_intensity, after_intensity );
        return adj;
    } else if( new_intensity > 0 ) {
        return map_self.add_field( p, type, new_intensity ) ? new_intensity : 0;
    }

    return 0;
}


time_duration map::get_field_age( const tripoint_bub_ms &p, const field_type_id &type ) const
{
    const field_entry *field_ptr = field_at( p ).find_field( type );
    return field_ptr == nullptr ? -1_turns : field_ptr->get_field_age();
}


int map::get_field_intensity( const tripoint_bub_ms &p, const field_type_id &type ) const
{
    const field_entry *field_ptr = get_field( p, type );
    return field_ptr == nullptr ? 0 : field_ptr->get_field_intensity();
}


bool ccb::domains::maps::has_field_at( const map &map_self,  const tripoint_bub_ms &p,
                                       bool check_bounds )
{
    if( ( check_bounds && !map_self.inbounds( p ) ) || ( !map_self.supports_zlevels() &&
            p.z() != map_self.abs_sub.z() ) ) {
        return false;
    }
    const submap *const sm = map_self.unsafe_get_submap_at( p );
    return sm && sm->field_count > 0;
}


bool ccb::domains::maps::has_field_at( const map &map_self,  const tripoint_bub_ms &p,
                                       const field_type_id &type )
{
    return map_self.get_field( p, type ) != nullptr;
}


template<typename Map>
static cata::copy_const<Map, field_entry> *get_field_helper(
    Map &m, const tripoint_bub_ms &p, const field_type_id &type )
{
    if( !m.inbounds( p ) || ( !m.supports_zlevels() && p.z() != m.get_abs_sub().z() ) ) {
        return nullptr;
    }

    point_sm_ms l;
    auto *const current_submap = m.unsafe_get_submap_at( tripoint_bub_ms( p ), l );
    if( !current_submap || current_submap->field_count <= 0 ) {
        return nullptr;
    }

    return current_submap->get_field( l ).find_field( type );
}


field_entry *map::get_field( const tripoint_bub_ms &p, const field_type_id &type )
{
    return get_field_helper( *this, p, type );
}


const field_entry *map::get_field( const tripoint_bub_ms &p, const field_type_id &type ) const
{
    return get_field_helper( *this, p, type );
}


std::optional<field_entry> ccb::domains::maps::get_impassable_field_at( map &map_self,
        const tripoint_bub_ms &p )
{
    std::optional<field_entry> potential_field;
    for( auto &pr : map_self.field_at( p ) ) {
        field_entry &fd = pr.second;
        if( fd.get_intensity_level().move_cost < 0 ) {
            return fd;
        }
    }
    return potential_field;
}


bool ccb::domains::maps::impassable_field_at( map &map_self,  const tripoint_bub_ms &p )
{
    for( auto &pr : map_self.field_at( p ) ) {
        field_entry &fd = pr.second;
        if( fd.get_intensity_level().move_cost < 0 ) {
            return true;
        }
    }
    return false;
}


std::vector<field_type_id> ccb::domains::maps::get_impassable_field_type_ids_at( map &map_self,
        const tripoint_bub_ms &p )
{
    std::vector<field_type_id> fields;
    for( auto &fa : map_self.field_at( p ) ) {
        if( fa.second.get_intensity_level().move_cost < 0 ) {
            fields.emplace_back( fa.first );
        }
    }
    return fields;
}


bool map::dangerous_field_at( const tripoint_bub_ms &p )
{
    for( auto &pr : field_at( p ) ) {
        field_entry &fd = pr.second;
        if( fd.is_dangerous() ) {
            return true;
        }
    }
    return false;
}


bool ccb::domains::maps::mopsafe_field_at( map &map_self,  const tripoint_bub_ms &p )
{
    for( const std::pair<const int_id<field_type>, field_entry> &pr : map_self.field_at( p ) ) {
        const field_entry &fd = pr.second;
        if( !fd.is_mopsafe() ) {
            return false;
        }
    }
    return true;
}


bool map::add_field( const tripoint_bub_ms &p, const field_type_id &type_id, int intensity,
                     const time_duration &age, bool hit_player, effect_source source )
{
    if( !inbounds( p ) ) {
        return false;
    }

    if( !type_id ) {
        return false;
    }

    // Don't spawn non-gaseous fields on open air
    if( has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p ) && type_id.obj().phase != phase_id::GAS ) {
        return false;
    }

    // Don't spawn liquid fields on water tiles
    if( has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) && type_id.obj().phase == phase_id::LIQUID ) {
        return false;
    }

    // Hacky way to force electricity fields to become unlit electricity fields
    const field_type_id &converted_type_id = ( type_id == fd_electricity ||
            type_id == fd_electricity_unlit ) ? ccb::domains::maps::get_applicable_electricity_field( *this,
                    p ) : type_id;
    const field_type &fd_type = *converted_type_id;

    intensity = std::min( intensity, fd_type.get_max_intensity() );
    if( intensity <= 0 ) {
        return false;
    }
    if( !cache_state_.mapgen_in_progress ) {
        if( const submap *const probe_sm = unsafe_get_submap_at( p );
            probe_sm != nullptr && probe_sm->is_deferred_mapgen() ) {
            ccb::domains::maps::materialize_deferred_at_bub( *this, p );
        }
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to add field at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }
    current_submap->ensure_nonuniform();
    ccb::domains::maps::invalidate_max_populated_zlev( *this,  p.z() );

    const field_entry *const prev_entry = current_submap->get_field( l ).find_field(
            converted_type_id );
    const int prev_intensity =
        ( prev_entry != nullptr && prev_entry->is_field_alive() ) ? prev_entry->get_field_intensity() : 0;

    if( current_submap->get_field( l ).add_field( converted_type_id, intensity, age, source ) ) {
        ++current_submap->field_count;
    }

    if( hit_player ) {
        if( world() != nullptr && world()->primary_character() != nullptr && is_reality_bubble() ) {
            Character &player_character = world()->player();
            if( p == player_character.pos_bub() ) {
                //Hit the player with the field if it spawned on top of them.
                ccb::domains::maps::creature_in_field( *this,  player_character );
            }
        }
    }

    const field_entry *const after_entry = current_submap->get_field( l ).find_field(
            converted_type_id );
    const int after_intensity =
        ( after_entry != nullptr &&
          after_entry->is_field_alive() ) ? after_entry->get_field_intensity() : 0;
    ccb::domains::maps::on_field_intensity_changed(
        *this, p, fd_type, prev_intensity, after_intensity );

    return true;
}


void map::remove_field( const tripoint_bub_ms &p, const field_type_id &field_to_remove )
{
    ccb::domains::maps::set_field_intensity( *this,  p, field_to_remove, 0 );
}


void map::delete_field( const tripoint_bub_ms &p, const field_type_id &field_to_remove )
{
    if( !has_loaded_submap( p ) ) {
        return;
    }
    submap *current_submap = this->unsafe_get_submap_at( p );
    field &curfield = this->get_field( p );

    // when displayed_field_type == fd_null it means that `curfield` has no fields inside
    // avoids instantiating (relatively) expensive map iterator
    if( !curfield.displayed_field_type() ) {
        return;
    }

    for( auto it = curfield.begin(); it != curfield.end(); it++ ) {
        if( it->second.get_field_type() == field_to_remove ) {
            --current_submap->field_count;
            curfield.remove_field( it );
            ccb::domains::maps::on_field_modified( *this,  p, *field_to_remove );
            break;
        }
    }
}


void map::clear_fields( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( !current_submap ) {
        return;
    }
    for( const auto &entry : current_submap->get_field( l ) ) {
        ccb::domains::maps::on_field_modified( *this,  p, *entry.second.get_field_type() );
    }
    current_submap->clear_fields( l );
}


namespace
{
struct FieldOpticalState {
    bool transparent = true;
    float translucency = 0.0f;
    float light_emitted = 0.0f;
    float local_light_override = -1.0f;
    light_color_rgb light_color{};
    bool dangerous = false;
};

FieldOpticalState field_optical_state( const field_type &fd_type, const int intensity )
{
    if( intensity <= 0 ) {
        return {};
    }
    const field_intensity_level &lvl = fd_type.get_intensity_level( intensity - 1 );
    const bool is_transparent = lvl.transparent && !fd_type.dirty_transparency_cache;
    return FieldOpticalState{
        is_transparent,
        lvl.translucency,
        lvl.light_emitted,
        lvl.local_light_override,
        lvl.light_color,
        lvl.dangerous
    };
}
} // namespace

void ccb::domains::maps::on_field_intensity_changed(
    map &map_self, const tripoint_bub_ms &p, const field_type &fd_type,
    const int prev_intensity, const int new_intensity )
{
    const int max_int = fd_type.get_max_intensity();
    const int prev_eff = std::max( 0, std::min( prev_intensity, max_int ) );
    const int new_eff = std::max( 0, std::min( new_intensity, max_int ) );
    if( prev_eff == new_eff ) {
        return;
    }
    const FieldOpticalState before = field_optical_state( fd_type, prev_eff );
    const FieldOpticalState after = field_optical_state( fd_type, new_eff );
    const bool affects_populated = ( prev_eff == 0 ) != ( new_eff == 0 );
    const bool affects_transparency =
        before.transparent != after.transparent ||
        ( ( !before.transparent || !after.transparent ) && before.translucency != after.translucency );
    const bool affects_light =
        affects_transparency ||
        before.light_emitted != after.light_emitted ||
        before.local_light_override != after.local_light_override ||
        before.light_color != after.light_color;
    const bool affects_danger = before.dangerous != after.dangerous;

    if( affects_populated || affects_light || affects_transparency || affects_danger ) {
        ccb::internal::map_split::visit_tile_views(
        map_self, p, [&]( map & view, const tripoint_bub_ms & local ) {
            if( affects_populated ) {
                ccb::domains::maps::invalidate_max_populated_zlev( view, local.z() );
            }
            if( affects_light ) {
                ccb::domains::maps::set_lightmap_cache_dirty( view, local.z() );
            }
            if( affects_transparency ) {
                view.set_transparency_cache_dirty( local, true );
                view.set_seen_cache_dirty( local );
            }
            if( affects_danger ) {
                view.set_pathfinding_cache_dirty( local );
            }
        } );
    }
    if( map_self.supports_zlevels() && fd_type.accelerated_decay && affects_populated ) {
        ccb::domains::maps::support_dirty( map_self, p );
    }
}

void ccb::domains::maps::on_field_modified( map &map_self,  const tripoint_bub_ms &p,
        const field_type &fd_type )
{
    const bool affects_transparency = fd_type.dirty_transparency_cache || !fd_type.is_transparent();
    bool affects_light = affects_transparency;
    if( !affects_light ) {
        for( const field_intensity_level &lvl : fd_type.intensity_levels ) {
            if( lvl.light_emitted > 0.0f || lvl.local_light_override >= 0.0f ) {
                affects_light = true;
                break;
            }
        }
    }

    ccb::internal::map_split::visit_tile_views( map_self, p, [&]( map & view,
    const tripoint_bub_ms & local ) {
        ccb::domains::maps::invalidate_max_populated_zlev( view,  local.z() );
        if( affects_light ) {
            ccb::domains::maps::set_lightmap_cache_dirty( view,  local.z() );
        }

        if( affects_transparency ) {
            view.set_transparency_cache_dirty( local, true );
            view.set_seen_cache_dirty( local );
        }

        if( fd_type.is_dangerous() ) {
            view.set_pathfinding_cache_dirty( local );
        }
    } );

    // Ensure blood type fields don't hang in the air
    if( map_self.supports_zlevels() && fd_type.accelerated_decay ) {
        ccb::domains::maps::support_dirty( map_self,  p );
    }
}


void ccb::domains::maps::add_splatter( map &map_self,  const field_type_id &type,
                                       const tripoint_bub_ms &where, int intensity )
{
    if( intensity <= 0 ) {
        return;
    }
    if( type.obj().is_splattering ) {
        if( const optional_vpart_position vp = map_self.veh_at( where ) ) {
            vehicle *const veh = &vp->vehicle();
            // Might be -1 if all the vehicle's parts at where are marked for removal
            const int part = veh->is_subtile()
                             ? veh->part_displayed_at_world_tile( veh->part( vp->part_index() ).precalc[0], true )
                             : veh->part_displayed_at( vp->mount_pos3(), true );
            if( part != -1 ) {
                veh->part( part ).blood += 200 * std::min( intensity, 3 ) / 3;
                return;
            }
        }
    }
    ccb::domains::maps::mod_field_intensity( map_self,  where, type, intensity );
}


void ccb::domains::maps::add_splatter_trail( map &map_self,  const field_type_id &type,
        const tripoint_bub_ms &from,
        const tripoint_bub_ms &to )
{
    if( !type.id() ) {
        return;
    }
    const auto trail = line_to( from, to );
    int remainder = trail.size();
    for( const tripoint_bub_ms &elem : trail ) {
        ccb::domains::maps::add_splatter( map_self,  type, elem );
        remainder--;
        if( map_self.impassable( elem ) ) { // Blood splatters stop at walls.
            ccb::domains::maps::add_splatter( map_self,  type, elem, remainder );
            return;
        }
    }
}


void ccb::domains::maps::add_splash( map &map_self,  const field_type_id &type,
                                     const tripoint_bub_ms &center, int radius,
                                     int intensity )
{
    if( !type.id() ) {
        return;
    }
    // TODO: use Bresenham here and take obstacles into account
    for( const tripoint_bub_ms &pnt : map_self.points_in_radius( center, radius ) ) {
        if( trig_dist( pnt, center ) <= radius &&
            !ccb::sim::random::chance( map_self.world(),  intensity ) ) {
            ccb::domains::maps::add_splatter( map_self,  type, pnt );
        }
    }
}


field &map::get_field( const tripoint_bub_ms &p )
{
    return field_at( p );
}
