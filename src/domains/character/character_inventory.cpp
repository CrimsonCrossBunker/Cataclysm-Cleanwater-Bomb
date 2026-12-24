#include <algorithm>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/item_source.h"
#include "domains/items/item_move.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/items/gun_mode.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_unload.h"
#include "domains/systems/json.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/map.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/morale.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pickup.h"
#include "sim/world/world_session_hooks.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/profession.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle.h"


static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

void ccb::domains::character::handle_contents_changed( Character &char_self,
        const std::vector<item_location> &containers )
{
    if( containers.empty() ) {
        return;
    }

    class item_loc_with_depth
    {
        public:
            // NOLINTNEXTLINE(google-explicit-constructor)
            item_loc_with_depth( const item_location &_loc )
                : _loc( _loc ) {
                item_location ancestor = _loc;
                while( ancestor.has_parent() ) {
                    ++_depth;
                    ancestor = ancestor.parent_item();
                }
            }

            const item_location &loc() const {
                return _loc;
            }

            int depth() const {
                return _depth;
            }

        private:
            item_location _loc;
            int _depth = 0;
    };

    class sort_by_depth
    {
        public:
            bool operator()( const item_loc_with_depth &lhs, const item_loc_with_depth &rhs ) const {
                return lhs.depth() < rhs.depth();
            }
    };

    std::multiset<item_loc_with_depth, sort_by_depth> sorted_containers(
        containers.begin(), containers.end() );
    ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &m = wr->current_map();

    // unseal and handle containers, from innermost (max depth) to outermost (min depth)
    // so inner containers are always handled before outer containers are possibly removed.
    while( !sorted_containers.empty() ) {
        item_location loc = std::prev( sorted_containers.end() )->loc();
        sorted_containers.erase( std::prev( sorted_containers.end() ) );
        if( !loc ) {
            debugmsg( "invalid item location" );
            continue;
        }
        loc->on_contents_changed();
        const bool handle_drop = loc.where() != item_location::type::map && !char_self.is_wielding( *loc );
        bool drop_unhandled = false;
        for( item_pocket *const pocket : ccb::domains::items::get_container_pockets( *( loc ) ) ) {
            if( pocket && !pocket->sealed() ) {
                // pockets are unsealed but on_contents_changed is not called
                // in contents_change_handler::unseal_pocket_containing
                pocket->on_contents_changed();
            }
            if( pocket && handle_drop && pocket->will_spill() ) {
                // the pocket's contents (with a larger depth value) are not
                // inside `sorted_containers` and can be safely disposed of.
                pocket->handle_liquid_or_spill( char_self, /*avoid=*/&*loc );
                // drop the container instead if canceled.
                if( !pocket->empty() ) {
                    // drop later since we still need to access the container item
                    drop_unhandled = true;
                    // canceling one pocket cancels spilling for the whole container
                    break;
                }
            }
        }

        if( loc.has_parent() ) {
            item_location parent_loc = loc.parent_item();
            item_loc_with_depth parent( parent_loc );
            item_pocket *const pocket = loc.parent_pocket();
            pocket->unseal();
            bool exists = false;
            auto it = sorted_containers.lower_bound( parent );
            for( ; it != sorted_containers.end() && it->depth() == parent.depth(); ++it ) {
                if( it->loc() == parent_loc ) {
                    exists = true;
                    break;
                }
            }
            if( !exists ) {
                sorted_containers.emplace_hint( it, parent );
            }
        }

        if( drop_unhandled ) {
            // We can drop the unhandled container now since the container and
            // its contents (with a larger depth) are not inside `sorted_containers`.
            char_self.add_msg_player_or_npc(
                _( "To avoid spilling its contents, you set your %1$s on the %2$s." ),
                _( "To avoid spilling its contents, <npcname> sets their %1$s on the %2$s." ),
                loc->display_name(), m.name( char_self.pos_bub() )
            );
            item it_copy( *loc );
            loc.remove_item();
            // target item of `loc` is invalidated and should not be used from now on
            m.add_item_or_charges( char_self.pos_bub(), it_copy );
        }
    }
}



