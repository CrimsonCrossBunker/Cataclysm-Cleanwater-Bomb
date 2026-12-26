#include "map_internal.h"
#include "domains/map/map_lazy_z.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/vehicles/vehicle.h"

static const damage_type_id damage_bash( "bash" );
static const item_group_id Item_spawn_data_EMPTY_GROUP( "EMPTY_GROUP" );
static const material_id material_glass( "glass" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_open_air( "t_open_air" );


// Check if there is supporting furniture cardinally adjacent to the bashed furniture
// For example, a washing machine behind the bashed door
static bool furn_is_supported( const map &m, const tripoint_bub_ms &p )
{
    static constexpr std::array<int8_t, 4> cx = { 0, -1, 0, 1 };
    static constexpr std::array<int8_t, 4> cy = { -1,  0, 1, 0 };

    for( int i = 0; i < 4; i++ ) {
        const point_bub_ms adj( p.xy() + point( cx[i], cy[i] ) );
        if( m.has_furn( tripoint_bub_ms( adj, p.z() ) ) &&
            m.furn( tripoint_bub_ms( adj, p.z() ) ).obj().has_flag( ter_furn_flag::TFLAG_BLOCKSDOOR ) ) {
            return true;
        }
    }

    return false;
}


namespace
{

struct bash_target_state {
    const ter_t &terid;
    const furn_t &furnid;
    tripoint_bub_ms below;
    bool roof_of_below_tile = false;
    bool smash_furn = false;
    bool smash_ter = false;
    std::optional<map_common_bash_info> bash = std::nullopt;
    map_ter_bash_info ter_bash{};
    map_furn_bash_info furn_bash{};
};

bash_target_state resolve_bash_target( map &map_self, const tripoint_bub_ms &p,
                                       const bash_params &params )
{
    bash_target_state state{ map_self.ter( p ).obj(), map_self.furn( p ).obj(),
                             p + tripoint_rel_ms::below };
    ter_str_id below_tile_roof = ter_t_dirt;

    if( map_self.supports_zlevels() ) {
        below_tile_roof = ccb::domains::maps::get_roof( map_self, state.below, false );
        state.roof_of_below_tile = ( state.terid.id.id() == below_tile_roof.id() );
    }

    if( map_self.has_furn( p ) && state.furnid.bash ) {
        state.furn_bash = *state.furnid.bash;
        state.bash = static_cast<map_common_bash_info &>( state.furn_bash );
        state.smash_furn = true;
    } else if( map_self.ter( p ).obj().bash ) {
        state.ter_bash = *map_self.ter( p ).obj().bash;
        state.bash = static_cast<map_common_bash_info &>( state.ter_bash );
        state.smash_ter = true;
    }

    // Floor bashing check
    // Only allow bashing floors when we want to bash floors and we're in z-level mode
    // Unless we're destroying, then it gets a little weird
    if( state.smash_ter && state.bash->bash_below &&
        ( !map_self.supports_zlevels() || !params.bash_floor ) ) {
        if( !params.destroy ) { // NOLINT(bugprone-branch-clone)
            state.smash_ter = false;
            state.bash.reset();
        } else if( !state.ter_bash.ter_set && map_self.supports_zlevels() ) {
            // HACK: A hack for destroy && !bash_floor
            // We have to check what would we create and cancel if it is what we have now
            if( state.roof_of_below_tile ) {
                state.smash_ter = false;
                state.bash.reset();
            }
        } else if( !state.ter_bash.ter_set &&
                   north_america::canonical_soil( map_self.ter( p ) ) == ter_t_dirt ) {
            // As above, except for no-z-levels case
            state.smash_ter = false;
            state.bash.reset();
        }
    }

    return state;
}

bool try_damage_bash_target( map &map_self, const tripoint_bub_ms &p, bash_params &params,
                             const bash_target_state &state, bool &success,
                             std::string &soundfxvariant )
{
    bool blocked = false;
    bool supported = false;
    const int sound_fail_vol = state.bash->sound_fail_vol;
    if( !params.destroy ) {
        blocked = ( state.bash->str_min_blocked != -1 || state.bash->str_max_blocked != -1 ) &&
                  furn_is_supported( map_self, p );

        if( state.bash->str_min_supported != -1 || state.bash->str_max_supported != -1 ) {
            if( !map_self.supports_zlevels() ||
                map_self.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, state.below ) ) {
                supported = true;
            }
        }
        // Semi-persistant map damage. Increment by one for each bash over smin
        // Gradually makes hard bashes easier
        int damage = ccb::domains::maps::get_map_damage( map_self, tripoint_bub_ms( p ) );
        int damage_dealt = state.bash->damage_to( params.strength, supported, blocked );
        add_msg_debug( debugmode::DF_MAP,
                       "Smash: damage is %d + %d, hp: %d)",
                       damage_dealt, damage, state.bash->hp( supported, blocked ) );
        if( damage_dealt + damage >= state.bash->hp( supported, blocked ) ) {
            damage = 0;
            success = true;
        } else if( damage_dealt > 0 ) {
            damage += damage_dealt;
            params.can_bash = true;
        }
        ccb::domains::maps::set_map_damage( map_self, p, damage );
    }

    soundfxvariant = state.smash_furn ? state.furnid.id.str() : state.terid.id.str();

    if( !params.destroy && !success ) {
        const int sound_volume = sound_fail_vol == -1 ? 12 : sound_fail_vol;
        params.did_bash = true;
        if( !params.silent ) {
            sounds::sound( map_self.world(), p, sound_volume, sounds::sound_t::combat,
                           state.bash->sound_fail, false, "smash_fail", soundfxvariant );
        }

        // add here because early return, otherwise they're added at the end
        if( !state.bash->hit_field.first.is_null() ) {
            map_self.add_field( p, state.bash->hit_field.first, state.bash->hit_field.second );
        }

        return false;
    }

    return true;
}

void take_down_bashed_tent( map &map_self, const tripoint_bub_ms &p,
                            const std::pair<tripoint_bub_ms, furn_id> &tentp,
                            const std::set<furn_id> &centers )
{
    const std::optional<map_furn_bash_info> &tent_bash = tentp.second.obj().bash;
    const int rad = tent_bash ? tent_bash->collapse_radius : 0;
    for( const tripoint_bub_ms &pt : map_self.points_in_radius( tentp.first, rad ) ) {
        const furn_id &frn = map_self.furn( pt );
        if( frn == furn_str_id::NULL_ID() ) {
            continue;
        }
        const std::optional<map_furn_bash_info> &tent_recur_bash = frn.obj().bash;
        if( !tent_recur_bash ) {
            continue;
        }
        for( const auto &cur_id : tent_recur_bash->tent_centers ) {
            if( centers.count( cur_id.id() ) > 0 ) {
                map_self.spawn_items( p, item_group::items_from( tent_recur_bash->drop_group,
                                      calendar::now( map_self.world() ) ) );
                map_self.furn_set( pt, tent_recur_bash->furn_set );
                break;
            }
        }
    }
}

void collapse_bashed_tent( map &map_self, const tripoint_bub_ms &p, const bash_target_state &state )
{
    // Get ids of possible centers
    std::set<furn_id> centers;
    for( const auto &cur_id : state.bash->tent_centers ) {
        if( cur_id.is_valid() ) {
            centers.insert( cur_id );
        }
    }

    std::optional<std::pair<tripoint_bub_ms, furn_id>> tentp;

    // Find the center of the tent
    // First check if we're not currently bashing the center
    if( centers.count( map_self.furn( p ) ) > 0 ) {
        tentp.emplace( p, map_self.furn( p ) );
    } else {
        for( const tripoint_bub_ms &pt : map_self.points_in_radius( p, state.bash->collapse_radius ) ) {
            const furn_id &f_at = map_self.furn( pt );
            // Check if we found the center of the current tent
            if( centers.count( f_at ) > 0 ) {
                tentp.emplace( pt, f_at );
                break;
            }
        }
    }
    if( tentp ) {
        take_down_bashed_tent( map_self, p, *tentp, centers );
        return;
    }
    if( state.bash ) {
        if( state.smash_ter ) {
            ccb::domains::maps::drop_bash_results( map_self, state.terid, p );
        } else {
            ccb::domains::maps::drop_bash_results( map_self, state.furnid, p );
        }
        map_self.spawn_items( p, item_group::items_from( state.bash->drop_group,
                              calendar::now( map_self.world() ) ) );
        map_self.furn_set( p, state.furn_bash.furn_set );
    }
}

void apply_bash_tile_destruction( map &map_self, const tripoint_bub_ms &p,
                                  const bash_params &params, const bash_target_state &state,
                                  bool repair_missing_ground, bool tent,
                                  std::string &soundfxvariant, bool &set_to_air, bool &phased )
{
    if( tent ) {
        collapse_bashed_tent( map_self, p, state );
        soundfxvariant = "smash_cloth";
    } else if( state.smash_furn ) {
        map_self.furn_set( p, state.furn_bash.furn_set );
        for( item &it : map_self.i_at( p ) ) {
            ccb::domains::items::on_drop( it, p, map_self );
        }
        // HACK: Hack alert.
        // Signs have cosmetics associated with them on the submap since
        // furniture can't store dynamic data to disk. To prevent writing
        // mysteriously appearing for a sign later built here, remove the
        // writing from the submap.
        ccb::domains::maps::delete_signage( map_self, p );
    } else if( !state.smash_ter ) {
        // Handle error earlier so that we can assume smash_ter is true below
        debugmsg( "terrain %s does not have bash.ter_set set!",
                  map_self.ter( p ).obj().id.c_str() );
    } else if( ccb::domains::maps::has_original_terrain_at( map_self, p ) &&
               map_self.ter( p )->has_flag( "PHASE_BACK" ) ) {
        const ter_id orig = ccb::domains::maps::get_original_terrain_at( map_self, p );
        map_self.ter_set( p, orig );
        phased = true;
    } else if( params.bashing_from_above && state.ter_bash.ter_set_bashed_from_above ) {
        // If this terrain is being bashed from above and this terrain
        // has a valid post-destroy bashed-from-above terrain, set it
        map_self.ter_set( p, state.ter_bash.ter_set_bashed_from_above );
    } else if( state.ter_bash.ter_set && !state.roof_of_below_tile ) {
        // If the terrain has a valid post-destroy terrain, set it
        map_self.ter_set( p, state.ter_bash.ter_set );
    } else {
        const ter_t &ter_below = map_self.ter( state.below ).obj();
        if( state.bash->bash_below && ter_below.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF ) ) {
            // When bashing the tile below, don't allow bashing the floor
            bash_params params_below = params; // Make a copy
            params_below.bashing_from_above = true;
            //the roof tile will be destroyed, so the below tile should also be destroyed
            params_below.destroy = true;
            ccb::domains::maps::bash_ter_furn( map_self, state.below, params_below );
        }

        set_to_air =
            state.roof_of_below_tile; //do not add the roof for the tile below if it was already removed
        map_self.furn_set( p, furn_str_id::NULL_ID() );
        if( repair_missing_ground && ter_below.has_flag( "NATURAL_UNDERGROUND" ) ) {
            map_self.ter_set( p, ter_below.roof );
        } else {
            map_self.ter_set( p, ter_t_open_air );
        }
    }
}

} // namespace

