#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_session_state.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_item_handling.h"
#include "activity_type.h"
#include "auto_pickup.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "butchery.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "computer.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "enums.h"
#include "faction.h"
#include "fault.h"
#include "field.h"
#include "field_type.h"
#include "flexbuffer_json-inl.h"
#include "flood_fill.h"
#include "gates.h"
#include "iexamine.h"
#include "inventory.h"
#include "item_activation.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_search.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "messages.h"
#include "mission.h"
#include "monexamine.h"
#include "monster.h"
#include "monstergenerator.h"
#include "sim/world/world_session_hooks.h"
#include "mtype.h"
#include "npc_lifetime.h"
#include "npctrade.h"
#include "omdata.h"
#include "options.h"
#include "domains/systems/output_text.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "profession.h"
#include "recipe.h"
#include "rng.h"
#include "safe_reference.h"
#include "safemode_ui.h"
#include "scent_map.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "veh_appliance.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "visitable.h"
#include "vpart_position.h"
#include "walking.h"
#include "weakpoint.h"
#include "weather.h"
#include "zzip.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/game/sim_world.h"

static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_adrenaline_mycus( "adrenaline_mycus" );
static const species_id species_PLANT( "PLANT" );
static const trait_id trait_M_DEFENDER( "M_DEFENDER" );

static constexpr int DANGEROUS_PROXIMITY = 5;
namespace ccb::domains::game
{

void catch_a_monster( ccb::sim::WorldRuntime &wr, monster *fish, const tripoint_bub_ms &pos,
                      Character *p, const time_duration &catch_duration ) // catching function
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    //spawn the corpse, rotten by a part of the duration
    here.add_item_or_charges( pos, item::make_corpse( fish->type->id,
                              calendar::now( wr ) + ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),
                                      0_turns,
                                      catch_duration ) ) );
    if( sw.u.sees( here, pos ) ) {
        sw.u.add_msg_if_player( m_good, _( "You caught a %s." ), fish->type->nname() );
    }
    //quietly kill the caught
    fish->no_corpse_quiet = true;
    fish->die( &here, p );
}
Creature *is_hostile_nearby( ccb::sim::WorldRuntime &wr )
{
    int distance = ( options_manager::get_option<int>( wr.options(),
        "SAFEMODEPROXIMITY" ) <= 0 ) ? MAX_VIEW_DISTANCE :
                   options_manager::get_option<int>( wr.options(), "SAFEMODEPROXIMITY" );
    return is_hostile_within( wr, distance );
}

Creature *is_hostile_very_close( ccb::sim::WorldRuntime &wr, bool dangerous )
{
    return is_hostile_within( wr, DANGEROUS_PROXIMITY, dangerous );
}

Creature *is_hostile_within( ccb::sim::WorldRuntime &wr, int distance, bool dangerous )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    for( Creature *&critter : ccb::domains::character::get_visible_creatures( sw.u,  distance ) ) {
        if( sw.u.attitude_to( *critter ) == Creature::Attitude::HOSTILE ) {
            if( dangerous ) {
                if( critter->is_ranged_attacker() ) {
                    return critter;
                }

                const pathfinding_settings pf_settings = pathfinding_settings{ {{{ damage_bash, 8}}}, distance, distance * 2, 4, true, true, false, true, false, false };
                const pathfinding_target pf_t = pathfinding_target::point( critter->pos_bub() );
                if( !ccb::domains::maps::route( wr.current_map(), sw.u.pos_bub(), pf_t,
                                                pf_settings ).empty() ) {
                    return critter;
                }
                continue;
            }
            return critter;
        }
    }

    return nullptr;
}

field_entry *is_in_dangerous_field( ccb::sim::WorldRuntime &wr )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    for( std::pair<const field_type_id, field_entry> &field : here.field_at(
             sw.u.pos_bub() ) ) {
        if( field.first.obj().has_acid &&
            !options_manager::get_option<bool>( wr.options(), "ACID_DANGER_WARNING" ) ) {
            continue;
        }
        if( sw.u.is_dangerous_field( field.second ) ) {
            if( sw.u.body_state().in_vehicle ) {
                bool not_safe = false;
                for( const field_effect &fe : field.second.field_effects() ) {
                    not_safe |= !fe.immune_inside_vehicle;
                }
                if( !not_safe ) {
                    continue;
                }
            }
            return &field.second;
        }
    }

    return nullptr;
}

