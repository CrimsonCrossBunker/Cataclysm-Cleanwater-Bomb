#include "domains/game/action.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <optional>
#include <string>

#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/game_constants.h"
#include "domains/items/flag.h"
#include "domains/systems/input_enums.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/iuse/iuse.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/combat/sling.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"


static const itype_id itype_swim_fins( "swim_fins" );

static const quality_id qual_BUTCHER( "BUTCHER" );
static const quality_id qual_CUT_FINE( "CUT_FINE" );

class temp_crafting_inventory;

bool can_butcher_at( map &here, const tripoint_bub_ms &p )
{
    map_stack items = here.i_at( p );
    // Early exit when there's definitely nothing to butcher
    if( items.empty() ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = here.world();
    cata_assert( wr != nullptr && wr->primary_character() != nullptr );
    Character &player_character = wr->player();
    // TODO: unify this with game::butcher
    const int factor = player_character.max_quality( qual_BUTCHER, pickup_range );
    const int factorD = player_character.max_quality( qual_CUT_FINE, pickup_range );
    bool has_item = false;
    bool has_corpse = false;

    const temp_crafting_inventory &crafting_inv = player_character.crafting_inventory();

    static const std::string salvage_string = "salvage";
    const auto salvage_filter = []( const item & it ) {
        return ccb::domains::items::get_usable_item( it,  salvage_string ) != nullptr;
    };
    const std::vector<item *> salvage_tools = player_character.items_with( salvage_filter );
    const iuse_actor *salvage_iuse = nullptr;
    if( !salvage_tools.empty() ) {
        item *usable = ccb::domains::items::get_usable_item( *( salvage_tools.front() ),  salvage_string );
        salvage_iuse = usable->get_use( salvage_string )->get_actor_ptr();
    }

    for( item &items_it : items ) {
        if( items_it.is_corpse() ) {
            if( factor != INT_MIN  || factorD != INT_MIN ) {
                has_corpse = true;
            }
        } else if( ccb::domains::character::can_disassemble( player_character,  items_it,
                   crafting_inv ).success() ||
                   ( salvage_iuse && salvage_iuse->valid_to_cut_up( nullptr, items_it ) ) ) {
            has_item = true;
        }
    }
    return has_corpse || has_item;
}

static bool is_near_subtile_vehicle( const map &here, const vehicle &v,
                                     const tripoint_bub_ms &a, const tripoint_bub_ms &b )
{
    if( !v.is_subtile() ) {
        return false;
    }
    const tripoint_bub_ms orig = v.pos_bub( here );
    const int scale = std::max( 1, v.grid_scale );
    const int rad_x = std::max( std::abs( v.mount_min.x() ), std::abs( v.mount_max.x() ) );
    const int rad_y = std::max( std::abs( v.mount_min.y() ), std::abs( v.mount_max.y() ) );
    const int max_rad = ( rad_x + rad_y ) / scale + 2;
    return std::max( std::abs( a.x() - orig.x() ), std::abs( a.y() - orig.y() ) ) <= max_rad ||
           std::max( std::abs( b.x() - orig.x() ), std::abs( b.y() - orig.y() ) ) <= max_rad;
}

static bool has_closed_locked_openable_at( const vehicle &veh, const int part_index )
{
    const std::vector<int> parts_here =
        veh.is_subtile()
        ? veh.parts_at_world_tile( veh.parts[part_index].precalc[0] )
        : veh.parts_at_relative(
            veh.parts[part_index].mount_pos3(), true, true );
    for( const int elem : parts_here ) {
        if( elem < 0 || elem >= veh.part_count() ) {
            continue;
        }
        const vehicle_part &vpart = veh.part( elem );
        const vpart_info &vpi = vpart.info();
        if( vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "CABIN_WINDOW" ) &&
            vpart.is_available() && vpart.open == 0 && vpart.locked ) {
            return true;
        }
    }
    return false;
}

