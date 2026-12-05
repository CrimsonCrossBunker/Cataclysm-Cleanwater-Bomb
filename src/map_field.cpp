#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "lua_platform_runtime.h"
#include "character.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "domains/game/world_ops.h"
#include "effect.h"
#include "emit.h"
#include "enums.h"
#include "field.h"
#include "field_type.h"
#include "fire.h"
#include "fungal_effects.h"
#include "item.h"
#include "itype.h"
#include "map.h"
#include "map_field.h"
#include "sim/world/world_runtime.h"
#include "sim/map/field_rule_registry.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_simulation_regions.h"
#include "mapdata.h"
#include "maptile_fwd.h"
#include "material.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "overmapbuffer.h"
#include "player_control.h"
#include "point.h"
#include "rng.h"
#include "scent_block.h"
#include "scent_map.h"
#include "string_formatter.h"
#include "submap.h"
#include "talker.h"
#include "teleport.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weather.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_collision.h"

static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_electric( "electric" );
static const damage_type_id damage_heat( "heat" );

static const efftype_id effect_badpoison( "badpoison" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_corroding( "corroding" );
static const efftype_id effect_fungus( "fungus" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_poison( "poison" );
static const efftype_id effect_quadruped_full( "quadruped_full" );
static const efftype_id effect_quadruped_half( "quadruped_half" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_teargas( "teargas" );

static const flag_id json_flag_GAS_PROOF( "GAS_PROOF" );
static const flag_id json_flag_NO_UNLOAD( "NO_UNLOAD" );

static const furn_str_id furn_f_ash( "f_ash" );

static const itype_id itype_ash( "ash" );
static const itype_id itype_rock( "rock" );

static const json_character_flag json_flag_HEATSINK( "HEATSINK" );
static const json_character_flag json_flag_HEAT_IMMUNE( "HEAT_IMMUNE" );

static const material_id material_iflesh( "iflesh" );
static const material_id material_veggy( "veggy" );

static const species_id species_FUNGUS( "FUNGUS" );

static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_pit( "t_pit" );

static const trait_id trait_ACIDPROOF( "ACIDPROOF" );
static const trait_id trait_GASTROPOD_FOOT( "GASTROPOD_FOOT" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );
static const trait_id trait_M_SKIN2( "M_SKIN2" );
static const trait_id trait_M_SKIN3( "M_SKIN3" );
static const trait_id trait_THRESH_INSECT( "THRESH_INSECT" );
static const trait_id trait_THRESH_MARLOSS( "THRESH_MARLOSS" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );
static const trait_id trait_THRESH_SPIDER( "THRESH_SPIDER" );

using namespace map_field_processing;

void ccb::domains::maps::create_burnproducts( map &map_self,  const tripoint_bub_ms &p, const item &fuel,
                               const units::mass &burned_mass )
{
    const std::map<material_id, int> &all_mats = fuel.made_of();
    if( all_mats.empty() ) {
        return;
    }
    const units::mass by_weight = burned_mass;
    const float mat_total = fuel.type->mat_portion_total == 0 ? 1 : fuel.type->mat_portion_total;
    for( const auto &mat : all_mats ) {
        for( const auto &bp : mat.first->burn_products() ) {
            itype_id id = bp.first;
            // Spawning the same item as the one that was just burned is pointless
            // and leads to infinite recursion.
            if( fuel.typeId() == id ) {
                continue;
            }
            const float eff = bp.second;
            // distribute byproducts by weight AND portion of item
            const int n = std::floor( eff * ( by_weight / item::find_type( id )->weight ) *
                                      ( mat.second / mat_total ) );

            if( n <= 0 ) {
                continue;
            }
            map_self.spawn_item( p, id, n, 1, calendar::now( map_self.world() ) );
        }
    }
}

// Use a helper for a bit less boilerplate
int ccb::domains::maps::burn_body_part( map &/*map_self*/, Character &you, field_entry &cur, const bodypart_id &bp, const int scale )
{
    int total_damage = 0;
    const int intensity = cur.get_field_intensity();
    const int damage = ccb::sim::random::range( you.world(),  1, ( scale + intensity ) / 2 );
    // A bit ugly, but better than being annoyed by acid when in hazmat
    if( you.get_armor_type( damage_acid, bp ) < damage ) {
        const dealt_damage_instance ddi = you.deal_damage( nullptr, bp, damage_instance( damage_acid,
                                          damage ) );
        total_damage += ddi.total_damage();
    }
    // Represents acid seeping in rather than being splashed on
    you.add_env_effect( effect_corroding, bp, 2 + intensity,
                        time_duration::from_turns( ccb::sim::random::range( you.world(),  2,
                                1 + intensity ) ), bp, false, 0 );
    return total_damage;
}

void ccb::domains::maps::process_fields( map &map_self )
{
    ccb::sim::WorldRuntime *const wr = map_self.world();
    cata_assert( wr != nullptr && wr->scent() != nullptr );
    ccb::domains::maps::process_fields( map_self, *wr->scent(), nullptr );
}

void ccb::domains::maps::process_fields( map &map_self,  scent_map &scents,
        const map_simulation_regions &regions )
{
    ccb::domains::maps::process_fields( map_self,  scents, &regions );
}

void ccb::domains::maps::process_fields( map &map_self,  scent_map &scents, const map_simulation_regions *regions )
{
    const int minz = map_self.supports_zlevels() ? -OVERMAP_DEPTH : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? OVERMAP_HEIGHT : map_self.abs_sub.z();
    for( int z = minz; z <= maxz; z++ ) {
        for( int x = 0; x < map_self.getmapsize(); x++ ) {
            for( int y = 0; y < map_self.getmapsize(); y++ ) {
                const tripoint_rel_sm local( x, y, z );
                submap *const current_submap = map_self.get_submap_at_grid( local );
                if( current_submap && current_submap->field_count > 0 &&
                    ( !regions || regions->owns( map_self, map_self.abs_sub.xy() + local ) ) ) {
                    ccb::domains::maps::process_fields_in_submap( map_self,  current_submap, { x, y, z }, scents );
                }
            }
        }
    }
}

bool ter_furn_has_flag( const ter_t &ter, const furn_t &furn, const ter_furn_flag flag )
{
    return ter.has_flag( flag ) || furn.has_flag( flag );
}

static int ter_furn_movecost( const ter_t &ter, const furn_t &furn )
{
    if( ter.movecost == 0 ) {
        return 0;
    }

    if( furn.movecost < 0 ) {
        return 0;
    }

    return ter.movecost + furn.movecost;
}

// Wrapper to allow skipping bound checks except at the edges of the map
std::pair<tripoint_bub_ms, maptile> ccb::domains::maps::maptile_has_bounds( map &map_self,  const tripoint_bub_ms &p,
        const bool bounds_checked )
{
    if( bounds_checked ) {
        // We know that the point is in bounds
        return { p, ccb::domains::maps::maptile_at_internal( map_self,  p ) };
    }

    return { p, map_self.maptile_at( p ) };
}

std::array<std::pair<tripoint_bub_ms, maptile>, 8> ccb::domains::maps::get_neighbors( map &map_self,  const tripoint_bub_ms &p )
{
    // Find out which edges are in the bubble
    // Where possible, do just one bounds check for all the neighbors
    const bool west = p.x() > 0;
    const bool north = p.y() > 0;
    const bool east = p.x() < SEEX * map_self.getmapsize() - 1;
    const bool south = p.y() < SEEY * map_self.getmapsize() - 1;
    return std::array< std::pair<tripoint_bub_ms, maptile>, 8 > { {
            ccb::domains::maps::maptile_has_bounds( map_self,  p + eight_horizontal_neighbors[0], west &&north ),
            ccb::domains::maps::maptile_has_bounds( map_self,  p + eight_horizontal_neighbors[1], north ),
            ccb::domains::maps::maptile_has_bounds( map_self,  p + eight_horizontal_neighbors[2], east &&north ),
            ccb::domains::maps::maptile_has_bounds( map_self,  p + eight_horizontal_neighbors[3], west ),
            ccb::domains::maps::maptile_has_bounds( map_self,  p + eight_horizontal_neighbors[4], east ),
            ccb::domains::maps::maptile_has_bounds( map_self,  p + eight_horizontal_neighbors[5], west &&south ),
            ccb::domains::maps::maptile_has_bounds( map_self,  p + eight_horizontal_neighbors[6], south ),
            ccb::domains::maps::maptile_has_bounds( map_self,  p + eight_horizontal_neighbors[7], east &&south ),
        }
    };
}

bool ccb::domains::maps::gas_can_spread_to( map &/*map_self*/, field_entry &cur, const maptile &dst )
{
    const field_entry *tmpfld = dst.get_field().find_field( cur.get_field_type() );
    // Candidates are existing weaker fields or navigable/flagged tiles with no field.
    if( tmpfld == nullptr || tmpfld->get_field_intensity() < cur.get_field_intensity() ) {
        const ter_t &ter = dst.get_ter_t();
        const furn_t &frn = dst.get_furn_t();
        return ter_furn_movecost( ter, frn ) > 0 ||
               ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_PERMEABLE );
    }
    return false;
}

void ccb::domains::maps::gas_spread_to( map &map_self,  field_entry &cur, maptile &dst, const tripoint_bub_ms &p )
{
    const field_type_id current_type = cur.get_field_type();
    const time_duration current_age = cur.get_field_age();
    const int current_intensity = cur.get_field_intensity();
    field_entry *f = dst.find_field( current_type );
    // Nearby gas grows thicker, and ages are shared.
    const time_duration age_fraction = current_age / current_intensity;
    if( f != nullptr ) {
        f->set_field_intensity( f->get_field_intensity() + 1 );
        cur.set_field_intensity( current_intensity - 1 );
        f->set_field_age( f->get_field_age() + age_fraction );
        cur.set_field_age( current_age - age_fraction );
        // Or, just create a new field.
    } else if( map_self.add_field( p, current_type, 1, 0_turns ) ) {
        f = dst.find_field( current_type );
        if( f != nullptr ) {
            f->set_field_age( age_fraction );
        } else {
            debugmsg( "While spreading the gas, field was added but doesn't exist." );
        }
        cur.set_field_intensity( current_intensity - 1 );
        cur.set_field_age( current_age - age_fraction );
    }
}

void ccb::domains::maps::spread_gas( map &map_self,  field_entry &cur, const tripoint_bub_ms &p, int percent_spread,
                      const time_duration &outdoor_age_speedup, scent_block &sblk, const oter_id &om_ter )
{
    const int current_intensity = cur.get_field_intensity();
    const field_type_id ft_id = cur.get_field_type();

    const int scent_neutralize = ft_id->get_intensity_level( current_intensity -
                                 1 ).scent_neutralization;

    if( scent_neutralize > 0 ) {
        // modify scents by neutralization value (minus)
        for( const tripoint_bub_ms &tmp : map_self.points_in_radius( p, 1 ) ) {
            sblk.apply_gas( tmp, scent_neutralize );
        }
    }

    // Dissipate faster outdoors.
    if( map_self.is_outside( p ) ) {
        const time_duration current_age = cur.get_field_age();
        cur.set_field_age( current_age + outdoor_age_speedup );
    }

    // Thin gas still ages and affects scent, but cannot spread.  Avoid the
    // local weather/terrain queries for every tile of a dissipating plume.
    if( current_intensity <= 1 ) {
        return;
    }

    ccb::sim::WorldRuntime *const wr = map_self.world();
    if( wr == nullptr || wr->weather() == nullptr ) {
        return;
    }
    const bool sheltered = ccb::domains::game::is_sheltered( *wr, p );
    weather_manager &weather = *wr->weather();
    const int winddirection = weather.winddirection;
    const int windpower = get_local_windpower( &map_self, weather.windspeed, om_ter,
                          map_self.get_abs( p ), winddirection, sheltered );

    if( ccb::sim::random::range( map_self.world(),  1, 100 - windpower ) > percent_spread ) {
        return;
    }

    // First check if we can fall
    // TODO: Make fall and rise chances parameters to enable heavy/light gas
    if( p.z() > -OVERMAP_DEPTH ) {
        const tripoint_bub_ms down = p + tripoint_rel_ms::below;
        maptile down_tile = ccb::domains::maps::maptile_at_internal( map_self,  down );
        if( ccb::domains::maps::gas_can_spread_to( map_self,  cur, down_tile ) && ccb::domains::maps::valid_move( map_self,  p, down, true, true ) ) {
            ccb::domains::maps::gas_spread_to( map_self,  cur, down_tile, down );
            return;
        }
    }

    auto neighs = ccb::domains::maps::get_neighbors( map_self,  p );
    size_t end_it = static_cast<size_t>( ccb::sim::random::range( map_self.world(),  0,
                                         neighs.size() - 1 ) );
    std::vector<size_t> spread;
    // Then, spread to a nearby point.
    // If not possible (or randomly), try to spread up
    // Wind direction will block the field spreading into the wind.
    // Start at end_it + 1, then wrap around until all elements have been processed.
    for( size_t i = ( end_it + 1 ) % neighs.size(), count = 0;
         count != neighs.size();
         i = ( i + 1 ) % neighs.size(), count++ ) {
        const auto &neigh = neighs[i];
        if( ccb::domains::maps::gas_can_spread_to( map_self,  cur, neigh.second ) ) {
            spread.push_back( i );
        }
    }

    if( !spread.empty() && ccb::sim::random::chance( map_self.world(),  spread.size() ) ) {
        // Construct the destination from offset and p
        if( sheltered || windpower < 5 ) {
            std::pair<tripoint_bub_ms, maptile> &n = neighs[ random_entry( map_self.world(),  spread ) ];
            ccb::domains::maps::gas_spread_to( map_self,  cur, n.second, n.first );
        } else {
            std::vector<size_t> neighbour_vec;
            auto maptiles = ccb::domains::maps::get_wind_blockers( map_self,  winddirection, p );
            // Three map tiles that are facing the wind direction.
            const maptile &remove_tile = std::get<0>( maptiles );
            const maptile &remove_tile2 = std::get<1>( maptiles );
            const maptile &remove_tile3 = std::get<2>( maptiles );
            for( const size_t &i : spread ) {
                const maptile &neigh = neighs[i].second;
                if( ( neigh.pos_ != remove_tile.pos_ &&
                      neigh.pos_ != remove_tile2.pos_ &&
                      neigh.pos_ != remove_tile3.pos_ ) ||
                    ccb::sim::random::ratio( map_self.world(),  1, std::max( 2, windpower ) ) ) {
                    neighbour_vec.push_back( i );
                }
            }
            if( !neighbour_vec.empty() ) {
                std::pair<tripoint_bub_ms, maptile> &n = neighs[ random_entry( map_self.world(),  neighbour_vec ) ];
                ccb::domains::maps::gas_spread_to( map_self,  cur, n.second, n.first );
            }
        }
    } else if( p.z() < OVERMAP_HEIGHT ) {
        const tripoint_bub_ms up = p + tripoint_rel_ms::above;
        maptile up_tile = ccb::domains::maps::maptile_at_internal( map_self,  up );
        if( ccb::domains::maps::gas_can_spread_to( map_self,  cur, up_tile ) && ccb::domains::maps::valid_move( map_self,  p, up, true, true ) ) {
            ccb::domains::maps::gas_spread_to( map_self,  cur, up_tile, up );
        }
    }
}

void ccb::domains::maps::furniture_terrain_emit_fields( map &map_self,  const map_simulation_regions *regions )
{
    if( !calendar::once_every( map_self.world(), 10_seconds ) ) {
        return;
    }
    const auto emit_at = [&]( const std::vector<tripoint_bub_ms> &indexed, const auto & emissions ) {
        // An emission's Lua handler may mutate the map and its index.
        const auto positions = indexed;
        for( const tripoint_bub_ms &p : positions ) {
            const tripoint_abs_sm submap_position = project_to<coords::sm>( map_self.get_abs( p ) );
            if( !map_self.has_loaded_submap( p ) || ( regions && !regions->owns( map_self, submap_position ) ) ) {
                continue;
            }
            for( const emit_id &source : emissions( p ) ) {
                map_self.emit_field( p, source );
            }
        }
    };
    emit_at( ccb::domains::maps::get_furn_field_locations( map_self ), [&]( const tripoint_bub_ms & p ) -> const auto & {
        return map_self.furn( p )->emissions;
    } );
    emit_at( ccb::domains::maps::get_ter_field_locations( map_self ), [&]( const tripoint_bub_ms & p ) -> const auto & {
        return map_self.ter( p )->emissions;
    } );
}

/*
Helper function that encapsulates the logic involved in creating hot air.
*/
void ccb::domains::maps::create_hot_air( map &map_self,  const tripoint_bub_ms &p, int intensity )
{
    field_type_id hot_air;
    switch( intensity ) {
        case 1:
            hot_air = fd_hot_air1;
            break;
        case 2:
            hot_air = fd_hot_air2;
            break;
        case 3:
            hot_air = fd_hot_air3;
            break;
        case 4:
            hot_air = fd_hot_air4;
            break;
        default:
            debugmsg( "Tried to spread hot air with intensity %d", intensity );
            return;
    }

    for( int counter = 0; counter < 5; counter++ ) {
        tripoint_bub_ms dst( p + point( ccb::sim::random::range( map_self.world(),  -1, 1 ),
                                        ccb::sim::random::range( map_self.world(),  -1, 1 ) ) );
        map_self.add_field( dst, hot_air, 1 );
    }
}

/**
 * Common field processing data: shared per submap and field_type.
 * Note: maptile here is mutable and is modified for each point in the submap scanning loop.
 */
struct field_proc_data {
    scent_block &sblk;
    const oter_id &om_ter;
    map &here;
    maptile &map_tile;
    field_type_id cur_fd_type_id;
    field_type const *cur_fd_type;
};

/*
Function: process_fields_in_submap
Iterates over every field on every tile of the given submap given as parameter.
This is the general update function for field effects. This should only be called once per game turn.
If you need to insert a new field behavior per unit time add a case statement in the switch below.
*/
void ccb::domains::maps::process_fields_in_submap( map &map_self,  submap *const current_submap,
                                    const tripoint_bub_sm &submap, scent_map &scents )
{
    ccb::sim::WorldRuntime *const wr = map_self.world();
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    const oter_id &om_ter = omb.ter( coords::project_to<coords::omt>(
                                map_self.abs_sub + rebase_rel( submap ) ) );
    scent_block sblk( submap, scents );

    // Initialize the map tile wrapper
    maptile map_tile( current_submap, point_sm_ms::zero );
    int &locx = map_tile.pos_.x();
    int &locy = map_tile.pos_.y();
    const point_bub_ms sm_offset = coords::project_to<coords::ms>( submap.xy() );

    field_proc_data pd{
        sblk,
        om_ter,
        map_self,
        map_tile,
        fd_null,
        &( *fd_null )
    };

    // Loop through all tiles in this submap indicated by current_submap
    for( locx = 0; locx < SEEX; locx++ ) {
        for( locy = 0; locy < SEEY; locy++ ) {
            // Get a reference to the field variable from the submap;
            // contains all the pointers to the real field effects.
            field &curfield = current_submap->get_field( { static_cast<int>( locx ), static_cast<int>( locy ) } );

            // when displayed_field_type == fd_null it means that `curfield` has no fields inside
            // avoids instantiating (relatively) expensive map iterator
            if( !curfield.displayed_field_type() ) {
                continue;
            }

            // This is a translation from local coordinates to submap coordinates.
            const tripoint_bub_ms p{sm_offset + rebase_rel( map_tile.pos() ), submap.z()};

            for( auto it = curfield.begin(); it != curfield.end(); ) {
                // Iterating through all field effects in the submap's field.
                field_entry &cur = it->second;
                const int prev_intensity = cur.is_field_alive() ? cur.get_field_intensity() : 0;

                pd.cur_fd_type_id = cur.get_field_type();
                pd.cur_fd_type = &( *pd.cur_fd_type_id );

                // The field might have been killed by processing a neighbor field
                if( prev_intensity == 0 ) {
                    ccb::domains::maps::on_field_modified( map_self,  p, *pd.cur_fd_type );
                    --current_submap->field_count;
                    curfield.remove_field( it++ );
                    continue;
                }

                // Don't process "newborn" fields. This gives the player time to run if they need to.
                const time_point now = calendar::now( map_self.world() );
                if( cur.get_field_age() == 0_turns ) {
                    cur.do_decay( now, map_self.world() );
                    if( !cur.is_field_alive() || cur.get_field_intensity() != prev_intensity ) {
                        ccb::domains::maps::on_field_modified( map_self,  p, *pd.cur_fd_type );
                    }
                    ++it;
                    continue;
                }

                for( const FieldProcessorPtr &proc : pd.cur_fd_type->get_processors() ) {
                    proc( p, cur, pd );
                }

                cur.do_decay( now, map_self.world() );
                if( !cur.is_field_alive() || cur.get_field_intensity() != prev_intensity ) {
                    ccb::domains::maps::on_field_modified( map_self,  p, *pd.cur_fd_type );
                }
                ++it;
            }
        }
    }
    sblk.commit_modifications();
}

static void field_processor_upgrade_intensity( const tripoint_bub_ms &, field_entry &cur,
        field_proc_data &pd )
{
    // Upgrade field intensity
    const field_intensity_level &int_level = cur.get_intensity_level();
    if( int_level.intensity_upgrade_chance > 0 &&
        int_level.intensity_upgrade_duration > 0_turns &&
        calendar::once_every( pd.here.world(), int_level.intensity_upgrade_duration ) &&
        ccb::sim::random::chance( pd.here.world(),  int_level.intensity_upgrade_chance ) ) {
        cur.mod_field_intensity( 1 );
    }
}

static void field_processor_underwater_dissipation( const tripoint_bub_ms &, field_entry &cur,
        field_proc_data &pd )
{
    // Dissipate faster in water
    if( pd.map_tile.get_ter_t().has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ) {
        cur.mod_field_age( pd.cur_fd_type->underwater_age_speedup );
    }
}

static void field_processor_fd_acid( const tripoint_bub_ms &p, field_entry &cur,
                                     field_proc_data &pd )
{
    //cur_fd_type_id == fd_acid
    if( p.z() <= -OVERMAP_DEPTH ) {
        return;
    }

    // Try to fall by a z-level
    tripoint_bub_ms dst = p + tripoint::below;
    if( ccb::domains::maps::valid_move( pd.here,  p, dst, true, true ) ) {
        field_entry *acid_there = pd.here.get_field( dst, fd_acid );
        if( !acid_there ) {
            pd.here.add_field( dst, fd_acid, cur.get_field_intensity(), cur.get_field_age() );
        } else {
            // Math can be a bit off,
            // but "boiling" falling acid can be allowed to be stronger
            // than acid that just lies there
            const int sum_intensity = cur.get_field_intensity() + acid_there->get_field_intensity();
            const int new_intensity = std::min( 3, sum_intensity );
            // No way to get precise elapsed time, let's always reset
            // Allow falling acid to last longer than regular acid to show it off
            const time_duration new_age = -1_minutes * ( sum_intensity - new_intensity );
            acid_there->set_field_intensity( new_intensity );
            acid_there->set_field_age( new_age );
        }

        // Set ourselves up for removal
        cur.set_field_intensity( 0 );
    }

    // TODO: Allow spreading to the sides if age < 0 && intensity == 3
}

static void field_processor_fd_extinguisher( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    //  if( cur_fd_type_id == fd_extinguisher )
    if( field_entry *fire_here = pd.map_tile.find_field( fd_fire ) ) {
        // extinguisher fights fire in 1:1 ratio
        const int min_int = std::min( fire_here->get_field_intensity(), cur.get_field_intensity() );
        ccb::domains::maps::mod_field_intensity( pd.here,  p, fd_fire, -min_int );
        cur.mod_field_intensity( -min_int );
    }
}

static void field_processor_apply_slime( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    // if( cur_fd_type.apply_slime_factor > 0 )
    pd.sblk.apply_slime( p, cur.get_field_intensity() * pd.cur_fd_type->apply_slime_factor );
}

// Spread gaseous fields
void field_processor_spread_gas( const tripoint_bub_ms &p, field_entry &cur, field_proc_data &pd )
{
    // if( cur.gas_can_spread() )
    ccb::domains::maps::spread_gas( pd.here,  cur, p, pd.cur_fd_type->percent_spread, pd.cur_fd_type->outdoor_age_speedup,
                        pd.sblk, pd.om_ter );
}

static void field_processor_fd_fungal_haze( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    // if( cur_fd_type_id == fd_fungal_haze ) {
    if( ccb::sim::random::chance( pd.here.world(),  10 - 2 * cur.get_field_intensity() ) ) {
        // Haze'd terrain
        fungal_effects().spread_fungus( pd.here, p );
    }
}

// Process npc complaints moved to player_in_field

static void field_processor_extra_radiation( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    // Apply radiation
    const field_intensity_level &ilevel = cur.get_intensity_level();
    if( ilevel.extra_radiation_max > 0 ) {
        int extra_radiation = ccb::sim::random::range( pd.here.world(),  ilevel.extra_radiation_min,
                              ilevel.extra_radiation_max );
        ccb::domains::maps::adjust_radiation( pd.here,  p, extra_radiation );
    }
}

void field_processor_wandering_field( const tripoint_bub_ms &p, field_entry &cur,
                                      field_proc_data &pd )
{
    // Apply wandering fields from vents
    const field_type_id wandering_field_type_id = pd.cur_fd_type->wandering_field;
    for( const tripoint_bub_ms &pnt : points_in_radius( p,
            cur.get_field_intensity() - 1 ) ) {
        field &wandering_field = pd.here.get_field( pnt );
        field_entry *tmpfld = wandering_field.find_field( wandering_field_type_id );
        if( tmpfld && tmpfld->get_field_intensity() < cur.get_field_intensity() ) {
            ccb::domains::maps::mod_field_intensity( pd.here,  pnt, wandering_field_type_id, 1 );
        } else {
            pd.here.add_field( pnt, wandering_field_type_id, cur.get_field_intensity() );
        }
    }
}

void field_processor_fd_fire_vent( const tripoint_bub_ms &p, field_entry &cur, field_proc_data &pd )
{
    if( cur.get_field_intensity() > 1 ) {
        if( ccb::sim::random::chance( pd.here.world(),  3 ) ) {
            cur.set_field_intensity( cur.get_field_intensity() - 1 );
        }
        ccb::domains::maps::create_hot_air( pd.here,  p, cur.get_field_intensity() );
    } else {
        pd.here.add_field( p, fd_flame_burst, 3, cur.get_field_age() );
        cur.set_field_intensity( 0 );
    }
}

//TODO extract common logic from this and field_processor_fd_fire_vent
void field_processor_fd_flame_burst( const tripoint_bub_ms &p, field_entry &cur,
                                     field_proc_data &pd )
{
    if( cur.get_field_intensity() > 1 ) {
        cur.set_field_intensity( cur.get_field_intensity() - 1 );
        ccb::domains::maps::create_hot_air( pd.here,  p, cur.get_field_intensity() );
    } else {
        pd.here.add_field( p, fd_fire_vent, 3, cur.get_field_age() );
        cur.set_field_intensity( 0 );
    }
}

static void field_processor_fd_electricity( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    // Higher chance of spreading for intense fields
    int current_intensity = cur.get_field_intensity();
    if( ccb::sim::random::chance( pd.here.world(),  current_intensity * 2 ) ) {
        return;
    }

    const int spread_intensity_cap = 3 + std::max( ( current_intensity - 3 ) / 2, 0 );

    std::vector<tripoint_bub_ms> grounded_tiles;
    std::vector<tripoint_bub_ms> tiles_with_creatures;
    std::vector<tripoint_bub_ms> other_tiles;

    bool valid_candidates = false;
    for( const tripoint_bub_ms &dst : points_in_radius( p, 1 ) ) {
        if( !pd.here.inbounds( dst ) ) {
            continue;
        }
        // Skip tiles with intense fields
        const field_type_str_id &field_type = ccb::domains::maps::get_applicable_electricity_field( pd.here,  dst );
        if( field_entry *field = pd.here.get_field( dst, field_type ) ) {
            if( field->get_field_intensity() >= spread_intensity_cap ) {
                continue;
            }
        }

        if( pd.here.impassable( dst ) ) {
            grounded_tiles.push_back( dst );
        } else {
            ccb::sim::WorldRuntime *const wr = pd.here.world();
            if( wr != nullptr && wr->creatures() != nullptr && wr->creatures()->creature_at( dst ) ) {
                tiles_with_creatures.push_back( dst );
            } else {
                other_tiles.push_back( dst );
            }
        }
        valid_candidates = true;
    }

    if( !valid_candidates ) {
        return;
    }

    const bool here_impassable = pd.here.impassable( p );
    int grounded_weight = here_impassable ? 1 : 6;
    int creature_weight = here_impassable ? 5 : 6;
    int other_weight = here_impassable ? 0 : 1;

    std::vector<tripoint_bub_ms> *target_vector = nullptr;
    while( current_intensity > 0 ) {

        if( here_impassable && ccb::sim::random::chance( pd.here.world(),  3 ) ) {
            // Electricity in impassable tiles will find a way to the ground sometimes
            cur.set_field_intensity( --current_intensity );
            continue;
        }

        const int vector_choice = bucket_index_from_weight_list( std::vector<int>( {
            grounded_tiles.empty() ? 0 : grounded_weight,
            tiles_with_creatures.empty() ? 0 : creature_weight,
            other_tiles.empty() ? 0 : other_weight
        } ) );

        switch( vector_choice ) {
            default:
            case 0:
                if( here_impassable && !ccb::sim::random::chance( pd.here.world(),  5 ) ) {
                    return;
                }
                target_vector = &grounded_tiles;
                break;
            case 1:
                target_vector = &tiles_with_creatures;
                break;
            case 2:
                target_vector = &other_tiles;
                break;
        }

        if( target_vector->empty() ) {
            return;
        }

        int vector_index = ccb::sim::random::range( pd.here.world(),  0, target_vector->size() - 1 );
        auto target_it = target_vector->begin() + vector_index;
        tripoint_bub_ms target_point = *target_it;

        const field_type_str_id &field_type = ccb::domains::maps::get_applicable_electricity_field( pd.here, 
                target_point );

        // Intensify target field if it exists, create a new one otherwise
        if( field_entry *target_field = pd.here.get_field( target_point, field_type ) ) {
            int target_field_intensity = target_field->get_field_intensity();
            target_field->set_field_intensity( ++target_field_intensity );
            if( target_field_intensity >= spread_intensity_cap ) {
                target_vector->erase( target_it );
            }
        } else {
            pd.here.add_field( target_point, field_type, 1, cur.get_field_age() + 1_turns );
        }

        cur.set_field_intensity( --current_intensity );

        if( ccb::sim::random::chance( pd.here.world(),  current_intensity * 2 ) ) {
            // Weaker fields have a harder time spreading
            break;
        }
    }
}

void field_processor_monster_spawn( const tripoint_bub_ms &p, field_entry &cur,
                                    field_proc_data &pd )
{
    const field_intensity_level &int_level = cur.get_intensity_level();
    int monster_spawn_chance = int_level.monster_spawn_chance;
    int monster_spawn_count = int_level.monster_spawn_count;
    if( monster_spawn_count > 0 && monster_spawn_chance > 0 &&
        ccb::sim::random::chance( pd.here.world(),  monster_spawn_chance ) ) {
        for( ; monster_spawn_count > 0; monster_spawn_count-- ) {
            std::vector<MonsterGroupResult> spawn_details =
                MonsterGroupManager::GetResultFromGroup( int_level.monster_spawn_group, &monster_spawn_count,
                        nullptr, false, nullptr, false, pd.here.world() );
            for( const MonsterGroupResult &mgr : spawn_details ) {
                if( !mgr.id ) {
                    continue;
                }
                if( const std::optional<tripoint_bub_ms> spawn_point =
                        random_point( pd.here.world(),  points_in_radius( p, int_level.monster_spawn_radius ),
                [&pd]( const tripoint_bub_ms & n ) {
                return pd.here.passable_through( n );
                } ) ) {
                    const tripoint_bub_ms pt = spawn_point.value();
                    pd.here.add_spawn( mgr, pt );
                }
            }
        }
    }
}

static void field_processor_fd_push_items( const tripoint_bub_ms &p, field_entry &,
        field_proc_data &pd )
{
    map_stack items = pd.here.i_at( p );
    ccb::sim::WorldRuntime *const wr = pd.here.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( auto pushee = items.begin(); pushee != items.end(); ) {
        if( pushee->typeId() != itype_rock ||
            ccb::domains::items::age( *( pushee ), calendar::now( pd.here.world() ) ) < 1_turns ) {
            pushee++;
        } else {
            std::vector<tripoint_bub_ms> valid;
            for( const tripoint_bub_ms &dst : points_in_radius( p, 1 ) ) {
                if( dst != p && pd.here.get_field( dst, fd_push_items ) ) {
                    valid.push_back( dst );
                }
            }
            if( !valid.empty() ) {
                item tmp = *pushee;
                ccb::domains::items::set_age( tmp,  0_turns, calendar::now( pd.here.world() ) );
                pushee = items.erase( pushee );
                tripoint_bub_ms newp = random_entry( pd.here.world(),  valid );
                pd.here.add_item_or_charges( newp, tmp );
                const tripoint_abs_ms impact = pd.here.get_abs( newp );
                if( Character *const target = creatures.creature_at<Character>( impact ) ) {
                    target->add_msg_player_or_npc( m_bad, _( "A %1$s hits you!" ),
                                                   _( "A %1$s hits <npcname>!" ), tmp.tname() );
                    target->deal_damage( nullptr, target->get_random_body_part(),
                                         damage_instance( damage_bash, 6 ) );
                    target->check_dead_state( &pd.here );
                } else if( monster *const mon = creatures.creature_at<monster>( impact ) ) {
                    mon->apply_damage( nullptr, bodypart_id( "torso" ),
                                       6 - mon->get_armor_type( damage_bash, bodypart_id( "torso" ) ) );
                    add_msg_if_player_sees( pd.here.world(), newp, _( "A %1$s hits the %2$s!" ),
                                            tmp.tname(), mon->name() );
                    mon->check_dead_state( &pd.here );
                }
            } else {
                pushee++;
            }
        }
    }
}

static void field_processor_fd_shock_vent( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    if( cur.get_field_intensity() > 1 ) {
        if( ccb::sim::random::chance( pd.here.world(),  5 ) ) {
            cur.set_field_intensity( cur.get_field_intensity() - 1 );
        }
    } else {
        cur.set_field_intensity( 3 );
        int num_bolts = ccb::sim::random::range( pd.here.world(),  3, 6 );
        for( int i = 0; i < num_bolts; i++ ) {
            point_rel_ms dir;
            while( dir == point_rel_ms::zero ) {
                dir = { ccb::sim::random::range( pd.here.world(),  -1, 1 ), ccb::sim::random::range( pd.here.world(),  -1, 1 ) };
            }
            int dist = ccb::sim::random::range( pd.here.world(),  4, 12 );
            point_bub_ms bolt = p.xy();
            for( int n = 0; n < dist; n++ ) {
                bolt += dir;
                pd.here.add_field( tripoint_bub_ms( bolt, p.z() ), fd_electricity,
                                   ccb::sim::random::range( pd.here.world(),  2, 3 ) );
                if( ccb::sim::random::chance( pd.here.world(),  4 ) ) {
                    if( dir.x() == 0 ) {
                        dir.x() = ccb::sim::random::range( pd.here.world(),  0, 1 ) * 2 - 1;
                    } else {
                        dir.x() = 0;
                    }
                }
                if( ccb::sim::random::chance( pd.here.world(),  4 ) ) {
                    if( dir.y() == 0 ) {
                        dir.y() = ccb::sim::random::range( pd.here.world(),  0, 1 ) * 2 - 1;
                    } else {
                        dir.y() = 0;
                    }
                }
            }
        }
    }
}

static void field_processor_fd_acid_vent( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    if( cur.get_field_intensity() > 1 ) {
        if( cur.get_field_age() >= 1_minutes ) {
            cur.set_field_intensity( cur.get_field_intensity() - 1 );
            cur.set_field_age( 0_turns );
        }
    } else {
        cur.set_field_intensity( 3 );
        for( const tripoint_bub_ms &t : points_in_radius( p, 5 ) ) {
            const field_entry *acid = pd.here.get_field( t, fd_acid );
            if( acid && acid->get_field_intensity() == 0 ) {
                int new_intensity = 3 - rl_dist( p, t ) / 2 + ( ccb::sim::random::chance( pd.here.world(),
                                    3 ) ? 1 : 0 );
                if( new_intensity > 3 ) {
                    new_intensity = 3;
                }
                if( new_intensity > 0 ) {
                    pd.here.add_field( t, fd_acid, new_intensity );
                }
            }
        }
    }
}

void field_processor_fd_incendiary( const tripoint_bub_ms &p, field_entry &cur,
                                    field_proc_data &pd )
{
    // Needed for variable scope
    tripoint_bub_ms dst( p + point( ccb::sim::random::range( pd.here.world(),  -1, 1 ),
                                    ccb::sim::random::range( pd.here.world(),  -1, 1 ) ) );

    if( pd.here.has_flag( ter_furn_flag::TFLAG_FLAMMABLE, dst ) ||
        pd.here.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH, dst ) ||
        pd.here.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_HARD, dst ) ) {
        pd.here.add_field( dst, fd_fire, 1 );
    }

    // Check piles for flammable items and set those on fire
    if( ccb::domains::maps::flammable_items_at( pd.here,  dst ) ) {
        pd.here.add_field( dst, fd_fire, 1 );
    }

    ccb::domains::maps::create_hot_air( pd.here,  p, cur.get_field_intensity() );
}

