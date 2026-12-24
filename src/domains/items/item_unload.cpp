#include "domains/items/item_unload.h"

#include <algorithm>
#include <optional>
#include <utility>
#include <set>

#include "activities/activity_actor_definitions.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/rng.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/items/flag.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/systems/json.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/items/liquid_transfer.h"
#include "domains/map/map_query_ops.h"
#include "domains/systems/messages.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/character.h"

namespace
{
struct pocket_source {
    item *magazine = nullptr;
    item_pocket *integral = nullptr;
    unload_source_option option;
};

std::vector<pocket_source> pocket_sources( item &target )
{
    std::vector<pocket_source> result;
    for( item *mag : ccb::domains::items::magazines_current( target ) ) {
        result.push_back( { mag, nullptr, { mag->uid().get_value(), mag->tname() } } );
    }
    if( ccb::domains::items::uses_firing_requirements( target ) ) {
        for( item_pocket *pocket : ccb::domains::items::get_pockets( target,  []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE );
        } ) ) {
            for( item *ammo : pocket->all_items_top() ) {
                if( ammo->has_flag( flag_CASING ) || !ammo->is_ammo() ) {
                    continue;
                }
                std::string label = ammo->tname();
                if( const pocket_data *data = pocket->get_pocket_data() ) {
                    const std::string name = data->pocket_name.translated();
                    if( !name.empty() || !data->pocket_id.empty() ) {
                        label = string_format( "%s (%s)", label, name.empty() ? data->pocket_id : name );
                    }
                }
                result.push_back( { nullptr, pocket, { ammo->uid().get_value(), label } } );
                break;
            }
        }
    }
    return result;
}

} // namespace

std::vector<item_location> unload_targets( const item_location &root )
{
    if( !root ) {
        return {};
    }
    std::vector<item_location> result{ root };
    if( !root->is_container() ) {
        item_location mutable_root = root;
        for( item *mod : ccb::domains::items::gunmods( *( mutable_root ) ) ) {
            if( ( mod->is_gun() && !mod->has_flag( flag_NO_UNLOAD ) &&
                  ( ccb::domains::items::magazine_current( *( mod ) ) || mod->ammo_remaining() > 0 ||
                    ccb::domains::items::casings_count( *( mod ) ) > 0 ||
                    ccb::domains::items::has_chamber_round( *( mod ) ) ||
                    ccb::domains::items::has_spent_chamber_casing( *( mod ) ) ) ) ||
                ( mod->has_flag( flag_BRASS_CATCHER ) && !ccb::domains::items::is_container_empty( *( mod ) ) ) ) {
                result.emplace_back( root, mod );
            }
        }
    }
    return result;
}

std::vector<unload_source_option> unload_sources( item &target )
{
    std::vector<unload_source_option> result;
    if( !target.is_container() && ( !target.is_magazine() ||
                                    ccb::domains::items::uses_firing_requirements( target ) ) ) {
        for( const pocket_source &source : pocket_sources( target ) ) {
            result.push_back( source.option );
        }
    }
    return result;
}

std::optional<unload_selection> query_unload_selection( const item_location &root,
        bool all_sources )
{
    const auto targets = unload_targets( root );
    if( targets.empty() ) {
        return std::nullopt;
    }
    int picked = 0;
    if( targets.size() > 1 ) {
        std::vector<ccb::protocol::ChoiceOption> options;
        options.reserve( targets.size() );
        for( size_t i = 0; i < targets.size(); ++i ) {
            options.push_back( { std::to_string( i ), targets[i]->tname(), true } );
        }
        const ccb::protocol::ChoiceAnswer *const target_ans = ccb::sim::ChoiceSession::query_active(
                    root.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "item_unload::select_target", _( "Unload what?" ), std::move( options ) ) );
        if( !target_ans || target_ans->cancelled || !target_ans->selected_index ||
            *target_ans->selected_index < 0 ||
            static_cast<size_t>( *target_ans->selected_index ) >= targets.size() ) {
            return std::nullopt;
        }
        picked = *target_ans->selected_index;
    }
    unload_selection result{ targets[picked], {} };
    const auto sources = unload_sources( *result.target );
    if( sources.size() > 1 && !all_sources ) {
        std::vector<ccb::protocol::ChoiceOption> options;
        options.reserve( sources.size() + 1 );
        for( size_t i = 0; i < sources.size(); ++i ) {
            options.push_back( { std::to_string( i ), sources[i].label, true } );
        }
        options.push_back( { std::to_string( sources.size() ), _( "All" ), true } );
        const ccb::protocol::ChoiceAnswer *const src_ans = ccb::sim::ChoiceSession::query_active(
                    root.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "item_unload::select_source", _( "Unload which source?" ),
                        std::move( options ) ) );
        if( !src_ans || src_ans->cancelled || !src_ans->selected_index ||
            *src_ans->selected_index < 0 ||
            static_cast<size_t>( *src_ans->selected_index ) > sources.size() ) {
            return std::nullopt;
        }
        picked = *src_ans->selected_index;
        if( static_cast<size_t>( picked ) < sources.size() ) {
            result.sources.push_back( sources[picked].identity );
            return result;
        }
    }
    for( const unload_source_option &source : sources ) {
        result.sources.push_back( source.identity );
    }
    return result;
}

