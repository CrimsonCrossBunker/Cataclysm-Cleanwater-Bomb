#include "activities/activity_actor.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "activities/actor_defs_build_camp.h"
#include "activities/activity_item_handling.h"
#include "activities/actor_defs_tools_medical.h"
#include "activities/actor_defs_vehicle_leisure.h"
#include "activities/actor_defs_zone_multi.h"

#include "domains/systems/cata_scope_helpers.h"
#include <cstddef>
#include <list>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

#include "domains/character/avatar_action.h"
#include "domains/character/character_action_guard.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/crafting/craft_command.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/items/gunmod_ui.h"
#include "domains/items/item_pocket.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/rng.h"
#include "sim/world/world_session_hooks.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/iuse/iuse.h"
#include "domains/game/sim_world.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const activity_id ACT_GUNMOD_ADD( "ACT_GUNMOD_ADD" );
static const activity_id ACT_WEAR( "ACT_WEAR" );
static const itype_id itype_detergent( "detergent" );
static const itype_id itype_liquid_soap( "liquid_soap" );
static const itype_id itype_soap( "soap" );
static const itype_id itype_water( "water" );
static const itype_id itype_water_clean( "water_clean" );
static const morale_type morale_haircut( "morale_haircut" );
static const morale_type morale_shave( "morale_shave" );

void outfit_swap_actor::start( player_activity &act, Character &who )
{
    if( !who.is_wielding( *outfit_item ) && !who.wield( *outfit_item ) ) {
        who.add_msg_if_player( m_warning,
                               _( "You'll need the outfit in your hands before you can change outfits." ) );
        act.set_to_null();
        return;
    }
    if( !outfit_item ) { // if we wielded it in the last if, it's invalidated and reacquired here
        outfit_item = who.get_wielded_item();
    }
    item fake_storage( outfit_item->typeId() );
    for( const item_location &worn_item : ccb::domains::character::get_visible_worn_items( who ) ) {
        act.moves_total += ccb::domains::character::item_handling_cost( who,  *worn_item ); // Cost of taking it off
        act.moves_total += ccb::domains::character::item_store_cost( who,  *worn_item, fake_storage ); // And putting it away
    }
    for( const item *clothing : outfit_item->all_items_top() ) {
        auto ret = who.can_wear( *clothing );
        // Note this is checking if we can put something new on, but it might conflict with our current clothing, causing a
        // spurious failure. Maybe we should strip the player first?
        if( ret.success() ) {
            act.moves_total += ccb::domains::character::item_wear_cost( who,  *clothing );
        } else {
            act.moves_total += ccb::domains::character::item_retrieve_cost( who,  *clothing, *outfit_item );
            // Dropping takes no time? So I guess that's all we need
        }
    }
    act.moves_left = act.moves_total;
}

void outfit_swap_actor::finish( player_activity &act, Character &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    map &here = who.world()->current_map();
    // First, make a new outfit and shove all our existing clothes into it.
    item new_outfit( outfit_item->typeId() );
    item_location ground = here.add_item_or_charges_ret_loc( who.pos_bub(), new_outfit, true );
    if( !ground ) {
        debugmsg( "Failed to swap outfits during outfit_swap_actor::finish" );
        act.set_to_null();
        return;
    }
    // Taken-off items are put in this temporary list, then naturally deleted from the world when the function returns.
    std::list<item> it_list;
    for( item_location &worn_item : ccb::domains::character::top_items_loc( who ) ) {
        if( !static_cast<bool>( worn_item ) ) {
            //Due to the eoc triggered who.takeoff, the item may become invalid.
            continue;
        }
        // Copy is intentional: who.takeoff below may invalidate worn_item.
        // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
        item outfit_component( *worn_item );
        std::size_t old_it_list_size = it_list.size();
        if( who.takeoff( worn_item, &it_list ) && it_list.size() > old_it_list_size ) {
            ccb::domains::items::force_insert_item( *(ground),  outfit_component, pocket_type::CONTAINER );
        }
    }

    // Now we have to take clothes out of the one we activated
    for( item *component : outfit_item->all_items_top() ) {
        auto ret = who.can_wear( *component );
        if( ret.success() ) {
            item_location new_clothes( who, component );
            who.wear( new_clothes );
        } else {
            // For some reason we couldn't wear this item. Maybe the player mutated in the meanwhile, but
            // drop the item instead of deleting it.
            here.add_item( who.pos_bub(), *component );
        }
    }

    who.i_rem( outfit_item.get_item() );

    // Now we just did a whole bunch of wearing and taking off at once, but we had already paid that movecost by doing the activity
    // So we reset our moves
    who.set_moves( 0 );
    // TODO: Granularize this and allow resumable swapping if you were interrupted during the activity

    act.set_to_null();
}