void ccb::domains::maps::bash_ter_furn( map &map_self, const tripoint_bub_ms &p,
                                        bash_params &params,
                                        bool repair_missing_ground )
{
    ccb::domains::maps::materialize_deferred_at_bub( map_self, p );
    if( map_self.supports_zlevels() ) {
        ccb::domains::maps::materialize_deferred_at_bub( map_self, p + tripoint_rel_ms::below );
    }
    bash_target_state state = resolve_bash_target( map_self, p, params );

    if( map_self.has_flag( ter_furn_flag::TFLAG_ALARMED, p ) ) {
        sounds::sound( map_self.world(), p, 40, sounds::sound_t::alarm, _( "an alarm go off!" ),
                       false, "environment", "alarm" );
    }

    if( !state.bash || ( state.bash->destroy_only && !params.destroy ) ) {
        // Nothing bashable here
        if( map_self.impassable( p ) ) {
            if( !params.silent ) {
                sounds::sound( map_self.world(), p, 18, sounds::sound_t::combat, _( "thump!" ),
                               false, "smash_fail", "default" );
            }

            params.did_bash = true;
            params.bashed_solid = true;
        }

        return;
    }

    bool success = false;
    std::string soundfxvariant;
    if( !try_damage_bash_target( map_self, p, params, state, success, soundfxvariant ) ) {
        return;
    }

    // Clear out any partially grown seeds
    if( map_self.has_flag_ter_or_furn( ter_furn_flag::TFLAG_PLANT, p ) ) {
        map_self.i_clear( p );
    }

    if( ( ( state.smash_furn && map_self.has_flag_furn( ter_furn_flag::TFLAG_FUNGUS, p ) ) ||
          ( state.smash_ter && map_self.has_flag_ter( ter_furn_flag::TFLAG_FUNGUS, p ) ) ) &&
        map_self.field_at( p ).find_field( fd_fire ) == nullptr ) {
        fungal_effects().create_spores( map_self, p );
    }

    const int sound_vol = state.bash->sound_vol;
    int sound_volume = 0;
    if( params.destroy ) {
        sound_volume = state.bash->str_min * 2;
    } else if( sound_vol == -1 ) {
        sound_volume = std::min<int>( state.bash->str_min * 1.5, state.bash->str_max );
    } else {
        sound_volume = sound_vol;
    }

    const std::string soundfxid = "smash_success";
    const translation &sound = state.bash->sound;
    // Set this now in case the ter_set below changes this
    const bool will_collapse = state.smash_ter &&
                               map_self.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p ) &&
                               !map_self.has_flag( ter_furn_flag::TFLAG_INDOORS, p );
    const bool tent = state.smash_furn && !state.bash->tent_centers.empty();
    bool set_to_air = false;
    bool phased = false;

    apply_bash_tile_destruction( map_self, p, params, state, repair_missing_ground, tent,
                                 soundfxvariant, set_to_air, phased );

    if( !tent ) {
        if( state.smash_ter ) {
            ccb::domains::maps::drop_bash_results( map_self, state.terid, p );
        } else {
            ccb::domains::maps::drop_bash_results( map_self, state.furnid, p );
        }
    }
    //regenerates roofs for tiles that should be walkable from above
    if( map_self.supports_zlevels() && state.smash_ter && !set_to_air &&
        map_self.ter( p )->has_flag( "EMPTY_SPACE" ) &&
        map_self.ter( state.below )->has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF ) && !phased ) {
        const ter_str_id roof = ccb::domains::maps::get_roof( map_self, state.below,
                                params.bash_floor && map_self.ter( state.below ).obj().movecost != 0 );
        map_self.ter_set( p, roof );
    }

    if( state.bash->explosive > 0 ) {
        explosion_handler::explosion( nullptr, &map_self, p, state.bash->explosive, 0.8, false );
    }

    if( will_collapse && !map_self.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p ) ) {
        ccb::domains::maps::collapse_at( map_self, tripoint_bub_ms( p ), params.silent, true,
                                         state.bash->explosive > 0 );
    }

    if( !state.bash->hit_field.first.is_null() ) {
        map_self.add_field( p, state.bash->hit_field.first, state.bash->hit_field.second );
    }
    if( !state.bash->destroyed_field.first.is_null() ) {
        map_self.add_field( p, state.bash->destroyed_field.first, state.bash->destroyed_field.second );
    }

    params.did_bash = true;
    params.success |= success; // Not always true, so that we can tell when to stop destroying
    params.bashed_solid = true;
    if( !sound.empty() && !params.silent ) {
        sounds::sound( map_self.world(), p, sound_volume, sounds::sound_t::combat, sound, false,
                       soundfxid, soundfxvariant );
    }
}