bool valid_unload_selection( const item_location &root, const unload_selection &selection )
{
    const auto targets = unload_targets( root );
    if( std::find( targets.begin(), targets.end(), selection.target ) == targets.end() ) {
        return false;
    }
    item_location target = selection.target;
    const auto sources = unload_sources( *target );
    if( sources.empty() != selection.sources.empty() ) {
        return false;
    }
    std::set<int64_t> seen;
    for( int64_t identity : selection.sources ) {
        if( !seen.insert( identity ).second || std::none_of( sources.begin(), sources.end(),
        [identity]( const unload_source_option & option ) {
        return option.identity == identity;
    } ) ) {
            return false;
        }
    }
    return true;
}

void visit_unload_liquids( const unload_selection &selection, const time_point &now,
                           const std::function<void( int64_t, const item & )> &visit )
{
    if( !selection.target ) {
        return;
    }
    item_location location = selection.target;
    item &target = *location;
    const auto inspect = [&]( item * ammo ) {
        if( ammo->made_of( phase_id::LIQUID ) && !ammo->has_flag( flag_CASING ) ) {
            visit( ammo->uid().get_value(), *ammo );
        }
    };
    if( target.is_container() || ( target.is_magazine() &&
                                   !ccb::domains::items::uses_firing_requirements( target ) ) ||
        target.has_flag( flag_BRASS_CATCHER ) ) {
        for( pocket_type type : {
                 pocket_type::CONTAINER, pocket_type::MAGAZINE_WELL, pocket_type::MAGAZINE
             } ) {
            for( item *ammo : target.all_items_top( type, true ) ) {
                inspect( ammo );
            }
        }
    } else if( !selection.sources.empty() ) {
        for( const pocket_source &source : pocket_sources( target ) ) {
            if( source.integral && std::find( selection.sources.begin(), selection.sources.end(),
                                              source.option.identity ) != selection.sources.end() ) {
                for( item *ammo : source.integral->all_items_top() ) {
                    inspect( ammo );
                }
            }
        }
    } else if( target.ammo_remaining() > 0 ) {
        item ammo( target.ammo_current(), now, target.ammo_remaining() );
        if( ammo.made_of( phase_id::LIQUID ) ) {
            visit( target.uid().get_value(), ammo );
        }
    }
}

unload_liquid_choice query_liquid_destination( const Character &who, const item &liquid,
        const item *target, int64_t identity, bool allow_consume )
{
    const ccb::sim::WorldRuntime *const wr = who.world();
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( wr ) );
    item preview = liquid;
    const liquid_dest_opt selected = liquid_handler::query_liquid_target( who, preview,
                                     target, 1, allow_consume );
    unload_liquid_choice choice;
    choice.source = identity;
    choice.kind = selected.dest_opt;
    choice.container = capture_item_source( who, selected.item_loc );
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return choice;
    }
    map &here = wr->current_map();
    if( selected.dest_opt == LD_VEH && selected.veh ) {
        std::vector<vpart_reference> tank_parts;
        for( const vpart_reference &vp : selected.veh->get_all_parts() ) {
            const vehicle_part &part = vp.part();
            if( part.is_tank() && &part.get_base() != target && part.can_reload( preview ) ) {
                tank_parts.push_back( vp );
            }
        }
        std::optional<int> tank_idx;
        if( tank_parts.size() == 1 ) {
            tank_idx = static_cast<int>( tank_parts.front().part_index() );
        } else if( tank_parts.size() > 1 ) {
            std::vector<ccb::protocol::ChoiceOption> options;
            options.reserve( tank_parts.size() );
            for( size_t i = 0; i < tank_parts.size(); ++i ) {
                options.push_back( { std::to_string( i ), tank_parts[i].part().name(), true } );
            }
            const ccb::protocol::ChoiceAnswer *const tank_ans = ccb::sim::ChoiceSession::query_active(
                        who.world(),
                        ccb::protocol::ChoiceSpec::select_one(
                            "item_unload::select_tank", _( "Select target tank" ),
                            std::move( options ) ) );
            if( tank_ans && !tank_ans->cancelled && tank_ans->selected_index &&
                *tank_ans->selected_index >= 0 &&
                static_cast<size_t>( *tank_ans->selected_index ) < tank_parts.size() ) {
                tank_idx = static_cast<int>( tank_parts[*tank_ans->selected_index].part_index() );
            }
        }
        if( tank_idx ) {
            choice.vehicle = selected.veh->uid().get_value();
            choice.tank = selected.veh->part( *tank_idx ).get_base().uid().get_value();
        } else {
            choice.kind = LD_NULL;
        }
    } else if( selected.dest_opt == LD_GROUND || selected.dest_opt == LD_KEG ) {
        choice.position = ccb::domains::maps::get_abs( here, selected.pos );
    }
    return choice;
}