static void field_processor_make_rubble( const tripoint_bub_ms &p, field_entry &,
        field_proc_data &pd )
{
    // if( cur_fd_type.legacy_make_rubble )
    // Legacy Stuff
    pd.here.make_rubble( p );
}

static void field_processor_fd_fungicidal_gas( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    // Check the terrain and replace it accordingly to simulate the fungus dieing off
    const ter_t &ter = pd.map_tile.get_ter_t();
    const furn_t &frn = pd.map_tile.get_furn_t();
    const int intensity = cur.get_field_intensity();
    if( ter.has_flag( ter_furn_flag::TFLAG_FUNGUS ) &&
        ccb::sim::random::chance( pd.here.world(),  10 / intensity ) ) {
        pd.here.ter_set( p, ter_t_dirt );
    }
    if( frn.has_flag( ter_furn_flag::TFLAG_FUNGUS ) &&
        ccb::sim::random::chance( pd.here.world(),  10 / intensity ) ) {
        pd.here.furn_set( p, furn_str_id::NULL_ID() );
    }
}

static void field_processor_fire_reactions( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    const int fire_intensity = cur.get_field_intensity();
    for( const std::pair<const field_type_id, field_entry> &entry : pd.map_tile.get_field() ) {
        const field_type &other_type = entry.first.obj();
        const field_type::fire_reaction_data &reaction = other_type.fire_reaction;
        if( other_type.has_fire ) {
            continue;
        }
        if( reaction.clear_at > 0 && fire_intensity >= reaction.clear_at ) {
            pd.here.remove_field( p, entry.first );
        } else if( reaction.degrade_at > 0 && reaction.interval > 0_turns &&
                   fire_intensity >= reaction.degrade_at &&
                   calendar::once_every( pd.here.world(), reaction.interval ) ) {
            ccb::domains::maps::mod_field_intensity( pd.here,  p, entry.first, -1 );
        }
    }
}

