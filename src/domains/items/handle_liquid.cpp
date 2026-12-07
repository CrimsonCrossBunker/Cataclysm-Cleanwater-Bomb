#include "domains/items/item_consumption.h"
#include "domains/items/handle_liquid.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <list>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/fill_liquid_activity.h"
#include "activities/activity_actor_definitions.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/map/finite_water.h"
#include "domains/iexamine/iexamine.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/map/line.h"
#include "domains/items/liquid_transfer.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

static const flag_id json_flag_FROM_FROZEN_LIQUID( "FROM_FROZEN_LIQUID" );

namespace liquid_handler
{
static bool check_liquid( item &liquid );

void handle_all_liquid( item liquid, const int radius, const item *const avoid,
                        const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr || world->primary_character() == nullptr ) {
        return;
    }
    Character &who = *world->primary_character();
    while( liquid.charges > 0 && can_handle_liquid( liquid, world ) ) {
        // handle_liquid allows to pour onto the ground, which will handle all the liquid and
        // set charges to 0. This allows terminating the loop.
        // The result of handle_liquid is ignored, the player *has* to handle all the liquid.
        liquid_dest_opt liquid_target;
        if( !handle_liquid( who, liquid, liquid_target, avoid, radius ) ) {
            break;
        }
    }
}

static void handle_npc_liquid_impl( item &liquid, Character &who, item_location *source )
{
    const character_action_guard lifetime( who );
    if( !liquid.count_by_charges() ) {
        debugmsg( "Attempted to run handle_npc_liquid on an item that doesn't have count_by_charges: %s",
                  liquid.type_name() );
        return;
    }
    if( liquid.charges <= 0 ) {
        return;
    }

    std::vector<item_location> container_locs;
    std::vector<int> capacities;
    std::vector<int> priorities;

    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        map &here = who.world()->current_map();
        const tripoint_bub_ms char_pos = who.pos_bub();
        // Look for containers in adjacent tiles or in the character's inventory
        for( const tripoint_bub_ms &pos : closest_points_first( char_pos, 1 ) ) {
            for( item &it : here.i_at( pos ) ) {
                if( ccb::domains::items::is_watertight_container( it ) ) {
                    container_locs.emplace_back( map_cursor( here, pos ), &it );
                }
            }
            const std::optional<vpart_reference> ovp = here.veh_at( pos ).cargo();
            if( ovp ) {
                for( item &it : ovp->items() ) {
                    if( ccb::domains::items::is_watertight_container( it ) ) {
                        container_locs.emplace_back( vehicle_cursor( ovp->vehicle(), ovp->part_index() ), &it );
                    }
                }
            }
        }
    }
    for( item_location &item_loc : who.all_items_loc() ) {
        if( ccb::domains::items::is_watertight_container( *(item_loc) ) ) {
            container_locs.push_back( item_loc );
        }
    }
    for( item_location &container_loc : container_locs ) {
        const bool allow_buckets = container_loc.where() == item_location::type::map;
        const int capacity = ccb::domains::items::get_remaining_capacity_for_liquid(
                                 *container_loc, liquid, allow_buckets );
        capacities.push_back( capacity );
        int priority = 0;
        if( capacity > 0 ) {
            priority = ( !container_loc->empty() ? 40 : 0 ) +
                       ( container_loc.carrier() == nullptr ? 20 : 0 ) +
                       ( !ccb::domains::items::will_spill( *container_loc ) ? 10 : 0 );
        }
        priorities.push_back( priority );
    }
    const auto is_better = [&]( int idx, int best ) {
        if( best < 0 || priorities[idx] != priorities[best] ) {
            return best < 0 || priorities[idx] > priorities[best];
        }
        if( capacities[idx] != capacities[best] ) {
            return capacities[idx] > capacities[best];
        }
        return ccb::domains::items::base_volume( *container_locs[idx] ) <
               ccb::domains::items::base_volume( *container_locs[best] );
    };
    const int num_containers = container_locs.size();
    while( liquid.charges > 0 ) {
        int best_idx = -1;
        for( int idx = 0; idx < num_containers; idx++ ) {
            if( capacities[idx] > 0 && is_better( idx, best_idx ) ) {
                best_idx = idx;
            }
        }
        if( best_idx < 0 ) {
            // No suitable container, spill on the ground
            if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
                map &here = who.world()->current_map();
                const tripoint_bub_ms char_pos = who.pos_bub();
                if( source ) {
                    ccb::domains::maps::transfer_item_or_charges( here, char_pos, *source, item( liquid ), who, 1, true );
                    if( lifetime ) {
                        who.invalidate_weight_carried_cache();
                    }
                    return;
                }
                here.add_item_or_charges( char_pos, liquid, true, &who );
            }
            liquid.charges = 0;
            break;
        }
        const int amount = std::min( liquid.charges, capacities[best_idx] );
        const int filled = ccb::domains::items::fill_with(
                               *container_locs[best_idx], liquid, amount, false, false, false,
                               /*into_bottom=*/false, /*allow_nested=*/false );
        if( !lifetime || ( source && !*source ) ) {
            return;
        }
        liquid.charges -= filled;
        capacities[best_idx] = 0;
    }
    if( source && *source && liquid.charges <= 0 ) {
        source->remove_item();
    }
    if( lifetime ) {
        who.invalidate_weight_carried_cache();
    }
}

