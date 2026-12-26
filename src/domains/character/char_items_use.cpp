#include "activities/activity_tracker.h"
#include "domains/character/world_ui_session.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/craft_command.h"
#include "domains/combat/damage.h"
#include "domains/movement/grab.h"
#include "domains/items/item_source.h"
#include "sim/scripting/domain_script_port.h"
#include "activities/player_activity.h"
#include "domains/combat/ranged.h"
#include "domains/systems/safe_reference.h"
#include "domains/character/sleep.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"

#include "domains/character/character_action_guard.h"
#include "domains/character/character_actions.h"
#include "domains/character/player_session_state.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_reload.h"
#include "domains/character/player_control.h"
#include "sim/world/world_runtime.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor.h"
#include "domains/character/addiction.h"
#include "domains/character/anatomy.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/items/flag.h"
#include "domains/items/gunmod_ui.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/character/morale.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"


static const efftype_id effect_incorporeal( "incorporeal" );

std::vector<item_location> ccb::domains::character::nearby( const Character &char_self,  const
        std::function<bool( const item *, const item * )> &func, int radius )
{
    map &here = char_self.active_map();
    std::vector<item_location> res;

    char_self.visit_items( [&]( const item * e, const item * parent ) {
        if( func( e, parent ) ) {
            res.emplace_back( const_cast<Character &>( char_self ), const_cast<item *>( e ) );
        }
        return VisitResponse::NEXT;
    } );

    for( const map_cursor &cur : map_selector( here, char_self.pos_bub( here ), radius ) ) {
        cur.visit_items( [&]( const item * e, const item * parent ) {
            if( func( e, parent ) ) {
                res.emplace_back( cur, const_cast<item *>( e ) );
            }
            return VisitResponse::NEXT;
        } );
    }

    for( const vehicle_cursor &cur : vehicle_selector( here, char_self.pos_bub( here ), radius ) ) {
        cur.visit_items( [&]( const item * e, const item * parent ) {
            if( func( e, parent ) ) {
                res.emplace_back( cur, const_cast<item *>( e ) );
            }
            return VisitResponse::NEXT;
        } );
    }

    return res;
}


bool Character::can_use( const item &it, const item &context ) const
{
    if( has_effect( effect_incorporeal ) ) {
        add_msg_player_or_npc( m_bad, _( "You can't use anything while incorporeal." ),
                               _( "<npcname> can't use anything while incorporeal." ) );
        return false;
    }
    const item &ctx = !context.is_null() ? context : it;

    if( !ccb::domains::character::meets_requirements( *this,  it, ctx ) ) {
        const std::string unmet( ccb::domains::character::enumerate_unmet_requirements( *this,  it, ctx ) );

        if( &it == &ctx ) {
            //~ %1$s - list of unmet requirements, %2$s - item name.
            add_msg_player_or_npc( m_bad, _( "You need at least %1$s to use this %2$s." ),
                                   _( "<npcname> needs at least %1$s to use this %2$s." ),
                                   unmet, it.tname() );
        } else {
            //~ %1$s - list of unmet requirements, %2$s - item name, %3$s - indirect item name.
            add_msg_player_or_npc( m_bad, _( "You need at least %1$s to use this %2$s with your %3$s." ),
                                   _( "<npcname> needs at least %1$s to use this %2$s with their %3$s." ),
                                   unmet, it.tname(), ctx.tname() );
        }

        return false;
    }

    return true;
}

std::string ccb::domains::character::enumerate_unmet_requirements( const Character &char_self,
        const item &it, const item &context )
{
    std::vector<std::string> unmet_reqs;

    const auto check_req = [ &unmet_reqs ]( const std::string & name, int cur, int req ) {
        if( cur < req ) {
            unmet_reqs.push_back( string_format( "%s %d", name, req ) );
        }
    };

    check_req( _( "strength" ),     char_self.get_str(), ccb::domains::items::get_min_str( it,
               char_self ) );
    check_req( _( "dexterity" ),    char_self.get_dex(), it.type->min_dex );
    check_req( _( "intelligence" ), char_self.get_int(), it.type->min_int );
    check_req( _( "perception" ),   char_self.get_per(), it.type->min_per );

    for( const auto &elem : it.type->min_skills ) {
        check_req( ccb::domains::items::contextualize_skill( context,  elem.first )->name(),
                   static_cast<int>( char_self.get_skill_level( elem.first, context ) ),
                   elem.second );
    }

    return enumerate_as_string( unmet_reqs );
}