static void fire_burn_items_on_tile( map &here, const tripoint_bub_ms &p, const field_entry &cur,
                                     const bool can_spread, int &smoke, time_duration &time_added )
{
    map_stack items_here = here.i_at( p );
    std::vector<item> new_content;
    for( auto it = items_here.begin(); it != items_here.end(); ) {
        if( ccb::domains::items::will_explode_in_fire( *it ) ) {
            item copy = *it;
            it = items_here.erase( it );
            if( ccb::domains::items::detonate( copy, p, new_content ) ) {
                it = items_here.begin();
            }
        } else {
            ++it;
        }
    }

    fire_data frd( cur.get_field_intensity(), !can_spread );
    const int max_consume = cur.get_field_intensity() * 2;
    int consumed = 0;

    for( auto fuel = items_here.begin(); fuel != items_here.end() && consumed < max_consume; ) {
        const units::mass old_weight = fuel->weight( false );
        const bool destroyed = ccb::domains::items::burn( *fuel, frd, calendar::now( here.world() ) );
        const units::mass new_weight = destroyed ? 0_gram : fuel->weight( false );
        if( old_weight != new_weight ) {
            ccb::domains::maps::create_burnproducts( here, p, *fuel, old_weight - new_weight );
        }
        if( destroyed ) {
            if( !fuel->has_flag( json_flag_NO_UNLOAD ) ) {
                for( item *it : fuel->all_items_top() ) {
                    if( !ccb::domains::items::is_irremovable( *it ) ) {
                        new_content.emplace_back( *it );
                    }
                }
            }
            fuel = items_here.erase( fuel );
            consumed++;
        } else {
            ++fuel;
        }
    }

    here.spawn_items( p, new_content );
    smoke = roll_remainder( here.world(),  frd.smoke_produced );
    time_added = 1_turns * roll_remainder( here.world(),  frd.fuel_produced );
}