bash_params ccb::domains::maps::bash( map &map_self,  const tripoint_bub_ms &p, const int str,
                                      bool silent, bool destroy, bool bash_floor,
                                      const vehicle *bashing_vehicle, bool repair_missing_ground )
{
    // Temporary map is bound to a const reference for the call duration; bash returns by value.
    // NOLINTNEXTLINE(clang-analyzer-core.StackAddressEscape)
    return ccb::domains::maps::bash( map_self,  p, {{{damage_bash, str}}}, silent, destroy, bash_floor,
    bashing_vehicle,
    repair_missing_ground );
}

bash_params ccb::domains::maps::bash( map &map_self,  const tripoint_bub_ms &p,
                                      const std::map<damage_type_id, int> &str,
                                      bool silent, bool destroy, bool bash_floor,
                                      const vehicle *bashing_vehicle, bool repair_missing_ground )
{
    bash_params bsh{
        str, silent, destroy, bash_floor, static_cast<float>( rng_float( map_self.world(),  0, 1.0f ) ), false, false, false, false
    };
    if( !map_self.inbounds( p ) ) {
        return bsh;
    }

    const ter_id old_terrain = map_self.ter( p );
    const furn_id old_furniture = map_self.furn( p );
    const int old_damage = ccb::domains::maps::get_map_damage( map_self, p );
    bool bashed_sealed = false;
    if( map_self.has_flag( ter_furn_flag::TFLAG_SEALED, p ) ) {
        ccb::domains::maps::bash_ter_furn( map_self,  p, bsh, repair_missing_ground );
        bashed_sealed = true;
    }

    ccb::domains::maps::bash_field( map_self,  p, bsh );

    // Don't bash items inside terrain/furniture with SEALED flag
    if( !bashed_sealed ) {
        ccb::domains::maps::bash_items( map_self,  p, bsh );
    }
    // Don't bash the vehicle doing the bashing
    const vehicle *veh = veh_pointer_or_null( map_self.veh_at( p ) );
    if( veh != nullptr && veh != bashing_vehicle ) {
        ccb::domains::maps::bash_vehicle( map_self,  p, bsh );
    }

    // If we still didn't bash anything solid (a vehicle) or a tile with SEALED flag, bash ter/furn
    if( !bsh.bashed_solid && !bashed_sealed ) {
        ccb::domains::maps::bash_ter_furn( map_self,  p, bsh, repair_missing_ground );
    }

    // If the bash operation modified the tile (solid) then treat it as a
    // deliberate map modification and clear any recorded original terrain
    // to avoid incorrect phase-change reversion.
    if( bsh.did_bash && bsh.bashed_solid ) {
        ccb::domains::maps::clear_original_terrain_at( map_self,  p );
    }

    bsh.did_damage |= map_self.ter( p ) != old_terrain || map_self.furn( p ) != old_furniture ||
                      ccb::domains::maps::get_map_damage( map_self, p ) != old_damage;
    return bsh;
}