void handle_npc_liquid( item liquid, Character &who )
{
    handle_npc_liquid_impl( liquid, who, nullptr );
}

void handle_npc_liquid( item_location liquid, Character &who )
{
    if( liquid ) {
        handle_npc_liquid_impl( *liquid, who, &liquid );
    }
}

void handle_all_or_npc_liquid( Character &p, item &newit, int radius, const item *avoid )
{
    if( p.world() != nullptr && &p == p.world()->primary_avatar() ) {
        liquid_handler::handle_all_liquid( newit, radius, avoid, p.world() );
    } else {
        liquid_handler::handle_npc_liquid( newit, p );
    }
}

bool consume_liquid( Character &who, item &liquid, const int radius, const item *const avoid )
{
    const int original_charges = liquid.charges;
    liquid_dest_opt liquid_target;
    while( liquid.charges > 0 &&
           handle_liquid( who, liquid, liquid_target, avoid, radius ) ) {
        liquid_target.dest_opt = LD_NULL;
        // try again with the remaining charges
    }
    return original_charges != liquid.charges;
}

bool handle_all_liquids_from_container( item_location &container, int radius )
{
    bool handled = false;
    for( item *contained : container->all_items_top() ) {
        item_location loc( container, contained );
        if( handle_liquid( loc, &*container, radius ) ) {
            handled = true;
        }
    }
    return handled;
}

static std::string build_liquid_prompt_text( map &here, const std::string &liquid_name,
        const item *const source, const tripoint_bub_ms *const source_pos,
        const vehicle *const source_veh, const monster *const source_mon )
{
    if( source_pos != nullptr ) {
        return string_format( pgettext( "liquid", "What to do with the %1$s from %2$s?" ), liquid_name, here.name( *source_pos ) );
    }
    if( source_veh != nullptr ) {
        return string_format( pgettext( "liquid", "What to do with the %1$s from %2$s?" ), liquid_name, source_veh->disp_name() );
    }
    if( source_mon != nullptr ) {
        return string_format( pgettext( "liquid", "What to do with the %1$s from the %2$s?" ), liquid_name, source_mon->get_name() );
    }
    if( source != nullptr ) {
        if( ccb::domains::items::is_bucket_nonempty( *source ) ) {
            return string_format( pgettext( "liquid", "The %1$s would spill.\nWhat to do with the %2$s inside it?" ),
                                  source->display_name(), liquid_name );
        }
        return string_format( pgettext( "liquid", "What to do with the %1$s in the %2$s?" ), liquid_name, source->display_name() );
    }
    return string_format( pgettext( "liquid", "What to do with the %s?" ), liquid_name );
}