static bool fire_burn_terrain_and_fall( map &here, const tripoint_bub_ms &p, field_entry &cur,
                                        const ter_t &ter, const furn_t &frn, const int windpower,
                                        int &smoke, time_duration &time_added )
{
    using ccb::sim::map::FireBurnPlan;
    if( ter.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ) {
        cur.set_field_age( cur.get_field_age() + 4_minutes );
    }

    const int intensity = cur.get_field_intensity();
    const auto add_flammable_feed = [&]( const bool hard ) {
        time_added += 1_turns * FireBurnPlan::terrain_fuel_turns( intensity, hard );
        smoke += FireBurnPlan::terrain_smoke( windpower );
    };

    if( ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_FLAMMABLE ) ) {
        add_flammable_feed( false );
        if( intensity > 1 && ccb::sim::random::chance( here.world(),  200 - intensity * 50 ) ) {
            ccb::domains::maps::bash( here, p, 999, false, true, true );
        }
    } else if( ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_FLAMMABLE_HARD ) &&
               ccb::sim::random::chance( here.world(),  3 ) ) {
        add_flammable_feed( true );
        if( intensity > 1 && ccb::sim::random::chance( here.world(),  200 - intensity * 50 ) ) {
            ccb::domains::maps::bash( here, p, 999, false, true, true );
        }
    } else if( ter.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH ) ) {
        add_flammable_feed( false );
        if( intensity > 1 && ccb::sim::random::chance( here.world(),  200 - intensity * 50 ) ) {
            ccb::domains::maps::bash( here, p, 999, false, true, true );
            here.spawn_item( p, itype_ash, 1, ccb::sim::random::range( here.world(),  10, 1000 ) );
        }
    } else if( frn.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH ) ) {
        add_flammable_feed( false );
        if( intensity > 1 && ccb::sim::random::chance( here.world(),  200 - intensity * 50 ) ) {
            here.furn_set( p, furn_f_ash );
            here.add_item_or_charges( p, item( itype_ash ) );
        }
    } else if( ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) && p.z() > -OVERMAP_DEPTH ) {
        const tripoint_bub_ms dst = p + tripoint::below;
        if( ccb::domains::maps::valid_move( here, p, dst, true, true ) ) {
            maptile dst_tile = ccb::domains::maps::maptile_at_internal( here, dst );
            field_entry *fire_there = dst_tile.find_field( ::fd_fire );
            if( !fire_there ) {
                here.add_field( dst, ::fd_fire, 1, 0_turns, true, cur.get_effect_source() );
                cur.mod_field_intensity( -1 );
            } else {
                int new_intensity = std::max( intensity, fire_there->get_field_intensity() );
                if( new_intensity < 3 && intensity == fire_there->get_field_intensity() ) {
                    new_intensity++;
                }
                if( fire_there->get_field_intensity() < 3 || ccb::sim::random::chance( here.world(),  10 ) ) {
                    cur.set_field_intensity( intensity - 1 );
                }
                fire_there->set_field_intensity( new_intensity );
            }
            return true;
        }
    }
    return false;
}

static void fire_boost_or_grow_intensity(
    const ccb::sim::WorldRuntime *world,
    std::array<std::pair<tripoint_bub_ms, maptile>, 8> &neighs,
    const std::vector<size_t> &neighbour_vec, field_entry &cur,
    const bool sheltered, const int windpower, const bool in_pit, int &adjacent_fires )
{
    if( cur.get_field_intensity() > 1 && ccb::sim::random::chance( world,  3 ) ) {
        const bool use_all = sheltered || windpower < 5;
        const size_t total = use_all ? neighs.size() : neighbour_vec.size();
        const size_t end_it = static_cast<size_t>( ccb::sim::random::range( world,  0, total - 1 ) );
        for( size_t i = ( end_it + 1 ) % total, count = 0;
             count != total && cur.get_field_age() < 0_turns;
             i = ( i + 1 ) % total, count++ ) {
            maptile &dst = neighs[use_all ? i : neighbour_vec[i]].second;
            field_entry *dstfld = dst.find_field( ::fd_fire );
            if( dstfld &&
                ( dstfld->get_field_intensity() <= cur.get_field_intensity() ||
                  dstfld->get_field_age() > cur.get_field_age() ) &&
                ( in_pit == ( dst.get_ter() == ter_t_pit ) ) ) {
                if( dstfld->get_field_intensity() < 2 ) {
                    dstfld->mod_field_intensity( 1 );
                }
                dstfld->mod_field_age( -5_minutes );
                cur.set_field_age( cur.get_field_age() + 5_minutes );
            }
            if( dstfld ) {
                adjacent_fires++;
            }
        }
    } else if( cur.get_field_age() < 0_turns && cur.get_field_intensity() < 3 ) {
        const int age_minutes = to_minutes<int>( cur.get_field_age() );
        if( cur.get_field_age() >= -500_minutes ) {
            for( auto &neigh : neighs ) {
                if( neigh.second.get_field().find_field( ::fd_fire ) ) {
                    adjacent_fires++;
                }
            }
        }
        const int maximum_intensity =
            ccb::sim::map::FireBurnPlan::max_fire_intensity( age_minutes, adjacent_fires );
        if( cur.get_field_intensity() < maximum_intensity && cur.get_field_age() < 0_turns ) {
            cur.set_field_intensity( cur.get_field_intensity() + 1 );
            cur.set_field_age( cur.get_field_age() + 10_minutes * cur.get_field_intensity() );
        }
    }
}

static void fire_spread_to_neighbors(
    map &here, const tripoint_bub_ms &p, field_entry &cur,
    std::array<std::pair<tripoint_bub_ms, maptile>, 8> &neighs,
    const std::vector<size_t> &neighbour_vec, const bool sheltered,
    const int windpower, const bool can_spread, const bool in_pit )
{
    if( ( cur.get_field_intensity() == 3 ||
          here.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_TREE ) ) && p.z() < OVERMAP_HEIGHT ) {
        const tripoint_bub_ms dst_p = p + tripoint::above;
        maptile dst = ccb::domains::maps::maptile_at_internal( here, dst_p );
        const ter_t &dst_ter = dst.get_ter_t();
        if( dst_ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
            dst_ter.has_flag( ter_furn_flag::TFLAG_FLAMMABLE ) ||
            dst_ter.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH ) ||
            dst_ter.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_HARD ) ) {
            if( field_entry *nearfire = dst.find_field( ::fd_fire ) ) {
                nearfire->mod_field_age( -2_turns );
            } else {
                here.add_field( dst_p, ::fd_fire, 1, 0_turns, true, cur.get_effect_source() );
            }
        }
    }

    const bool use_all = sheltered || windpower < 5;
    const size_t total = use_all ? neighs.size() : neighbour_vec.size();
    const size_t end_i = static_cast<size_t>( ccb::sim::random::range( here.world(),  0, total - 1 ) );
    for( size_t i = ( end_i + 1 ) % total, count = 0; count != total; i = ( i + 1 ) % total, count++ ) {
        if( ccb::sim::random::chance( here.world(),  cur.get_field_intensity() * 2 ) ) {
            continue;
        }
        if( !use_all && neighbour_vec.empty() ) {
            continue;
        }
        const size_t idx = use_all ? i : neighbour_vec[i];
        tripoint_bub_ms &dst_p = neighs[idx].first;
        maptile &dst = neighs[idx].second;
        if( dst.find_field( ::fd_fire ) ) {
            continue;
        }

        field_entry *nearwebfld = dst.find_field( fd_web );
        const int spread_chance = ccb::sim::map::FireBurnPlan::spread_chance_percent(
                                      cur.get_field_intensity(), nearwebfld != nullptr );
        const ter_t &dster = dst.get_ter_t();
        const furn_t &dsfrn = dst.get_furn_t();
        const int power = cur.get_field_intensity() + ccb::sim::random::chance( here.world(),  5 );
        if( can_spread && ccb::sim::random::range( here.world(),  1, 100 ) < spread_chance &&
            ( in_pit == ( dster.id.id() == ter_t_pit ) ) &&
            (
                ( power >= 2 && ter_furn_has_flag( dster, dsfrn, ter_furn_flag::TFLAG_FLAMMABLE ) &&
                  ccb::sim::random::chance( here.world(),  2 ) ) ||
                ( power >= 2 && ter_furn_has_flag( dster, dsfrn, ter_furn_flag::TFLAG_FLAMMABLE_ASH ) &&
                  ccb::sim::random::chance( here.world(),  2 ) ) ||
                ( power >= 3 && ter_furn_has_flag( dster, dsfrn, ter_furn_flag::TFLAG_FLAMMABLE_HARD ) &&
                  ccb::sim::random::chance( here.world(),  5 ) ) ||
                nearwebfld ||
                ( ccb::sim::random::chance( here.world(),  5 ) && dst.get_item_count() > 0 &&
                  ccb::domains::maps::flammable_items_at( here, p + eight_horizontal_neighbors[i] ) )
            ) ) {
            if( here.add_field( dst_p, ::fd_fire, 1, 2_minutes, true, cur.get_effect_source() ) ) {
                cur.set_field_age( cur.get_field_age() + 1_minutes );
            }
            if( nearwebfld ) {
                nearwebfld->set_field_intensity( 0 );
            }
        }
    }
}