std::unordered_set<tripoint_abs_ms> get_fishable_locations_abs( ccb::sim::WorldRuntime &wr,
        int distance, const tripoint_bub_ms &fish_pos )
{
    const std::unordered_set<tripoint_bub_ms> temp = get_fishable_locations_bub( wr, distance,
        fish_pos );
    std::unordered_set<tripoint_abs_ms> result;
    map &here = wr.current_map();
    for( const tripoint_bub_ms pos : temp ) {
        result.insert( here.get_abs( pos ) );
    }

    return result;
}
std::unordered_set<tripoint_bub_ms> get_fishable_locations_bub( ccb::sim::WorldRuntime &wr,
        int distance, const tripoint_bub_ms &fish_pos )
{
    map &here = wr.current_map();

    // We're going to get the contiguous fishable terrain starting at
    // the provided fishing location (e.g. where a line was cast or a fish
    // trap was set), and then check whether or not fishable monsters are
    // actually in those locations. This will help us ensure that we're
    // getting our fish from the location that we're ACTUALLY fishing,
    // rather than just somewhere in the vicinity.

    std::unordered_set<tripoint_bub_ms> visited;

    const tripoint_bub_ms fishing_boundary_min( fish_pos + point( -distance, -distance ) );
    const tripoint_bub_ms fishing_boundary_max( fish_pos + point( distance, distance ) );

    const inclusive_cuboid<tripoint_bub_ms> fishing_boundaries(
        fishing_boundary_min, fishing_boundary_max );

    // Starting at the provided location, get our fishable terrain
    // and populate a set with those locations which we'll then use
    // to determine if any fishable monsters are in those locations.
    return ff::point_flood_fill_4_connected<std::unordered_set>( fish_pos, visited, [&here,
    &fishing_boundaries]( const tripoint_bub_ms & p ) {
        return fishing_boundaries.contains( p ) && here.inbounds( p ) &&
               here.has_flag( ter_furn_flag::TFLAG_FISHABLE, p );
    } );
}

std::vector<monster *> get_fishable_monsters( ccb::sim::WorldRuntime &wr,
        std::unordered_set<tripoint_abs_ms> &fishable_locations )
{
    const map &here = wr.current_map();
    std::unordered_set<tripoint_bub_ms> temp;

    for( const tripoint_abs_ms pos : fishable_locations ) {
        temp.insert( here.get_bub( pos ) );
    }

    return get_fishable_monsters( wr, temp );
}

std::vector<monster *> get_fishable_monsters( ccb::sim::WorldRuntime &wr,
        std::unordered_set<tripoint_bub_ms> &fishable_locations )
{
    std::vector<monster *> unique_fish;
    for( monster &critter : all_monsters( wr ) ) {
        // If it is fishable...
        if( critter.has_flag( mon_flag_FISHABLE ) ) {
            const tripoint_bub_ms critter_pos = critter.pos_bub();
            // ...and it is in a fishable location.
            if( fishable_locations.find( critter_pos ) != fishable_locations.end() ) {
                unique_fish.push_back( &critter );
            }
        }
    }

    return unique_fish;
}

} // namespace ccb::domains::game

