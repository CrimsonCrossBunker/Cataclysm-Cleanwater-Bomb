#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/map/emit.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/items/itype.h"
#include "domains/map/map_field.h"
#include "sim/world/world_runtime.h"
#include "sim/map/field_rule_registry.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/mapdata.h"
#include "domains/map/maptile_fwd.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_block.h"
#include "domains/creatures/scent_map.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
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

#include "domains/map/map_field_internal.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const damage_type_id damage_acid( "acid" );
static const efftype_id effect_corroding( "corroding" );

using namespace map_field_processing;

void ccb::domains::maps::create_burnproducts( map &map_self,  const tripoint_bub_ms &p,
        const item &fuel,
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
int ccb::domains::maps::burn_body_part( map &/*map_self*/, Character &you, field_entry &cur,
                                        const bodypart_id &bp, const int scale )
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

void ccb::domains::maps::process_fields( map &map_self,  scent_map &scents,
        const map_simulation_regions *regions )
{
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();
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
std::pair<tripoint_bub_ms, maptile> ccb::domains::maps::maptile_has_bounds( map &map_self,
        const tripoint_bub_ms &p,
        const bool bounds_checked )
{
    if( bounds_checked ) {
        // We know that the point is in bounds
        return { p, ccb::domains::maps::maptile_at_internal( map_self,  p ) };
    }

    return { p, map_self.maptile_at( p ) };
}

std::array<std::pair<tripoint_bub_ms, maptile>, 8> ccb::domains::maps::get_neighbors( map &map_self,
        const tripoint_bub_ms &p )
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

bool ccb::domains::maps::gas_can_spread_to( map &/*map_self*/, field_entry &cur,
        const maptile &dst )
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

void ccb::domains::maps::gas_spread_to( map &map_self,  field_entry &cur, maptile &dst,
                                        const tripoint_bub_ms &p )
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

void ccb::domains::maps::spread_gas( map &map_self,  field_entry &cur, const tripoint_bub_ms &p,
                                     int percent_spread,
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
    if( p.z() > map_self.min_z() ) {
        const tripoint_bub_ms down = p + tripoint_rel_ms::below;
        maptile down_tile = ccb::domains::maps::maptile_at_internal( map_self,  down );
        if( ccb::domains::maps::gas_can_spread_to( map_self,  cur, down_tile ) &&
            ccb::domains::maps::valid_move( map_self,  p, down, true, true ) ) {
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
    } else if( p.z() < map_self.max_z() ) {
        const tripoint_bub_ms up = p + tripoint_rel_ms::above;
        const submap *const up_sm = map_self.unsafe_get_submap_at( up );
        if( up_sm != nullptr && up_sm->is_deferred_mapgen() ) {
            // Deferred non-uniform upper floors use t_open_air as a proxy, not a real hole.
            // Do not let passive gas chain-materialize unopened building stories far from the player.
            const bool real_opening_up = map_self.has_flag( ter_furn_flag::TFLAG_GOES_UP, p );
            const bool near_player = map_self.world() != nullptr &&
                                     map_self.world()->primary_character() != nullptr &&
                                     rl_dist( p.xy(), map_self.world()->primary_character()->pos_bub( map_self ).xy() ) <= 12;
            if( !real_opening_up && !near_player ) {
                return;
            }
        }
        maptile up_tile = ccb::domains::maps::maptile_at_internal( map_self,  up );
        if( ccb::domains::maps::gas_can_spread_to( map_self,  cur, up_tile ) &&
            ccb::domains::maps::valid_move( map_self,  p, up, true, true ) ) {
            ccb::domains::maps::gas_spread_to( map_self,  cur, up_tile, up );
        }
    }
}

void ccb::domains::maps::furniture_terrain_emit_fields( map &map_self,
        const map_simulation_regions *regions )
{
    if( !calendar::once_every( map_self.world(), 10_seconds ) ) {
        return;
    }
    const auto emit_at = [&]( const std::vector<tripoint_bub_ms> &indexed, const auto & emissions ) {
        // An emission's Lua handler may mutate the map and its index.
        const auto positions = indexed;
        for( const tripoint_bub_ms &p : positions ) {
            const tripoint_abs_sm submap_position = project_to<coords::sm>( map_self.get_abs( p ) );
            if( !map_self.has_loaded_submap( p ) || ( regions &&
                    !regions->owns( map_self, submap_position ) ) ) {
                continue;
            }
            for( const emit_id &source : emissions( p ) ) {
                map_self.emit_field( p, source );
            }
        }
    };
    emit_at( ccb::domains::maps::get_furn_field_locations( map_self ), [&](
    const tripoint_bub_ms & p ) -> const auto & {
        return map_self.furn( p )->emissions;
    } );
    emit_at( ccb::domains::maps::get_ter_field_locations( map_self ), [&](
    const tripoint_bub_ms & p ) -> const auto & {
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

void ccb::domains::maps::maybe_apply_field_effect( const map &map_self,
        const std::vector<field_effect> &vfe, Creature &critter )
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
            ccb::domains::maps::maybe_apply_field_effect( map_self,
                    cur_field_entry.get_intensity_level().field_effects, critter );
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
            z.apply_damage( cur.get_causer( map_self.world() ),
                            z.get_random_body_part_of_type( bp_type::torso ),
                            ctx.dam, true );
            z.check_dead_state( &map_self );
        }
    }
}

std::tuple<maptile, maptile, maptile> ccb::domains::maps::get_wind_blockers( map &map_self,
        const int &winddirection,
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
    const ccb::sim::scripting::EmissionProfile fallback = {
        fallback_field.id().str(), src->intensity( d ), src->qty( d ), src->chance( d )
    };
    const ccb::sim::scripting::EmissionProfile profile =
        ccb::sim::scripting::domain_script_port( wr ).invoke_emission_profile_handler(
            src.str(), ccb::sim::scripting::to_domain_point3( pos ), fallback ).value_or( fallback );
    const float chance = profile.chance * mul;
    if( ccb::sim::random::ratio( world(),  chance, 100 ) ) {
        const int qty = chance > 100.0f ?
                        roll_remainder( world(),  profile.quantity * chance / 100.0f ) :
                        profile.quantity;
        ccb::domains::maps::propagate_field( *this,  pos, field_type_id( profile.field ), qty,
                                             profile.intensity );
    }
}

void ccb::domains::maps::propagate_field( map &map_self,  const tripoint_bub_ms &center,
        const field_type_id &type, int amount,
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

                if( map_self.impassable( pt ) && ( not_gas ||
                                                   !map_self.has_flag( ter_furn_flag::TFLAG_PERMEABLE, pt ) ) ) {
                    closed.insert( pt );
                    continue;
                }

                open.emplace( static_cast<float>( rl_dist( center, pt ) ), pt );
            }
        }
    }
}

const field_type_str_id &ccb::domains::maps::get_applicable_electricity_field( const map &map_self,
        const tripoint_bub_ms &p )
{
    return ccb::domains::maps::is_transparent( map_self,  p ) ? fd_electricity : fd_electricity_unlit;
}