void Character::drop( item_location loc, const tripoint_bub_ms &where )
{
    drop( { std::make_pair( loc, loc->count() ) }, where );
    ccb::domains::character::invalidate_inventory_validity_cache( *this );
}

void Character::drop( const drop_locations &what, const tripoint_bub_ms &target,
                      bool stash )
{
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();

    if( what.empty() ) {
        return;
    }
    ccb::domains::character::invalidate_leak_level_cache( *this );
    const optional_vpart_position vpos = here.veh_at( target );
    const std::optional<vpart_reference> vp = vpos.cargo();
    if( !stash && vp.has_value() &&
        vpos->vehicle().is_tile_cargo_locked_from( here, target, this ) ) {
        add_msg_player_or_npc( m_info, _( "That compartment is locked!" ),
                               _( "<npcname> can't place items here!" ) );
        return;
    }
    if( rl_dist( pos_bub(), target ) > 1 || !( stash || here.can_put_items( target ) )
        || ( vp.has_value() && vp->part().is_cleaner_on() ) ) {
        add_msg_player_or_npc( m_info, _( "You can't place items here!" ),
                               _( "<npcname> can't place items here!" ) );
        return;
    }

    if( !stash && submit_client_item_move( *this, what, target,
                                           item_move_destination::prefer_cargo, true ) ) {
        return;
    }
    const tripoint_rel_ms placement = target - pos_bub();
    std::vector<drop_or_stash_item_info> items;
    size_t idx = 0;
    for( const drop_location &item_pair : what ) {
        const size_t cur_idx = idx++;
        if( wr->primary_avatar() != nullptr && this == &wr->u() &&
            vp.has_value() && ccb::domains::items::is_bucket_nonempty( *( item_pair.first ) ) ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        wr, ccb::protocol::ChoiceSpec::confirm(
                            "character_inventory::spill_contents_" + std::to_string( cur_idx ),
                            string_format( _( "The %s would spill if stored there.  Remove its contents first?" ),
                                           item_pair.first->tname() ), false ) );
            if( ans == nullptr ) {
                if( ccb::sim::active_choice_session( wr ) != nullptr &&
                    ccb::sim::active_choice_session( wr )->has_pending_choice() ) {
                    return;
                }
                continue;
            }
            if( !ans->confirmed ) {
                continue;
            }
        }
        if( can_drop( *item_pair.first ).success() ) {
            items.emplace_back( item_pair.first, item_pair.second );
        }
    }
    if( stash ) {
        assign_activity( stash_activity_actor( items, placement ) );
    } else {
        assign_activity( drop_activity_actor( items, placement, /* force_ground = */ false ) );
    }
}

void Character::pick_up( const drop_locations &what )
{
    ccb::sim::WorldRuntime *const wr = world();
    if( wr != nullptr && wr->mp_hooks() != nullptr &&
        wr->mp_hooks()->is_client_mode( *wr ) &&
        wr->primary_avatar() != nullptr && this == &wr->u() ) {
        Pickup::selection selection;
        for( const auto &[location, quantity] : what ) {
            selection.targets.push_back( location );
            selection.quantities.push_back( quantity );
        }
        wr->mp_hooks()->client_request_pickup( *wr, selection );
        return;
    }
    Pickup::pick_info pick_info = Pickup::pick_info();
    pick_up( what, pick_info );
}

void Character::pick_up( const drop_locations &what, Pickup::pick_info &info )
{
    if( what.empty() ) {
        return;
    }
    ccb::domains::character::invalidate_leak_level_cache( *this );
    //todo: refactor pickup_activity_actor to just use drop_locations, also rename drop_locations
    std::vector<item_location> items;
    std::vector<int> quantities;
    items.reserve( what.size() );
    quantities.reserve( what.size() );
    for( const drop_location &dl : what ) {
        items.emplace_back( dl.first );
        quantities.emplace_back( dl.second );
    }

    inventory_.last_item = item( *items.back() ).typeId();
    assign_activity( pickup_activity_actor( items, quantities, pos_bub(), false, info ) );
}

