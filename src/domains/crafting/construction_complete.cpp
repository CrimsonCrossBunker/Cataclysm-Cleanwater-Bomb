#include "domains/crafting/construction.h"

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/build_reqs.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction_category.h"
#include "domains/crafting/construction_group.h"
#include "domains/systems/coordinates.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/iteminfo_query.h"
#include "domains/iuse/iuse.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"


#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const flag_id json_flag_FILTHY( "FILTHY" );
static const furn_str_id furn_f_coffin_c( "f_coffin_c" );
static const furn_str_id furn_f_coffin_o( "f_coffin_o" );
static const item_group_id Item_spawn_data_allclothes( "allclothes" );
static const item_group_id Item_spawn_data_grave( "grave" );
static const item_group_id Item_spawn_data_jewelry_front( "jewelry_front" );
static const itype_id itype_2x4( "2x4" );
static const itype_id itype_bone_human( "bone_human" );
static const itype_id itype_nail( "nail" );
static const itype_id itype_rope_30( "rope_30" );
static const itype_id itype_sheet( "sheet" );
static const itype_id itype_stick( "stick" );
static const itype_id itype_string_36( "string_36" );
static const itype_id itype_wall_wiring( "wall_wiring" );
static const morale_type morale_funeral( "morale_funeral" );
static const mtype_id mon_skeleton( "mon_skeleton" );
static const mtype_id mon_zombie( "mon_zombie" );
static const mtype_id mon_zombie_crawler( "mon_zombie_crawler" );
static const mtype_id mon_zombie_fat( "mon_zombie_fat" );
static const mtype_id mon_zombie_rot( "mon_zombie_rot" );
static const quality_id qual_CUT( "CUT" );
static const ter_str_id ter_t_clay( "t_clay" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_ladder_up( "t_ladder_up" );
static const ter_str_id ter_t_lava( "t_lava" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_pit( "t_pit" );
static const ter_str_id ter_t_ramp_down_high( "t_ramp_down_high" );
static const ter_str_id ter_t_ramp_down_low( "t_ramp_down_low" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );
static const ter_str_id ter_t_sand( "t_sand" );
static const ter_str_id ter_t_stairs_down( "t_stairs_down" );
static const ter_str_id ter_t_stairs_up( "t_stairs_up" );
static const ter_str_id ter_t_wood_stairs_down( "t_wood_stairs_down" );
static const trait_id trait_PAINRESIST_TROGLO( "PAINRESIST_TROGLO" );
static const trait_id trait_SPIRITUAL( "SPIRITUAL" );
static const trait_id trait_STOCKY_TROGLO( "STOCKY_TROGLO" );
static const trap_str_id tr_firewood_source( "tr_firewood_source" );
static const trap_str_id tr_practice_target( "tr_practice_target" );
static const vpart_id vpart_frame( "frame" );
static const vproto_id vehicle_prototype_none( "none" );

using ccb::internal::crafting_split::excavated_pit_floor;

namespace ccb::internal::crafting_split
{

void construct::done_nothing( const tripoint_bub_ms &, Character & ) {}

void construct::done_dig_pit( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    const std::optional<ter_id> floor = excavated_pit_floor( here, p );
    if( !floor ) {
        // The lower tile may have changed while an NPC was constructing.
        here.ter_set( p, ter_t_pit );
        who.add_msg_if_player( m_bad, _( "You cannot dig through the terrain below the pit." ) );
        return;
    }
    here.ter_set( p + tripoint::below, *floor );
}

void construct::done_trunk_plank( const tripoint_bub_ms &/*p*/, Character &player_character )
{
    const character_action_guard lifetime( player_character );
    int num_logs = ccb::sim::random::range( player_character.world(),  2, 3 );
    for( int i = 0; i < num_logs; ++i ) {
        if( !lifetime || ccb::domains::character::cant_do_mounted( player_character ) ) {
            return;
        }
        player_character.add_msg_if_player( _( "You cut the log into planks." ) );
        player_activity work( chop_planks_activity_actor( to_moves<int>( 20_minutes ) ) );
        work.placement = player_character.pos_abs();
        player_character.assign_activity( work );
    }
}

void construct::done_grave( const tripoint_bub_ms &p, Character &player_character )
{
    if( player_character.world() == nullptr || !player_character.world()->active_map_context() ) {
        return;
    }
    map &here = player_character.world()->current_map();
    map_stack its = here.i_at( p );
    for( const item &it : its ) {
        if( it.is_corpse() ) {
            if( ccb::domains::items::get_corpse_name( it ).empty() ) {
                if( ccb::domains::items::get_mtype( it )->has_flag( mon_flag_HUMAN ) ) {
                    if( player_character.has_trait( trait_SPIRITUAL ) ) {
                        player_character.add_morale( morale_funeral, 50, 75, 1_days, 1_hours );
                        ccb::sim::messages::push( player_character.world(),  m_good,
                                 _( "You feel relieved after providing last rites for this human being, whose name is lost in the Cataclysm." ) );
                    } else {
                        ccb::sim::messages::push( player_character.world(),  m_neutral,
                                                  _( "You bury remains of a human, whose name is lost in the Cataclysm." ) );
                    }
                }
            } else {
                if( player_character.has_trait( trait_SPIRITUAL ) ) {
                    player_character.add_morale( morale_funeral, 50, 75, 1_days, 1_hours );
                    ccb::sim::messages::push( player_character.world(),  m_good,
                             _( "You feel sadness, but also relief after providing last rites for %s, whose name you will keep in your memory." ),
                             ccb::domains::items::get_corpse_name( it ) );
                } else {
                    ccb::sim::messages::push( player_character.world(),  m_neutral,
                             _( "You bury remains of %s, who joined uncounted masses perished in the Cataclysm." ),
                             ccb::domains::items::get_corpse_name( it ) );
                }
            }
            if( here.world() != nullptr && here.world()->events() != nullptr ) {
                here.world()->events()->send<event_type::buries_corpse>(
                    player_character.getID(), ccb::domains::items::get_mtype( it )->id,
                    ccb::domains::items::get_corpse_name( it ) );
            }
        }
    }
    if( player_character.has_quality( qual_CUT ) ) {
        iuse::handle_ground_graffiti( player_character, nullptr, _( "Inscribe something on the grave?" ),
                                      &here, p );
    } else {
        ccb::sim::messages::push( player_character.world(),  m_neutral,
                 _( "Unfortunately you don't have anything sharp to place an inscription on the grave." ) );
    }

    ccb::domains::maps::destroy_furn( here,  p, true );
}

static vpart_id vpart_from_item( const itype_id &item_id )
{
    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        if( vpi.base_item == item_id && vpi.has_flag( flag_INITIAL_PART.str() ) ) {
            return vpi.id;
        }
    }
    // The INITIAL_PART flag is optional, if no part (based on the given item) has it, just use the
    // first part that is based in the given item (this is fine for example if there is only one
    // such type anyway).
    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        if( vpi.base_item == item_id ) {
            return vpi.id;
        }
    }
    debugmsg( "item %s used by construction is not base item of any vehicle part!", item_id.c_str() );
    return vpart_frame;
}

void construct::done_vehicle( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
            who.world(),
            ccb::protocol::ChoiceSpec::text_input(
                "construction::done_vehicle", _( "Enter new vehicle name:" ) ) );
    const std::string name = ( ans != nullptr && !ans->cancelled ) ? ans->text_value : std::string();
    complete_vehicle( who.world()->current_map(), p, name );
}