void outfit_swap_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "outfit_item", outfit_item );
    jsout.end_object();
}

std::unique_ptr<activity_actor> outfit_swap_actor::deserialize( JsonValue &jsin )
{
    outfit_swap_actor actor( {} );

    JsonObject data = jsin.get_object();

    data.read( "outfit_item", actor.outfit_item );
    return actor.clone();
}

void shave_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( 5_minutes );
    act.moves_left = act.moves_total;
}

void shave_activity_actor::finish( player_activity &act, Character &who )
{
    who.add_msg_if_player( _( "You open up your kit and shave." ) );
    who.add_morale( morale_shave, 8, 8, 240_minutes, 3_minutes );
    act.set_to_null();
}

void shave_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.write_null();
}

std::unique_ptr<activity_actor> shave_activity_actor::deserialize( JsonValue & )
{
    return shave_activity_actor().clone();
}

void haircut_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( 30_minutes );
    act.moves_left = act.moves_total;
}

static bool equip_has_pending_choice( const ccb::sim::WorldRuntime *const rt ) noexcept
{
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( rt );
    return cs != nullptr && cs->has_pending_choice();
}

void haircut_activity_actor::finish( player_activity &act, Character &who )
{
    if( who.world() != nullptr && &who == who.world()->primary_character() ) {
        const std::vector<ccb::protocol::ChoiceOption> options = {
            { "hair", _( "Change hairstyle" ), true },
            { "facial_hair", _( "Change facial hairstyle" ), true },
        };
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    who.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "p2_equipment_mods::haircut_finish", _( "Change what?" ), options, true ) );
        if( equip_has_pending_choice( who.world() ) ) {
            return;
        }
        if( ans != nullptr && !ans->cancelled ) {
            if( ans->selected_id == "hair" || ( ans->selected_index && *ans->selected_index == 0 ) ) {
                ccb::domains::character::customize_appearance( who, customize_appearance_choice::HAIR );
            } else if( ans->selected_id == "facial_hair" ||
                       ( ans->selected_index && *ans->selected_index == 1 ) ) {
                ccb::domains::character::customize_appearance( who, customize_appearance_choice::HAIR_F );
            }
            if( equip_has_pending_choice( who.world() ) ) {
                return;
            }
        }
    }
    who.add_msg_if_player( _( "You give your hair a trim." ) );
    who.add_morale( morale_haircut, 3, 3, 480_minutes, 3_minutes );
    act.set_to_null();
}

void haircut_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.write_null();
}

std::unique_ptr<activity_actor> haircut_activity_actor::deserialize( JsonValue & )
{
    return haircut_activity_actor().clone();
}

static bool check_stealing( Character &who, item &it )
{
    if( !it.is_owned_by( who, true ) ) {
        const std::string thief_mode = who.get_value( "THIEF_MODE" ).str();
        if( thief_mode == "THIEF_HONEST" ) {
            return false;
        } else if( thief_mode != "THIEF_STEAL" ) {
            // Default (THIEF_ASK) - check faction steal_persist
            faction *owner_fac = ( who.world() != nullptr && who.world()->factions() != nullptr ) ?
                                 who.world()->factions()->get( it.get_owner(), false ) : nullptr;
            if( owner_fac && owner_fac->steal_persist.has_value() ) {
                if( !*owner_fac->steal_persist ) {
                    return false; // NEVER
                }
                // ALWAYS
            } else if( !Pickup::query_thief( who.world(), it ) ) {
                return false;
            }
        }
    }
    return true;
}