void ccb::domains::maps::bash_items( map &map_self,  const tripoint_bub_ms &p, bash_params &params )
{
    if( !map_self.has_items( p ) || map_self.has_flag_ter_or_furn( ter_furn_flag::TFLAG_PLANT, p ) ) {
        return;
    }

    std::vector<item> smashed_contents;
    map_stack bashed_items = map_self.i_at( p );
    bool smashed_glass = false;
    for( auto bashed_item = bashed_items.begin(); bashed_item != bashed_items.end(); ) {
        // the check for active suppresses Molotovs smashing themselves with their own explosion
        int glass_portion = bashed_item->made_of( material_glass );
        float glass_fraction = glass_portion / static_cast<float>( bashed_item->type->mat_portion_total );
        if( glass_portion && !bashed_item->active &&
            rng_float( map_self.world(),  0.0f, 1.0f ) < glass_fraction * 0.5f ) {
            params.did_bash = true;
            params.did_damage = true;
            smashed_glass = true;
            for( const item *bashed_content : bashed_item->all_items_top() ) {
                smashed_contents.emplace_back( *bashed_content );
            }
            bashed_item = bashed_items.erase( bashed_item );
        } else {
            ++bashed_item;
        }
    }
    // Now plunk in the contents of the smashed items.
    map_self.spawn_items( p, smashed_contents );

    // Add a glass sound even when something else also breaks
    if( smashed_glass && !params.silent ) {
        sounds::sound( map_self.world(), p, 12, sounds::sound_t::combat,
                       _( "glass shattering." ), false, "smash_success", "smash_glass_contents" );
    }
}