invlets_bitset ccb::domains::character::allocated_invlets( const Character &char_self )
{
    invlets_bitset invlets = char_self.inventory_state().inv->allocated_invlets();

    char_self.visit_items( [&invlets]( item * i, item * ) -> VisitResponse {
        invlets.set( i->invlet );
        return VisitResponse::NEXT;
    } );

    invlets[0] = false;

    return invlets;
}

bool ccb::domains::character::has_active_item( const Character &char_self,  const itype_id &id )
{
    return char_self.has_item_with( [id]( const item & it ) {
        return it.active && it.typeId() == id;
    } );
}

ret_val<void> Character::can_drop( const item &it ) const
{
    if( it.has_flag( flag_NO_UNWIELD ) || it.has_flag( flag_INTEGRATED ) ) {
        return ret_val<void>::make_failure( _( "You cannot drop your %s." ), it.tname() );
    }
    return ret_val<void>::make_success();
}

void ccb::domains::character::drop_invalid_inventory( Character &char_self )
{
    ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();

    if( char_self.inventory_state().cache_inventory_is_valid ) {
        return;
    }
    bool dropped_liquid = false;
    for( const std::list<item> *stack : char_self.inventory_state().inv->const_slice() ) {
        const item &it = stack->front();
        if( it.made_of( phase_id::LIQUID ) ) {
            dropped_liquid = true;
            here.add_item_or_charges( char_self.pos_bub( here ), it );
            // must be last
            char_self.i_rem( &it );
        }
    }
    if( dropped_liquid ) {
        char_self.add_msg_if_player( m_bad, _( "Liquid from your inventory has leaked onto the ground." ) );
    }

    item_location weap = char_self.get_wielded_item();
    if( weap ) {
        weap.overflow( here );
    }
    char_self.inventory_state().worn.overflow( char_self );
    char_self.inventory_state().cache_inventory_is_valid = true;
}