bool avatar_action::check_stealing( Character &who, item &weapon )
{
    return ::check_stealing( who, weapon );
}

void wield_activity_actor::do_turn( player_activity &, Character &who )
{
    if( who.get_moves() <= 0 ) {
        return;
    }
    if( target_item ) {
        // Make copies so the original remains untouched if wielding fails
        item newit = *target_item;
        item leftovers = newit;

        // Handle charges, quantity == 0 means move all
        if( quantity != 0 && newit.count_by_charges() ) {
            leftovers.charges = newit.charges - quantity;
            if( leftovers.charges > 0 ) {
                newit.charges = quantity;
            }
        } else {
            leftovers.charges = 0;
        }

        const bool allowed = check_stealing( who, newit );
        if( equip_has_pending_choice( who.world() ) ) {
            return;
        }
        if( allowed ) {
            const bool wielded = who.wield( newit );
            if( equip_has_pending_choice( who.world() ) ) {
                return;
            }
            if( wielded ) {
                handler.unseal_pocket_containing( target_item );
                // If we wielded up a whole stack, remove the original item
                // Otherwise, replace the item with the leftovers
                if( leftovers.charges > 0 ) {
                    *target_item = std::move( leftovers );
                } else {
                    target_item.remove_item();
                }
            }
            handler.handle_by( who );
        }
    }

    who.cancel_activity();
}

void wield_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "target_items", target_item );
    jsout.member( "quantities", quantity );
    jsout.member( "handler", handler );

    jsout.end_object();
}

std::unique_ptr<activity_actor> wield_activity_actor::deserialize( JsonValue &jsin )
{
    wield_activity_actor actor( {}, {} );

    JsonObject data = jsin.get_object();

    data.read( "target_items", actor.target_item );
    data.read( "quantities", actor.quantity );
    data.read( "handler", actor.handler );

    return actor.clone();
}

void wear_activity_actor::start( player_activity &, Character &who )
{
    if( owned_selection_json && !operator_id.is_valid() ) {
        operator_id = who.getID();
    }
}

void wear_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( owned_selection_json ) {
        if( operator_id != who.getID() || who.world() == nullptr ||
            who.world()->mp_hooks() == nullptr ) {
            act.set_to_null();
            return;
        }
        who.world()->mp_hooks()->do_owned_wear_json( act, who, *owned_selection_json );
        return;
    }
    // ACT_WEAR has item_location targets, and int quantities
    while( who.get_moves() > 0 && !target_items.empty() ) {
        item_location target = std::move( target_items.back() );
        int quantity = quantities.back();
        target_items.pop_back();
        quantities.pop_back();

        if( !target ) {
            debugmsg( "Lost target item of ACT_WEAR" );
            continue;
        }

        // Make copies so the original remains untouched if wearing fails
        item newit = *target;
        item leftovers = newit;

        // Handle charges, quantity == 0 means move all
        if( quantity != 0 && newit.count_by_charges() ) {
            leftovers.charges = newit.charges - quantity;
            if( leftovers.charges > 0 ) {
                newit.charges = quantity;
            }
        } else {
            leftovers.charges = 0;
        }

        const bool allowed = check_stealing( who, newit );
        if( equip_has_pending_choice( who.world() ) ) {
            target_items.push_back( std::move( target ) );
            quantities.push_back( quantity );
            return;
        }
        if( allowed ) {
            const bool worn = static_cast<bool>( who.wear_item( newit ) );
            if( equip_has_pending_choice( who.world() ) ) {
                target_items.push_back( std::move( target ) );
                quantities.push_back( quantity );
                return;
            }
            if( worn ) {
                handler.unseal_pocket_containing( target );
                // If we wore up a whole stack, remove the original item
                // Otherwise, replace the item with the leftovers
                if( leftovers.charges > 0 ) {
                    *target = std::move( leftovers );
                } else {
                    target.remove_item();
                }
            }
        }
    }

    // If there are no items left we are done
    if( target_items.empty() ) {
        handler.handle_by( who );
        who.cancel_activity();
    }
}