void unload_liquid_choice::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "source", source );
    out.member( "kind", static_cast<int>( kind ) );
    out.member( "container", container );
    out.member( "position", position );
    out.member( "vehicle", vehicle );
    out.member( "tank", tank );
    out.end_object();
}

void unload_liquid_choice::deserialize( const JsonObject &object )
{
    object.read( "source", source, true );
    kind = static_cast<liquid_dest>( object.get_int( "kind" ) );
    object.read( "container", container, true );
    object.read( "position", position, true );
    object.read( "vehicle", vehicle, true );
    object.read( "tank", tank, true );
}

bool resolve_liquid_destination( Character &who, const unload_liquid_choice &choice,
                                 const item &source, liquid_dest_opt &destination,
                                 std::optional<int> &tank )
{
    destination = {};
    tank.reset();
    destination.dest_opt = choice.kind;
    if( who.world() == nullptr || who.world()->active_map_context() == nullptr ) {
        return false;
    }
    map &here = who.world()->current_map();
    if( choice.kind == LD_ITEM ) {
        destination.item_loc = resolve_item_source( who, here, choice.container );
        if( !destination.item_loc || &*destination.item_loc == &source ||
            source.has_item( *destination.item_loc ) || destination.item_loc->has_item( source ) ) {
            return false;
        }
    } else if( choice.kind == LD_VEH ) {
        if( choice.tank == source.uid().get_value() ) {
            return false;
        }
        for( const tripoint_bub_ms &pos : ccb::domains::maps::points_in_radius( here, who.pos_bub(), 1 ) ) {
            const optional_vpart_position at = ccb::domains::maps::veh_at( here, pos );
            if( !at || at->vehicle().uid().get_value() != choice.vehicle ) {
                continue;
            }
            vehicle &veh = at->vehicle();
            for( const vpart_reference &part : veh.get_all_parts() ) {
                if( part.part().get_base().uid().get_value() == choice.tank ) {
                    destination.veh = &veh;
                    tank = part.part_index();
                    break;
                }
            }
            break;
        }
        if( !tank ) {
            return false;
        }
    } else if( choice.kind == LD_GROUND || choice.kind == LD_KEG ) {
        destination.pos = ccb::domains::maps::get_bub( here, choice.position );
        if( destination.pos.z() != who.pos_bub().z() ||
            rl_dist( destination.pos, who.pos_bub() ) > 1 ) {
            return false;
        }
    } else {
        return false;
    }
    return true;
}

bool receive_unloaded_item( Character &who, item &output, const item &target,
                            const item *original, const unload_liquid_choices &choices )
{
    if( !choices || !output.made_of( phase_id::LIQUID ) ) {
        return ccb::domains::character::add_or_drop_with_msg( who,  output, output.count_by_charges() &&
                output.charges > 1,
                &target, original );
    }
    const int64_t identity = ( original ? original : &target )->uid().get_value();
    const auto selected = std::find_if( choices->begin(), choices->end(),
    [identity]( const unload_liquid_choice & choice ) {
        return choice.source == identity;
    } );
    if( selected == choices->end() || selected->kind == LD_NULL ) {
        return false;
    }
    liquid_dest_opt destination;
    std::optional<int> tank;
    if( !resolve_liquid_destination( who, *selected, target, destination, tank ) ) {
        return false;
    }
    liquid_handler::transfer_liquid( who, output, destination, tank );
    return output.charges <= 0;
}