static void fire_emit_smoke_and_hot_air( map &here, const tripoint_bub_ms &p,
        const field_entry &cur, const ter_t &ter, const furn_t &frn,
        const int windpower, const int smoke, const int adjacent_fires )
{
    if( !ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_SUPPRESS_SMOKE ) &&
        ccb::sim::random::range( here.world(),  0, 100 - windpower ) <= smoke &&
        ccb::sim::random::range( here.world(),  3, 35 ) < cur.get_field_intensity() * 10 ) {
        bool smoke_up = p.z() < OVERMAP_HEIGHT;
        if( smoke_up ) {
            const tripoint_bub_ms up{ p + tripoint::above };
            if( here.has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR, up ) ) {
                here.add_field( up, fd_smoke, ccb::sim::random::range( here.world(),  1,
                                cur.get_field_intensity() ), 0_turns, false );
            } else {
                smoke_up = false;
            }
        }
        if( !smoke_up ) {
            here.add_field( p, fd_smoke, cur.get_field_intensity(), 0_turns, false );
        }
    }
    if( adjacent_fires < 5 && ccb::sim::random::range( here.world(),  0, 4 - adjacent_fires ) ) {
        ccb::domains::maps::create_hot_air( here, p, cur.get_field_intensity() );
    }
}

void field_processor_fd_fire( const tripoint_bub_ms &p, field_entry &cur, field_proc_data &pd )
{
    map &here = pd.here;
    maptile &map_tile = pd.map_tile;
    const oter_id om_ter = pd.om_ter;

    cur.set_field_age( std::max( -24_hours, cur.get_field_age() ) );
    ccb::sim::WorldRuntime *const wr = here.world();
    cata_assert( wr != nullptr && wr->weather() != nullptr );
    const bool sheltered = ccb::domains::game::is_sheltered( *wr, p );
    weather_manager &weather = *wr->weather();
    const int winddirection = weather.winddirection;
    const int windpower = get_local_windpower( &here, weather.windspeed, om_ter, here.get_abs( p ),
                          winddirection, sheltered );
    const ter_t &ter = map_tile.get_ter_t();
    const furn_t &frn = map_tile.get_furn_t();

    const bool is_sealed = ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_SEALED ) &&
                           !ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_ALLOW_FIELD_EFFECT );
    int smoke = 0;
    time_duration time_added = 0_turns;
    const bool can_spread = !ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_FIRE_CONTAINER );
    const bool can_burn = ( ter.is_flammable() || frn.is_flammable() ) && can_spread;

    if( !is_sealed && map_tile.get_item_count() > 0 ) {
        fire_burn_items_on_tile( here, p, cur, can_spread, smoke, time_added );
    }

    int part;
    if( vehicle *veh = ccb::domains::maps::veh_at_internal( here, p, part ) ) {
        ccb::domains::vehicles::collision::damage(
            *veh, here, part,
            ccb::sim::map::FireBurnPlan::vehicle_heat_damage( cur.get_field_intensity() ),
            damage_heat, true );
    }
    if( can_burn && fire_burn_terrain_and_fall( here, p, cur, ter, frn, windpower, smoke, time_added ) ) {
        return;
    }

    if( time_added != 0_turns ) {
        cur.set_field_age( cur.get_field_age() - time_added );
    } else if( can_burn ) {
        cur.mod_field_age( 10_seconds * cur.get_field_intensity() );
    }

    auto neighs = ccb::domains::maps::get_neighbors( here, p );
    auto maptiles = ccb::domains::maps::get_wind_blockers( here, winddirection, p );
    const maptile &remove_tile = std::get<0>( maptiles );
    const maptile &remove_tile2 = std::get<1>( maptiles );
    const maptile &remove_tile3 = std::get<2>( maptiles );
    std::vector<size_t> neighbour_vec;
    neighbour_vec.reserve( neighs.size() );
    const size_t end_it = static_cast<size_t>( ccb::sim::random::range( here.world(),  0,
                          neighs.size() - 1 ) );
    for( size_t i = ( end_it + 1 ) % neighs.size(), count = 0;
         count != neighs.size(); i = ( i + 1 ) % neighs.size(), count++ ) {
        const maptile &neigh = neighs[i].second;
        if( ( neigh.pos().x() != remove_tile.pos().x() && neigh.pos().y() != remove_tile.pos().y() ) ||
            ( neigh.pos().x() != remove_tile2.pos().x() && neigh.pos().y() != remove_tile2.pos().y() ) ||
            ( neigh.pos().x() != remove_tile3.pos().x() && neigh.pos().y() != remove_tile3.pos().y() ) ||
            ccb::sim::random::ratio( here.world(),  1, std::max( 2, windpower ) ) ) {
            neighbour_vec.push_back( i );
        }
    }

    const bool in_pit = ter.id.id() == ter_t_pit;
    int adjacent_fires = 0;
    if( can_spread ) {
        fire_boost_or_grow_intensity( here.world(), neighs, neighbour_vec, cur, sheltered, windpower,
                                      in_pit,
                                      adjacent_fires );
    }
    fire_spread_to_neighbors( here, p, cur, neighs, neighbour_vec, sheltered, windpower, can_spread,
                              in_pit );
    fire_emit_smoke_and_hot_air( here, p, cur, ter, frn, windpower, smoke, adjacent_fires );
}

static void field_processor_fd_last_known( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    ( void )pd;
    ccb::sim::WorldRuntime *const wr = pd.here.world();
    Creature *const loc_creature = ( wr != nullptr && wr->creatures() != nullptr ) ?
                                   wr->creatures()->creature_at( p, false ) : nullptr;
    // Remove field when duration expires or non-player creature enters
    if( cur.get_field_age() > 5_seconds ||
        ( loc_creature != nullptr &&
          ( wr == nullptr || wr->primary_avatar() == nullptr || loc_creature != &wr->u() ) ) ) {
        cur.set_field_intensity( 0 );
    }
}
// This entire function makes very little sense. Why are the rules the way they are? Why does walking into some things destroy them but not others?

/*
Function: step_in_field
Triggers any active abilities a field effect would have. Fire burns you, acid melts you, etc.
If you add a field effect that interacts with the player place a case statement in the switch here.
If you wish for a field effect to do something over time (propagate, interact with terrain, etc) place it in process_subfields
*/
namespace
{

struct char_field_contact_ctx {
    map &here;
    Character &you;
    field_entry &cur;
    bool inside = false;
    bool skip_rest = false;
};

struct mon_field_contact_ctx {
    map &here;
    monster &z;
    field_entry &cur;
    int dam = 0;
    bool early_return = false;
};

void char_field_acid( map & here, Character & you, field_entry & cur, bool /*inside*/, bool & /*skip_rest*/ )
{
    if( you.body_state().in_vehicle || you.has_trait( trait_ACIDPROOF ) ) {
        return;
    }
    int total_damage = 0;
    const bool on_ground = you.is_on_ground();
    if( !on_ground ) {
        for( const bodypart_id &bp : you.get_ground_contact_bodyparts() ) {
            total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bp, 2 );
        }
    } else {
        for( const bodypart_id &bp : you.get_ground_contact_bodyparts( true ) ) {
            total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bp, 2 );
        }
        total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bodypart_id( "torso" ), 2 );
        if( ( !ccb::domains::character::has_two_arms_lifting( you ) &&
              ccb::sim::random::chance( you.world(),  4 ) ) || ccb::sim::random::chance( you.world(),  2 ) ) {
            total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bodypart_id( "arm_l" ), 1 );
            total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bodypart_id( "arm_r" ), 1 );
            total_damage += ccb::domains::maps::burn_body_part( here, you, cur, bodypart_id( "head" ), 1 );
        }
    }
    if( on_ground && total_damage > 0 ) {
        you.add_msg_player_or_npc( m_bad, _( "The acid burns your body!" ),
                                       _( "The acid burns <npcname>'s body!" ) );
    } else if( total_damage > 0 ) {
        const std::vector<bodypart_id> bps = you.get_ground_contact_bodyparts();
        you.add_msg_player_or_npc( m_bad,
                                       string_format( _( "The acid burns your %s!" ), you.string_for_ground_contact_bodyparts( bps ) ),
                                       string_format( _( "The acid burns <npcname>'s %s!" ),
                                               you.string_for_ground_contact_bodyparts( bps ) ) );
    } else if( on_ground ) {
        you.add_msg_if_player( m_warning, _( "You're lying in a pool of acid!" ) );
    } else if( !you.is_immune_field( fd_acid ) ) {
        you.add_msg_if_player( m_warning, _( "You're standing in a pool of acid!" ) );
    }
    you.check_dead_state( &here );
}

void char_field_sap( map & here, Character & you, field_entry & cur, bool /*inside*/, bool & /*skip_rest*/ )
{
    if( !you.body_state().in_vehicle ) {
        ccb::domains::maps::mod_field_intensity( here, you.pos_bub( here ),
                cur.get_field_type(), -1 );
    }
}

void char_field_sludge( map & /*here*/, Character & you, field_entry & cur, bool /*inside*/, bool & /*skip_rest*/ )
{
    if( !you.has_trait( trait_GASTROPOD_FOOT ) && !you.body_state().in_vehicle ) {
        you.add_msg_if_player( m_bad, _( "The sludge is thick and sticky.  You struggle to pull free." ) );
        you.mod_moves( -cur.get_field_intensity() * 300 );
        cur.set_field_intensity( 0 );
    }
}

void char_field_fire( map & here, Character & you, field_entry & cur, bool inside, bool & skip_rest )
{
    if( you.has_flag( json_flag_HEATSINK ) || you.has_flag( json_flag_HEAT_IMMUNE ) ) {
        return;
    }
    const int raw_intensity = cur.get_field_intensity();
    const int adjusted_intensity = ccb::sim::map::FireBurnPlan::character_fire_intensity(
                                       raw_intensity, you.body_state().in_vehicle, inside );
    if( raw_intensity == 1 || ( raw_intensity == 2 &&
                                !ccb::sim::random::chance( you.world(),  10 ) ) ) {
        skip_rest = true;
        return;
    }
    if( adjusted_intensity < 1 ) {
        return;
    }
    static const std::array<std::string, 4> player_burn_msg = { {
            translate_marker( "You burn your legs and feet!" ),
            translate_marker( "You're burning up!" ),
            translate_marker( "You're set ablaze!" ),
            translate_marker( "Your whole body is burning!" )
        }
    };
    static const std::array<std::string, 4> npc_burn_msg = { {
            translate_marker( "<npcname> burns their legs and feet!" ),
            translate_marker( "<npcname> is burning up!" ),
            translate_marker( "<npcname> is set ablaze!" ),
            translate_marker( "<npcname>s whole body is burning!" )
        }
    };
    static const std::array<std::string, 4> player_warn_msg = { {
            translate_marker( "You're standing in a fire!" ),
            translate_marker( "You're waist-deep in a fire!" ),
            translate_marker( "You're surrounded by raging fire!" ),
            translate_marker( "You're lying in fire!" )
        }
    };

    const int burn_min = adjusted_intensity;
    const int burn_max = 3 * adjusted_intensity + 3;
    std::list<bodypart_id> parts_burned;
    int msg_num = adjusted_intensity - 1;
    if( !you.is_on_ground() ) {
        switch( adjusted_intensity ) {
            case 3:
                parts_burned.emplace_back( "hand_l" );
                parts_burned.emplace_back( "hand_r" );
                parts_burned.emplace_back( "arm_l" );
                parts_burned.emplace_back( "arm_r" );
                [[fallthrough]];
            case 2:
                parts_burned.emplace_back( "torso" );
                [[fallthrough]];
            case 1:
                parts_burned.emplace_back( "foot_l" );
                parts_burned.emplace_back( "foot_r" );
                parts_burned.emplace_back( "leg_l" );
                parts_burned.emplace_back( "leg_r" );
        }
    } else {
        msg_num = 3;
        const std::vector<bodypart_id> all_parts = you.get_all_body_parts();
        parts_burned.assign( all_parts.begin(), all_parts.end() );
    }

    int total_damage = 0;
    for( const bodypart_id &part_burned : parts_burned ) {
        const dealt_damage_instance dealt = you.deal_damage( cur.get_causer( you.world() ), part_burned,
                                            damage_instance( damage_heat, ccb::sim::random::range( you.world(),  burn_min, burn_max ) ) );
        total_damage += dealt.type_damage( damage_heat );
    }
    if( total_damage > 0 ) {
        you.add_msg_player_or_npc( m_bad, _( player_burn_msg[msg_num] ), _( npc_burn_msg[msg_num] ) );
    } else {
        you.add_msg_if_player( m_warning, _( player_warn_msg[msg_num] ) );
    }
    you.check_dead_state( &here );
}