using menu_opt_vec = std::vector<ccb::protocol::ChoiceOption>;
using menu_action_vec = std::vector<std::function<void()>>;

static void add_menu_action( menu_opt_vec &menu_opts, menu_action_vec &actions,
                             std::string key, std::string text, int /*hotkey*/, std::function<void()> action )
{
    const size_t idx = menu_opts.size();
    menu_opts.push_back( { key.empty() ? std::to_string( idx ) : std::move( key ), std::move( text ), true } );
    actions.emplace_back( std::move( action ) );
}

static void append_keg_options( const map &here, const Character &who,
                                const tripoint_bub_ms *const source_pos, const char *const fmt,
                                liquid_dest_opt &target, menu_opt_vec &menu_opts, menu_action_vec &actions )
{
    for( const tripoint_bub_ms &target_pos : here.points_in_radius( who.pos_bub(), 1 ) ) {
        if( !iexamine::has_keg( here, target_pos ) || ( source_pos != nullptr && *source_pos == target_pos ) ) {
            continue;
        }
        const std::string dir = direction_name( direction_from( who.pos_bub(), target_pos ) );
        add_menu_action( menu_opts, actions, "", string_format( fmt, dir ), -1, [&target, target_pos]() {
            target.pos = target_pos;
            target.dest_opt = LD_KEG;
        } );
    }
}

static void append_nearby_liquid_vehicle_and_keg_options(
    const map &here, const Character &player_character, const item &liquid,
    const tripoint_bub_ms *const source_pos, const vehicle *const source_veh,
    liquid_dest_opt &target, menu_opt_vec &menu_opts, menu_action_vec &actions )
{
    std::set<vehicle *> opts;
    for( const tripoint_bub_ms &e : here.points_in_radius( player_character.pos_bub(), 1 ) ) {
        if( vehicle *veh = veh_pointer_or_null( here.veh_at( e ) ) ) {
            const vehicle_part_range vpr = veh->get_all_parts();
            if( std::any_of( vpr.begin(), vpr.end(), [&liquid]( const vpart_reference & pt ) { return pt.part().can_reload( liquid ); } ) ) {
                opts.insert( veh );
            }
        }
    }
    for( vehicle *veh : opts ) {
        const auto pick_veh = [&target, veh]() {
            target.veh = veh;
            target.dest_opt = LD_VEH;
        };
        if( veh == source_veh && veh->has_part( "FLUIDTANK", false ) ) {
            for( const vpart_reference &vp : veh->get_avail_parts( "FLUIDTANK" ) ) {
                if( ccb::domains::items::can_reload_with( vp.part().get_base(), liquid, true ) ) {
                    add_menu_action( menu_opts, actions, "", _( "Fill available tank" ), -1, pick_veh );
                    break;
                }
            }
        } else {
            add_menu_action( menu_opts, actions, "", string_format( _( "Fill nearby vehicle %s" ), veh->name ), -1, pick_veh );
        }
    }
    append_keg_options( here, player_character, source_pos, _( "Pour into an adjacent keg (%s)" ), target, menu_opts, actions );
}

static void append_liquid_containers_from(
    const item_location &loc, const item &liquid, const item *avoid, bool allow_buckets,
    std::vector<item_location> &out )
{
    const item *const ptr = loc.get_item();
    if( ptr == nullptr || ptr == avoid ) {
        return;
    }
    if( ccb::domains::items::get_remaining_capacity_for_liquid( *ptr, liquid, allow_buckets ) > 0 ) {
        out.push_back( loc );
    }
    for( item *nested : const_cast<item *>( ptr )->all_items_top() ) {
        append_liquid_containers_from( item_location( loc, nested ), liquid, avoid, false, out );
    }
}