void construct::complete_vehicle( map &here, const tripoint_bub_ms &p, const std::string &selected_name )
{
    const std::string name = selected_name.empty() ? _( "Car" ) : selected_name;
    partial_con *pc = ccb::domains::maps::partial_con_at( here,  p );
    if( !pc ) {
        debugmsg( "constructing failed: can't find partial construction" );
        return;
    }

    const std::list<item> components = pc->components;
    ccb::domains::maps::partial_con_remove( here,  p );

    if( components.size() != 1 ) {
        debugmsg( "constructing failed: components size expected 1 actual %d", components.size() );
        return;
    }

    vehicle *veh = here.add_vehicle( vehicle_prototype_none, p, 270_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );

    if( !veh ) {
        debugmsg( "constructing failed: add_vehicle returned null" );
        return;
    }
    const item &base = components.front();

    veh->name = name;
    const int partnum = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_from_item( base.typeId() ),
                                           item( base ) );
    veh->part( partnum ).set_flag( vp_flag::unsalvageable_flag );

    // Update the vehicle cache immediately,
    // or the vehicle will be invisible for the first couple of turns.
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
}

void construct::done_wiring( const tripoint_bub_ms &p, Character &who )
{
    complete_wiring( p, who, std::nullopt );
}

void construct::complete_wiring( const tripoint_bub_ms &p, Character &who,
                                 std::optional<bool> reveal )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    ccb::domains::maps::partial_con_remove( here,  p );

    place_appliance( here, p, vpart_from_item( itype_wall_wiring ), who );
    bool should_reveal = false;
    if( reveal ) {
        should_reveal = *reveal;
    } else {
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                who.world(),
            ccb::protocol::ChoiceSpec::confirm(
                "construction::complete_wiring", _( "Also reveal all nearby wirings?" ) ) );
        should_reveal = ans != nullptr && ans->confirmed && !ans->cancelled;
    }
    if( should_reveal ) {
        // This is a *really* terrible check to ensure we iterate the current OMT and nothing else.
        const tripoint_abs_omt current_omt( coords::project_to<coords::omt>( here.get_abs( p ) ) );
        for( const tripoint_bub_ms &target : here.points_on_zlevel() ) {
            const tripoint_abs_omt target_omt( coords::project_to<coords::omt>( here.get_abs( target ) ) );
            if( target_omt != current_omt ) {
                continue;
            }
            if( here.has_flag_ter( ter_furn_flag::TFLAG_WIRED_WALL, target ) &&
                check_no_wiring( here.world(), target ) ) {
                place_appliance( here, target, vpart_from_item( itype_wall_wiring ), who );
            }
        }
    }
}