bool unload_ammo_pocket( Character &who, item &target, item_pocket &pocket,
                         const std::function<bool( item &, const item & )> &receive )
{
    const auto pockets = ccb::domains::items::get_pockets( target,  []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE );
    } );
    if( !receive || std::find( pockets.begin(), pockets.end(), &pocket ) == pockets.end() ) {
        return false;
    }

    const auto actor_lifetime = who.get_safe_reference();
    const auto target_lifetime = target.get_safe_reference();
    int moved = 0;
    std::optional<item> representative;
    bool complete = true;
    for( item *source : pocket.all_items_top() ) {
        if( source->has_flag( flag_CASING ) || !source->is_ammo() ) {
            continue;
        }
        const auto source_lifetime = source->get_safe_reference();
        const int quantity = source->count_by_charges() ? source->charges : 1;
        if( quantity <= 0 ) {
            continue;
        }
        item dropped = *source;
        if( target.is_filthy() ) {
            dropped.set_flag( flag_FILTHY );
        }
        const bool accepted = receive( dropped, *source );
        if( !actor_lifetime || !target_lifetime || !source_lifetime ) {
            return false;
        }
        const int transferred = accepted ? quantity : source->count_by_charges() ?
                                std::clamp( quantity - dropped.charges, 0, quantity ) : 0;
        if( transferred > 0 ) {
            moved += transferred;
            if( !representative ) {
                representative.emplace( std::move( dropped ) );
            }
            // Settle each transfer immediately: a later cancellation must not
            // leave a second copy of ammo already placed by the receiver.
            if( transferred == quantity ) {
                pocket.remove_item( *source );
            } else {
                source->charges -= transferred;
            }
        }
        if( !accepted ) {
            complete = false;
            break;
        }
    }
    if( moved > 0 ) {
        // item_reload_cost clamps to the supplied stack's charges. The stack
        // passed to the receiver may now be empty or only a partial remainder.
        representative->charges = moved;
        who.mod_moves( -ccb::domains::character::item_reload_cost( who,  target, *representative,
                       moved ) / 2 );
        pocket.on_contents_changed();
        target.on_contents_changed();
        who.invalidate_weight_carried_cache();
    }
    return complete;
}