static item_location select_liquid_container_choice(
    Character &who, const item &liquid, int radius, const item *avoid,
    const std::string &choice_id, bool &cancelled_or_empty )
{
    cancelled_or_empty = false;
    std::vector<item_location> cands;
    for( const item_location &loc : who.all_items_loc() ) {
        if( loc.get_item() != avoid &&
            ccb::domains::items::get_remaining_capacity_for_liquid( *loc, liquid, who ) > 0 ) {
            cands.push_back( loc );
        }
    }
    if( radius >= 0 && who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        map &here = who.world()->current_map();
        const tripoint_bub_ms origin = who.pos_bub();
        for( const tripoint_bub_ms &pos : closest_points_first( origin, radius ) ) {
            if( origin != pos && !here.clear_path( origin, pos, rl_dist( origin, pos ), 1, 100 ) ) {
                continue;
            }
            if( ccb::domains::maps::accessible_items( here, pos ) ) {
                for( item &it : here.i_at( pos ) ) {
                    append_liquid_containers_from(
                        item_location( map_cursor( here, pos ), &it ), liquid, avoid, true, cands );
                }
            }
            if( const std::optional<vpart_reference> ovp = here.veh_at( pos ).cargo() ) {
                for( item &it : ovp->items() ) {
                    append_liquid_containers_from(
                        item_location( vehicle_cursor( ovp->vehicle(), ovp->part_index() ), &it ),
                        liquid, avoid, false, cands );
                }
            }
        }
    }
    if( cands.empty() ) {
        cancelled_or_empty = true;
        return item_location();
    }
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( cands.size() );
    for( size_t i = 0; i < cands.size(); ++i ) {
        opts.push_back( { std::to_string( i ), cands[i]->tname(), true } );
    }
    const std::string title = string_format( _( "Pour %s into:" ), liquid.display_name( liquid.charges ) );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                who.world(), ccb::protocol::ChoiceSpec::select_one( choice_id, title, std::move( opts ) ) );
    if( !ans ) {
        return item_location();
    }
    if( ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<size_t>( *ans->selected_index ) >= cands.size() ) {
        cancelled_or_empty = true;
        return item_location();
    }
    return cands[*ans->selected_index];
}

static void run_liquid_target_menu(
    ccb::sim::WorldRuntime *wr, const Character &who, const std::string &choice_id,
    const std::string &prompt, menu_opt_vec &menu_opts, const menu_action_vec &actions )
{
    if( menu_opts.empty() ) {
        return;
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                wr, ccb::protocol::ChoiceSpec::select_one( choice_id, prompt, std::move( menu_opts ) ) );
    if( !ans ) {
        return;
    }
    if( ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<size_t>( *ans->selected_index ) >= actions.size() ) {
        ccb::sim::messages::push( who.world(), _( "Never mind." ) );
        return;
    }
    actions[*ans->selected_index]();
}