static bool can_open_or_close_nearby_subtile( map &here, Character &u, const tripoint_bub_ms &p,
        const tripoint_bub_ms &player_pos, const bool has_vp_at_p, const bool open )
{
    using ccb::domains::vehicles::subtile::evaluate_vehicle_step;
    using ccb::domains::vehicles::subtile::step_actor_ctx;
    using ccb::domains::vehicles::subtile::step_verdict;
    using ccb::domains::vehicles::subtile::subtile_step_plan;
    using ccb::domains::vehicles::subtile::subtile_world_tile_cell;

    if( p.z() != player_pos.z() ) {
        return false;
    }
    bool has_nearby_subtile = false;
    const int z_min = std::max( -OVERMAP_DEPTH, p.z() - 1 );
    const int z_max = std::min( OVERMAP_HEIGHT, p.z() + 1 );
    for( int z = z_min; z <= z_max; ++z ) {
        const level_cache *const zcache = here.get_cache_lazy( z );
        if( zcache == nullptr || zcache->vehicle_list.empty() ) {
            continue;
        }
        for( const vehicle *const v : zcache->vehicle_list ) {
            if( v == nullptr || ( z != p.z() && !v->has_multi_z_parts ) ||
                !is_near_subtile_vehicle( here, *v, player_pos, p ) ) {
                continue;
            }
            has_nearby_subtile = true;
            if( !has_vp_at_p ) {
                const subtile_world_tile_cell *const cell =
                    v->find_world_tile_cell( p - v->pos_bub( here ) );
                if( cell != nullptr && ( open ? cell->has_closed_door : cell->has_open_door ) &&
                    v->find_directional_door_part( u, p.xy() - player_pos.xy(), open ) >= 0 ) {
                    return true;
                }
            }
        }
    }
    if( !open || !has_nearby_subtile || p == player_pos ) {
        return false;
    }
    step_actor_ctx ctx;
    ctx.ch = &u;
    ctx.allow_interior_slide = false;
    ctx.allow_threshold_step = false;
    ctx.assume_inside_if_on_boardable = false;
    const subtile_step_plan plan = evaluate_vehicle_step( here, player_pos, p, ctx );
    if( plan.verdict != step_verdict::blocked_door || plan.target_vehicle == nullptr ||
        plan.blocker_part_idx < 0 || plan.blocker_part_idx >= plan.target_vehicle->part_count() ) {
        return false;
    }
    const vehicle_part &bvp = plan.target_vehicle->part( plan.blocker_part_idx );
    return !bvp.removed && !bvp.is_fake && bvp.is_available() && bvp.open == 0;
}

static bool can_open_or_close_at( map &here, Character &u, const tripoint_bub_ms &p,
                                  const tripoint_bub_ms &player_pos, const bool open )
{
    const optional_vpart_position vp = here.veh_at( p );
    if( vp ) {
        const vehicle &veh = vp->vehicle();
        const bool outside = veh.is_subtile()
                             ? ( veh.find_passenger_part( u ) < 0 )
                             : ( veh_pointer_or_null( here.veh_at( player_pos ) ) != &veh );
        const int part = open
                         ? ccb::domains::vehicles::interaction::next_part_to_open(
                             veh, vp->part_index(), outside )
                         : ccb::domains::vehicles::interaction::next_part_to_close(
                             veh, vp->part_index(), outside );
        if( part >= 0 ) {
            return true;
        }
        if( open && ( ( outside && ccb::domains::vehicles::interaction::next_part_to_open(
                            veh, vp->part_index(), false ) >= 0 ) ||
                      has_closed_locked_openable_at( veh, vp->part_index() ) ) ) {
            return true;
        }
    }
    const bool inside = !here.is_outside( player_pos );
    const bool terrain_ok = open ? here.open_door( u, p, inside, true )
                            : here.close_door( p, inside, true );
    if( terrain_ok ) {
        return true;
    }
    const optional_vpart_position vp_player = here.veh_at( player_pos );
    if( vp_player && vp_player->vehicle().is_subtile() &&
        vp_player->vehicle().find_directional_door_part(
            u, p.xy() - player_pos.xy(), open ) >= 0 ) {
        return true;
    }
    return can_open_or_close_nearby_subtile( here, u, p, player_pos, vp.has_value(), open );
}

