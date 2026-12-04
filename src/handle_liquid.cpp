#include "item_consumption.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "handle_liquid.h"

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

#include "action.h"
#include "activities/fill_liquid_activity.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "coordinates.h"
#include "debug.h"
#include "enums.h"
#include "finite_water.h"
#include "game.h"
#include "game_inventory.h"
#include "iexamine.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "line.h"
#include "liquid_transfer.h"
#include "map.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "messages.h"
#include "monster.h"
#include "player_activity.h"
#include "point.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vpart_position.h"
#include "vpart_range.h"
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
void handle_all_liquid( item liquid, const int radius, const item *const avoid,
                        const ccb::sim::WorldRuntime *const world )
{
    while( liquid.charges > 0 && can_handle_liquid( liquid, world ) ) {
        // handle_liquid allows to pour onto the ground, which will handle all the liquid and
        // set charges to 0. This allows terminating the loop.
        // The result of handle_liquid is ignored, the player *has* to handle all the liquid.
        liquid_dest_opt liquid_target;
        handle_liquid( liquid, liquid_target, avoid, radius );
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
        const bool is_carried = container_loc.carrier() != nullptr;
        const bool allow_buckets = container_loc.where() == item_location::type::map;
        // The amount of liquid that can fit into the container
        const int capacity = ccb::domains::items::get_remaining_capacity_for_liquid( *(container_loc),  liquid, allow_buckets );
        capacities.push_back( capacity );
        int priority = 0;
        if( capacity > 0 ) {
            // Adding to a partially filled container is ideal
            if( !container_loc->empty() ) {
                priority += 40;
            }
            // Prefer containers that are not being carried
            if( !is_carried ) {
                priority += 20;
            }
            // Prefer containers that don't spill
            if( !ccb::domains::items::will_spill( *(container_loc) ) ) {
                priority += 10;
            }
        }
        priorities.push_back( priority );
    }
    const int num_containers = container_locs.size();
    while( liquid.charges > 0 ) {
        int best_idx = -1;
        for( int idx = 0; idx < num_containers; idx++ ) {
            if( capacities[idx] <= 0 ) {
                continue;
            }
            if( best_idx < 0 ) {
                // This is the first valid container we have seen so far
                best_idx = idx;
            } else if( priorities[idx] != priorities[best_idx] ) {
                // Prefer containers with higher priority
                if( priorities[idx] > priorities[best_idx] ) {
                    best_idx = idx;
                }
            } else if( capacities[idx] != capacities[best_idx] ) {
                // Within the same priority, prefer containers that can fit more
                if( capacities[idx] > capacities[best_idx] ) {
                    best_idx = idx;
                }
            } else if( ccb::domains::items::base_volume( *(container_locs[idx]) ) != ccb::domains::items::base_volume( *(container_locs[best_idx]) ) ) {
                // For the same [remaining] capacity, prefer the smallest container
                if( ccb::domains::items::base_volume( *(container_locs[idx]) ) < ccb::domains::items::base_volume( *(container_locs[best_idx]) ) ) {
                    best_idx = idx;
                }
            }
        }
        if( best_idx < 0 ) {
            // No suitable container, spill on the ground
            if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
                map &here = who.world()->current_map();
                const tripoint_bub_ms char_pos = who.pos_bub();
                if( source ) {
                    ccb::domains::maps::transfer_item_or_charges( here,  char_pos, *source, item( liquid ), who, 1, true );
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
        const int filled = ccb::domains::items::fill_with( *(container_locs[best_idx]),  liquid, amount, false, false, false,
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
    if( p.world() != nullptr && &p == &p.world()->u() ) {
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

bool consume_liquid( item &liquid, const int radius, const item *const avoid )
{
    // WAVE2-CROSS-SHARD
    if( g == nullptr ) {
        return false;
    }
    return consume_liquid( g->runtime().player(), liquid, radius, avoid );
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
        //~ %1$s: liquid name, %2$s: terrain name
        return string_format( pgettext( "liquid", "What to do with the %1$s from %2$s?" ), liquid_name,
                              here.name( *source_pos ) );
    }
    if( source_veh != nullptr ) {
        //~ %1$s: liquid name, %2$s: vehicle name
        return string_format( pgettext( "liquid", "What to do with the %1$s from %2$s?" ), liquid_name,
                              source_veh->disp_name() );
    }
    if( source_mon != nullptr ) {
        //~ %1$s: liquid name, %2$s: monster name
        return string_format( pgettext( "liquid", "What to do with the %1$s from the %2$s?" ),
                              liquid_name, source_mon->get_name() );
    }
    if( source != nullptr ) {
        if( ccb::domains::items::is_bucket_nonempty( *source ) ) {
            return string_format( pgettext( "liquid",
                                            //~ %1$s: liquid name, %2$s: container name
                                            "The %1$s would spill.\nWhat to do with the %2$s inside it?" ),
                                  source->display_name(), liquid_name );
        }
        //~ %1$s: liquid name, %2$s: container name
        return string_format( pgettext( "liquid", "What to do with the %1$s in the %2$s?" ),
                              liquid_name, source->display_name() );
    }
    //~ %s: liquid name
    return string_format( pgettext( "liquid", "What to do with the %s?" ), liquid_name );
}

static void append_nearby_liquid_vehicle_and_keg_options(
    const map &here, const Character &player_character, const item &liquid,
    const tripoint_bub_ms *const source_pos, const vehicle *const source_veh,
    liquid_dest_opt &target, std::vector<ccb::sim::prompts::PromptMenuOption> &menu_opts,
    std::vector<std::function<void()>> &actions )
{
    // This handles liquids stored in vehicle parts directly (e.g. tanks).
    std::set<vehicle *> opts;
    for( const tripoint_bub_ms &e : here.points_in_radius( player_character.pos_bub(), 1 ) ) {
        vehicle *veh = veh_pointer_or_null( here.veh_at( e ) );
        if( veh ) {
            vehicle_part_range vpr = veh->get_all_parts();
            const auto veh_accepts_liquid = [&liquid]( const vpart_reference & pt ) {
                return pt.part().can_reload( liquid );
            };
            if( std::any_of( vpr.begin(), vpr.end(), veh_accepts_liquid ) ) {
                opts.insert( veh );
            }
        }
    }
    for( vehicle *veh : opts ) {
        if( veh == source_veh && veh->has_part( "FLUIDTANK", false ) ) {
            for( const vpart_reference &vp : veh->get_avail_parts( "FLUIDTANK" ) ) {
                if( ccb::domains::items::can_reload_with( vp.part().get_base(), liquid, true ) ) {
                    menu_opts.push_back( {
                        static_cast<int>( menu_opts.size() ),
                        std::to_string( menu_opts.size() ),
                        _( "Fill available tank" ), true, -1
                    } );
                    actions.emplace_back( [&target, veh]() {
                        target.veh = veh;
                        target.dest_opt = LD_VEH;
                    } );
                    break;
                }
            }
        } else {
            menu_opts.push_back( {
                static_cast<int>( menu_opts.size() ),
                std::to_string( menu_opts.size() ),
                string_format( _( "Fill nearby vehicle %s" ), veh->name ), true, -1
            } );
            actions.emplace_back( [&target, veh]() {
                target.veh = veh;
                target.dest_opt = LD_VEH;
            } );
        }
    }

    for( const tripoint_bub_ms &target_pos : here.points_in_radius( player_character.pos_bub(), 1 ) ) {
        if( !iexamine::has_keg( here, target_pos ) ) {
            continue;
        }
        if( source_pos != nullptr && *source_pos == target_pos ) {
            continue;
        }
        const std::string dir = direction_name( direction_from( player_character.pos_bub(), target_pos ) );
        menu_opts.push_back( {
            static_cast<int>( menu_opts.size() ),
            std::to_string( menu_opts.size() ),
            string_format( _( "Pour into an adjacent keg (%s)" ), dir ), true, -1
        } );
        actions.emplace_back( [&target, target_pos]() {
            target.pos = target_pos;
            target.dest_opt = LD_KEG;
        } );
    }
}

// todo: remove in favor of the item_location version
static bool get_liquid_target_for_world( const ccb::sim::WorldRuntime *const world_rt,
        item &liquid, const item *const source, const int radius,
        const tripoint_bub_ms *const source_pos, const vehicle *const source_veh,
        const monster *const source_mon, liquid_dest_opt &target, bool allow_consume = true )
{
    if( !liquid.made_of_from_type( phase_id::LIQUID ) ) {
        dbg( D_ERROR ) << "game:handle_liquid: Tried to handle_liquid a non-liquid!";
        debugmsg( "Tried to handle_liquid a non-liquid!" );
        // "canceled by the user" because we *can* not handle it.
        return false;
    }

    if( world_rt == nullptr || world_rt->active_map_context() == nullptr ) {
        return false;
    }
    Character &player_character = const_cast<ccb::sim::WorldRuntime *>( world_rt )->player();
    if( test_mode ) {
        switch( test_mode_spilling_action ) {
            case test_mode_spilling_action_t::spill_all:
                target.pos = player_character.pos_bub();
                target.dest_opt = LD_GROUND;
                return true;
            case test_mode_spilling_action_t::cancel_spill:
                return false;
        }
    }

    ccb::sim::prompts::PromptMenuConfig cfg;
    map &here = const_cast<ccb::sim::WorldRuntime *>( world_rt )->current_map();
    const std::string liquid_name = liquid.display_name( liquid.charges );
    cfg.text = build_liquid_prompt_text( here, liquid_name, source, source_pos, source_veh,
                                         source_mon );

    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    std::vector<std::function<void()>> actions;
    // Allow consuming freshly crafted liquids (no vehicle/map source), matching CBN;
    // still exclude liquids obtained from monsters.
    if( allow_consume && ccb::domains::character::can_consume_as_is( player_character, liquid ) &&
        !source_mon ) {
        menu_opts.push_back( {
            static_cast<int>( menu_opts.size() ), "consume", _( "Consume it" ), true, 'e'
        } );
        actions.emplace_back( [&]() {
            target.dest_opt = LD_CONSUME;
        } );
    }
    // This handles containers found anywhere near the player, including on the map and in vehicle storage.
    menu_opts.push_back( {
        static_cast<int>( menu_opts.size() ), "container", _( "Pour into a container" ), true, 'c'
    } );
    actions.emplace_back( [&]() {
        target.item_loc = item_location();
        ccb::sim::prompts::inv_container_for_into( player_character, liquid, radius, /*avoid=*/source,
                target.item_loc );
        item *const cont = target.item_loc.get_item();

        if( cont == nullptr || cont->is_null() ) {
            ccb::sim::messages::push( player_character.world(),  _( "Never mind." ) );
            return;
        }
        // Sometimes the cont parameter is omitted, but the liquid is still within a container that counts
        // as valid target for the liquid. So check for that.
        if( cont == source || ( !cont->empty() && cont->has_item( liquid ) ) ) {
            ccb::sim::messages::push( player_character.world(),  m_info, _( "That's the same container!" ) );
            return; // The user has intended to do something, but mistyped.
        }
        target.dest_opt = LD_ITEM;
    } );

    append_nearby_liquid_vehicle_and_keg_options( here, player_character, liquid, source_pos,
            source_veh, target, menu_opts, actions );

    menu_opts.push_back( {
        static_cast<int>( menu_opts.size() ), "ground", _( "Pour on the ground" ), true, 'g'
    } );
    actions.emplace_back( [&]() {
        // From infinite source to the ground somewhere else. The target has
        // infinite space and the liquid can not be used from there anyway.
        if( ccb::domains::items::has_infinite_charges( liquid ) && source_pos != nullptr ) {
            ccb::sim::messages::push( player_character.world(),  m_info,
                                      _( "Clearing out the %s would take forever." ), here.name( *source_pos ) );
            return;
        }

        const std::string liqstr = string_format( _( "Pour %s where?" ), liquid_name );

        const std::optional<ccb::protocol::world_coord> target_pos_ =
            ccb::sim::prompts::choose_adjacent_tile( liqstr );
        if( !target_pos_ ) {
            return;
        }
        target.pos = tripoint_bub_ms( target_pos_->x, target_pos_->y, target_pos_->z );

        if( source_pos != nullptr && *source_pos == target.pos ) {
            ccb::sim::messages::push( player_character.world(),  m_info,
                                      _( "That's where you took it from!" ) );
            return;
        }
        if( !here.can_put_items_ter_furn( target.pos ) ) {
            ccb::sim::messages::push( player_character.world(),  m_info, _( "You can't pour there!" ) );
            return;
        }
        target.dest_opt = LD_GROUND;
    } );

    if( ccb::domains::items::rotten( liquid ) && !menu_opts.empty() ) {
        // Pre-select this one as it is the most likely one for rotten liquids
        cfg.initial_selected = static_cast<int>( menu_opts.size() ) - 1;
    }

    if( menu_opts.empty() ) {
        return false;
    }

    while( target.dest_opt == LD_NULL ) {
        const int ret = ccb::sim::prompts::choose_gameplay_menu(
                            "handle_liquid::handle_liquid", cfg, menu_opts );
        if( ret < 0 || static_cast<size_t>( ret ) >= actions.size() ) {
            ccb::sim::messages::push( player_character.world(),  _( "Never mind." ) );
            // Explicitly canceled all options (container, drink, pour).
            return false;
        }

        actions[ret]();
    }
    return true;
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
        if( !target.veh ) {
            return false;
        }
        const auto accepts = [&liquid]( const map &, const vehicle_part & part ) {
            return part.is_tank() && part.can_reload( liquid );
        };
        const units::volume stack = 250_ml / liquid.type->stack_size;
        const std::string title = string_format( _( "Select target tank for <color_%s>%.1fL %s</color>" ),
            get_all_colors().get_name( liquid.color() ),
            round_up( to_liter( liquid.charges * stack ), 1 ), liquid.tname() );
        if( who.world() == nullptr || who.world()->active_map_context() == nullptr ) {
            return false;
        }
        map &here = who.world()->current_map();
        if( const std::optional<int> idx = ccb::sim::prompts::select_vehicle_part_index(
                here, *target.veh, accepts, title ) ) {
            tank = vpart_reference( *target.veh, static_cast<size_t>( *idx ) );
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
        } else {
            if( wr.active_map_context() == nullptr ) {
                return false;
            }
            actor->set_target( wr.current_map(), target.pos );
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

static bool perform_liquid_transfer_for_world( ccb::sim::WorldRuntime &wr, item_location &liquid,
        liquid_dest_opt &target )
{
    map &here = wr.current_map();

    if( !check_liquid( *liquid ) ) {
        // "canceled by the user" because we *can* not handle it.
        return false;
    }

    Character &player_character = wr.player();
    const auto create_actor = [&]() -> std::optional<fill_liquid_activity_actor> {
        fill_liquid_activity_actor actor;
        if( liquid.where() == item_location::type::vehicle )
        {
            const vehicle_cursor *veh_cur = liquid.veh_cursor();
            actor.set_source( veh_cur->veh, veh_cur->part, *liquid );
            return actor;
        } else if( liquid.where() == item_location::type::map )
        {
            actor.set_source( here, liquid.pos_bub( here ), *liquid );
            return actor;
        } else
        {
            return std::nullopt;
        }
    };

    switch( target.dest_opt ) {
        case LD_CONSUME:
            start_item_consumption( player_character, liquid );
            return true;
        case LD_ITEM:
        case LD_VEH:
        case LD_KEG:
        case LD_GROUND:
            return prepare_liquid_transfer( wr, player_character, *liquid, target, create_actor, false );
        case LD_NULL:
        default:
            return false;
    }
}

bool perform_liquid_transfer( item_location &liquid, liquid_dest_opt &target )
{
    ccb::sim::WorldRuntime *const wr =
        const_cast<ccb::sim::WorldRuntime *>( liquid.world() );
    if( wr == nullptr ) {
        return false;
    }
    return perform_liquid_transfer_for_world( *wr, liquid, target );
}

static bool perform_liquid_transfer_for_world( ccb::sim::WorldRuntime &wr, item &liquid,
        const tripoint_bub_ms *const source_pos, const vehicle *const source_veh,
        const int part_num, liquid_dest_opt &target, bool silent )
{
    if( !check_liquid( liquid ) ) {
        // "canceled by the user" because we *can* not handle it.
        return false;
    }

    Character &player_character = wr.player();
    const auto create_actor = [&]() -> std::optional<fill_liquid_activity_actor> {
        fill_liquid_activity_actor actor;
        if( source_veh != nullptr )
        {
            actor.set_source( *source_veh, part_num, liquid );
            return actor;
        } else if( source_pos != nullptr && wr.active_map_context() != nullptr )
        {
            actor.set_source( wr.current_map(), *source_pos, liquid );
            return actor;
        } else
        {
            return std::nullopt;
        }
    };

    switch( target.dest_opt ) {
        case LD_CONSUME: {
            // This liquid is a temporary crafting result, not an item_location.
            // The caller keeps asking about the remainder synchronously.  Queuing
            // an activity here would overwrite every preceding drink activity.
            const int moves = to_moves<int>( ccb::domains::character::get_consume_time( player_character,  liquid ) );
            if( ccb::domains::character::consume( player_character,  liquid ) == trinary::NONE ) {
                return false;
            }
            player_character.mod_moves( -moves );
            return true;
        }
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

bool perform_liquid_transfer( ccb::sim::WorldRuntime &wr, item &liquid,
                              const tripoint_bub_ms *const source_pos,
                              const vehicle *const source_veh, const int part_num,
                              liquid_dest_opt &target, bool silent )
{
    return perform_liquid_transfer_for_world( wr, liquid, source_pos, source_veh, part_num, target,
            silent );
}

// todo: Remove in favor of the item_location version.
bool perform_liquid_transfer( item &liquid, const tripoint_bub_ms *const source_pos,
                              const vehicle *const source_veh, const int part_num,
                              const monster *const source_mon, liquid_dest_opt &target, bool silent )
{
    const ccb::sim::WorldRuntime *const rt =
        source_veh != nullptr ? source_veh->world() :
        ( source_mon != nullptr ? source_mon->world() : nullptr );
    ccb::sim::WorldRuntime *const wr =
        rt != nullptr ? const_cast<ccb::sim::WorldRuntime *>( rt ) :
        // STEP3-LEGACY-WRAPPER (LF-ONLY)
        ( g != nullptr ? &g->runtime() : nullptr );
    if( wr == nullptr ) {
        return false;
    }
    return perform_liquid_transfer_for_world( *wr, liquid, source_pos, source_veh, part_num, target,
            silent );
}

bool can_handle_liquid( const item &liquid, const ccb::sim::WorldRuntime *const world )
{
    if( liquid.made_of_from_type( phase_id::SOLID ) ) {
        dbg( D_ERROR ) << "game:handle_liquid: Tried to handle_liquid a non-liquid!";
        debugmsg( "Tried to handle_liquid a non-liquid!" );
        // "canceled by the user" because we *can* not handle it.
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
    if( liquid_target.dest_opt != LD_NULL ||
        get_liquid_target_for_world( world, liquid, source, radius, source_pos, source_veh,
                                     source_mon, liquid_target ) ) {
        success = perform_liquid_transfer_for_world( *world, liquid, source_pos, source_veh,
                  part_num, liquid_target, silent );
        if( success && ( ( liquid_target.dest_opt == LD_ITEM &&
                           ccb::domains::items::is_watertight_container( *(liquid_target.item_loc) ) ) || liquid_target.dest_opt == LD_KEG ) ) {
            liquid.unset_flag( flag_id( json_flag_FROM_FROZEN_LIQUID ) );
        }
        return success;
    }
    return false;
}

bool handle_liquid( item &liquid, liquid_dest_opt &liquid_target, const item *const source,
                    const int radius,
                    const tripoint_bub_ms *const source_pos,
                    const vehicle *const source_veh, const int part_num,
                    const monster *const source_mon, bool silent )
{
    // WAVE2-CROSS-SHARD
    if( g == nullptr ) {
        return false;
    }
    return handle_liquid( g->runtime().player(), liquid, liquid_target, source, radius,
                          source_pos, source_veh, part_num, source_mon, silent );
}

bool handle_liquid( item_location &liquid, const item *const source, const int radius )
{
    bool success = false;
    if( !can_handle_liquid( *liquid, liquid.world() ) ) {
        return false;
    }
    struct liquid_dest_opt liquid_target;
    if( get_liquid_target( liquid, source, radius, liquid_target ) ) {
        success = perform_liquid_transfer( liquid, liquid_target );
        if( success && ( ( liquid_target.dest_opt == LD_ITEM &&
                           ccb::domains::items::is_watertight_container( *(liquid_target.item_loc) ) ) || liquid_target.dest_opt == LD_KEG ) ) {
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
    return false;
}

liquid_dest_opt query_liquid_target( const Character &who, item &liquid, const item *source,
                                     int radius, bool allow_consume )
{
    liquid_dest_opt target;
    get_liquid_target_for_world( who.world(), liquid, source, radius, nullptr, nullptr, nullptr,
                                 target, allow_consume );
    return target;
}

liquid_dest_opt select_liquid_target( Character &who, item &liquid, const int radius )
{
    liquid_dest_opt target;

    if( !liquid.made_of_from_type( phase_id::LIQUID ) ) {
        dbg( D_ERROR ) << "select_liquid_target: Tried to handle_liquid a non-liquid!";
        debugmsg( "Tried to handle_liquid a non-liquid!" );
        return target;
    }

    if( who.world() == nullptr || who.world()->active_map_context() == nullptr ) {
        return target;
    }

    ccb::sim::prompts::PromptMenuConfig cfg;

    map &here = who.world()->current_map();
    const std::string liquid_name = liquid.display_name( liquid.charges );
    //~ %s: liquid name
    cfg.text = string_format( pgettext( "liquid", "What to do with the %s?" ), liquid_name );

    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    std::vector<std::function<void()>> actions;
    // This handles containers found anywhere near the player, including on the map and in vehicle storage.
    menu_opts.push_back( {
        static_cast<int>( menu_opts.size() ), "container", _( "Select a container" ), true, 'c'
    } );
    actions.emplace_back( [&]() {
        target.item_loc = item_location();
        ccb::sim::prompts::inv_container_for_into( who, liquid, radius, nullptr, target.item_loc );
        item *const cont = target.item_loc.get_item();

        if( cont == nullptr || cont->is_null() ) {
            ccb::sim::messages::push( who.world(),  _( "Never mind." ) );
            return;
        }
        target.dest_opt = LD_ITEM;
    } );

    for( const tripoint_bub_ms &target_pos : here.points_in_radius( who.pos_bub(), 1 ) ) {
        if( !iexamine::has_keg( here, target_pos ) ) {
            continue;
        }
        const std::string dir = direction_name( direction_from( who.pos_bub(), target_pos ) );
        menu_opts.push_back( {
            static_cast<int>( menu_opts.size() ),
            std::to_string( menu_opts.size() ),
            string_format( _( "Select an adjacent keg (%s)" ), dir ), true, -1
        } );
        actions.emplace_back( [ &, target_pos]() {
            target.pos = target_pos;
            target.dest_opt = LD_KEG;
        } );
    }

    if( menu_opts.empty() ) {
        return target;
    }

    while( target.dest_opt == LD_NULL ) {
        const int ret = ccb::sim::prompts::choose_gameplay_menu(
                            "handle_liquid::select_liquid_target", cfg, menu_opts );
        if( ret < 0 || static_cast<size_t>( ret ) >= actions.size() ) {
            ccb::sim::messages::push( who.world(),  _( "Never mind." ) );
            // Explicitly canceled all options (container, drink, pour).
            return target;
        }

        actions[ret]();
    }
    return target;
}

liquid_dest_opt select_liquid_target( item &liquid, const int radius )
{
    // WAVE2-CROSS-SHARD
    if( g == nullptr ) {
        return liquid_dest_opt();
    }
    return select_liquid_target( g->runtime().player(), liquid, radius );
}

} // namespace liquid_handler