std::string ccb::domains::character::enumerate_unmet_requirements( const Character &char_self,
        const item &it )
{
    static const item null_item;
    return ccb::domains::character::enumerate_unmet_requirements( char_self, it, null_item );
}

bool ccb::domains::character::meets_stat_requirements( const Character &char_self,  const item &it )
{
    return char_self.get_str() >= ccb::domains::items::get_min_str( it, char_self ) &&
           char_self.get_dex() >= it.type->min_dex &&
           char_self.get_int() >= it.type->min_int &&
           char_self.get_per() >= it.type->min_per;
}

bool ccb::domains::character::meets_requirements( const Character &char_self,  const item &it,
        const item &context )
{
    const item &ctx = !context.is_null() ? context : it;
    return ccb::domains::character::meets_stat_requirements( char_self,  it ) &&
           char_self.meets_skill_requirements( it.type->min_skills, ctx );
}

bool ccb::domains::character::meets_requirements( const Character &char_self, const item &it )
{
    static const item null_item;
    return ccb::domains::character::meets_requirements( char_self, it, null_item );
}

bool ccb::domains::character::pour_into( Character &char_self,  item_location &container,
        item &liquid, bool ignore_settings,
        bool silent )
{
    if( !liquid.made_of( phase_id::LIQUID ) || liquid.charges <= 0 ) {
        return false;
    }
    rem_cap_return err = rem_cap_return::SUCCESS;
    int max_remaining_capacity = ccb::domains::items::get_remaining_capacity_for_liquid( *( container ),
                                 liquid, char_self, &err );
    // amount of liquid that can be inserted
    int amount = ccb::domains::items::all_pockets_rigid( *( container ) ) ? max_remaining_capacity :
                 std::min( max_remaining_capacity, container.max_charges_by_parent_recursive( liquid ).value() );

    const bool desired_liquid_is_in = container->has_item_with( [&liquid]( const item & it ) {
        return it.typeId() == liquid.typeId();
    } );

    if( err == rem_cap_return::NO_SPACE && desired_liquid_is_in ) {
        char_self.add_msg_if_player( _( "You filled %1$s to the brim with %2$s." ), container->tname(),
                                     liquid.tname() );
        return false;
    }

    switch( err ) {
        case rem_cap_return::CANNOT_REFILL:
            char_self.add_msg_if_player( m_bad, _( "That %s cannot be refilled." ), container->tname() );
            return false;
        case rem_cap_return::BUCKET_FAIL:
            char_self.add_msg_if_player( m_bad, _( "That %s must be on the ground or held to hold contents!" ),
                                         container->tname() );
            return false;
        case rem_cap_return::ANOTHER_LIQUID_INSIDE:
            char_self.add_msg_if_player( m_bad, _( "That %1$s won't hold %2$s." ),
                                         container->tname(), liquid.tname() );
            return false;
        case rem_cap_return::NO_SPACE:
            char_self.add_msg_if_player( m_bad, _( "Your %1$s can't hold any more %2$s." ),
                                         container->tname(), liquid.tname() );
            return false;
        case rem_cap_return::NO_SPACE_IN_PARENT:
            char_self.add_msg_if_player( m_bad, _( "That %s doesn't have room to expand." ),
                                         container->tname() );
            return false;
        default:
            break;
    }

    if( amount <= 0 ) {
        char_self.add_msg_if_player( _( "The %1$s can't expand to fit any more %2$s." ), container->tname(),
                                     liquid.tname() );
        return false;
    }

    // get_remaining_capacity_for_liquid doesn't consider the current amount of liquid
    if( liquid.count_by_charges() ) {
        amount = std::min( amount, liquid.charges );
    }

    // Capacity and refill permission were checked for this container, not its contents.
    const int transferred = ccb::domains::items::fill_with( *( container ),  liquid, amount, false,
                            false, ignore_settings,
                            /*into_bottom=*/false, /*allow_nested=*/false );
    if( transferred <= 0 ) {
        return false;
    }

    if( !silent ) {
        char_self.add_msg_if_player( _( "You pour %1$s into the %2$s." ), liquid.tname(),
                                     container->tname() );
    }

    liquid.charges -= transferred;
    char_self.inventory_state().inv->unsort();

    if( liquid.charges > 0 && !silent ) {
        char_self.add_msg_if_player( _( "There's some left over!" ) );
    }

    char_self.invalidate_weight_carried_cache();

    return true;
}