void construct::done_appliance( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();

    partial_con *pc = ccb::domains::maps::partial_con_at( here,  p );
    if( !pc ) {
        debugmsg( "constructing failed: can't find partial construction" );
        return;
    }

    const std::list<item> components = pc->components;
    ccb::domains::maps::partial_con_remove( here,  p );

    if( components.size() != 1 ) {
        debugmsg( "constructing failed: components size expected 1 actual %d", components.size() );
        return;
    }

    const item &base = components.front();
    const vpart_id &vpart = vpart_appliance_from_item( base.typeId() );

    place_appliance( here, p, vpart, who, base );
}

void construct::done_deconstruct( const tripoint_bub_ms &p, Character &player_character )
{
    if( player_character.world() == nullptr || !player_character.world()->active_map_context() ) {
        return;
    }
    map &here = player_character.world()->current_map();

    auto deconstruction_practice_skill = [ &player_character ]( auto & skill ) {
        if( player_character.get_skill_level( skill.id ) >= skill.min ) {
            // Uses a modified version of the complete_construction formula using 20 minutes with halved yield before the multiplier
            player_character.practice( skill.id,
                                       static_cast<int>( skill.multiplier * ( 5.0 / 6.0 ) * ( 10 + 7.5 * ( skill.min +
                                           skill.max ) ) ), skill.max );
        }
    };

    // TODO: Make this the argument
    if( here.has_furn( p ) ) {
        const furn_t &f = here.furn( p ).obj();
        if( !f.has_disassembly() ) {
            ccb::sim::messages::push( player_character.world(),  m_info,
                                      _( "That %s can not be disassembled!" ), f.name() );
            return;
        }
        if( !f.deconstruct || f.deconstruct->furn_set.str().empty() ) {
            here.furn_set( p, furn_str_id::NULL_ID() );
        } else {
            here.furn_set( p, f.deconstruct->furn_set );
        }
        ccb::sim::messages::push( player_character.world(),  _( "The %s is disassembled." ), f.name() );
        item &item_here = here.i_at( p ).size() != 1 ? null_item_reference() : here.i_at( p ).only_item();
        std::vector<item *> drop;
        if( !f.base_item.is_null() ) {
            here.spawn_item( p, f.base_item );
        } else {
            drop = here.spawn_items( p, item_group::items_from( f.deconstruct->drop_group,
                                     calendar::now( here.world() ) ) );
        }

        if( f.deconstruct && f.deconstruct->skill.has_value() ) {
            deconstruction_practice_skill( f.deconstruct->skill.value() );
        }
        // if furniture has liquid in it and deconstructs into watertight containers then fill them
        if( f.has_flag( "LIQUIDCONT" ) && item_here.made_of( phase_id::LIQUID ) ) {
            for( item *it : drop ) {
                if( ccb::domains::items::get_remaining_capacity_for_liquid( *(it),  item_here ) <= 0 ) {
                    continue;
                }
                item_here.charges -= ccb::domains::items::fill_with( *(it),  item_here, item_here.charges, false, true, true );
                if( item_here.charges <= 0 ) {
                    here.i_rem( p, &item_here );
                    break;
                }
            }
        }
        // HACK: Hack alert.
        // Signs have cosmetics associated with them on the submap since
        // furniture can't store dynamic data to disk. To prevent writing
        // mysteriously appearing for a sign later built here, remove the
        // writing from the submap.
        ccb::domains::maps::delete_signage( here,  p );
    } else {
        const ter_t &t = here.ter( p ).obj();
        if( !t.deconstruct ) {
            ccb::sim::messages::push( player_character.world(),  _( "That %s can not be disassembled!" ),
                                      t.name() );
            return;
        }
        if( t.deconstruct->deconstruct_above ) {
            const tripoint_bub_ms top = p + tripoint::above;
            if( here.has_furn( top ) ) {
                ccb::sim::messages::push( player_character.world(),
                                          _( "That %s can not be disassembled, since there is furniture above it." ), t.name() );
                return;
            }
            done_deconstruct( top, player_character );
        }
        here.ter_set( p, t.deconstruct->ter_set );
        ccb::sim::messages::push( player_character.world(),  _( "The %s is disassembled." ), t.name() );

        if( !t.base_item.is_null() ) {
            here.spawn_item( p, t.base_item );
        } else {
            here.spawn_items( p, item_group::items_from( t.deconstruct->drop_group,
                              calendar::now( here.world() ) ) );
        }

        if( t.deconstruct->skill.has_value() ) {
            deconstruction_practice_skill( t.deconstruct->skill.value() );
        }
    }
}