namespace
{

int mon_info_direction_index( const tripoint_bub_ms &view, const tripoint_bub_ms &c_pos )
{
    const direction dir_to_mon = direction_from( view.raw().xy(), c_pos.xy().raw() );
    if( ccb::sim::session::is_relative_pos_in_terrain_window(
            c_pos.x() - view.x(), c_pos.y() - view.y() ) ) {
        return 8;
    }
    // for compatibility with old code, see diagram below, it explains the values for index,
    // also might need revisiting one z-levels are in.
    switch( dir_to_mon ) {
        case direction::ABOVENORTHWEST:
        case direction::NORTHWEST:
        case direction::BELOWNORTHWEST:
            return 7;
        case direction::ABOVENORTH:
        case direction::NORTH:
        case direction::BELOWNORTH:
            return 0;
        case direction::ABOVENORTHEAST:
        case direction::NORTHEAST:
        case direction::BELOWNORTHEAST:
            return 1;
        case direction::ABOVEWEST:
        case direction::WEST:
        case direction::BELOWWEST:
            return 6;
        case direction::ABOVECENTER:
        case direction::CENTER:
        case direction::BELOWCENTER:
            return 8;
        case direction::ABOVEEAST:
        case direction::EAST:
        case direction::BELOWEAST:
            return 2;
        case direction::ABOVESOUTHWEST:
        case direction::SOUTHWEST:
        case direction::BELOWSOUTHWEST:
            return 5;
        case direction::ABOVESOUTH:
        case direction::SOUTH:
        case direction::BELOWSOUTH:
            return 4;
        case direction::ABOVESOUTHEAST:
        case direction::SOUTHEAST:
        case direction::BELOWSOUTHEAST:
            return 3;
        case direction::last:
            cata_fatal( "invalid direction" );
    }
    return 8;
}

void process_visible_creature_info( ccb::sim::WorldRuntime &wr, const map &here,
                                    const tripoint_bub_ms &pos,
                                    Creature *c, int index, int iProxyDist,
                                    const time_duration &sm_ignored_turns,
                                    monster_visible_info &mon_visible, int &newseen )
{
    ccb::sim::SimWorld &world = ccb::internal::game_split::sim_world_ref( wr );
    monster *m = dynamic_cast<monster *>( c );
    npc *p = dynamic_cast<npc *>( c );
    bool need_processing = false;
    const bool safemode_empty = get_safemode().empty();

    if( m != nullptr ) {
        //Safemode monster check
        monster &critter = *m;

        const monster_attitude matt = critter.attitude( &world.u );
        const int mon_dist = rl_dist( pos, critter.pos_bub( here ) );
        if( !safemode_empty ) {
            need_processing = get_safemode().check_monster(
                                  critter.name(),
                                  critter.attitude_to( world.u ),
                                  mon_dist,
                                  world.u.body_state().controlling_vehicle ) == rule_state::BLACKLISTED;
        } else {
            need_processing = MATT_ATTACK == matt || ( MATT_FOLLOW == matt &&
                              critter.get_dest() == world.u.pos_abs() );
        }
        if( need_processing ) {
            if( index < 8 && critter.sees( here, world.u ) ) {
                mon_visible.dangerous[index] = true;
            }

            if( !safemode_empty || mon_dist <= iProxyDist ) {
                bool passmon = false;
                mon_visible.has_dangerous_creature_in_proximity = true;
                if( critter.ignoring > 0 ) {
                    if( world.safe_mode != SAFE_MODE_ON ) {
                        critter.ignoring = 0;
                    } else if( ( sm_ignored_turns == time_duration() ||
                                 ( critter.lastseen_turn &&
                                   *critter.lastseen_turn > calendar::now( here.world() ) - sm_ignored_turns ) ) &&
                               ( mon_dist > critter.ignoring / 2 || mon_dist < 6 ) ) {
                        passmon = true;
                    }
                    critter.lastseen_turn = calendar::now( here.world() );
                }

                if( !passmon ) {
                    newseen++;
                    mon_visible.new_seen_mon.push_back( ccb::domains::game::shared_from( wr, critter ) );
                }
            }
        }

        std::vector<std::pair<const mtype *, int>> &vec = mon_visible.unique_mons[index];
        const auto mon_it = std::find_if( vec.begin(), vec.end(),
        [&]( const std::pair<const mtype *, int> &elem ) {
            return elem.first == critter.type;
        } );
        if( mon_it == vec.end() ) {
            vec.emplace_back( critter.type, 1 );
        } else {
            mon_it->second++;
        }
    } else if( p != nullptr ) {
        //Safe mode NPC check
        const int npc_dist = rl_dist( world.u.pos_abs(), p->pos_abs() );
        if( !safemode_empty ) {
            need_processing = get_safemode().check_monster(
                                  get_safemode().npc_type_name(),
                                  p->attitude_to( world.u ),
                                  npc_dist,
                                  world.u.body_state().controlling_vehicle ) == rule_state::BLACKLISTED;
        }
        if( !need_processing ) {
            need_processing = npc_dist <= iProxyDist &&
                              p->get_attitude() == NPCATT_KILL;
        }
        if( need_processing ) {
            mon_visible.has_dangerous_creature_in_proximity = true;
            newseen++;
        }
        mon_visible.unique_types[index].push_back( p->get_safe_reference() );
    }
}

void apply_mon_info_safemode_alerts( ccb::sim::WorldRuntime &wr,
                                     monster_visible_info &mon_visible, int newseen,
                                     time_point previous_turn )
{
    ccb::sim::SimWorld &world = ccb::internal::game_split::sim_world_ref( wr );
    if( wr.distractions().distraction_hostile_spotted && newseen > world.mostseen ) {
        if( newseen - world.mostseen == 1 ) {
            if( !mon_visible.new_seen_mon.empty() ) {
                monster &critter = *mon_visible.new_seen_mon.back();
                ccb::domains::game::cancel_activity_or_ignore_query(
                    wr, distraction_type::hostile_spotted_far,
                    string_format( _( "%s spotted!" ), critter.name() ) );
                if( world.u.has_trait( trait_M_DEFENDER ) && critter.type->in_species( species_PLANT ) ) {
                    ccb::sim::messages::push( critter.world(),  m_warning,
                                              _( "We have detected a %s - an enemy of the Mycus!" ), critter.name() );
                    if( !world.u.has_effect( effect_adrenaline_mycus ) ) {
                        world.u.add_effect( effect_adrenaline_mycus, 30_minutes );
                    } else if( world.u.get_effect_int( effect_adrenaline_mycus ) == 1 ) {
                        // Triffids present.  We ain't got TIME to adrenaline comedown!
                        world.u.add_effect( effect_adrenaline_mycus, 15_minutes );
                        world.u.mod_pain( 3 ); // Does take it out of you, though
                        ccb::sim::messages::push( critter.world(),  m_info, _( "Our fibers strain with renewed wrath!" ) );
                    }
                }
            } else {
                //Hostile NPC
                ccb::domains::game::cancel_activity_or_ignore_query(
                    wr, distraction_type::hostile_spotted_far,
                    _( "Hostile survivor spotted!" ) );
            }
        } else {
            ccb::domains::game::cancel_activity_or_ignore_query(
                wr, distraction_type::hostile_spotted_far,
                _( "Monsters spotted!" ) );
        }
        world.turnssincelastmon = 0_turns;
        if( world.safe_mode == SAFE_MODE_ON ) {
            ccb::domains::game::set_safe_mode( wr, SAFE_MODE_STOP );
        }
    } else if( calendar::now( wr ) > previous_turn &&
               options_manager::get_option<bool>( wr.options(), "AUTOSAFEMODE" ) &&
               newseen == 0 ) { // Auto safe mode, but only if it's a new turn
        world.turnssincelastmon += calendar::now( wr ) - previous_turn;
        time_duration auto_safe_mode =
            time_duration::from_turns( options_manager::get_option<int>( wr.options(),
                "AUTOSAFEMODETURNS" ) );
        if( world.turnssincelastmon >= auto_safe_mode && world.safe_mode == SAFE_MODE_OFF ) {
            ccb::domains::game::set_safe_mode( wr, SAFE_MODE_ON );
            ccb::sim::messages::push( &wr,  m_info, _( "Safe mode ON!" ) );
        }
    }

    if( newseen == 0 && world.safe_mode == SAFE_MODE_STOP ) {
        ccb::domains::game::set_safe_mode( wr, SAFE_MODE_ON );
    }
}

} // namespace