void wear_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "target_items", target_items );
    jsout.member( "quantities", quantities );
    jsout.member( "handler", handler );
    if( owned_selection_json ) {
        jsout.member( "operator_id", operator_id );
        jsout.member( "owned_selection" );
        jsout.write_separator();
        *jsout.get_stream() << *owned_selection_json;
        jsout.set_need_separator();
    }

    jsout.end_object();
}

std::unique_ptr<activity_actor> wear_activity_actor::deserialize( JsonValue &jsin )
{
    wear_activity_actor actor( {}, {} );

    JsonObject data = jsin.get_object();

    data.read( "target_items", actor.target_items );
    data.read( "quantities", actor.quantities );
    data.read( "handler", actor.handler );
    data.read( "operator_id", actor.operator_id );
    if( data.has_array( "owned_selection" ) ) {
        std::ostringstream os;
        JsonOut jsout( os );
        jsout.start_array();
        for( const JsonValue &elem : data.get_array( "owned_selection" ) ) {
            JsonObject eo = elem.get_object();
            eo.allow_omitted_members();
            jsout.write_separator();
            *jsout.get_stream() << eo.str();
            jsout.set_need_separator();
        }
        jsout.end_array();
        actor.owned_selection_json = os.str();
    }

    return actor.clone();
}

void invoke_item_activity_actor::do_turn( player_activity &act, Character &who )
{
    const character_action_guard lifetime( who );
    item_location source = item;
    const std::string selected_method = method;
    if( !lifetime || !source ) {
        act.set_to_null();
        return;
    }
    const std::size_t backlog_before = who.mind().backlog.size();
    const std::uint64_t generation = act.identity_generation();
    if( selected_method.empty() ) {
        who.invoke_item( source.get_item() );
    } else {
        who.invoke_item( source.get_item(), selected_method );
    }
    if( !lifetime || equip_has_pending_choice( who.world() ) ) {
        return;
    }
    const bool replaced = who.mind().activity &&
                          who.mind().activity.identity_generation() != generation;
    if( replaced ) {
        if( who.mind().backlog.size() > backlog_before ) {
            who.mind().backlog.pop_front();
        }
        return;
    }
    if( who.mind().activity && who.mind().activity.identity_generation() == generation ) {
        who.cancel_activity();
    }
}

void invoke_item_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "item", item );
    jsout.member( "method", method );

    jsout.end_object();
}

std::unique_ptr<activity_actor> invoke_item_activity_actor::deserialize( JsonValue &jsin )
{
    invoke_item_activity_actor actor( {}, {} );

    JsonObject data = jsin.get_object();

    data.read( "item", actor.item );
    data.read( "method", actor.method );

    return actor.clone();
}