static void unroll_digging( map &here, const int numer_of_2x4s, const Character &builder )
{
    // refund components!
    item rope( itype_rope_30 );
    tripoint_bub_ms avatar_pos = builder.pos_bub();
    here.add_item_or_charges( avatar_pos, rope );
    // presuming 2x4 to conserve lumber.
    here.spawn_item( avatar_pos, itype_2x4, numer_of_2x4s );
}

void construct::done_digormine_stair( const tripoint_bub_ms &p, bool dig,
                                      Character &player_character )
{
    complete_digormine_stair( p, dig, player_character, std::nullopt );
}

void construct::complete_digormine_stair( const tripoint_bub_ms &p, bool dig,
        Character &player_character, std::optional<bool> proceed )
{
    if( player_character.world() == nullptr || !player_character.world()->active_map_context() ) {
        return;
    }
    map &here = player_character.world()->current_map();
    const tripoint_bub_ms p_below = p + tripoint::below;

    bool dig_muts = player_character.has_trait( trait_PAINRESIST_TROGLO ) ||
                    player_character.has_trait( trait_STOCKY_TROGLO );

    int no_mut_penalty = dig_muts ? 10 : 0;
    int mine_penalty = dig ? 0 : 10;
    player_character.mod_stored_kcal( -43 - 9 * mine_penalty - 9 * no_mut_penalty );
    player_character.mod_thirst( 5 + mine_penalty + no_mut_penalty );
    player_character.mod_sleepiness( 10 + mine_penalty + no_mut_penalty );

    if( here.ter( p_below ) == ter_t_lava ) {
        bool lava_ok = false;
        if( proceed ) {
            lava_ok = *proceed;
        } else {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                    player_character.world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "construction::dig_lava",
                        _( "The rock feels much warmer than normal.  Proceed?" ) ) );
            lava_ok = ans != nullptr && ans->confirmed && !ans->cancelled;
        }
        if( !lava_ok ) {
            here.ter_set( p, ter_t_pit ); // You dug down a bit before detecting the problem
            unroll_digging( here, dig ? 8 : 12, player_character );
        } else {
            ccb::sim::messages::push( player_character.world(),  m_warning,
                                      _( "You just tunneled into lava!" ) );
            if( here.world() != nullptr && here.world()->events() != nullptr ) {
                here.world()->events()->send<event_type::digs_into_lava>();
            }
            here.ter_set( p, ter_t_open_air );
        }

        return;
    }

    bool impassable = here.impassable( p_below );
    if( !impassable ) {
        ccb::sim::messages::push( player_character.world(),
                                  _( "You dig into a preexisting space, and improvise a ladder." ) );
    } else if( dig ) {
        ccb::sim::messages::push( player_character.world(),
                                  _( "You dig a stairway, adding sturdy timbers and a rope for safety." ) );
    } else {
        ccb::sim::messages::push( player_character.world(),
                                  _( "You drill out a passage, heading deeper underground." ) );
    }
    here.ter_set( p, ter_t_stairs_down ); // There's the top half
    here.ter_set( p_below, impassable ? ter_t_stairs_up :
                  ter_t_ladder_up ); // and there's the bottom half.
}

