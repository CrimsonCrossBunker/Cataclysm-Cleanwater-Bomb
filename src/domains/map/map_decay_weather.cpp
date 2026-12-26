#include "map_internal.h"
#include "domains/creatures/monster.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"

#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_tree_birch( "t_tree_birch" );
static const ter_str_id ter_t_tree_birch_harvested( "t_tree_birch_harvested" );
static const ter_str_id ter_t_tree_dead( "t_tree_dead" );
static const ter_str_id ter_t_tree_deadpine( "t_tree_deadpine" );
static const ter_str_id ter_t_tree_hickory( "t_tree_hickory" );
static const ter_str_id ter_t_tree_hickory_dead( "t_tree_hickory_dead" );
static const ter_str_id ter_t_tree_hickory_harvested( "t_tree_hickory_harvested" );
static const ter_str_id ter_t_tree_pine( "t_tree_pine" );
static const ter_str_id ter_t_tree_willow( "t_tree_willow" );
static const ter_str_id ter_t_tree_willow_harvested( "t_tree_willow_harvested" );
static const ter_str_id ter_t_tree_young( "t_tree_young" );


void ccb::domains::maps::handle_decayed_corpse( map &map_self,  const item &it,
        const tripoint_abs_ms &pnt )
{
    if( !it.is_corpse() ) {
        debugmsg( "Tried to decay a non-corpse item %s. Aborted", it.tname() );
        return;
    }
    const mtype *dead_monster = ccb::domains::items::get_corpse_mon( it );
    if( !dead_monster ) {
        debugmsg( "Corpse at abs_ms %s has no associated monster?!", pnt.to_string() );
        return;
    }

    //FIXME: Get this working using is_null(). harvest_list and harvest_id resolving is bizarre
    if( dead_monster->decay.is_empty() ) {
        return;
    }
    int decayed_weight_grams = to_gram( dead_monster->weight ); // corpse might have stuff in it!
    decayed_weight_grams += std::round( decayed_weight_grams * rng_float( map_self.world(),  -0.1,
                                        0.1 ) );
    bool notify_player = false;
    if( calendar::once_every( map_self.world(), 30_minutes ) ) {
        //one corpse max in 30 minutes will notify if seen, for *all* the items it left
        notify_player = true;
    }

    bool anything_left = false;
    for( const harvest_entry &entry : *dead_monster->decay ) {
        item harvest = item( itype_id( entry.drop ) );
        const float random_decay_modifier = rng_float( map_self.world(),  0.0f,
                                            static_cast<float>( MAX_SKILL ) );
        const float min_num = entry.scale_num.first * random_decay_modifier + entry.base_num.first;
        const float max_num = entry.scale_num.second * random_decay_modifier + entry.base_num.second;
        int roll = 0;
        if( entry.mass_ratio != 0.00f ) {
            roll = static_cast<int>( std::round( entry.mass_ratio * decayed_weight_grams ) );
            roll = std::ceil( static_cast<double>( roll ) / to_gram( harvest.type->weight ) );
        } else {
            roll = std::min<int>( entry.max, std::round( rng_float( map_self.world(),  min_num, max_num ) ) );
        }
        anything_left = roll > 0;
        for( int i = 0; i < roll; i++ ) {
            if( ccb::domains::items::has_temperature( harvest ) &&
                map_self.world() != nullptr && map_self.world()->weather() != nullptr ) {
                ccb::domains::items::set_item_temperature(
                    harvest, map_self.world()->weather()->get_area_temperature( project_to<coords::omt>( pnt ) ) );
            }
            map_self.add_item_or_charges( map_self.get_bub( pnt ), harvest, false );
            if( anything_left && notify_player ) {
                add_msg_if_player_sees( map_self.world(), map_self.get_bub( pnt ),
                                        _( "You notice a %1$s has rotted away, leaving a %2$s." ),
                                        it.tname(), harvest.tname() );
            }
        }
    }
}


void ccb::domains::maps::rotten_item_spawn( map &map_self,  const item &item,
        const tripoint_bub_ms &pnt )
{
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() :
                                        nullptr;
    if( creatures != nullptr && creatures->creature_at( pnt ) != nullptr ) {
        return;
    }
    const auto &comest = item.get_comestible();
    mongroup_id mgroup = comest->rot_spawn.rot_spawn_group;
    mtype_id monster = comest->rot_spawn.rot_spawn_monster;
    if( mgroup.is_null() && monster.is_null() ) {
        return;
    }

    if( ccb::sim::random::range( map_self.world(),  0, 100 ) < comest->rot_spawn.rot_spawn_chance ) {
        ccb::sim::scripting::IDomainScriptPort &script_port =
            ccb::sim::scripting::domain_script_port( map_self.world() );
        const bool has_egg_hook = script_port.has_native_hook( "on_egg_hatch" ) &&
                                  map_self.world() != nullptr &&
                                  map_self.world()->sim_ops() != nullptr;
        std::vector<const Creature *> offspring;
        const auto spawn_immediate = [&]( const mtype_id & id, const int count ) {
            const ccb::protocol::world_coord origin{ pnt.x(), pnt.y(), pnt.z() };
            for( int i = 0; i < count; ++i ) {
                auto *placed = map_self.world()->sim_ops()->place_critter_around(
                                   id.str(), origin, 3 );
                if( placed != nullptr ) {
                    offspring.push_back( placed );
                } else {
                    map_self.add_spawn( id, 1, tripoint_bub_ms( pnt ) );
                }
            }
        };
        if( !mgroup.is_null() ) {
            std::vector<MonsterGroupResult> spawn_details = MonsterGroupManager::GetResultFromGroup( mgroup,
                    nullptr, nullptr, false, nullptr, false, map_self.world() );
            for( const MonsterGroupResult &mgr : spawn_details ) {
                if( has_egg_hook ) {
                    spawn_immediate( mgr.id, std::max( 1, mgr.pack_size ) );
                } else {
                    map_self.add_spawn( mgr, tripoint_bub_ms( pnt ) );
                }
            }
        }
        if( !monster.is_null() ) {
            const int count = ccb::sim::random::range( map_self.world(),
                              comest->rot_spawn.rot_spawn_monster_amount.first,
                              comest->rot_spawn.rot_spawn_monster_amount.second );
            if( has_egg_hook ) {
                spawn_immediate( monster, count );
            } else {
                map_self.add_spawn( monster, count, tripoint_bub_ms( pnt ) );
            }
        }
        if( has_egg_hook && !offspring.empty() ) {
            script_port.dispatch_egg_hatch(
                item, offspring,
                ccb::sim::scripting::to_domain_point3( map_self.get_abs( pnt ) ) );
        }
        const viewer *const player_view = map_self.world() != nullptr ? map_self.world()->player_view() :
                                          nullptr;
        if( player_view != nullptr && player_view->sees( map_self, pnt ) ) {
            if( item.is_seed() ) {
                ccb::sim::messages::push( map_self.world(),  m_warning,
                                          _( "Something has crawled out of the %s plants!" ), ccb::domains::items::get_plant_name( item ) );
            } else {
                ccb::sim::messages::push( map_self.world(),  m_warning, _( "Something has crawled out of the %s!" ),
                                          item.tname() );
            }
        }
    }
}