void ccb::domains::maps::bash_vehicle( map &map_self,  const tripoint_bub_ms &p,
                                       bash_params &params )
{
    // Smash vehicle if present
    if( const optional_vpart_position vp = map_self.veh_at( p ) ) {
        int hp_before = 0;
        int parts_before = 0;
        for( const vpart_reference &part : vp->vehicle().get_all_parts() ) {
            hp_before += part.part().hp();
            ++parts_before;
        }
        for( const std::pair<const damage_type_id, int> &dam : params.strength ) {
            ccb::domains::vehicles::collision::damage( vp->vehicle(),  map_self, vp->part_index(), dam.second,
                    dam.first );
        }
        int hp_after = 0;
        int parts_after = 0;
        for( const vpart_reference &part : vp->vehicle().get_all_parts() ) {
            hp_after += part.part().hp();
            ++parts_after;
        }
        params.did_damage |= hp_after < hp_before || parts_after < parts_before;
        if( !params.silent ) {
            sounds::sound( map_self.world(), p, 18, sounds::sound_t::combat, _( "crash!" ), false,
                           "smash_success", "hit_vehicle" );
        }

        params.did_bash = true;
        params.success = true;
        params.bashed_solid = true;
    }
}


void ccb::domains::maps::bash_field( map &map_self,  const tripoint_bub_ms &p, bash_params &params )
{
    std::vector<field_type_id> to_remove;
    for( const std::pair<const field_type_id, field_entry> &fd : map_self.field_at( p ) ) {
        if( fd.first->bash_info && !fd.first->indestructible ) {
            params.did_bash = true;
            params.bashed_solid = true; // To prevent bashing furniture/vehicles
            to_remove.push_back( fd.first );
        }
    }
    for( field_type_id fd : to_remove ) {
        params.did_damage = true;
        map_self.remove_field( p, fd );
        // A zero-intensity entry remains in the field container until field
        // processing runs.  That stale entry would intercept an immediate
        // follow-up bash (for example, cutting a no-stump tree through webs),
        // so erase a successfully bashed field synchronously.
        map_self.delete_field( p, fd );
    }
}