void construct::done_dig_grave( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    if( ccb::sim::random::chance( who.world(),  10 ) ) {
        static const std::array<mtype_id, 5> monids = {
            { mon_zombie, mon_zombie_fat, mon_zombie_rot, mon_skeleton, mon_zombie_crawler }
        };

        ccb::domains::game::place_critter_at( *who.world(), random_entry( who.world(),  monids ), p );
        here.furn_set( p, furn_f_coffin_o );
        who.add_msg_if_player( m_warning, _( "Something crawls out of the coffin!" ) );
    } else {
        here.spawn_item( p, itype_bone_human, ccb::sim::random::range( who.world(),  5, 15 ) );
        here.furn_set( p, furn_f_coffin_c );
    }
    std::vector<item *> dropped =
        here.place_items( Item_spawn_data_allclothes, 50, p, p, false, calendar::now( here.world() ) );
    here.place_items( Item_spawn_data_grave, 25, p, p, false, calendar::now( here.world() ) );
    here.place_items( Item_spawn_data_jewelry_front, 20, p, p, false, calendar::now( here.world() ) );
    for( item * const &it : dropped ) {
        if( it->is_armor() ) {
            it->set_flag( json_flag_FILTHY );
            it->set_damage( ccb::sim::random::range( who.world(),  1, it->max_damage() - 1 ) );
            ccb::domains::items::rand_degradation( *( it ), who.world() );
        }
    }
    if( who.world()->events() != nullptr ) {
        who.world()->events()->send<event_type::exhumes_grave>( who.getID() );
    }
}

void construct::done_dig_grave_nospawn( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    here.furn_set( p, furn_f_coffin_c );
    if( who.world()->events() != nullptr ) {
        who.world()->events()->send<event_type::exhumes_grave>( who.getID() );
    }
}

void construct::done_channel_fill( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    finite_water::fill_channel_at( here, here.get_abs( p ) );
}

void construct::done_channel_close( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    finite_water::refresh_adjacent_waterways( here, here.get_abs( p ) );
}

void construct::done_dig_stair( const tripoint_bub_ms &p, Character &who )
{
    done_digormine_stair( p, true, who );
}

void construct::done_mine_downstair( const tripoint_bub_ms &p, Character &who )
{
    done_digormine_stair( p, false, who );
}