static bool get_liquid_target_for_world( const ccb::sim::WorldRuntime *const world_rt,
        item &liquid, const item *const source, const int radius,
        const tripoint_bub_ms *const source_pos, const vehicle *const source_veh,
        const monster *const source_mon, liquid_dest_opt &target, bool allow_consume = true )
{
    if( !check_liquid( liquid ) || world_rt == nullptr || world_rt->active_map_context() == nullptr ) {
        return false;
    }
    Character &player_character = const_cast<ccb::sim::WorldRuntime *>( world_rt )->player();
    if( test_mode ) {
        if( test_mode_spilling_action == test_mode_spilling_action_t::spill_all ) {
            target.pos = player_character.pos_bub();
            target.dest_opt = LD_GROUND;
            return true;
        }
        return false;
    }
    map &here = const_cast<ccb::sim::WorldRuntime *>( world_rt )->current_map();
    const std::string liquid_name = liquid.display_name( liquid.charges );
    const std::string prompt_text = build_liquid_prompt_text(
                                        here, liquid_name, source, source_pos, source_veh, source_mon );
    menu_opt_vec menu_opts;
    menu_action_vec actions;
    if( allow_consume && ccb::domains::character::can_consume_as_is( player_character, liquid ) &&
        !source_mon ) {
        add_menu_action( menu_opts, actions, "consume", _( "Consume it" ), 'e', [&]() { target.dest_opt = LD_CONSUME; } );
    }
    add_menu_action( menu_opts, actions, "container", _( "Pour into a container" ), 'c', [&]() {
        bool cancelled_or_empty = false;
        target.item_loc = select_liquid_container_choice(
                              player_character, liquid, radius, source,
                              "handle_liquid::select_container", cancelled_or_empty );
        item *const cont = target.item_loc.get_item();
        if( cont == nullptr || cont->is_null() ) {
            if( cancelled_or_empty ) { ccb::sim::messages::push( player_character.world(), _( "Never mind." ) ); }
            return;
        }
        if( cont == source || ( !cont->empty() && cont->has_item( liquid ) ) ) {
            ccb::sim::messages::push( player_character.world(), m_info, _( "That's the same container!" ) );
            return;
        }
        target.dest_opt = LD_ITEM;
    } );
    append_nearby_liquid_vehicle_and_keg_options( here, player_character, liquid, source_pos,
            source_veh, target, menu_opts, actions );
    add_menu_action( menu_opts, actions, "ground", _( "Pour on the ground" ), 'g', [&]() {
        if( ccb::domains::items::has_infinite_charges( liquid ) && source_pos != nullptr ) {
            ccb::sim::messages::push( player_character.world(), m_info,
                                      _( "Clearing out the %s would take forever." ), here.name( *source_pos ) );
            return;
        }
        const ccb::protocol::ChoiceAnswer *const target_ans = ccb::sim::ChoiceSession::query_active(
                    const_cast<ccb::sim::WorldRuntime *>( world_rt ),
                    ccb::protocol::ChoiceSpec::target_coord(
                        "handle_liquid::pour_where", string_format( _( "Pour %s where?" ), liquid_name ) ) );
        if( !target_ans || target_ans->cancelled || !target_ans->target_coord ) {
            return;
        }
        target.pos = here.get_bub( tripoint_abs_ms(
                                       target_ans->target_coord->x, target_ans->target_coord->y,
                                       target_ans->target_coord->z ) );
        if( source_pos != nullptr && *source_pos == target.pos ) {
            ccb::sim::messages::push( player_character.world(), m_info, _( "That's where you took it from!" ) );
            return;
        }
        if( !here.can_put_items_ter_furn( target.pos ) ) {
            ccb::sim::messages::push( player_character.world(), m_info, _( "You can't pour there!" ) );
            return;
        }
        target.dest_opt = LD_GROUND;
    } );
    run_liquid_target_menu( const_cast<ccb::sim::WorldRuntime *>( world_rt ), player_character,
                            "handle_liquid::handle_liquid", prompt_text, menu_opts, actions );
    return target.dest_opt != LD_NULL;
}

static bool get_liquid_target( item_location &liquid, const item *const source, const int radius,
                               liquid_dest_opt &target )
{
    const tripoint_bub_ms *source_pos = nullptr;
    const vehicle *source_veh = nullptr;
    const monster *source_mon = nullptr;

    tripoint_bub_ms pos;
    switch( liquid.where() ) {
        case item_location::type::container:
            // intentionally empty
            break;
        case item_location::type::map:
            if( liquid.world() == nullptr || liquid.world()->active_map_context() == nullptr ) {
                return false;
            }
            pos = liquid.pos_bub( liquid.world()->current_map() );
            source_pos = &pos;
            break;
        case item_location::type::vehicle:
            source_veh = &liquid.veh_cursor()->veh;
            break;
        default:
            debugmsg( "Tried to get liquid target %s from invalid location %s", liquid->display_name(),
                      liquid.where() );
            return false;
    }

    return get_liquid_target_for_world( liquid.world(), *liquid, source, radius, source_pos,
                                        source_veh, source_mon, target, true );
}