bool ccb::domains::character::pour_into( const Character &char_self,  const vpart_reference &vp,
        item &liquid )
{
    if( !vp.part().fill_with( liquid ) ) {
        return false;
    }

    //~ $1 - vehicle name, $2 - part name, $3 - liquid type
    char_self.add_msg_if_player( _( "You refill the %1$s's %2$s with %3$s." ),
                                 vp.vehicle().name, vp.part().name(), liquid.type_name() );

    if( liquid.charges > 0 ) {
        char_self.add_msg_if_player( _( "There's some left over!" ) );
    }
    return true;
}

bool Character::invoke_item( item *used, const std::string &method )
{
    return invoke_item( used, method, pos_bub() );
}

bool Character::invoke_item( item *used, const std::string &method, const tripoint_bub_ms &pt,
                             int pre_obtain_moves )
{
    if( mind_.player_session != nullptr && pre_obtain_moves == -1 ) {
        pre_obtain_moves = get_moves();
    }
    return invoke_item( used, method, pt, pre_obtain_moves, nullptr );
}

bool Character::invoke_item( item *used, const std::string &method, const tripoint_bub_ms &pt,
                             int pre_obtain_moves, const item_activation_choices *choices )
{
    if( method.empty() ) {
        return choices && !choices->empty() ? false : invoke_item( used, pt, pre_obtain_moves );
    }
    const character_action_guard lifetime( *this );
    if( !lifetime || !used ||
        ( ( choices || mind_.activity.execution() == activity_execution::authoritative ) &&
          !valid_item_activation_choices( *used, method,
                                          choices ? *choices : item_activation_choices{},
                                          calendar::now( world() ) ) ) ) {
        return false;
    }

    if( used->is_broken() ) {
        add_msg_if_player( m_bad, _( "Your %s was broken and won't turn on." ), used->tname() );
        return false;
    }
    if( !ccb::domains::items::ammo_sufficient( *( used ),  this, method ) ) {
        std::string it_name = used->tname();
        if( ccb::domains::items::uses_firing_requirements( *( used ) ) ) {
            const std::string req = ccb::domains::items::format_consumption_requirements( *( used ),  method );
            add_msg_if_player( m_info, _( "Your %s needs: %s." ), it_name, req );
        } else {
            int ammo_req = ccb::domains::items::ammo_required( *( used ) );
            if( used->has_flag( flag_USE_UPS ) ) {
                add_msg_if_player( m_info,
                                   n_gettext( "Your %s needs %d charge from some UPS.",
                                              "Your %s needs %d charges from some UPS.",
                                              ammo_req ),
                                   it_name, ammo_req );
            } else if( used->has_flag( flag_USES_BIONIC_POWER ) ) {
                add_msg_if_player( m_info,
                                   n_gettext( "Your %s needs %d kJ of bionic power.",
                                              "Your %s needs %d kJ of bionic power.",
                                              ammo_req ),
                                   it_name, ammo_req );
            } else {
                int ammo_rem = used->ammo_remaining( );
                add_msg_if_player( m_info,
                                   n_gettext( "Your %s has %d charge, but needs %d.",
                                              "Your %s has %d charges, but needs %d.",
                                              ammo_rem ),
                                   it_name, ammo_rem, ammo_req );
            }
        }
        set_moves( pre_obtain_moves );
        return false;
    }

    item *actually_used = ccb::domains::items::get_usable_item( *( used ),  method );
    if( actually_used == nullptr ) {
        debugmsg( "Tried to invoke a method %s on item %s, which doesn't have this method",
                  method.c_str(), used->tname() );
        set_moves( pre_obtain_moves );
        return false;
    }
    const auto used_reference = actually_used->get_safe_reference();
    const itype_id used_type = actually_used->typeId();
    map *const here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                      &active_map() : nullptr;
    const auto context =
    here != nullptr ? here->get_context_reference() : decltype( here->get_context_reference() ) {};
    const std::uint64_t activity_generation = mind_.activity.identity_generation();
    std::optional < int > charges_used = actually_used->type->invoke( this, *actually_used,
                                         here, pt, method, choices );
    if( !lifetime || ( here != nullptr && !context ) ) {
        return false;
    }
    if( !charges_used.has_value() ) {
        if( mind_.activity.identity_generation() == activity_generation ) {
            set_moves( pre_obtain_moves );
        }
        return false;
    }

    // Item-use callbacks may retire, move, or transform the cutter. Settle only
    // the original tool, never a replacement occupying its old inventory slot.
    actually_used = used_reference.get();
    if( charges_used.value() == 0 || !actually_used ||
        ( ( method == "salvage" || method == "LUMBER" ) && actually_used->typeId() != used_type ) ) {
        return false;
    }
    ccb::domains::items::activation_consume( *( actually_used ),  charges_used.value(), pt, this );

    if( actually_used->has_flag( flag_SINGLE_USE ) ||
        ccb::domains::items::is_bionic( *( actually_used ) ) ) {
        // For a stackable (count_by_charges) single-use item, only one unit of
        // the stack is spent per activation. Removing the whole item object
        // would destroy the entire stack rather than the single item used.
        if( actually_used->count_by_charges() && actually_used->charges > 1 ) {
            actually_used->charges -= 1;
        } else {
            i_rem( actually_used );
        }
        return true;
    }

    return false;
}