void char_field_tear_gas( map & /*here*/, Character & you, field_entry & cur, bool inside, bool & /*skip_rest*/ )
{
    if( ( cur.get_field_intensity() > 1 || !ccb::sim::random::chance( you.world(),  3 ) ) &&
        ( !inside || ccb::sim::random::chance( you.world(),  3 ) ) ) {
        you.add_env_effect( effect_teargas, bodypart_id( "mouth" ), 5, 20_seconds );
    }
    if( cur.get_field_intensity() > 1 && ( !inside || ccb::sim::random::chance( you.world(),  3 ) ) ) {
        you.add_env_effect( effect_blind, bodypart_id( "eyes" ), cur.get_field_intensity() * 2,
                                10_seconds );
    }
}

void char_field_fungal_haze( map & /*here*/, Character & you, field_entry & /*cur*/, bool inside, bool & /*skip_rest*/ )
{
    if( !you.has_trait( trait_M_IMMUNE ) && ( !inside ||
            ccb::sim::random::chance( you.world(),  4 ) ) ) {
        you.add_env_effect( effect_fungus, bodypart_id( "mouth" ), 4, 10_minutes, true );
        you.add_env_effect( effect_fungus, bodypart_id( "eyes" ), 4, 10_minutes, true );
    }
}

void char_field_flame_burst( map & here, Character & you, field_entry & /*cur*/, bool inside, bool & /*skip_rest*/ )
{
    if( inside ) {
        return;
    }
    if( !you.has_flag( json_flag_HEATSINK ) ) {
        you.add_msg_player_or_npc( m_bad, _( "You're torched by flames!" ),
                                   _( "<npcname> is torched by flames!" ) );
        you.deal_damage( nullptr, bodypart_id( "leg_l" ), damage_instance( damage_heat,
                         ccb::sim::random::range( you.world(),  2, 6 ) ) );
        you.deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_heat,
                         ccb::sim::random::range( you.world(),  2, 6 ) ) );
        you.deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_heat,
                         ccb::sim::random::range( you.world(),  4, 9 ) ) );
        you.check_dead_state( &here );
    } else {
        you.add_msg_player_or_npc( _( "These flames do not burn you." ),
                                       _( "Those flames do not burn <npcname>." ) );
    }
}

void char_field_electricity( map & /*here*/, Character & you, field_entry & cur, bool /*inside*/, bool & /*skip_rest*/ )
{
    if( cur.get_field_intensity() <= 0 || you.is_elec_immune() ||
        you.body_state().in_vehicle ) {
        return;
    }
    const bodypart_id &main_part = bodypart_id( "torso" );
    const int dmg = std::max( 1, ccb::sim::random::range( you.world(),  cur.get_field_intensity() / 2,
                                      cur.get_field_intensity() ) );
    const int main_part_damage = you.deal_damage( nullptr, main_part,
                                 damage_instance( damage_electric, dmg ) ).total_damage();
    if( main_part_damage > 0 ) {
        for( const bodypart_id &bp : you.get_all_body_parts( get_body_part_flags::only_main ) ) {
            if( bp != main_part ) {
                you.apply_damage( nullptr, bp, dmg, true );
            }
        }
    } else {
        you.add_msg_player_or_npc( _( "The electric cloud doesn't affect you." ),
                                       _( "The electric cloud doesn't seem to affect <npcname>." ) );
    }
}

void char_field_fatigue( map & /*here*/, Character & you, field_entry & cur, bool /*inside*/, bool & /*skip_rest*/ )
{
    if( !you.body_state().in_vehicle &&
        ccb::sim::random::range( you.world(),  0, 2 ) < cur.get_field_intensity() &&
        ( you.world() != nullptr && you.world()->controls() != nullptr ?
          you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ) {
        you.add_msg_if_player( m_bad, _( "You're violently teleported!" ) );
        you.hurtall( cur.get_field_intensity(), nullptr );
        teleport::teleport_creature( you );
    }
}

void char_field_clear_vent( map & /*here*/, Character & /*you*/, field_entry & cur, bool /*inside*/, bool & /*skip_rest*/ )
{
    cur.set_field_intensity( 0 );
}

void char_field_incendiary( map & /*here*/, Character & you, field_entry & cur, bool /*inside*/, bool & /*skip_rest*/ )
{
    if( you.has_trait( trait_M_SKIN2 ) || you.has_trait( trait_M_SKIN3 ) ||
        cur.get_field_intensity() == 1 ) {
        you.add_msg_player_or_npc( m_bad, _( "The incendiary burns you!" ),
                                       _( "The incendiary burns <npcname>!" ) );
        you.hurtall( ccb::sim::random::range( you.world(),  1, 3 ), nullptr );
    } else {
        you.add_msg_player_or_npc( m_bad, _( "The incendiary melts into your skin!" ),
                                       _( "The incendiary melts into <npcname>s skin!" ) );
        you.add_effect( effect_onfire, 8_turns, bodypart_id( "torso" ) );
        you.hurtall( ccb::sim::random::range( you.world(),  2, 6 ), nullptr );
    }
}

void char_field_bio_gas( map & /*here*/, Character & you, field_entry & cur, bool inside, bool & /*skip_rest*/ )
{
    if( inside ) {
        return;
    }
    if( you.worn_with_flag( json_flag_GAS_PROOF ) &&
        you.get_env_resist( bodypart_id( "mouth" ) ) >= 15 &&
        you.get_env_resist( bodypart_id( "eyes" ) ) >= 15 ) {
        return;
    }
    const int intensity = cur.get_field_intensity();
    const field_type_id ft = cur.get_field_type();
    bool inhaled = you.add_env_effect( effect_poison, bodypart_id( "mouth" ), 5,
                                           intensity * 1_minutes );
    if( you.has_trait( trait_THRESH_MYCUS ) || you.has_trait( trait_THRESH_MARLOSS ) ||
        ( ft == fd_insecticidal_gas &&
          ( you.has_trait( trait_THRESH_INSECT ) || you.has_trait( trait_THRESH_SPIDER ) ) ) ) {
        inhaled |= you.add_env_effect( effect_badpoison, bodypart_id( "mouth" ), 5,
                                           intensity * 1_minutes );
        you.hurtall( ccb::sim::random::range( you.world(),  intensity, intensity * 2 ), nullptr );
        you.add_msg_if_player( m_bad, _( "The %s burns your skin." ), cur.name() );
    }
    if( inhaled ) {
        you.add_msg_if_player( m_bad, _( "The %s makes you feel sick." ), cur.name() );
    }
}

void mon_field_acid( map & here, monster & z, field_entry & cur, int & /*dam*/, bool & /*early_return*/ )
{
    if( !z.flies() ) {
        const int d = ccb::sim::random::range( here.world(),  cur.get_field_intensity(),
                                               cur.get_field_intensity() * 3 );
        z.deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_acid, d ) );
        z.check_dead_state( &here );
    }
}

void mon_field_sap( map & here, monster & z, field_entry & cur, int & /*dam*/, bool & /*early_return*/ )
{
    z.mod_moves( -cur.get_field_intensity() * 5 );
    ccb::domains::maps::mod_field_intensity( here, here.get_bub( z.pos_abs() ),
            cur.get_field_type(), -1 );
}

void mon_field_sludge( map & /*here*/, monster & z, field_entry & cur, int & /*dam*/, bool & /*early_return*/ )
{
    if( !z.digs() && !z.flies() && !z.has_flag( mon_flag_SLUDGEPROOF ) ) {
        z.mod_moves( -cur.get_field_intensity() * 300 );
        cur.set_field_intensity( 0 );
    }
}

int mon_fire_material_base( const monster &z, const int flammable_bonus, const int flameres_penalty )
{
    int dam = 0;
    if( z.made_of_any( Creature::cmat_flesh ) ) {
        dam += 3;
    }
    if( z.made_of( material_veggy ) ) {
        dam += 12;
    }
    if( z.made_of( phase_id::LIQUID ) || z.made_of_any( Creature::cmat_flammable ) ) {
        dam += flammable_bonus;
    }
    if( z.made_of_any( Creature::cmat_flameres ) ) {
        dam += flameres_penalty;
    }
    return dam;
}

void mon_field_fire( map & /*here*/, monster & z, field_entry & cur, int & dam, bool & early_return )
{
    if( z.has_flag( mon_flag_FIREPROOF ) || z.has_flag( mon_flag_FIREY ) ) {
        early_return = true;
        return;
    }
    dam += mon_fire_material_base( z, 20, -20 );
    if( z.flies() ) {
        dam -= 15;
    }
    dam -= z.get_armor_type( damage_heat, bodypart_id( "torso" ) );
    const int intensity = cur.get_field_intensity();
    if( intensity == 1 ) {
        dam += ccb::sim::random::range( z.world(),  2, 6 );
    } else if( intensity == 2 ) {
        dam += ccb::sim::random::range( z.world(),  6, 12 );
        if( !z.flies() ) {
            z.mod_moves( -to_moves<int>( 1_seconds ) * 0.2 );
            if( dam > 0 ) {
                z.add_effect( effect_onfire, 1_turns * ccb::sim::random::range( z.world(),  dam / 2, dam * 2 ) );
            }
        }
    } else if( intensity == 3 ) {
        dam += ccb::sim::random::range( z.world(),  10, 20 );
        if( !z.flies() || ccb::sim::random::chance( z.world(),  3 ) ) {
            z.mod_moves( -to_moves<int>( 1_seconds ) * 0.4 );
            if( dam > 0 ) {
                z.add_effect( effect_onfire, 1_turns * ccb::sim::random::range( z.world(),  dam / 2, dam * 2 ) );
            }
        }
    }
}

void mon_field_smoke( map & /*here*/, monster & z, field_entry & cur, int & /*dam*/, bool & /*early_return*/ )
{
    if( z.has_flag( mon_flag_NO_BREATHE ) ) {
        return;
    }
    if( cur.get_field_intensity() == 3 ) {
        z.mod_moves( -to_moves<int>( 1_seconds ) * rng_float( z.world(),  0.1, 0.2 ) );
    }
    if( z.made_of( material_veggy ) ) {
        z.mod_moves( -to_moves<int>( 1_seconds ) *
                     rng_float( z.world(),  0.01, cur.get_field_intensity() * 0.12 ) );
    }
}

void mon_field_tear_gas( map & /*here*/, monster & z, field_entry & cur, int & /*dam*/, bool & /*early_return*/ )
{
    if( !z.made_of_any( Creature::cmat_fleshnveg ) || z.has_flag( mon_flag_NO_BREATHE ) ) {
        return;
    }
    const int intensity = cur.get_field_intensity();
    if( intensity == 3 ) {
        z.add_effect( effect_stunned, ccb::sim::random::range( z.world(),  1_minutes, 2_minutes ) );
    } else if( intensity == 2 ) {
        z.add_effect( effect_stunned, ccb::sim::random::range( z.world(),  5_turns, 10_turns ) );
    } else {
        z.add_effect( effect_stunned, ccb::sim::random::range( z.world(),  1_turns, 5_turns ) );
    }
    if( z.has_flag( mon_flag_SEES ) ) {
        z.add_effect( effect_blind, intensity * 8_turns );
    }
}

void mon_field_relax_gas( map & /*here*/, monster & z, field_entry & cur, int & /*dam*/, bool & /*early_return*/ )
{
    if( z.made_of_any( Creature::cmat_fleshnveg ) && !z.has_flag( mon_flag_NO_BREATHE ) ) {
        z.add_effect( effect_stunned, ccb::sim::random::range( z.world(),
                      cur.get_field_intensity() * 4_turns,
                      cur.get_field_intensity() * 8_turns ) );
    }
}