static bool prepare_liquid_transfer( const ccb::sim::WorldRuntime &wr, Character &who,
                                     item &liquid, liquid_dest_opt &target,
                                     const std::function<std::optional<fill_liquid_activity_actor>()> &create_actor,
                                     bool silent )
{
    // Destination selection is local UI. The transfer operation receives an
    // explicit actor and selected tank and never opens a second menu.
    std::optional<vpart_reference> tank;
    if( target.dest_opt == LD_VEH ) {
        if( !target.veh || who.world() == nullptr || who.world()->active_map_context() == nullptr ) {
            return false;
        }
        const units::volume stack = 250_ml / liquid.type->stack_size;
        const std::string title = string_format(
                                      _( "Select target tank for <color_%s>%.1fL %s</color>" ),
                                      get_all_colors().get_name( liquid.color() ),
                                      round_up( to_liter( liquid.charges * stack ), 1 ), liquid.tname() );
        std::vector<vpart_reference> tank_parts;
        for( const vpart_reference &vp : target.veh->get_all_parts() ) {
            if( vp.part().is_tank() && vp.part().can_reload( liquid ) ) {
                tank_parts.push_back( vp );
            }
        }
        if( tank_parts.size() == 1 ) {
            tank = tank_parts.front();
        } else if( tank_parts.size() > 1 ) {
            std::vector<ccb::protocol::ChoiceOption> opts;
            opts.reserve( tank_parts.size() );
            for( size_t i = 0; i < tank_parts.size(); ++i ) {
                opts.push_back( { std::to_string( i ), tank_parts[i].part().name(), true } );
            }
            const ccb::protocol::ChoiceAnswer *const tank_ans = ccb::sim::ChoiceSession::query_active(
                        who.world(),
                        ccb::protocol::ChoiceSpec::select_one( "handle_liquid::select_tank", title, std::move( opts ) ) );
            if( tank_ans && !tank_ans->cancelled && tank_ans->selected_index &&
                *tank_ans->selected_index >= 0 &&
                static_cast<size_t>( *tank_ans->selected_index ) < tank_parts.size() ) {
                tank = tank_parts[*tank_ans->selected_index];
            }
        }
        if( !tank ) {
            return false;
        }
    } else if( target.dest_opt == LD_ITEM && !target.item_loc ) {
        return false;
    }
    if( std::optional<fill_liquid_activity_actor> actor = create_actor() ) {
        if( tank ) {
            actor->set_target( *tank );
        } else if( target.dest_opt == LD_ITEM ) {
            actor->set_target( target.item_loc );
        } else if( wr.active_map_context() != nullptr ) {
            actor->set_target( wr.current_map(), target.pos );
        } else {
            return false;
        }
        who.assign_activity( *actor );
        return true;
    }
    return transfer_liquid( who, liquid, target,
                            tank ? std::optional<int>( tank->part_index() ) : std::nullopt, silent );
}

static bool check_liquid( item &liquid )
{
    if( !liquid.made_of_from_type( phase_id::LIQUID ) ) {
        dbg( D_ERROR ) << "game:handle_liquid: Tried to handle_liquid a non-liquid!";
        debugmsg( "Tried to handle_liquid a non-liquid!" );
        return false;
    }
    return true;
}

static bool dispatch_liquid_transfer( ccb::sim::WorldRuntime &wr, item &liquid,
                                      liquid_dest_opt &target,
                                      const std::function<std::optional<fill_liquid_activity_actor>()> &create_actor,
                                      const std::function<bool( Character & )> &on_consume, bool silent )
{
    if( !check_liquid( liquid ) ) {
        // "canceled by the user" because we *can* not handle it.
        return false;
    }
    Character &player_character = wr.player();
    switch( target.dest_opt ) {
        case LD_CONSUME:
            return on_consume( player_character );
        case LD_ITEM:
        case LD_VEH:
        case LD_KEG:
        case LD_GROUND:
            return prepare_liquid_transfer( wr, player_character, liquid, target, create_actor, silent );
        case LD_NULL:
        default:
            return false;
    }
}