bool ccb::domains::character::consume_charges( Character &char_self,  item &used, int qty )
{
    if( qty < 0 ) {
        debugmsg( "Tried to consume negative charges" );
        return false;
    }

    if( qty == 0 ) {
        return false;
    }

    if( !used.is_tool() && !used.is_food() && !used.is_medication() ) {
        debugmsg( "Tried to consume charges for non-tool, non-food, non-med item" );
        return false;
    }

    if( ccb::domains::items::uses_firing_requirements( used ) ) {
        debugmsg( "consume_charges called on multimag tool %s; caller must use "
                  "consume_tool_uses instead", used.tname() );
        return false;
    }

    // Consume comestibles destroying them if no charges remain
    if( used.is_food() || used.is_medication() ) {
        used.charges -= qty;
        if( used.charges <= 0 ) {
            char_self.i_rem( &used );
            return true;
        }
        return false;
    }

    if( used.is_tool() && !ccb::domains::items::needs_charges_to_use( used ) ) {
        // A stackable (count_by_charges) tool consumes `qty` units from the
        // stack per use; removing the whole item object here would destroy the
        // entire stack instead. Mirror the comestible branch above.
        if( used.count_by_charges() && used.charges > qty ) {
            used.charges -= qty;
            return false;
        }
        if( char_self.has_item( used ) ) {
            char_self.i_rem( &used );
        } else {
            map &here = char_self.active_map();
            map_stack items = here.i_at( char_self.pos_bub() );
            for( item_stack::iterator iter = items.begin(); iter != items.end(); iter++ ) {
                if( &( *iter ) == &used ) {
                    iter = items.erase( iter );
                    break;
                }
            }
        }
        return true;
    }

    map *const here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr )
                      ? &char_self.world()->current_map()
                      : nullptr;
    ccb::domains::items::ammo_consume( used, qty, here,
                                       here != nullptr ? char_self.pos_bub( *here ) : char_self.pos_bub(),
                                       &char_self );
    return false;
}

void ccb::domains::character::use_wielded( Character &char_self )
{
    if( char_self.world() != nullptr && char_self.world()->controls() != nullptr ?
        char_self.world()->controls()->controlled( char_self ) : char_self.has_native_player_control() ) {
        item_location source = char_self.get_wielded_item();
        if( source && source->is_gun() && !source->is_gunmod() ) {
            avatar_action::use_item( char_self, source );
            return;
        }
    }
    if( ccb::sim::WorldRuntime *const wr = char_self.world();
        wr != nullptr && wr->mp_hooks() != nullptr &&
        wr->mp_hooks()->is_client_mode( *wr ) &&
        wr->primary_character() == &char_self ) {
        item_location source = char_self.get_wielded_item();
        std::string method;
        if( source && wr->mp_hooks()->client_activate_item( *wr, source, method, std::nullopt, nullptr ) ) {
            return;
        }
        char_self.use( source, -1, method );
        return;
    }
    char_self.use( -1 );
}

namespace
{
enum class item_use_dispatch_kind {
    tool,
    petfood,
    consumable,
    book,
    custom_use,
    splint,
    relic,
    none
};

item_use_dispatch_kind classify_item_use_dispatch( const item &used )
{
    if( used.is_tool() ) {
        return item_use_dispatch_kind::tool;
    }
    if( used.type->can_use( "PETFOOD" ) ) {
        return item_use_dispatch_kind::petfood;
    }
    if( !used.is_craft() && ( used.is_medication() || ( !used.type->has_use() && used.is_food() ) ) ) {
        return item_use_dispatch_kind::consumable;
    }
    if( used.is_book() ) {
        return item_use_dispatch_kind::book;
    }
    if( used.type->has_use() ) {
        return item_use_dispatch_kind::custom_use;
    }
    if( used.has_flag( flag_SPLINT ) ) {
        return item_use_dispatch_kind::splint;
    }
    if( used.is_relic() ) {
        return item_use_dispatch_kind::relic;
    }
    return item_use_dispatch_kind::none;
}
} // namespace