void mon_field_dazzling( map & /*here*/, monster & z, field_entry & cur, int & /*dam*/, bool & /*early_return*/ )
{
    if( z.has_flag( mon_flag_SEES ) && !z.has_flag( mon_flag_ELECTRONIC ) ) {
        z.add_effect( effect_blind, cur.get_field_intensity() * 12_turns );
        z.add_effect( effect_stunned, cur.get_field_intensity() * ccb::sim::random::range( z.world(),
                      5_turns, 12_turns ) );
    }
}

void mon_field_toxic_gas( map & /*here*/, monster & z, field_entry & cur, int & dam, bool & /*early_return*/ )
{
    if( !z.has_flag( mon_flag_NO_BREATHE ) ) {
        dam += cur.get_field_intensity();
        z.mod_moves( -cur.get_field_intensity() );
    }
}

void mon_field_nuke_gas( map & /*here*/, monster & z, field_entry & cur, int & dam, bool & /*early_return*/ )
{
    if( z.has_flag( mon_flag_NO_BREATHE ) ) {
        return;
    }
    const int intensity = cur.get_field_intensity();
    if( intensity == 3 ) {
        z.mod_moves( -to_moves<int>( 1_seconds ) * rng_float( z.world(),  0.6, 1.2 ) );
        dam += ccb::sim::random::range( z.world(),  30, 50 );
    } else if( intensity == 2 ) {
        z.mod_moves( -to_moves<int>( 1_seconds ) * rng_float( z.world(),  0.2, 0.5 ) );
        dam += ccb::sim::random::range( z.world(),  10, 25 );
    } else {
        z.mod_moves( -to_moves<int>( 1_seconds ) * rng_float( z.world(),  0.0, 0.15 ) );
        dam += ccb::sim::random::range( z.world(),  0, 12 );
    }
    if( z.made_of( material_veggy ) ) {
        z.mod_moves( -to_moves<int>( 1_seconds ) *
                     rng_float( z.world(),  intensity * 0.05, intensity * 0.12 ) );
        dam *= intensity;
    }
}

void mon_field_flame_burst( map & /*here*/, monster & z, field_entry & /*cur*/, int & dam, bool & early_return )
{
    if( z.has_flag( mon_flag_FIREPROOF ) || z.has_flag( mon_flag_FIREY ) ) {
        early_return = true;
        return;
    }
    dam += mon_fire_material_base( z, 50, -25 ) + ccb::sim::random::range( z.world(),  0, 8 );
    z.mod_moves( -to_moves<int>( 1_seconds ) * 0.2 );
}

void mon_field_electricity( map & /*here*/, monster & z, field_entry & cur, int & /*dam*/, bool & /*early_return*/ )
{
    const int field_dmg = std::max( 1, ccb::sim::random::range( z.world(),
                                    cur.get_field_intensity() / 2,
                                    cur.get_field_intensity() ) );
    z.deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_electric, field_dmg ) );
}

void mon_field_fatigue( map & /*here*/, monster & z, field_entry & cur, int & dam, bool & /*early_return*/ )
{
    if( ccb::sim::random::range( z.world(),  0, 2 ) < cur.get_field_intensity() ) {
        dam += cur.get_field_intensity();
        teleport::teleport_creature( z );
    }
}

void mon_field_incendiary( map & /*here*/, monster & z, field_entry & cur, int & dam, bool & early_return )
{
    if( z.has_flag( mon_flag_FIREPROOF ) || z.has_flag( mon_flag_FIREY ) ) {
        early_return = true;
        return;
    }
    dam += mon_fire_material_base( z, 20, -5 );
    const int intensity = cur.get_field_intensity();
    if( intensity == 1 ) {
        dam += ccb::sim::random::range( z.world(),  2, 6 );
    } else if( intensity == 2 ) {
        dam += ccb::sim::random::range( z.world(),  6, 12 );
        z.mod_moves( -to_moves<int>( 1_seconds ) * 0.2 );
        if( !z.made_of( phase_id::LIQUID ) && !z.made_of_any( Creature::cmat_flameres ) ) {
            z.add_effect( effect_onfire, ccb::sim::random::range( z.world(),  8_turns, 12_turns ) );
        }
    } else if( intensity == 3 ) {
        dam += ccb::sim::random::range( z.world(),  10, 20 );
        z.mod_moves( -to_moves<int>( 1_seconds ) * 0.4 );
        if( !z.made_of( phase_id::LIQUID ) && !z.made_of_any( Creature::cmat_flameres ) ) {
            z.add_effect( effect_onfire, ccb::sim::random::range( z.world(),  12_turns, 16_turns ) );
        }
    }
}

void mon_field_fungal_haze( map & /*here*/, monster & z, field_entry & cur, int & dam, bool & /*early_return*/ )
{
    if( !z.type->in_species( species_FUNGUS ) &&
        !z.type->has_flag( mon_flag_NO_BREATHE ) && !z.make_fungus() ) {
        const int intensity = cur.get_field_intensity();
        z.mod_moves( -ccb::sim::random::range( z.world(),  10 * intensity, 30 * intensity ) );
        dam += ccb::sim::random::range( z.world(),  0, 10 * intensity );
    }
}

void mon_field_fungicidal_gas( map & /*here*/, monster & z, field_entry & cur, int & dam, bool & /*early_return*/ )
{
    if( z.type->in_species( species_FUNGUS ) ) {
        const int intensity = cur.get_field_intensity();
        z.mod_moves( -ccb::sim::random::range( z.world(),  10 * intensity, 30 * intensity ) );
        dam += ccb::sim::random::range( z.world(),  4, 7 * intensity );
    }
}

void mon_field_insecticidal_gas( map & /*here*/, monster & z, field_entry & cur, int & dam, bool & /*early_return*/ )
{
    if( z.made_of( material_iflesh ) && !z.has_flag( mon_flag_INSECTICIDEPROOF ) ) {
        const int intensity = cur.get_field_intensity();
        z.mod_moves( -ccb::sim::random::range( z.world(),  10 * intensity, 30 * intensity ) );
        dam += ccb::sim::random::range( z.world(),  4, 7 * intensity );
    }
}

const ccb::sim::map::FieldRuleRegistry &contact_field_registry()
{
    static const ccb::sim::map::FieldRuleRegistry reg = []() {
        using ccb::sim::map::FieldRulePhase;
        using char_fn_t = void ( * )( map &, Character &, field_entry &, bool, bool & );
        using mon_fn_t = void ( * )( map &, monster &, field_entry &, int &, bool & );
        static constexpr std::array<std::pair<const char *, char_fn_t>, 14> char_rows = {{
            { "fd_acid", &char_field_acid },
            { "fd_sap", &char_field_sap },
            { "fd_sludge", &char_field_sludge },
            { "fd_fire", &char_field_fire },
            { "fd_tear_gas", &char_field_tear_gas },
            { "fd_fungal_haze", &char_field_fungal_haze },
            { "fd_flame_burst", &char_field_flame_burst },
            { "fd_electricity", &char_field_electricity },
            { "fd_fatigue", &char_field_fatigue },
            { "fd_shock_vent", &char_field_clear_vent },
            { "fd_acid_vent", &char_field_clear_vent },
            { "fd_incendiary", &char_field_incendiary },
            { "fd_fungicidal_gas", &char_field_bio_gas },
            { "fd_insecticidal_gas", &char_field_bio_gas },
        }};
        static constexpr std::array<std::pair<const char *, mon_fn_t>, 17> mon_rows = {{
            { "fd_acid", &mon_field_acid },
            { "fd_sap", &mon_field_sap },
            { "fd_sludge", &mon_field_sludge },
            { "fd_fire", &mon_field_fire },
            { "fd_smoke", &mon_field_smoke },
            { "fd_tear_gas", &mon_field_tear_gas },
            { "fd_relax_gas", &mon_field_relax_gas },
            { "fd_dazzling", &mon_field_dazzling },
            { "fd_toxic_gas", &mon_field_toxic_gas },
            { "fd_nuke_gas", &mon_field_nuke_gas },
            { "fd_flame_burst", &mon_field_flame_burst },
            { "fd_electricity", &mon_field_electricity },
            { "fd_fatigue", &mon_field_fatigue },
            { "fd_incendiary", &mon_field_incendiary },
            { "fd_fungal_haze", &mon_field_fungal_haze },
            { "fd_fungicidal_gas", &mon_field_fungicidal_gas },
            { "fd_insecticidal_gas", &mon_field_insecticidal_gas },
        }};
        ccb::sim::map::FieldRuleRegistry r;
        for( const auto &[id, fn] : char_rows ) {
            r.register_rule( id, FieldRulePhase::character_contact, [fn]( void *raw ) {
                auto &c = *static_cast<char_field_contact_ctx *>( raw );
                fn( c.here, c.you, c.cur, c.inside, c.skip_rest );
            } );
        }
        for( const auto &[id, fn] : mon_rows ) {
            r.register_rule( id, FieldRulePhase::monster_contact, [fn]( void *raw ) {
                auto &c = *static_cast<mon_field_contact_ctx *>( raw );
                fn( c.here, c.z, c.cur, c.dam, c.early_return );
            } );
        }
        return r;
    }();
    return reg;
}

} // namespace

void ccb::domains::maps::player_in_field( map &map_self,  Character &you )
{
    field &curfield = map_self.get_field( you.pos_bub( map_self ) );
    bool inside = false;
    if( you.body_state().in_vehicle ) {
        if( const optional_vpart_position vp = map_self.veh_at( you.pos_abs() ) ) {
            inside = vp->is_inside();
        }
    }

    const ccb::sim::map::FieldRuleRegistry &registry = contact_field_registry();
    for( auto &field_list_it : curfield ) {
        field_entry &cur = field_list_it.second;
        if( !cur.is_field_alive() ) {
            continue;
        }
        const field_type_id ft = cur.get_field_type();
        char_field_contact_ctx ctx{ map_self, you, cur, inside, false };
        registry.dispatch( ccb::sim::map::FieldRulePhase::character_contact, ft.id().str(), &ctx );
        if( ctx.skip_rest ) {
            continue;
        }

        if( cur.get_intensity_level().extra_radiation_min > 0 ) {
            const field_intensity_level &int_level = cur.get_intensity_level();
            const float rads = ccb::sim::random::range( you.world(),  int_level.extra_radiation_min + 1,
                                    int_level.extra_radiation_max * ( int_level.extra_radiation_max + 1 ) );
            const bool rad_proof = !ccb::domains::character::irradiate( you, rads );
            if( int_level.extra_radiation_min > 0 && !rad_proof ) {
                you.add_msg_if_player( m_bad, int_level.radiation_hurt_message.translated() );
                you.hurtall( ccb::sim::random::range( you.world(),  int_level.radiation_hurt_damage_min,
                                                      int_level.radiation_hurt_damage_max ),
                             nullptr );
            }
        }
        if( const int chance = std::get<0>( ft->npc_complain_data ); chance > 0 &&
            ccb::sim::random::chance( you.world(),  chance ) ) {
            const auto &npc_complain_data = ft->npc_complain_data;
            you.complain_if_autonomous( std::get<1>( npc_complain_data ),
                                        std::get<2>( npc_complain_data ),
                                        std::get<3>( npc_complain_data ).translated() );
        }
    }
}

void ccb::domains::maps::maybe_apply_field_effect( const map &map_self,  const std::vector<field_effect> &vfe, Creature &critter )
{

    bool in_vehicle = false;
    bool inside_vehicle = false;

    if( const optional_vpart_position vp = map_self.veh_at( critter.pos_abs() ); vp.has_value() ) {
        in_vehicle = true;
        if( vp->is_inside() ) {
            inside_vehicle = true;
        }
    }

    for( const field_effect &fe : vfe ) {
        if( in_vehicle && fe.immune_in_vehicle ) {
            continue;
        }
        if( inside_vehicle && fe.immune_inside_vehicle ) {
            continue;
        }
        if( !inside_vehicle && fe.immune_outside_vehicle ) {
            continue;
        }
        if( in_vehicle && !ccb::sim::random::chance( map_self.world(),  fe.chance_in_vehicle ) ) {
            continue;
        }
        if( inside_vehicle && !ccb::sim::random::chance( map_self.world(),  fe.chance_inside_vehicle ) ) {
            continue;
        }
        if( !inside_vehicle && !ccb::sim::random::chance( map_self.world(),  fe.chance_outside_vehicle ) ) {
            continue;
        }

        const effect field_fx = fe.get_effect( calendar::now( map_self.world() ), map_self.world() );
        if( critter.is_immune_effect( field_fx.get_id() ) ||
            critter.check_immunity_data( fe.immunity_data ) ) {
            continue;
        }
        bool effect_added = false;
        if( fe.is_environmental ) {
            effect_added = critter.add_env_effect( fe.id, fe.bp.id(), fe.intensity,
                                                   fe.get_duration( map_self.world() ) );
        } else {
            effect_added = true;
            critter.add_effect( field_fx.get_id(), field_fx.get_duration(), field_fx.get_bp(),
                                field_fx.is_permanent(), field_fx.get_intensity() );
        }
        if( effect_added ) {
            critter.add_msg_player_or_npc( fe.env_message_type, fe.get_message(), fe.get_message_npc() );
        }

    }

}