void ccb::domains::maps::fill_funnels( map &map_self,  const tripoint_bub_ms &p,
                                       const time_point &since )
{
    const trap &tr = map_self.tr_at( p );
    if( !tr.is_funnel() ) {
        return;
    }
    // Note: the inside/outside cache might not be correct at this time
    if( map_self.has_flag_ter_or_furn( ter_furn_flag::TFLAG_INDOORS, p ) ) {
        return;
    }
    map_stack items = map_self.i_at( p );
    units::volume maxvolume = 0_ml;
    auto biggest_container = items.end();
    for( auto candidate = items.begin(); candidate != items.end(); ++candidate ) {
        if( ccb::domains::items::is_funnel_container( *( candidate ),  maxvolume ) ) {
            biggest_container = candidate;
        }
    }
    if( biggest_container != items.end() &&
        map_self.world() != nullptr && map_self.world()->weather() != nullptr ) {
        retroactively_fill_from_funnel( *map_self.world()->weather(),
                                        *biggest_container, tr, since, calendar::now( map_self.world() ), map_self.get_abs( p ) );
    }
}


void ccb::domains::maps::rad_scorch( map &map_self,  const tripoint_bub_ms &p,
                                     const time_duration &time_since_last_actualize )
{
    const int rads = ccb::domains::maps::get_radiation( map_self,  p );
    if( rads == 0 ) {
        return;
    }

    // TODO: More interesting rad scorch chance - base on season length?
    if( !ccb::sim::random::ratio( map_self.world(),  1.0 * rads * rads * time_since_last_actualize,
                                  91_days ) ) {
        return;
    }

    // First destroy the farmable plants (those are furniture)
    // TODO: Rad-resistant mutant plants (that produce radioactive fruit)
    const furn_t &fid = map_self.furn( p ).obj();
    if( fid.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        map_self.i_clear( p );
        map_self.furn_set( p, furn_str_id::NULL_ID() );
    }

    const ter_id &tid = map_self.ter( p );
    // TODO: De-hardcode this
    static const std::map<ter_id, ter_str_id> dies_into {{
            {ter_t_grass, ter_t_dirt},
            {ter_t_tree_young, ter_t_dirt},
            {ter_t_tree_pine, ter_t_tree_deadpine},
            {ter_t_tree_birch, ter_t_tree_birch_harvested},
            {ter_t_tree_willow, ter_t_tree_willow_harvested},
            {ter_t_tree_hickory, ter_t_tree_hickory_dead},
            {ter_t_tree_hickory_harvested, ter_t_tree_hickory_dead},
        }};

    const auto iter = dies_into.find( north_america::canonical_soil( tid ) );
    if( iter != dies_into.end() ) {
        map_self.ter_set( p, north_america::preserve_soil( tid, iter->second.id() ) );
        return;
    }

    const ter_t &tr = tid.obj();
    if( tr.has_flag( ter_furn_flag::TFLAG_SHRUB ) ) {
        map_self.ter_set( p, ter_t_dirt );
    } else if( tr.has_flag( ter_furn_flag::TFLAG_TREE ) ) {
        map_self.ter_set( p, ter_t_tree_dead );
    }
}


void ccb::domains::maps::decay_cosmetic_fields( map &map_self,  const tripoint_bub_ms &p,
        const time_duration &time_since_last_actualize )
{
    for( auto &pr : map_self.field_at( p ) ) {
        field_entry &fd = pr.second;
        const time_duration hl = fd.get_field_type().obj().half_life;
        if( !fd.get_field_type()->accelerated_decay || hl <= 0_turns ) {
            continue;
        }

        const time_duration added_age = 2 * time_since_last_actualize / ccb::sim::random::range(
                                            map_self.world(),  2, 4 );
        fd.mod_field_age( added_age );
        const int intensity_drop = fd.get_field_age() / hl;
        if( intensity_drop > 0 ) {
            fd.set_field_intensity( fd.get_field_intensity() - intensity_drop );
            fd.mod_field_age( -hl * intensity_drop );
        }
    }
}