namespace ccb::domains::game
{

void mon_info_update( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const map &here = wr.current_map();
    const tripoint_bub_ms pos = sw.u.pos_bub( here );

    int newseen = 0;
    const int safe_proxy_dist = options_manager::get_option<int>( wr.options(),
        "SAFEMODEPROXIMITY" );
    const int iProxyDist = ( safe_proxy_dist <= 0 ) ? MAX_VIEW_DISTANCE :
                           safe_proxy_dist;

    monster_visible_info &mon_visible = ccb::domains::character::get_mon_visible( sw.u );
    mon_visible.has_dangerous_creature_in_proximity = false;

    // 7 0 1    unique_types uses these indices;
    // 6 8 2    0-7 are provide by direction_from()
    // 5 4 3    8 is used for local monsters (for when we explain them below)
    for( auto &t : mon_visible.unique_types ) {
        t.clear();
    }
    for( auto &m : mon_visible.unique_mons ) {
        m.clear();
    }
    std::fill( mon_visible.dangerous.begin(), mon_visible.dangerous.end(), false );

    const tripoint_bub_ms view = pos + sw.u.mind().view_offset;
    mon_visible.new_seen_mon.clear();

    const std::int64_t prev_turns = wr.transient_state().mon_info_previous_turn;
    const time_point previous_turn = prev_turns < 0
                                     ? calendar::turn_zero
                                     : calendar::turn_zero + time_duration::from_turns( prev_turns );
    const time_duration sm_ignored_turns =
        time_duration::from_turns( options_manager::get_option<int>( wr.options(),
            "SAFEMODEIGNORETURNS" ) );

    for( Creature *c : ccb::domains::character::get_visible_creatures( sw.u, MAPSIZE_X ) ) {
        const int index = mon_info_direction_index( view, c->pos_bub( here ) );
        process_visible_creature_info( wr, here, pos, c, index, iProxyDist,
                                       sm_ignored_turns, mon_visible, newseen );
    }

    apply_mon_info_safemode_alerts( wr, mon_visible, newseen, previous_turn );

    if( wr.mp_hooks() != nullptr ) {
        wr.mp_hooks()->mp_log_safemode_check(
            wr, newseen, sw.mostseen,
            static_cast<int>( sw.safe_mode ) );
    }

    wr.transient_state().mon_info_previous_turn = to_turns<std::int64_t>( calendar::now( wr ) - calendar::turn_zero );
    sw.mostseen = newseen;
}

void cleanup_dead( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    // Dead monsters need to stay in the tracker until everything else that needs to die does so
    // This is because dying monsters can still interact with other dying monsters (@ref Creature::killer)
    bool monster_is_dead = sw.critter_tracker->kill_marked_for_death();

    bool npc_is_dead = false;
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool has_regions = hooks != nullptr && hooks->has_regions( wr );
    // can't use all_npcs as that does not include dead ones
    for( const auto &n : sw.critter_tracker->active_npc ) {
        if( n->is_dead() ) {
            if( has_regions ) {
                const tripoint_abs_sm sm_pos = n->pos_abs_sm();
                map &owner = hooks->map_for_sm(
                    wr, sw.m,
                    ccb::protocol::world_coord{ sm_pos.x(), sm_pos.y(), sm_pos.z() } );
                const swap_map context( owner );
                n->die( &owner, nullptr );
            } else {
                n->die( &here, nullptr );
            }
            npc_is_dead = true;
        }
    }

    if( monster_is_dead ) {
        // From here on, pointers to creatures get invalidated as dead creatures get removed.
        sw.critter_tracker->remove_dead();
    }

    if( npc_is_dead ) {
        for( auto it = sw.critter_tracker->active_npc.begin(); it != sw.critter_tracker->active_npc.end(); ) {
            if( ( *it )->is_dead() ) {
                ccb::domains::character::get_mon_visible( sw.u ).remove_npc( ( *it ).get() );
                remove_npc_follower( wr, ( *it )->getID() );
                wr.overmaps()->remove_npc( ( *it )->getID() );
                it = sw.critter_tracker->active_npc.erase( it );
            } else {
                ++it;
            }
        }
    }

    sw.critter_died = false;
}

} // namespace ccb::domains::game