bool can_move_vertical_at( const map &here, const tripoint_bub_ms &p, int movez )
{
    if( !here.inbounds_z( p.z() + movez ) ) {
        return false;
    }
    if( const optional_vpart_position vp = here.veh_at( p );
        vp && ccb::domains::vehicles::topology::deck_transition( vp->vehicle(),  here, p, movez ) ) {
        return true;
    }
    ccb::sim::WorldRuntime *const wr = here.world();
    cata_assert( wr != nullptr && wr->primary_character() != nullptr );
    Character &player_character = wr->player();
    // TODO: unify this with game::move_vertical
    if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) &&
        here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, p ) ) {
        if( movez == -1 ) {
            return !player_character.is_underwater() && !player_character.worn_with_flag( flag_FLOTATION );
        } else {
            return ccb::domains::character::swim_speed( player_character ) < 500 ||
                   player_character.is_wearing( itype_swim_fins );
        }
    }

    if( movez == -1 ) {
        return here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, p );
    } else {
        return here.has_flag( ter_furn_flag::TFLAG_GOES_UP, p );
    }
}

bool can_examine_at( map &here, const tripoint_bub_ms &p, bool with_pickup )
{
    if( here.veh_at( p ) ) {
        return true;
    }
    if( here.has_flag( ter_furn_flag::TFLAG_CONSOLE, p ) ) {
        return true;
    }
    if( with_pickup && !here.has_flag( ter_furn_flag::TFLAG_SEALED, p ) && here.has_items( p ) ) {
        return true;
    }
    const furn_t &xfurn_t = here.furn( p ).obj();
    const ter_t &xter_t = here.ter( p ).obj();

    if( here.has_furn( p ) && xfurn_t.can_examine( here, p ) ) {
        return true;
    }
    if( ccb::domains::maps::partial_con_at( here,  p ) != nullptr ) {
        return true;
    }
    if( xter_t.can_examine( here, p ) ) {
        return true;
    }

    ccb::sim::WorldRuntime *const wr = here.world();
    Creature *c = ( wr != nullptr && wr->creatures() != nullptr ) ?
                  wr->creatures()->creature_at( p ) : nullptr;
    if( c != nullptr && ( wr == nullptr || wr->primary_avatar() == nullptr || c != &wr->u() ) ) {
        return true;
    }

    cata_assert( wr != nullptr && wr->primary_character() != nullptr );
    return here.can_see_trap_at( p, wr->player() );
}

static bool can_pickup_at( map &here, const tripoint_bub_ms &p )
{
    if( const std::optional<vpart_reference> ovp = here.veh_at( p ).cargo() ) {
        if( !ovp->items().empty() ) {
            return true;
        }
    }
    return !here.has_flag( ter_furn_flag::TFLAG_SEALED, p ) &&
           !ccb::domains::maps::only_liquid_in_liquidcont( here,  p ) &&
           here.has_items( p );
}