static bool perform_liquid_transfer_for_world( ccb::sim::WorldRuntime &wr, item_location &liquid,
        liquid_dest_opt &target )
{
    map &here = wr.current_map();
    const auto create_actor = [&]() -> std::optional<fill_liquid_activity_actor> {
        fill_liquid_activity_actor actor;
        if( liquid.where() == item_location::type::vehicle ) {
            const vehicle_cursor *veh_cur = liquid.veh_cursor();
            actor.set_source( veh_cur->veh, veh_cur->part, *liquid );
            return actor;
        }
        if( liquid.where() == item_location::type::map ) {
            actor.set_source( here, liquid.pos_bub( here ), *liquid );
            return actor;
        }
        return std::nullopt;
    };
    const auto on_consume = [&liquid]( Character & who ) {
        start_item_consumption( who, liquid );
        return true;
    };
    return dispatch_liquid_transfer( wr, *liquid, target, create_actor, on_consume, false );
}

bool perform_liquid_transfer( item_location &liquid, liquid_dest_opt &target )
{
    ccb::sim::WorldRuntime *const wr = const_cast<ccb::sim::WorldRuntime *>( liquid.world() );
    return wr != nullptr ? perform_liquid_transfer_for_world( *wr, liquid, target ) : false;
}

static bool perform_liquid_transfer_for_world( ccb::sim::WorldRuntime &wr, item &liquid,
        const tripoint_bub_ms *const source_pos, const vehicle *const source_veh,
        const int part_num, liquid_dest_opt &target, bool silent )
{
    const auto create_actor = [&]() -> std::optional<fill_liquid_activity_actor> {
        fill_liquid_activity_actor actor;
        if( source_veh != nullptr ) {
            actor.set_source( *source_veh, part_num, liquid );
            return actor;
        }
        if( source_pos != nullptr && wr.active_map_context() != nullptr ) {
            actor.set_source( wr.current_map(), *source_pos, liquid );
            return actor;
        }
        return std::nullopt;
    };
    const auto on_consume = [&liquid]( Character & who ) {
        // This liquid is a temporary crafting result, not an item_location.
        // The caller keeps asking about the remainder synchronously.  Queuing
        // an activity here would overwrite every preceding drink activity.
        const int moves = to_moves<int>( ccb::domains::character::get_consume_time( who, liquid ) );
        if( ccb::domains::character::consume( who, liquid ) == trinary::NONE ) {
            return false;
        }
        who.mod_moves( -moves );
        return true;
    };
    return dispatch_liquid_transfer( wr, liquid, target, create_actor, on_consume, silent );
}

bool perform_liquid_transfer( ccb::sim::WorldRuntime &wr, item &liquid,
                              const tripoint_bub_ms *const source_pos,
                              const vehicle *const source_veh, const int part_num,
                              liquid_dest_opt &target, bool silent )
{
    return perform_liquid_transfer_for_world( wr, liquid, source_pos, source_veh, part_num, target,
            silent );
}

bool can_handle_liquid( const item &liquid, const ccb::sim::WorldRuntime *const world )
{
    if( !check_liquid( const_cast<item &>( liquid ) ) ) {
        return false;
    }
    if( !liquid.made_of( phase_id::LIQUID ) ) {
        ccb::sim::messages::push( world, _( "The %s froze solid before you could finish." ),
                                  liquid.tname() );
        return false;
    }
    return true;
}