void ccb::domains::maps::drop_bash_results( map &map_self, const map_data_common_t &ter_furn,
        const tripoint_bub_ms &p )
{
    auto spawn_items_or_charges = []( map & here, const tripoint_bub_ms & p, const itype_id it,
    const int qty ) {
        // there seems to be some way to replace it with add_item_or_charges()
        // but it results in charges spawned in dumb ways, so i dropped it
        if( it->count_by_charges() ) {
            here.spawn_item( p, it, 1, qty );
        } else {
            here.spawn_item( p, it, qty );
        }
    };

    auto drop_components_or_subcomponents = [&map_self, spawn_items_or_charges](
    const std::vector<std::pair<itype_id, int>> &it_qty_v, const tripoint_bub_ms & p )->void {

        map &here = ( map_self.world() != nullptr && map_self.world()->active_map_context() != nullptr ) ?
        map_self.world()->current_map() : map_self;

        if( it_qty_v.empty() )
        {
            return;
        }

        add_msg_debug( debugmode::DF_MAP, "drop_bash_results():" );

        for( const std::pair<itype_id, int> &it_qty : it_qty_v )
        {
            const std::vector<item_comp> sub_uncraft_components = ccb::domains::items::get_uncraft_components(
                item( it_qty.first ) );

            if( sub_uncraft_components.empty() ) {
                // if no subcomponents, just straight drop 100% of item count
                spawn_items_or_charges( here, p, it_qty.first->id, it_qty.second );
                add_msg_debug( debugmode::DF_MAP, "type 1, plain item: %s, %s pcs.",
                               it_qty.first->id.c_str(), it_qty.second );
            } else {
                // if subcomponents, drop a bit of subcomponents and a bit of components
                const float broken_qty = rng_float( map_self.world(),  0.1f, 0.4f );
                for( const item_comp &sub_comp : sub_uncraft_components ) {
                    const int qty_or_charges_comp =  sub_comp.count * std::round( it_qty.second * broken_qty );
                    spawn_items_or_charges( here, p, sub_comp.type, qty_or_charges_comp );
                    add_msg_debug( debugmode::DF_MAP, "type 2, subcomponent: %s, %s pcs.",
                                   sub_comp.type->id.c_str(), qty_or_charges_comp );
                }
                const int qty_or_charges = std::round( it_qty.second * ( 1 - broken_qty ) );
                spawn_items_or_charges( here, p, it_qty.first->id, qty_or_charges );
                add_msg_debug( debugmode::DF_MAP, "type 3, component: %s, %s pcs.",
                               it_qty.first->id.c_str(), qty_or_charges ) ;
            }
        }
    };

    // todo: do the same component recursive loop for generic salvaging
    if( !ter_furn.base_item.is_null() ) {
        // if has underlying item, take it's uncraft components as bash result

        std::vector<std::pair<itype_id, int>> it_qty_v;
        it_qty_v.reserve( ter_furn.get_uncraft_components().size() );
        for( const item_comp &comp : ter_furn.get_uncraft_components() ) {
            it_qty_v.emplace_back( comp.type, comp.count );
        }
        drop_components_or_subcomponents( it_qty_v, p );
    } else {
        if( ter_furn.bash_info().has_value() ) {
            if( ter_furn.bash_info().value().drop_group == Item_spawn_data_EMPTY_GROUP
                && ter_furn.deconstruct_info().has_value()
                && ter_furn.deconstruct_info().value().drop_group != Item_spawn_data_EMPTY_GROUP ) {
                // if drop_group is not defined manually, and we have deconstruct group
                // then pick deconstruct group as a base, break it a bit, and then drop it.

                const std::map<const itype *, std::pair<int, int>> every_item = item_group::spawn_data_from_group(
                            ter_furn.deconstruct_info().value().drop_group )->every_item_min_max();
                std::vector<std::pair<itype_id, int>> it_qty_v;

                it_qty_v.reserve( every_item.size() );
                for( const std::pair<const itype *, std::pair<int, int>> item_instance : every_item ) {
                    it_qty_v.emplace_back( item_instance.first->id, ccb::sim::random::range( map_self.world(),
                                           item_instance.second.first,
                                           item_instance.second.second ) );
                }
                drop_components_or_subcomponents( it_qty_v, p );
            } else {
                map &here = ( map_self.world() != nullptr && map_self.world()->active_map_context() != nullptr ) ?
                            map_self.world()->current_map() : map_self;
                here.spawn_items( p, item_group::items_from( ter_furn.bash_info().value().drop_group,
                                  calendar::now( map_self.world() ), spawn_flags::none, here.world() ) );
            }
        }
    }
}