namespace
{
struct native_disposition {
    item_disposition choice;
    dispose_option option;
};

void append_disposition( std::vector<native_disposition> &options,
                         item_disposition choice, dispose_option option )
{
    options.push_back( { std::move( choice ), std::move( option ) } );
}

static void append_holster_dispositions( std::vector<native_disposition> &opts,
        const std::vector<item *> &worn_items, item_location obj, Character &guy )
{

    for( item *entry : worn_items ) {
        item &e = *entry;
        // check for attachable subpockets first (the parent item may be defined as a holster)
        if( e.get_contents().has_additional_pockets() &&
            ccb::domains::items::can_contain( e,  *obj ).success() ) {
            append_disposition( opts, item_disposition{ "container", e.uid().get_value(), 0 }, dispose_option{
                string_format( _( "Store in %s" ), e.tname() ), true, e.invlet,
                ccb::domains::character::item_store_cost( guy,  *obj, e, false, ccb::domains::items::insert_cost( e,  *obj ) ),
                [&guy, &e, obj] {
                    item &it = *item_location( obj );
                    guy.store( e, it, false, ccb::domains::items::insert_cost( e,  it ), pocket_type::CONTAINER, true );
                    return !guy.has_item( it );
                }
            } );
            int pkt_idx = 0;
            for( const item *it : e.get_contents().get_added_pockets() ) {
                item_pocket *con = const_cast<item_pocket *>( e.get_contents().get_added_pocket( pkt_idx++ ) );
                if( !con || !con->can_contain( *obj ).success() ) {
                    continue;
                }
                append_disposition( opts, item_disposition{ "pocket", e.uid().get_value(), it->uid().get_value() },
                dispose_option{
                    string_format( "  >%s", it->tname() ), true, it->invlet,
                    ccb::domains::character::item_store_cost( guy,  *obj, *it, false, ccb::domains::items::insert_cost( *( it ),  *obj ) ),
                    [&guy, it, con, obj] {
                        item &i = *item_location( obj );
                        guy.store( con, i, false, ccb::domains::items::insert_cost( *( it ),  i ) );
                        return !guy.has_item( i );
                    }
                } );
            }
        } else if( ccb::domains::items::can_holster( e,  *obj ) ) {
            const iuse_actor *ptr = e.type->get_use( "holster" )->get_actor_ptr();
            append_disposition( opts, item_disposition{ "holster", e.uid().get_value(), 0 }, dispose_option{
                string_format( _( "Store in %s" ), e.tname() ), true, e.invlet,
                ccb::domains::character::item_store_cost( guy,  *obj, e, false, ccb::domains::items::insert_cost( e,  *obj ) ),
                [&guy, ptr, &e, obj] {
                    // *obj by itself attempts to use the const version of the operator (in gcc9),
                    // so construct a new item_location which allows using the non-const version
                    return ptr->store( guy, e, *item_location( obj ) );
                }
            } );
        }
    }
}


std::vector<native_disposition> item_disposition_options( Character &who, item_location obj )
{
    std::vector<native_disposition> opts;
    if( !obj ) {
        return opts;
    }
    Character *owner = &who;
    const bool bucket = ccb::domains::items::will_spill( *( obj ) ) &&
                        !ccb::domains::items::is_container_empty( *( obj ) );

    append_disposition( opts, item_disposition{ "inventory", 0, 0 }, dispose_option{
        bucket ? _( "Spill contents and store in inventory" ) : _( "Store in inventory" ),
        ccb::domains::character::can_stash( *( owner ),  *obj ), '1',
        ccb::domains::character::item_handling_cost( *( owner ),  *obj ),
        [owner, bucket, obj]() mutable {
            if( bucket && !ccb::domains::items::spill_open_pockets( *( obj ),  *owner, obj.get_item() ) )
            {
                return false;
            }

            owner->mod_moves( -ccb::domains::character::item_handling_cost( *( owner ),  *obj ) );
            craft_relocated( owner->i_add( *obj, true, &*obj, &*obj ) );
            obj.remove_item();
            return true;
        }
    } );

    append_disposition( opts, item_disposition{ "drop", 0, 0 }, dispose_option{
        _( "Drop item" ), true, '2', 0, [owner, obj]() mutable {
            put_into_vehicle_or_drop( *owner, item_drop_reason::deliberate, { *obj } );
            obj.remove_item();
            return true;
        }
    } );

    append_disposition( opts, item_disposition{ "wear", 0, 0 }, dispose_option{
        bucket ? _( "Spill contents and wear item" ) : _( "Wear item" ),
        owner->can_wear( *obj ).success(), '3', ccb::domains::character::item_wear_cost( *( owner ),  *obj ),
        [owner, bucket, obj]() mutable {
            if( bucket && !ccb::domains::items::spill_contents( *( obj ),  *owner ) )
            {
                return false;
            }

            item it = *obj;
            obj.remove_item();
            const std::optional<std::list<item>::iterator> worn_it = owner->wear_item( it );
            if( worn_it )
            {
                craft_relocated( item_location( *owner, & **worn_it ) );
            }
            return !!worn_it;
        }
    } );


    std::vector<item *> worn_items;
    for( item_location candidate : ccb::domains::character::top_items_loc( who ) ) {
        if( who.is_worn( *candidate ) ) {
            worn_items.push_back( candidate.get_item() );
        }
    }
    append_holster_dispositions( opts, worn_items, obj, who );
    return opts;
}
std::optional<item_disposition> resolve_disposition_answer(
    const ccb::protocol::ChoiceAnswer *const ans,
    const std::vector<ccb::protocol::ChoiceOption> &choice_opts,
    const std::vector<native_disposition> &opts )
{
    if( ans == nullptr || ans->cancelled ) {
        return std::nullopt;
    }
    std::optional<size_t> chosen_idx;
    if( ans->selected_index && *ans->selected_index >= 0 ) {
        chosen_idx = static_cast<size_t>( *ans->selected_index );
    } else if( !ans->selected_id.empty() ) {
        for( size_t i = 0; i < choice_opts.size(); ++i ) {
            if( choice_opts[i].id == ans->selected_id ) {
                chosen_idx = i;
                break;
            }
        }
    }
    if( chosen_idx && *chosen_idx < opts.size() && opts[*chosen_idx].option.enabled ) {
        return opts[*chosen_idx].choice;
    }
    return std::nullopt;
}
} // namespace