void Character::process_in_field( map &here )
{
    ccb::domains::maps::player_in_field( here, *this );
}

void monster::process_in_field( map &here )
{
    ccb::domains::maps::monster_in_field( here, *this );
}

void ccb::domains::maps::creature_in_field( map &map_self,  Creature &critter )
{
    critter.process_in_field( map_self );

    field &curfield = map_self.get_field( critter.pos_bub() );
    for( auto &field_entry_it : curfield ) {
        field_entry &cur_field_entry = field_entry_it.second;
        if( !cur_field_entry.is_field_alive() ) {
            continue;
        }
        const field_type_id cur_field_id = cur_field_entry.get_field_type();

        if( !critter.is_immune_field( cur_field_id ) ) {
            ccb::domains::maps::maybe_apply_field_effect( map_self,  cur_field_entry.get_intensity_level().field_effects, critter );
        }

        if( cur_field_id->decrease_intensity_on_contact &&
            !critter.is_immune_field( cur_field_id ) ) {
            ccb::domains::maps::mod_field_intensity( map_self,  critter.pos_bub(), cur_field_id, -1 );
        }
    }
}

void ccb::domains::maps::monster_in_field( map &map_self,  monster &z )
{
    if( z.digging() || map_self.veh_at( z.pos_abs() ) ) {
        return;
    }
    field &curfield = map_self.get_field( map_self.get_bub( z.pos_abs() ) );
    const ccb::sim::map::FieldRuleRegistry &registry = contact_field_registry();
    for( auto &field_list_it : curfield ) {
        field_entry &cur = field_list_it.second;
        if( !cur.is_field_alive() ) {
            continue;
        }
        mon_field_contact_ctx ctx{ map_self, z, cur, 0, false };
        registry.dispatch( ccb::sim::map::FieldRulePhase::monster_contact,
                           cur.get_field_type().id().str(), &ctx );
        if( ctx.early_return ) {
            return;
        }
        if( ctx.dam > 0 ) {
            z.apply_damage( cur.get_causer( map_self.world() ), z.get_random_body_part_of_type( bp_type::torso ),
                            ctx.dam, true );
            z.check_dead_state( &map_self );
        }
    }
}

std::tuple<maptile, maptile, maptile> ccb::domains::maps::get_wind_blockers( map &map_self,  const int &winddirection,
        const tripoint_bub_ms &pos )
{
    static const std::array<std::pair<int, std::tuple< point_rel_ms, point_rel_ms, point_rel_ms >>, 9>
    outputs = { {
            { 330, std::make_tuple( point_rel_ms::east, point_rel_ms::north_east, point_rel_ms::south_east ) },
            { 301, std::make_tuple( point_rel_ms::south_east, point_rel_ms::east, point_rel_ms::south ) },
            { 240, std::make_tuple( point_rel_ms::south, point_rel_ms::south_west, point_rel_ms::south_east ) },
            { 211, std::make_tuple( point_rel_ms::south_west, point_rel_ms::west, point_rel_ms::south ) },
            { 150, std::make_tuple( point_rel_ms::west, point_rel_ms::north_west, point_rel_ms::south_west ) },
            { 121, std::make_tuple( point_rel_ms::north_west, point_rel_ms::north, point_rel_ms::west ) },
            { 60, std::make_tuple( point_rel_ms::north, point_rel_ms::north_west, point_rel_ms::north_east ) },
            { 31, std::make_tuple( point_rel_ms::north_east, point_rel_ms::east, point_rel_ms::north ) },
            { 0, std::make_tuple( point_rel_ms::east, point_rel_ms::north_east, point_rel_ms::south_east ) }
        }
    };

    tripoint_bub_ms removepoint;
    tripoint_bub_ms removepoint2;
    tripoint_bub_ms removepoint3;
    for( const std::pair<int, std::tuple< point_rel_ms, point_rel_ms, point_rel_ms >> &val : outputs ) {
        if( winddirection >= val.first ) {
            removepoint = pos + std::get<0>( val.second );
            removepoint2 = pos + std::get<1>( val.second );
            removepoint3 = pos + std::get<2>( val.second );
            break;
        }
    }

    const maptile remove_tile = map_self.maptile_at( removepoint );
    const maptile remove_tile2 = map_self.maptile_at( removepoint2 );
    const maptile remove_tile3 = map_self.maptile_at( removepoint3 );
    return std::make_tuple( remove_tile, remove_tile2, remove_tile3 );
}

void map::emit_field( const tripoint_bub_ms &pos, const emit_id &src, float mul )
{
    if( !src.is_valid() ) {
        return;
    }

    ccb::sim::WorldRuntime *const wr = world();
    dialogue d( ( wr != nullptr && wr->primary_avatar() != nullptr ) ?
                talker::create( wr->u() ) : nullptr, nullptr );
    const field_type_id fallback_field = src->field( d );
    const cata::lua_platform::emission_profile fallback = {
        fallback_field.id().str(), src->intensity( d ), src->qty( d ), src->chance( d )
    };
    const cata::lua_platform::emission_profile profile =
        cata::lua_platform::invoke_emission_profile_handler(
            src.str(), pos, fallback ).value_or( fallback );
    const float chance = profile.chance * mul;
    if( ccb::sim::random::ratio( world(),  chance, 100 ) ) {
        const int qty = chance > 100.0f ?
                        roll_remainder( world(),  profile.quantity * chance / 100.0f ) :
                        profile.quantity;
        ccb::domains::maps::propagate_field( *this,  pos, field_type_id( profile.field ), qty, profile.intensity );
    }
}

void ccb::domains::maps::propagate_field( map &map_self,  const tripoint_bub_ms &center, const field_type_id &type, int amount,
                           int max_intensity )
{
    using gas_blast = std::pair<float, tripoint_bub_ms>;
    std::priority_queue<gas_blast, std::vector<gas_blast>, pair_greater_cmp_first> open;
    std::set<tripoint_bub_ms> closed;
    open.emplace( 0.0f, center );

    const bool not_gas = type.obj().phase != phase_id::GAS;

    while( amount > 0 && !open.empty() ) {
        if( closed.count( open.top().second ) ) {
            open.pop();
            continue;
        }

        // All points with equal gas intensity should propagate at the same time
        std::list<gas_blast> gas_front;
        gas_front.push_back( open.top() );
        const int cur_intensity = map_self.get_field_intensity( open.top().second, type );
        open.pop();
        while( !open.empty() && map_self.get_field_intensity( open.top().second, type ) == cur_intensity ) {
            if( closed.count( open.top().second ) == 0 ) {
                gas_front.push_back( open.top() );
            }

            open.pop();
        }

        int increment = std::max<int>( 1, amount / gas_front.size() );

        while( !gas_front.empty() ) {
            gas_blast gp = random_entry_removed( map_self.world(),  gas_front );
            closed.insert( gp.second );
            const int cur_intensity = map_self.get_field_intensity( gp.second, type );
            if( cur_intensity < max_intensity ) {
                const int bonus = std::min( max_intensity - cur_intensity, increment );
                ccb::domains::maps::mod_field_intensity( map_self,  gp.second, type, bonus );
                amount -= bonus;
            } else {
                amount--;
            }

            if( amount <= 0 ) {
                return;
            }

            static const std::array<int, 8> x_offset = { { -1, 1,  0, 0,  1, -1, -1, 1  } };
            static const std::array<int, 8> y_offset = { {  0, 0, -1, 1, -1,  1, -1, 1  } };
            for( size_t i = 0; i < 8; i++ ) {
                tripoint_bub_ms pt = gp.second + point( x_offset[i], y_offset[i] );
                if( closed.count( pt ) > 0 ) {
                    continue;
                }

                if( map_self.impassable( pt ) && ( not_gas || !map_self.has_flag( ter_furn_flag::TFLAG_PERMEABLE, pt ) ) ) {
                    closed.insert( pt );
                    continue;
                }

                open.emplace( static_cast<float>( rl_dist( center, pt ) ), pt );
            }
        }
    }
}

std::vector<FieldProcessorPtr> map_field_processing::processors_for_type( const field_type &ft )
{
    std::vector<FieldProcessorPtr> processors;

    const bool intensity_upgrade_chance = std::any_of( ft.intensity_levels.begin(),
                                          ft.intensity_levels.end(),
    []( const field_intensity_level & elem ) {
        return elem.intensity_upgrade_chance > 0;
    } );
    const bool extra_radiation = std::any_of( ft.intensity_levels.begin(), ft.intensity_levels.end(),
    []( const field_intensity_level & elem ) {
        return elem.extra_radiation_max > 0;
    } );

    const bool has_monster_spawn_chance = std::any_of( ft.intensity_levels.begin(),
                                          ft.intensity_levels.end(),
    []( const field_intensity_level & elem ) {
        return elem.monster_spawn_chance > 0 && elem.monster_spawn_count > 0;
    } );

    if( intensity_upgrade_chance ) {
        processors.push_back( &field_processor_upgrade_intensity );
    }
    if( ft.underwater_age_speedup != 0_turns ) {
        processors.push_back( &field_processor_underwater_dissipation );
    }
    if( ft.apply_slime_factor > 0 ) {
        processors.push_back( &field_processor_apply_slime );
    }
    if( ft.gas_can_spread() ) {
        processors.push_back( &field_processor_spread_gas );
    }
    // Apply radiation
    if( extra_radiation ) {
        processors.push_back( &field_processor_extra_radiation );
    }
    // Apply wandering fields from vents
    if( ft.wandering_field ) {
        processors.push_back( &field_processor_wandering_field );
    }
    if( has_monster_spawn_chance ) {
        processors.push_back( &field_processor_monster_spawn );
    }
    // legacy
    if( ft.legacy_make_rubble ) {
        processors.push_back( &field_processor_make_rubble );
    }

    // Per-type processors:
    if( ft.id == fd_acid ) {
        processors.push_back( &field_processor_fd_acid );
    }
    if( ft.id == fd_extinguisher ) {
        processors.push_back( &field_processor_fd_extinguisher );
    }
    if( ft.id == fd_fire ) {
        processors.push_back( &field_processor_fd_fire );
    }
    if( ft.id == fd_fungal_haze ) {
        processors.push_back( &field_processor_fd_fungal_haze );
    }
    if( ft.id == fd_fire_vent ) {
        processors.push_back( &field_processor_fd_fire_vent );
    }
    if( ft.id == fd_flame_burst ) {
        processors.push_back( &field_processor_fd_flame_burst );
    }
    if( ft.id == fd_electricity || ft.id == fd_electricity_unlit ) {
        processors.push_back( &field_processor_fd_electricity );
    }
    if( ft.id == fd_push_items ) {
        processors.push_back( &field_processor_fd_push_items );
    }
    if( ft.id == fd_shock_vent ) {
        processors.push_back( &field_processor_fd_shock_vent );
    }
    if( ft.id == fd_acid_vent ) {
        processors.push_back( &field_processor_fd_acid_vent );
    }
    if( ft.id == fd_incendiary ) {
        processors.push_back( &field_processor_fd_incendiary );
    }
    if( ft.id == fd_fungicidal_gas ) {
        processors.push_back( &field_processor_fd_fungicidal_gas );
    }
    if( ft.id == fd_last_known ) {
        processors.push_back( &field_processor_fd_last_known );
    }
    if( ft.has_fire ) {
        processors.push_back( &field_processor_fire_reactions );
    }

    return processors;
}

const field_type_str_id &ccb::domains::maps::get_applicable_electricity_field( const map &map_self,  const tripoint_bub_ms &p )
{
    return ccb::domains::maps::is_transparent( map_self,  p ) ? fd_electricity : fd_electricity_unlit;
}