namespace
{

bool start_container_unload( Character &who, item_location &loc,
                             const item_location &new_container,
                             const unload_liquid_choices &choices )
{
    item &it = *loc;
    if( it.empty() ) {
        ccb::sim::messages::push( who.world(),  m_info, _( "The %s is already empty!" ), it.tname() );
        return false;
    }
    if( !ccb::domains::items::can_unload( it ) ) {
        ccb::sim::messages::push( who.world(),  m_info,
                                  _( "The item can't be unloaded in its current state!" ) );
        return false;
    }

    drop_locations locs;
    int moves = 0;
    item *prev_contained = nullptr;

    for( pocket_type ptype : {
             pocket_type::CONTAINER,
             pocket_type::MAGAZINE_WELL,
             pocket_type::MAGAZINE
         } ) {
        for( item *contained : it.all_items_top( ptype, true ) ) {
            if( new_container == item_location::nowhere ) {
                if( prev_contained && prev_contained->stacks_with( *contained ) ) {
                    moves += std::max( ccb::domains::character::item_handling_cost( who, *contained, true, 0, -1,
                                       true ), 1 );
                } else {
                    moves += ccb::domains::character::item_handling_cost( who, *contained );
                }
                prev_contained = contained;
            } else {
                // redirect to insert actor
                const int count = contained->count_by_charges() ? contained->charges : 1;
                locs.emplace_back( item_location( loc, contained ), count );
            }
        }
    }
    if( new_container == item_location::nowhere ) {
        who.assign_activity( unload_activity_actor( moves, loc, choices ) );
    } else if( !locs.empty() ) {
        start_item_insert( who, new_container, locs, !choices.has_value(), true, choices.has_value() );
    }

    return true;
}

bool validate_unloadable_target( const ccb::sim::WorldRuntime *const world, const item &target )
{
    if( target.has_flag( flag_BRASS_CATCHER ) ) {
        return true;
    }
    if( !target.is_magazine() && !ccb::domains::items::uses_magazine( target ) ) {
        ccb::sim::messages::push( world, m_info, _( "You can't unload a %s!" ), target.tname() );
        return false;
    }

    if( target.has_flag( flag_NO_UNLOAD ) ) {
        if( target.has_flag( flag_RECHARGE ) || target.has_flag( flag_USE_UPS ) ) {
            ccb::sim::messages::push( world, m_info, _( "You can't unload a rechargeable %s!" ),
                                      target.tname() );
        } else {
            ccb::sim::messages::push( world, m_info, _( "You can't unload a %s!" ), target.tname() );
        }
        return false;
    }

    if( !ccb::domains::items::magazine_current( target ) && target.ammo_remaining() <= 0 &&
        ccb::domains::items::casings_count( target ) <= 0 &&
        !ccb::domains::items::has_chamber_round( target ) &&
        !ccb::domains::items::has_spent_chamber_casing( target ) ) {
        if( target.is_tool() ) {
            ccb::sim::messages::push( world, m_info, _( "Your %s isn't charged." ), target.tname() );
        } else {
            ccb::sim::messages::push( world, m_info, _( "Your %s isn't loaded." ), target.tname() );
        }
        return false;
    }
    return true;
}

bool unload_selected_pocket_sources( Character &who, item &target,
                                     const unload_selection &selection,
                                     const unload_liquid_choices &choices )
{
    const auto receive = [&]( item & output, const item *original = nullptr ) {
        return receive_unloaded_item( who, output, target, original, choices );
    };
    const auto sources = pocket_sources( target );
    for( const pocket_source &source : sources ) {
        if( std::find( selection.sources.begin(), selection.sources.end(),
                       source.option.identity ) == selection.sources.end() ) {
            continue;
        }
        if( source.magazine ) {
            item *magazine = source.magazine;
            if( !receive( *magazine, magazine ) ) {
                return false;
            }
            who.mod_moves( -ccb::domains::character::item_reload_cost( who, target, *magazine, -1 ) / 2 );
            target.remove_items_with( [magazine]( const item & candidate ) {
                return &candidate == magazine;
            } );
        } else if( !unload_ammo_pocket( who, target, *source.integral,
        [&]( item & output, const item & original ) {
        return receive( output, &original );
        } ) ) {
            return false;
        }
    }
    return true;
}

enum class chamber_unload_result {
    none,
    unloaded_done,
    aborted,
};

bool should_unload_chamber_for_selection( const item &target, const unload_selection &selection )
{
    if( selection.sources.empty() ) {
        return true;
    }
    const auto all_sources = unload_sources( const_cast<item &>( target ) );
    return all_sources.empty() || selection.sources.size() >= all_sources.size();
}

chamber_unload_result unload_chamber_before_item_unload( Character &who, item &target,
        const unload_selection &selection, const unload_liquid_choices &choices,
        bool &unloaded_chamber )
{
    unloaded_chamber = false;
    if( !target.is_gun() || !should_unload_chamber_for_selection( target, selection ) ) {
        return chamber_unload_result::none;
    }
    bool ejected_spent = false;
    if( ccb::domains::items::has_spent_chamber_casing( target ) ) {
        const itype_id spent = ccb::domains::items::spent_chamber_ammo_id( target );
        ccb::domains::items::set_spent_chamber_casing( target, itype_id::NULL_ID() );
        if( !spent.is_null() && spent->ammo && spent->ammo->casing ) {
            item casing( *spent->ammo->casing );
            who.i_add_or_drop( casing );
        }
        ejected_spent = true;
    }
    if( !ccb::domains::items::has_chamber_round( target ) ) {
        if( ejected_spent && target.ammo_remaining() == 0 &&
            !ccb::domains::items::magazine_current( target ) ) {
            who.invalidate_weight_carried_cache();
            ccb::sim::messages::push( who.world(), _( "You eject the spent casing from your %s." ),
                                      target.tname() );
            who.body_state().recoil = MAX_RECOIL;
            return chamber_unload_result::unloaded_done;
        }
        return chamber_unload_result::none;
    }
    const itype_id chambered = ccb::domains::items::chambered_ammo_id( target );
    item round( chambered, calendar::now( who.world() ), 1 );
    if( target.is_filthy() ) {
        round.set_flag( flag_FILTHY );
    }
    if( !receive_unloaded_item( who, round, target, nullptr, choices ) ) {
        return chamber_unload_result::aborted;
    }
    ccb::domains::items::set_chambered_ammo( target, itype_id::NULL_ID() );
    who.mod_moves( -ccb::domains::character::item_reload_cost( who, target, round, 1 ) / 2 );
    unloaded_chamber = true;
    if( target.ammo_remaining() == 0 && !ccb::domains::items::magazine_current( target ) ) {
        who.invalidate_weight_carried_cache();
        ccb::sim::messages::push( who.world(), _( "You unload your %s." ), target.tname() );
        who.body_state().recoil = MAX_RECOIL;
        return chamber_unload_result::unloaded_done;
    }
    return chamber_unload_result::none;
}

} // namespace