void outfit::holster_opts( std::vector<dispose_option> &opts, item_location obj, Character &guy )
{
    std::vector<item *> worn_items;
    for( item &entry : worn ) {
        worn_items.push_back( &entry );
    }
    std::vector<native_disposition> choices;
    append_holster_dispositions( choices, worn_items, obj, guy );
    for( auto &choice : choices ) {
        opts.push_back( std::move( choice.option ) );
    }
}

std::optional<item_disposition> query_item_disposition( Character &who, item_location obj,
        const std::string &prompt )
{
    if( ( test_mode && ccb::sim::active_choice_session( who.world() ) == nullptr ) || !obj ) {
        return std::nullopt;
    }
    std::string header_text = prompt.empty() ? string_format( _( "Dispose of %s" ),
                              obj->tname() ) : prompt;
    auto opts = item_disposition_options( who, obj );
    int w = utf8_width( header_text, true ) + 4;
    for( const native_disposition &candidate : opts ) {
        const dispose_option &e = candidate.option;
        w = std::max( w, utf8_width( e.prompt, true ) + 4 );
    }
    for( native_disposition &candidate : opts ) {
        dispose_option &e = candidate.option;
        e.prompt += std::string( w - utf8_width( e.prompt, true ), ' ' );
    }

    header_text.insert( 0, 2, ' ' ); // add space for UI hotkeys
    header_text += std::string( w + 2 - utf8_width( header_text, true ), ' ' );
    header_text += _( " | Moves  " );

    int index = 0;
    std::vector<ccb::protocol::ChoiceOption> choice_opts;
    choice_opts.reserve( opts.size() );
    for( const native_disposition &candidate : opts ) {
        const dispose_option &e = candidate.option;
        choice_opts.push_back( {
            std::to_string( index ),
            string_format( e.enabled ? "%s | %-7d" : "%s |", e.prompt, e.moves ),
            e.enabled
        } );
        index++;
    }

    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                who.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "character_inventory::query_item_disposition", header_text,
                    choice_opts, true ) );
    return resolve_disposition_answer( ans, choice_opts, opts );
}

bool valid_item_disposition( Character &who, item_location object,
                             const item_disposition &choice )
{
    for( const native_disposition &candidate : item_disposition_options( who, object ) ) {
        if( candidate.choice == choice && candidate.option.enabled ) {
            return true;
        }
    }
    return false;
}

bool execute_item_disposition( Character &who, item_location object,
                               const item_disposition &choice )
{
    for( const native_disposition &candidate : item_disposition_options( who, object ) ) {
        if( candidate.choice == choice && candidate.option.enabled ) {
            return candidate.option.action();
        }
    }
    return false;
}

bool Character::dispose_item( item_location &&obj, const std::string &prompt )
{
    const auto choice = query_item_disposition( *this, obj, prompt );
    return choice && execute_item_disposition( *this, obj, *choice );
}



void ccb::domains::character::toolmod_add( Character &char_self,  item_location tool,
        item_location mod )
{
    if( !tool || !mod ) {
        debugmsg( "Tried toolmod installation but mod/tool not available" );
        return;
    }
    const ret_val<void> installation_check = iuse::can_attach_toolmod( mod, tool.get_item() );
    if( !installation_check.success() ) {
        char_self.add_msg_if_player( m_info, "%s", installation_check.str() );
        return;
    }
    // first check at least the minimum requirements are met
    if( !char_self.has_trait( trait_DEBUG_HS ) && !char_self.can_use( *mod, *tool ) ) {
        return;
    }

    if( ccb::domains::items::is_irremovable( *( mod ) ) ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    char_self.world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "character_inventory::toolmod_add",
                        string_format( _( "Permanently install your %1$s in your %2$s?" ),
                                       colorize( mod->tname(), ccb::domains::items::color_in_inventory( *( mod ), &char_self ) ),
                                       colorize( tool->tname(), ccb::domains::items::color_in_inventory( *( tool ), &char_self ) ) ),
                        false ) );
        if( ans == nullptr || !ans->confirmed ) {
            if( ans != nullptr || ccb::sim::active_choice_session( char_self.world() ) == nullptr ) {
                char_self.add_msg_if_player( _( "Never mind." ) );
            }
            return; // player canceled installation
        }
    }

    char_self.assign_activity( toolmod_add_activity_actor( 1_minutes, tool, mod ) );
}