std::unique_ptr<activity_actor> multi_chop_planks_activity_actor::deserialize( JsonValue &jsin )
{
    multi_chop_planks_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

std::unordered_set<tripoint_abs_ms> multi_chop_trees_activity_actor::multi_activity_locations(
    Character &you )
{
    const zone_query_context query = query_for( you );
    return multi_activity_actor::no_same_tile_locations( you, get_type(), &query );
}

std::unique_ptr<activity_actor> multi_chop_trees_activity_actor::deserialize( JsonValue &jsin )
{
    multi_chop_trees_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

void gunmod_add_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = moves;
    act.moves_left = moves;
    act.name = name;
}

void gunmod_add_activity_actor::finish( player_activity &act, Character &who )
{
    const bool show_menu = reopen_menu;
    act.set_to_null();
    // first unpack all of our arguments
    if( act.values.size() != 4 ) {
        debugmsg( "Insufficient arguments to ACT_GUNMOD_ADD" );
        return;
    }

    if( act.targets.size() != 2 || !act.targets[0] || !act.targets[1] ) {
        ccb::sim::messages::push( who.world(),  m_info,
                                  _( "The gun or modification is no longer available." ) );
        return;
    }
    const item_location gun_location = act.targets[0];
    item &gun = *act.targets.at( 0 );
    item &mod = *act.targets.at( 1 );

    // chance of success (%)
    const int roll = act.values[1];
    // chance of damage (%)
    const int risk = act.values[2];

    // any tool charges used during installation
    const itype_id tool( act.name );
    const int qty = act.values[3];

    if( !tool.is_empty() && qty > 0 && !who.has_charges( tool, qty ) ) {
        ccb::sim::messages::push( who.world(),  m_info,
                                  _( "The installation tool no longer has enough charges." ) );
        if( show_menu ) {
            ccb::sim::prompts::show_gunmod_ui( who, gun_location, true );
        }
        return;
    }

    if( !ccb::domains::items::is_gunmod_compatible( gun,  mod ).success() ) {
        debugmsg( "Invalid arguments in ACT_GUNMOD_ADD" );
        return;
    }

    if( !tool.is_empty() && qty > 0 ) {
        who.use_charges( tool, qty );
    }

    if( ccb::sim::random::range( who.world(),  0, 100 ) <= roll ) {
        ccb::sim::messages::push( who.world(),  m_good,
                                  _( "You successfully attached the %1$s to your %2$s." ), mod.tname(),
                                  gun.tname() );
        gun.put_in( who.i_rem( &mod ), pocket_type::MOD );
        gun.on_contents_changed();

    } else if( ccb::sim::random::range( who.world(),  0, 100 ) <= risk ) {
        if( ccb::domains::items::inc_damage( gun ) ) {
            // Remove irremovable mods prior to destroying the gun
            for( item *mod : ccb::domains::items::gunmods( gun ) ) {
                if( ccb::domains::items::is_irremovable( *(mod) ) ) {
                    who.remove_item( *mod );
                }
            }
            ccb::sim::messages::push( who.world(),  m_bad,
                                      _( "You failed at installing the %s and destroyed your %s!" ), mod.tname(),
                                      gun.tname() );
            who.i_rem( &gun );
        } else {
            ccb::sim::messages::push( who.world(),  m_bad,
                                      _( "You failed at installing the %s and damaged your %s!" ), mod.tname(),
                                      gun.tname() );
        }

    } else {
        ccb::sim::messages::push( who.world(),  m_info, _( "You failed at installing the %s." ),
                                  mod.tname() );
    }
    if( show_menu ) {
        ccb::sim::prompts::show_gunmod_ui( who, gun_location, true );
    }
}

void gunmod_add_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves", moves );
    jsout.member( "name", name );
    jsout.member( "reopen_menu", reopen_menu );

    jsout.end_object();
}

std::unique_ptr<activity_actor> gunmod_add_activity_actor::deserialize( JsonValue &jsin )
{
    gunmod_add_activity_actor actor( {}, {} );

    JsonObject data = jsin.get_object();

    data.read( "moves", actor.moves );
    data.read( "name", actor.name );
    data.read( "reopen_menu", actor.reopen_menu );

    return actor.clone();
}

void toolmod_add_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;
}

void toolmod_add_activity_actor::finish( player_activity &act, Character &who )
{
    act.set_to_null();
    if( !tool_to_mod || !mod_installed ) {
        debugmsg( "toolmod_add_activity_actor lost target tool or toolmod" );
        return;
    }
    const ret_val<void> installation_check = iuse::can_attach_toolmod( mod_installed,
            tool_to_mod.get_item() );
    if( !installation_check.success() ) {
        who.add_msg_if_player( m_info, "%s", installation_check.str() );
        return;
    }
    const ret_val<void> inserted = tool_to_mod->put_in( *mod_installed, pocket_type::MOD );
    if( !inserted.success() ) {
        who.add_msg_if_player( m_info, "%s", inserted.str() );
        return;
    }
    who.add_msg_if_player( m_good, _( "You successfully attached the %1$s to your %2$s." ),
                           mod_installed->tname(), tool_to_mod->tname() );
    tool_to_mod->on_contents_changed();
    mod_installed.remove_item();
}

void toolmod_add_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "tool_to_mod", tool_to_mod );
    jsout.member( "mod_installed", mod_installed );

    jsout.end_object();
}

std::unique_ptr<activity_actor> toolmod_add_activity_actor::deserialize( JsonValue &jsin )
{
    toolmod_add_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "tool_to_mod", actor.tool_to_mod );
    data.read( "mod_installed", actor.mod_installed );

    return actor.clone();
}

void wash_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = requirements.time;
    act.moves_left = requirements.time;
}