bool handle_liquid( Character &who, item &liquid, liquid_dest_opt &liquid_target,
                    const item *const source, const int radius,
                    const tripoint_bub_ms *const source_pos, const vehicle *const source_veh,
                    const int part_num, const monster *const source_mon, bool silent )
{
    bool success = false;
    ccb::sim::WorldRuntime *const world =
        who.world() != nullptr ? who.world() :
        const_cast<ccb::sim::WorldRuntime *>(
            source_veh != nullptr ? source_veh->world() :
            ( source_mon != nullptr ? source_mon->world() : nullptr ) );
    if( world == nullptr || !can_handle_liquid( liquid, world ) ) {
        return false;
    }
    if( !liquid_target.dest_opt &&
        !get_liquid_target_for_world( world, liquid, source, radius, source_pos, source_veh,
                                      source_mon, liquid_target ) ) {
        return false;
    }
    success = perform_liquid_transfer_for_world( *world, liquid, source_pos, source_veh,
              part_num, liquid_target, silent );
    if( success && ( liquid_target.dest_opt == LD_KEG || ( liquid_target.dest_opt == LD_ITEM &&
                     ccb::domains::items::is_watertight_container( *liquid_target.item_loc ) ) ) ) {
        liquid.unset_flag( flag_id( json_flag_FROM_FROZEN_LIQUID ) );
    }
    return success;
}

bool handle_liquid( item_location &liquid, const item *const source, const int radius )
{
    if( !can_handle_liquid( *liquid, liquid.world() ) ) {
        return false;
    }
    struct liquid_dest_opt liquid_target;
    if( !get_liquid_target( liquid, source, radius, liquid_target ) ) {
        return false;
    }
    const bool success = perform_liquid_transfer( liquid, liquid_target );
    if( success && ( liquid_target.dest_opt == LD_KEG || ( liquid_target.dest_opt == LD_ITEM &&
                     ccb::domains::items::is_watertight_container( *liquid_target.item_loc ) ) ) ) {
        liquid->unset_flag( flag_id( json_flag_FROM_FROZEN_LIQUID ) );
        if( liquid.where() == item_location::type::container ) {
            liquid.parent_item().on_contents_changed();
        }
        if( liquid->charges == 0 ) {
            liquid.remove_item();
        }
    }
    return success;
}

liquid_dest_opt query_liquid_target( const Character &who, item &liquid, const item *source,
                                     int radius, bool allow_consume )
{
    liquid_dest_opt target;
    get_liquid_target_for_world( who.world(), liquid, source, radius, nullptr, nullptr, nullptr, target,
                                 allow_consume );
    return target;
}

liquid_dest_opt select_liquid_target( Character &who, item &liquid, const int radius )
{
    liquid_dest_opt target;
    if( !check_liquid( liquid ) || who.world() == nullptr ||
        who.world()->active_map_context() == nullptr ) {
        return target;
    }
    //~ %s: liquid name
    const std::string prompt_text = string_format( pgettext( "liquid", "What to do with the %s?" ),
                                    liquid.display_name( liquid.charges ) );
    menu_opt_vec menu_opts;
    menu_action_vec actions;
    // This handles containers found anywhere near the player, including on the map and in vehicle storage.
    add_menu_action( menu_opts, actions, "container", _( "Select a container" ), 'c', [&]() {
        bool cancelled_or_empty = false;
        target.item_loc = select_liquid_container_choice(
                              who, liquid, radius, nullptr,
                              "handle_liquid::select_target_container", cancelled_or_empty );
        if( target.item_loc.get_item() == nullptr || target.item_loc.get_item()->is_null() ) {
            if( cancelled_or_empty ) {
                ccb::sim::messages::push( who.world(), _( "Never mind." ) );
            }
            return;
        }
        target.dest_opt = LD_ITEM;
    } );
    append_keg_options( who.world()->current_map(), who, nullptr, _( "Select an adjacent keg (%s)" ),
                        target, menu_opts, actions );
    run_liquid_target_menu( who.world(), who, "handle_liquid::select_liquid_target", prompt_text,
                            menu_opts, actions );
    return target;
}

} // namespace liquid_handler