void construct::done_mine_upstair( const tripoint_bub_ms &p, Character &player_character )
{
    if( player_character.world() == nullptr || !player_character.world()->active_map_context() ) {
        return;
    }
    map &here = player_character.world()->current_map();
    const tripoint_bub_ms p_above = p + tripoint::above;

    if( here.ter( p_above ) == ter_t_lava ) {
        here.ter_set( p, ter_t_rock_floor ); // You dug a bit before discovering the problem
        ccb::sim::messages::push( player_character.world(),  m_warning,
                                  _( "The rock overhead feels hot.  You decide *not* to mine magma." ) );
        unroll_digging( here, 12, player_character );
        return;
    }

    if( here.has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, p_above ) ||
        here.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, p_above ) ) {
        here.ter_set( p, ter_t_rock_floor ); // You dug a bit before discovering the problem
        ccb::sim::messages::push( player_character.world(),  m_warning,
                                  _( "The rock above is rather damp.  You decide *not* to mine water." ) );
        unroll_digging( here, 12, player_character );
        return;
    }

    bool dig_muts = player_character.has_trait( trait_PAINRESIST_TROGLO ) ||
                    player_character.has_trait( trait_STOCKY_TROGLO );

    int no_mut_penalty = dig_muts ? 15 : 0;
    player_character.mod_stored_kcal( -174 - 9 * no_mut_penalty );
    player_character.mod_thirst( 20 + no_mut_penalty );
    player_character.mod_sleepiness( 25 + no_mut_penalty );

    ccb::sim::messages::push( player_character.world(),
                              _( "You drill out a passage, heading for the surface." ) );
    here.ter_set( p, ter_t_stairs_up ); // There's the bottom half
    here.ter_set( p_above, ter_t_stairs_down ); // and there's the top half.
}

void construct::done_wood_stairs( const tripoint_bub_ms &p, Character &who )
{
    const tripoint_bub_ms top = p + tripoint::above;
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    here.ter_set( top, ter_t_wood_stairs_down );
}

void construct::done_window_curtains( const tripoint_bub_ms &, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    tripoint_bub_ms avatar_pos = who.pos_bub();
    // copied from iexamine::curtains
    here.spawn_item( avatar_pos, itype_nail, 1, 4 );
    here.spawn_item( avatar_pos, itype_sheet, 2 );
    here.spawn_item( avatar_pos, itype_stick );
    here.spawn_item( avatar_pos, itype_string_36 );
    ccb::sim::messages::push( who.world(),
                              _( "After boarding up the window the curtains and curtain rod are left." ) );
}

void construct::done_extract_maybe_revert_to_dirt( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    if( ccb::sim::random::chance( who.world(),  10 ) ) {
        here.ter_set( p, ter_t_dirt );
    }

    const ter_id &t = here.ter( p );
    if( t == ter_t_clay ) {
        ccb::sim::messages::push( who.world(),  _( "You gather some clay." ) );
    } else if( t == ter_t_sand ) {
        ccb::sim::messages::push( who.world(),  _( "You gather some sand." ) );
    } else {
        // Fall through to an undefined material.
        ccb::sim::messages::push( who.world(),  _( "You gather some materials." ) );
    }
}

void construct::done_mark_firewood( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    here.trap_set( p, tr_firewood_source );
}

void construct::done_mark_practice_target( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    here.trap_set( p, tr_practice_target );
}

void construct::done_ramp_low( const tripoint_bub_ms &p, Character &who )
{
    const tripoint_bub_ms top = p + tripoint::above;
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    here.ter_set( top, ter_t_ramp_down_low );
}

void construct::done_ramp_high( const tripoint_bub_ms &p, Character &who )
{
    const tripoint_bub_ms top = p + tripoint::above;
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    here.ter_set( top, ter_t_ramp_down_high );
}

void construct::add_matching_down_above( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    const std::string ter_here = here.ter( p ).id().str();
    const std::string ter_above = here.ter( p + tripoint::above ).id().str();
    const size_t separation = ter_here.find_last_of( '_' );
    if( separation > 0 ) {
        here.ter_set( p + tripoint::above, ter_id( ter_here.substr( 0, separation + 1 ) + "down" ) );
    }
}

void construct::remove_above( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    here.ter_set( p + tripoint::above, ter_t_open_air );
}

void construct::add_roof( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    const ter_id &t = here.ter( p );
    const ter_id &roof = t.obj().roof;
    if( !roof ) {
        debugmsg( "add_roof post_ter called on terrain lacking roof definition, %s.",
                  t.id().c_str() );
    }
    here.ter_set( p + tripoint::above, roof );
}

} // namespace ccb::internal::crafting_split