void wash_activity_actor::finish( player_activity &act, Character &p )
{
    const auto is_liquid_crafting_component = []( const item & it ) {
        return is_crafting_component( it ) && ( !it.count_by_charges() || it.made_of( phase_id::LIQUID ) );
    };
    const temp_crafting_inventory &crafting_inv = p.crafting_inventory();
    if( !crafting_inv.has_charges( itype_water, requirements.water, is_liquid_crafting_component ) &&
        !crafting_inv.has_charges( itype_water_clean, requirements.water, is_liquid_crafting_component ) ) {
        p.add_msg_if_player( _( "You need %1$i charges of water or clean water to wash these items." ),
                             requirements.water );
        act.set_to_null();
        return;
    } else if( !crafting_inv.has_charges( itype_soap, requirements.cleanser ) &&
               !crafting_inv.has_charges( itype_detergent, requirements.cleanser ) &&
               !crafting_inv.has_charges( itype_liquid_soap, requirements.cleanser,
                                          is_liquid_crafting_component ) ) {
        p.add_msg_if_player( _( "You need %1$i charges of cleansing agent to wash these items." ),
                             requirements.cleanser );
        act.set_to_null();
        return;
    }

    std::vector<item_comp> comps;
    comps.reserve( 2 );
    comps.emplace_back( itype_water, requirements.water );
    comps.emplace_back( itype_water_clean, requirements.water );

    std::vector<item_comp> comps1;
    comps1.reserve( 3 );
    comps1.emplace_back( itype_soap, requirements.cleanser );
    comps1.emplace_back( itype_detergent, requirements.cleanser );
    comps1.emplace_back( itype_liquid_soap, requirements.cleanser );

    temp_crafting_inventory map_inv;
    map_inv.form_from_map( p.pos_bub(), pickup_range, &p );
    const comp_selection<item_comp> sel_water = ccb::domains::character::select_item_component(
                p, comps, 1, map_inv, false, is_liquid_crafting_component );
    if( sel_water.use_from == usage_from::cancel ) {
        if( !equip_has_pending_choice( p.world() ) ) {
            act.set_to_null();
        }
        return;
    }
    const comp_selection<item_comp> sel_cleanser =
        ccb::domains::character::select_item_component( p, comps1, 1, map_inv );
    if( sel_cleanser.use_from == usage_from::cancel ) {
        if( !equip_has_pending_choice( p.world() ) ) {
            act.set_to_null();
        }
        return;
    }

    p.consume_items( sel_water, 1, is_liquid_crafting_component );
    p.consume_items( sel_cleanser, 1 );

    for( drop_location &ait : to_wash ) {
        item_location filthy_item = ait.first;
        if( filthy_item->count_by_charges() ) {
            item copy( *filthy_item );
            copy.charges = ait.second;
            copy.unset_flag( flag_FILTHY );
            filthy_item->charges -= ait.second;
            if( filthy_item->charges <= 0 ) {
                filthy_item.remove_item();
            }
            p.i_add_or_drop( copy );
        } else {
            filthy_item->unset_flag( flag_FILTHY );
            // Also clean attached pockets
            for( item *pocket : filthy_item->get_contents().get_added_pockets_mutable() ) {
                if( pocket->has_flag( flag_FILTHY ) ) {
                    pocket->unset_flag( flag_FILTHY );
                }
            }
            ccb::domains::character::on_worn_item_washed( p,  *filthy_item );
        }
    }

    p.add_msg_if_player( m_good, _( "You washed your items." ) );

    // Make sure newly washed components show up as available if player attempts to craft immediately
    p.invalidate_crafting_inventory();

    act.set_to_null();
}

void wash_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "to_wash", to_wash );
    jsout.member( "time", requirements.time );
    jsout.member( "water", requirements.water );
    jsout.member( "cleanser", requirements.cleanser );
    jsout.end_object();
}

std::unique_ptr<activity_actor> wash_activity_actor::deserialize( JsonValue &jsin )
{
    wash_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "to_wash", actor.to_wash );
    data.read( "time", actor.requirements.time );
    data.read( "water", actor.requirements.water );
    data.read( "cleanser", actor.requirements.cleanser );
    return actor.clone();
}