bool start_item_unload( Character &who, item_location loc, const unload_selection &selection,
                        bool bypass_activity, const item_location &new_container,
                        const unload_liquid_choices &choices )
{
    if( !valid_unload_selection( loc, selection ) ||
        ( new_container && !loc->is_container() ) ) {
        return false;
    }
    item &it = *loc;
    // Unload a container consuming moves per item successfully removed
    if( it.is_container() ) {
        return start_container_unload( who, loc, new_container, choices );
    }

    item_location targloc = selection.target;
    item *target = targloc.get_item();
    const auto receive = [&]( item & output, const item *original = nullptr ) {
        return receive_unloaded_item( who, output, *target, original, choices );
    };

    // Next check for any reasons why the item cannot be unloaded
    if( !validate_unloadable_target( who.world(), *target ) ) {
        return false;
    }

    ccb::domains::items::casings_handle( *( target ), [&]( item & e ) {
        return who.i_add_or_drop( e );
    } );
    bool unloaded_chamber = false;
    const chamber_unload_result ch_res = unload_chamber_before_item_unload(
            who, *target, selection, choices, unloaded_chamber );
    if( ch_res == chamber_unload_result::aborted ) {
        return false;
    }
    if( ch_res == chamber_unload_result::unloaded_done ) {
        return true;
    }
    ( void )unloaded_chamber;

    who.invalidate_weight_carried_cache();

    // is_magazine() includes guns/tools with integral MAGAZINE pockets. Their
    // multi-source selection must not be preempted by ordinary magazine unload.
    if( target->is_magazine() && !ccb::domains::items::uses_firing_requirements( *( target ) ) ) {
        if( bypass_activity ) {
            unload_activity_actor::unload( who, targloc, choices );
        } else {
            int mv = 0;
            for( const item *content : target->all_items_top() ) {
                // We use the same cost for both reloading and unloading
                mv += ccb::domains::character::item_reload_cost( who, it, *content, content->charges );
            }
            if( ccb::domains::items::is_ammo_belt( it ) ) {
                // Disassembling ammo belts is easier than assembling them
                mv /= 2;
            }
            who.assign_activity( unload_activity_actor( mv, targloc, choices ) );
        }
        return true;

    } else if( !selection.sources.empty() ) {
        if( !unload_selected_pocket_sources( who, *target, selection, choices ) ) {
            return false;
        }

    } else if( target->ammo_remaining() ) {
        int qty = target->ammo_remaining();

        // Construct a new ammo item and try to drop it
        item ammo( target->ammo_current(), calendar::now( who.world() ), qty );
        if( target->is_filthy() ) {
            ammo.set_flag( flag_FILTHY );
        }

        if( ammo.made_of_from_type( phase_id::LIQUID ) ) {
            if( !receive( ammo ) ) {
                qty -= ammo.charges; // only handled part (or none) of the liquid
            }
            if( qty <= 0 ) {
                return false; // no liquid was moved
            }

        } else if( !receive( ammo ) ) {
            return false;
        }

        // If successful remove appropriate qty of ammo consuming half as much time as required to load it
        who.mod_moves( -ccb::domains::character::item_reload_cost( who, *target, ammo, qty ) / 2 );

        target->ammo_set( target->ammo_current(), target->ammo_remaining() - qty );
    } else if( target->has_flag( flag_BRASS_CATCHER ) ) {
        // Container completion may relocate or invalidate the source. Do not
        // access its gunmod pointer after handling changed contents.
        who.body_state().recoil = MAX_RECOIL;
        unload_activity_actor::unload( who, targloc, choices );
        return true;
    }

    // Turn off any active tools
    if( target->is_tool() && target->active && target->ammo_remaining() == 0 ) {
        target->deactivate( &who );
    }

    ccb::sim::messages::push( who.world(),  _( "You unload your %s." ), target->tname() );

    if( it.has_flag( flag_MAG_DESTROY ) && it.ammo_remaining() == 0 ) {
        loc.remove_item();
    }

    who.body_state().recoil = MAX_RECOIL;

    return true;
}