bool can_interact_at( action_id action, map &here, const tripoint_bub_ms &p )
{
    if( ccb::domains::maps::impassable_field_at( here,  p ) ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = here.world();
    cata_assert( wr != nullptr && wr->primary_avatar() != nullptr );
    Character &u = wr->u();
    tripoint_bub_ms player_pos = u.pos_bub();
    switch( action ) {
        case ACTION_OPEN:
            return can_open_or_close_at( here, u, p, player_pos, true );
        case ACTION_CLOSE:
            return can_open_or_close_at( here, u, p, player_pos, false );
        case ACTION_BUTCHER:
            return can_butcher_at( here, p );
        case ACTION_MOVE_UP:
            return can_move_vertical_at( here, p, 1 );
        case ACTION_MOVE_DOWN:
            return can_move_vertical_at( here, p, -1 );
        case ACTION_EXAMINE:
            return can_examine_at( here, p, false );
        case ACTION_EXAMINE_AND_PICKUP:
            return can_examine_at( here, p, true );
        case ACTION_PICKUP:
            return can_pickup_at( here, p );
        case ACTION_SMASH:
            return ccb::domains::maps::is_bashable( here,  p );
        case ACTION_CHAT: {
            Creature *c = wr->creatures() != nullptr ? wr->creatures()->creature_at( p ) : nullptr;
            return c != nullptr && c != &u && u.sees( here, p );
        }
        default:
            return false;
    }
}

action_id get_movement_action_from_delta( const tripoint_rel_ms &d, const iso_rotate rot )
{
    point_rel_ms xy = d.xy();
    bool iso_mode = rot == iso_rotate::yes && ccb::sim::session::is_tileset_isometric();
    if( rot == iso_rotate::yes ) {
        if( ccb::sim::session::camera_map_to_screen_delta( xy.x(), xy.y() ) ) {
            iso_mode = false;
        }
    }
    if( xy == point_rel_ms::north ) {
        return iso_mode ? ACTION_MOVE_FORTH_LEFT : ACTION_MOVE_FORTH;
    } else if( xy == point_rel_ms::north_east ) {
        return iso_mode ? ACTION_MOVE_FORTH : ACTION_MOVE_FORTH_RIGHT;
    } else if( xy == point_rel_ms::east ) {
        return iso_mode ? ACTION_MOVE_FORTH_RIGHT : ACTION_MOVE_RIGHT;
    } else if( xy == point_rel_ms::south_east ) {
        return iso_mode ? ACTION_MOVE_RIGHT : ACTION_MOVE_BACK_RIGHT;
    } else if( xy == point_rel_ms::south ) {
        return iso_mode ? ACTION_MOVE_BACK_RIGHT : ACTION_MOVE_BACK;
    } else if( xy == point_rel_ms::south_west ) {
        return iso_mode ? ACTION_MOVE_BACK : ACTION_MOVE_BACK_LEFT;
    } else if( xy == point_rel_ms::west ) {
        return iso_mode ? ACTION_MOVE_BACK_LEFT : ACTION_MOVE_LEFT;
    } else if( xy == point_rel_ms::north_west ) {
        return iso_mode ? ACTION_MOVE_LEFT : ACTION_MOVE_FORTH_LEFT;
    }

    if( d.z() == -1 ) {
        return ACTION_MOVE_DOWN;
    } else if( d.z() == 1 ) {
        return ACTION_MOVE_UP;
    }

    return ACTION_NULL;
}

point_rel_ms get_delta_from_movement_action( const action_id act, const iso_rotate rot )
{
    point_rel_ms delta;
    switch( act ) {
        case ACTION_MOVE_FORTH:
            delta = point_rel_ms::north;
            break;
        case ACTION_MOVE_FORTH_RIGHT:
            delta = point_rel_ms::north_east;
            break;
        case ACTION_MOVE_RIGHT:
            delta = point_rel_ms::east;
            break;
        case ACTION_MOVE_BACK_RIGHT:
            delta = point_rel_ms::south_east;
            break;
        case ACTION_MOVE_BACK:
            delta = point_rel_ms::south;
            break;
        case ACTION_MOVE_BACK_LEFT:
            delta = point_rel_ms::south_west;
            break;
        case ACTION_MOVE_LEFT:
            delta = point_rel_ms::west;
            break;
        case ACTION_MOVE_FORTH_LEFT:
            delta = point_rel_ms::north_west;
            break;
        default:
            return point_rel_ms::zero;
    }
    if( rot == iso_rotate::yes ) {
        if( ccb::sim::session::camera_screen_to_map_delta( delta.x(), delta.y() ) ) {
            return delta;
        }
        if( ccb::sim::session::is_tileset_isometric() ) {
            switch( act ) {
                case ACTION_MOVE_FORTH:
                    return point_rel_ms::north_east;
                case ACTION_MOVE_FORTH_RIGHT:
                    return point_rel_ms::east;
                case ACTION_MOVE_RIGHT:
                    return point_rel_ms::south_east;
                case ACTION_MOVE_BACK_RIGHT:
                    return point_rel_ms::south;
                case ACTION_MOVE_BACK:
                    return point_rel_ms::south_west;
                case ACTION_MOVE_BACK_LEFT:
                    return point_rel_ms::west;
                case ACTION_MOVE_LEFT:
                    return point_rel_ms::north_west;
                case ACTION_MOVE_FORTH_LEFT:
                    return point_rel_ms::north;
                default:
                    break;
            }
        }
    }
    return delta;
}