void Character::use( int inventory_position )
{
    item &used = ccb::domains::character::i_at( *this,  inventory_position );
    item_location loc = item_location( *this, &used );

    use( loc );
}

void Character::use( item_location loc, int pre_obtain_moves, std::string const &method )
{
    map *const here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                      &active_map() : nullptr;

    if( has_effect( effect_incorporeal ) ) {
        add_msg_if_player( m_bad, _( "You can't use anything while incorporeal." ) );
        return;
    }

    // if -1 is passed in we don't want to change moves at all
    if( pre_obtain_moves == -1 ) {
        pre_obtain_moves = get_moves();
    }
    if( !loc ) {
        ccb::sim::messages::push( here != nullptr ? here->world() : world(), m_info,
                                  _( "You don't have that item." ) );
        set_moves( pre_obtain_moves );
        return;
    }

    item &used = *loc;
    inventory_.last_item = used.typeId();

    const bool is_u = world() != nullptr && world()->primary_character() == this;
    if( is_u && used.is_gun() && !used.is_gunmod() && method.empty() &&
        !used.type->has_use() && !ccb::domains::items::has_relic_activation( used ) ) {
        auto &ui = ccb::domains::character::world_ui_session( *world() );
        ui.reopen_gunmod_loc = loc;
        ui.reopen_gunmod_wait = false;
        set_moves( pre_obtain_moves );
        return;
    }

    switch( classify_item_use_dispatch( used ) ) {
        case item_use_dispatch_kind::tool: {
            if( !used.type->has_use() ) {
                add_msg_if_player( _( "You can't do anything interesting with your %s." ), used.tname() );
                set_moves( pre_obtain_moves );
                return;
            }
            invoke_item( &used, method, here != nullptr ? loc.pos_bub( *here ) : tripoint_bub_ms::zero,
                         pre_obtain_moves );
            break;
        }
        case item_use_dispatch_kind::petfood:
        case item_use_dispatch_kind::custom_use:
        case item_use_dispatch_kind::relic:
            invoke_item( &used, method, here != nullptr ? loc.pos_bub( *here ) : tripoint_bub_ms::zero,
                         pre_obtain_moves );
            break;
        case item_use_dispatch_kind::consumable: {
            if( used.is_medication() && !ccb::domains::character::can_use_heal_item( *this,  used ) ) {
                add_msg_if_player( m_bad, _( "Your biology is not compatible with that healing item." ) );
                set_moves( pre_obtain_moves );
                return;
            }

            if( is_u ) {
                const ccb::sim::WorldRuntime *const wr = world();
                const bool client_mode = wr != nullptr && wr->mp_hooks() != nullptr &&
                                         wr->mp_hooks()->is_client_mode( *wr );
                if( !client_mode && !ccb::domains::character::will_eat( *this, used, true ).success() ) {
                    set_moves( pre_obtain_moves );
                    return;
                }
                start_item_consumption( *this, loc );
            } else {
                const time_duration &consume_time = ccb::domains::character::get_consume_time( *this,  used );
                mod_moves( -to_moves < int > ( consume_time ) );
                ccb::domains::character::consume( *this,  loc );
            }
            break;
        }
        case item_use_dispatch_kind::book: {
            // TODO: Handle this with dynamic dispatch.
            if( is_u ) {
                if( loc.is_efile() ) {
                    ccb::domains::character::read_book( *this, loc, loc.parent_item() );
                } else {
                    ccb::domains::character::read_book( *this, loc );
                }
            }
            break;
        }
        case item_use_dispatch_kind::splint: {
            ret_val < void > need_splint = can_wear( *loc );
            if( need_splint.success() ) {
                wear_item( used );
                loc.remove_item();
            } else {
                ccb::sim::messages::push( here != nullptr ? here->world() : world(), m_info,
                                          need_splint.str() );
            }
            break;
        }
        case item_use_dispatch_kind::none: {
            ccb::sim::WorldRuntime *const msg_wr = here != nullptr ? here->world() : world();
            if( !is_armed() ) {
                ccb::sim::messages::push( msg_wr, m_info,
                                          _( "You are not wielding anything you could use." ) );
            } else {
                ccb::sim::messages::push( msg_wr, m_info,
                                          _( "You can't do anything interesting with your %s." ), used.tname() );
            }
            set_moves( pre_obtain_moves );
            break;
        }
    }
}
