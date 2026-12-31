#include "domains/game/world_command_handlers.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/crafting.h"
#include "domains/map/current_map.h"
#include "domains/items/contents_change_handler.h"
#include "domains/items/inventory_system.h"
#include "domains/items/item_combat_ops.h"
#include "item.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/itype.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/systems/memory_fast.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pickup.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"

namespace ccb::domains::game
{
namespace
{

protocol::world_coord to_wc( const tripoint_abs_ms &p ) noexcept
{
    return protocol::world_coord{ p.x(), p.y(), p.z() };
}

tripoint_abs_ms to_abs( const protocol::world_coord &c ) noexcept
{
    return tripoint_abs_ms( c.x, c.y, c.z );
}

map *resolve_map( sim::WorldRuntime &rt ) noexcept
{
    if( rt.services().active_map != nullptr ) {
        return &rt.services().active_map->get();
    }
    return rt.services().primary_map;
}

Character *resolve_actor( sim::WorldRuntime &rt, const protocol::ActorRef &actor_ref )
{
    const std::optional<int> cid_raw = actor_ref.entity.as_character_id();
    if( !cid_raw ) {
        return nullptr;
    }
    const character_id cid( *cid_raw );
    if( !cid.is_valid() ) {
        return nullptr;
    }
    WorldCommandExecContext *exec_ctx = active_world_command_exec_context( rt );
    if( exec_ctx != nullptr && exec_ctx->actor_override != nullptr &&
        exec_ctx->actor_override->getID() == cid ) {
        return exec_ctx->actor_override->is_dead_state() ? nullptr : exec_ctx->actor_override;
    }
    Character *primary = rt.services().primary_character;
    if( primary != nullptr && primary->getID() == cid ) {
        return primary->is_dead_state() ? nullptr : primary;
    }
    if( rt.services().overmaps != nullptr ) {
        const shared_ptr_fast<npc> guy = rt.services().overmaps->find_npc( cid );
        if( guy && !guy->is_dead_state() ) {
            return guy.get();
        }
    }
    return nullptr;
}

item_location find_carried_item( Character &who, const std::string &item_id )
{
    if( item_location w = who.get_wielded_item(); w && w->typeId().str() == item_id ) {
        return w;
    }
    for( const item_location &loc : who.all_items_loc() ) {
        if( loc && loc->typeId().str() == item_id ) {
            return loc;
        }
    }
    return item_location::nowhere;
}

item extract_item_or_charges( Character &who, item_location &loc, const int max_count, int &taken )
{
    if( loc->count_by_charges() && loc->charges > max_count ) {
        item partial( *loc );
        partial.charges = max_count;
        loc->charges -= max_count;
        loc.on_contents_changed();
        taken = max_count;
        return partial;
    }
    taken = loc->count_by_charges() ? std::max( 1, loc->charges ) : 1;
    return who.i_rem( loc.get_item() );
}

void emit_item_event( sim::WorldMutationLog &log, const sim::DomainEventKind kind,
                      const Character &actor, const tripoint_abs_ms &from_pos,
                      const tripoint_abs_ms &to_pos, const std::int64_t value,
                      std::string tag )
{
    const protocol::entity_ref aref =
        protocol::entity_ref::from_character( actor.getID().get_value() );
    log.entity_changed( aref );
    log.tile_changed( to_wc( to_pos ) );
    sim::DomainEvent ev;
    ev.kind = kind;
    ev.actor = aref;
    ev.from_pos = to_wc( from_pos );
    ev.to_pos = to_wc( to_pos );
    ev.value = value;
    ev.tag = std::move( tag );
    log.emit( std::move( ev ) );
}

protocol::CommandResult handle_pickup( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
                                       const protocol::WorldCommand &cmd,
                                       const protocol::PickupCmd &pickup )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    WorldCommandExecContext *exec_ctx = active_world_command_exec_context( rt );
    if( !pickup.raw_request_json.empty() && exec_ctx != nullptr &&
        exec_ctx->pickup_state != nullptr ) {
        if( rt.mp_hooks() == nullptr ) {
            return protocol::CommandResult::rejected( "invalid_actor", "MP hooks unavailable" );
        }
        const int before_moves = who->get_moves();
        JsonValue jv = json_loader::from_string( pickup.raw_request_json );
        jv.bind_world( &rt );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        exec_ctx->raw_response =
            rt.mp_hooks()->execute_pickup_request( *who, *here, jo, *exec_ctx->pickup_state );
        const std::int64_t spent = before_moves > who->get_moves()
                                   ? static_cast<std::int64_t>( before_moves - who->get_moves() )
                                   : 0;
        emit_item_event( log, sim::DomainEventKind::item_transferred, *who,
                         who->pos_abs(), who->pos_abs(), spent, "pickup" );
        return protocol::CommandResult::applied( spent );
    }
    if( !pickup.items.empty() ) {
        return items::default_inventory_system().execute( cmd, *who, *here, &log );
    }
    if( pickup.item_id.empty() ) {
        return protocol::CommandResult::rejected( "empty_pickup", "No pickup target specified" );
    }
    const tripoint_abs_ms src_abs = pickup.source_pos ? to_abs( *pickup.source_pos ) : who->pos_abs();
    const tripoint_bub_ms bub = here->get_bub( src_abs );
    if( !here->inbounds( bub ) || rl_dist( who->pos_bub( *here ), bub ) > 1 ) {
        return protocol::CommandResult::rejected( "out_of_reach", "Target tile is out of reach" );
    }
    const int saved = who->get_moves();
    if( saved < 0 ) {
        who->set_moves( 0 );
    }
    int picked = 0;
    bool stash_ok = true;
    bool ok = true;
    for( int rem = std::max( 1, pickup.count ); rem > 0; ) {
        item_location loc;
        for( item &it : here->i_at( bub ) ) {
            if( it.typeId().str() == pickup.item_id ) {
                loc = item_location( map_cursor( &rt, here->get_abs( bub ) ), &it );
                break;
            }
        }
        if( !loc ) {
            break;
        }
        const bool charged = loc->count_by_charges();
        const int taken = charged ? std::min( rem, std::max( 1, loc->charges ) ) : 1;
        std::vector<item_location> targets{ loc };
        std::vector<int> quantities{ charged ? rem : 0 };
        Pickup::pick_info info;
        ok = Pickup::do_pickup( *who, targets, quantities, pickup.autopickup, stash_ok, info,
                                Pickup::interaction::unattended );
        if( !ok || !stash_ok ) {
            break;
        }
        picked += taken;
        rem -= taken;
    }
    if( saved < 0 ) {
        who->set_moves( saved + who->get_moves() );
    }
    if( picked <= 0 ) {
        return protocol::CommandResult::rejected(
                   "pickup_failed",
                   ( !ok || !stash_ok ? "Unable to pick up item: " : "Item not found on tile: " ) +
                   pickup.item_id );
    }
    emit_item_event( log, sim::DomainEventKind::item_transferred, *who,
                     src_abs, who->pos_abs(), picked, "pickup" );
    return protocol::CommandResult::applied( 0 );
}

protocol::CommandResult handle_drop( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
                                     const protocol::WorldCommand &cmd,
                                     const protocol::DropItemCmd &drop )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    const tripoint_bub_ms pos = who->pos_bub( *here );
    if( !here->can_put_items( pos ) ) {
        return protocol::CommandResult::rejected(
                   "cannot_put_items", "Cannot place items on current tile" );
    }
    int dropped = 0;
    for( int rem = std::max( 1, drop.count ); rem > 0; ) {
        item_location loc = find_carried_item( *who, drop.item_id );
        if( loc && !who->can_drop( *loc ).success() ) {
            return protocol::CommandResult::rejected( "cannot_drop", "Cannot drop item: " + drop.item_id );
        }
        int taken = 0;
        item removed = loc ? extract_item_or_charges( *who, loc, rem, taken ) : item();
        if( removed.is_null() ) {
            break;
        }
        here->add_item_or_charges( pos, std::move( removed ) );
        dropped += taken;
        rem -= taken;
    }
    if( dropped == 0 ) {
        return protocol::CommandResult::rejected(
                   "item_not_found", "Item not found in inventory: " + drop.item_id );
    }
    ccb::domains::character::invalidate_inventory_validity_cache( *who );
    who->invalidate_weight_carried_cache();
    emit_item_event( log, sim::DomainEventKind::item_transferred, *who,
                     who->pos_abs(), who->pos_abs(), dropped, "drop" );
    return protocol::CommandResult::applied( 0 );
}

protocol::CommandResult handle_equip( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
                                      const protocol::WorldCommand &cmd,
                                      const protocol::EquipItemCmd &eq )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    if( !eq.raw_intent_json.empty() ) {
        if( rt.mp_hooks() == nullptr ) {
            return protocol::CommandResult::rejected( "equipment_rejected", "MP hooks unavailable" );
        }
        const int before_moves = who->get_moves();
        std::string operation;
        const bool ok =
            rt.mp_hooks()->execute_equipment_intent_json( *who, *here, eq.raw_intent_json, operation );
        const std::int64_t spent = before_moves > who->get_moves()
                                   ? static_cast<std::int64_t>( before_moves - who->get_moves() )
                                   : 0;
        if( !ok ) {
            return protocol::CommandResult::rejected( "equipment_rejected", "Equipment intent rejected" );
        }
        emit_item_event( log, sim::DomainEventKind::item_transferred, *who,
                         who->pos_abs(), who->pos_abs(), spent, operation );
        return protocol::CommandResult::applied( spent );
    }
    if( eq.source ) {
        item_location loc = resolve_item_source(
                                *who, *here, from_protocol_item_source( *eq.source ), 1 );
        if( !loc ) {
            return protocol::CommandResult::rejected(
                       "item_not_found", "Item not found at source: " + eq.item_id );
        }
        contents_change_handler handler;
        if( eq.wear ) {
            handler.unseal_pocket_containing( loc );
        }
        const bool ok = eq.wear
                        ? who->wear( loc ).has_value()
                        : who->takeoff( loc.obtain( *who ) );
        if( eq.wear ) {
            handler.handle_by( *who );
        }
        if( !ok ) {
            return protocol::CommandResult::rejected(
                       "equip_failed",
                       ( eq.wear ? "Cannot wear item: " : "Cannot take off item: " ) + eq.item_id );
        }
        emit_item_event( log, sim::DomainEventKind::item_transferred, *who,
                         who->pos_abs(), who->pos_abs(), 1, eq.wear ? "wear" : "takeoff" );
        return protocol::CommandResult::applied( 0 );
    }
    item_location loc = find_carried_item( *who, eq.item_id );
    if( !loc && eq.wear ) {
        const tripoint_bub_ms bub = who->pos_bub( *here );
        for( item &it : here->i_at( bub ) ) {
            if( it.typeId().str() == eq.item_id ) {
                loc = item_location( map_cursor( &rt, here->get_abs( bub ) ), &it );
                break;
            }
        }
    }
    if( !loc ) {
        return protocol::CommandResult::rejected(
                   "item_not_found", "Item not found in inventory: " + eq.item_id );
    }
    const bool ok = eq.wear
                    ? ( !who->is_worn( *loc ) && who->wear( loc, false, true, 0 ).has_value() )
                    : ( who->is_worn( *loc ) && who->can_takeoff( *loc ).success() && who->takeoff( loc ) );
    if( !ok ) {
        return protocol::CommandResult::rejected(
                   "equip_failed",
                   ( eq.wear ? "Cannot wear item: " : "Cannot take off item: " ) + eq.item_id );
    }
    emit_item_event( log, sim::DomainEventKind::item_transferred, *who,
                     who->pos_abs(), who->pos_abs(), 1, eq.wear ? "wear" : "takeoff" );
    return protocol::CommandResult::applied( 0 );
}

protocol::CommandResult handle_wield( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
                                      const protocol::WorldCommand &cmd,
                                      const protocol::WieldItemCmd &wield )
{
    Character *who = resolve_actor( rt, cmd.actor );
    if( who == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor unavailable" );
    }
    if( wield.source ) {
        map *here = resolve_map( rt );
        if( here == nullptr ) {
            return protocol::CommandResult::rejected( "invalid_actor", "Map unavailable" );
        }
        item_location loc = resolve_item_source(
                                *who, *here, from_protocol_item_source( *wield.source ), 1 );
        if( !loc ) {
            return protocol::CommandResult::rejected(
                       "item_not_found", "Item not found at source: " + wield.item_id );
        }
        if( !who->wield( loc ) ) {
            return protocol::CommandResult::rejected( "wield_failed",
                    "Failed to wield item: " + wield.item_id );
        }
        emit_item_event( log, sim::DomainEventKind::item_transferred, *who,
                         who->pos_abs(), who->pos_abs(), 1, "wield" );
        return protocol::CommandResult::applied( 0 );
    }
    item_location loc = find_carried_item( *who, wield.item_id );
    if( !loc ) {
        return protocol::CommandResult::rejected(
                   "item_not_found", "Item not found in inventory: " + wield.item_id );
    }
    if( who->is_wielding( *loc ) ) {
        return protocol::CommandResult::applied( 0 );
    }
    if( !who->can_wield( *loc ).success() ) {
        return protocol::CommandResult::rejected( "cannot_wield", "Cannot wield item: " + wield.item_id );
    }
    if( item_location cur = who->get_wielded_item(); cur && who->has_wield_conflicts( *loc ) ) {
        if( !ccb::domains::character::can_unwield( *who,  *cur ).success() ) {
            return protocol::CommandResult::rejected(
                       "cannot_unwield", "Cannot unwield current weapon" );
        }
        if( item prev = who->i_rem( cur.get_item() ); !prev.is_null() ) {
            who->i_add( std::move( prev ), true, nullptr, nullptr, true, false );
        }
        loc = find_carried_item( *who, wield.item_id );
    }
    if( !loc || !who->wield( loc ) ) {
        return protocol::CommandResult::rejected( "wield_failed",
                "Failed to wield item: " + wield.item_id );
    }
    emit_item_event( log, sim::DomainEventKind::item_transferred, *who,
                     who->pos_abs(), who->pos_abs(), 1, "wield" );
    return protocol::CommandResult::applied( 0 );
}

protocol::CommandResult handle_use_item( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
        const protocol::WorldCommand &cmd, const protocol::UseItemCmd &use )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    item_location loc = find_carried_item( *who, use.item_id );
    if( !loc || !who->can_use( *loc ) ) {
        return protocol::CommandResult::rejected(
                   "cannot_use", !loc ? ( "Item not found in inventory: " + use.item_id )
                   : ( "Cannot use item: " + use.item_id ) );
    }
    const bool has_lua = supports_owned_item_activation( *loc, {} );
    const bool has_native = loc->type->has_use() || items::has_relic_activation( *loc );
    const bool is_consumable = loc->is_medication() || loc->is_food();
    if( !has_lua && !has_native && !is_consumable ) {
        return protocol::CommandResult::rejected(
                   "no_use_handler",
                   "Item has no non-interactive activation handler: " + use.item_id );
    }
    tripoint_bub_ms pt = who->pos_bub( *here );
    bool has_explicit_coord = false;
    if( use.target ) {
        const tripoint_bub_ms tb = here->get_bub( to_abs( *use.target ) );
        if( here->inbounds( tb ) ) {
            pt = tb;
            has_explicit_coord = true;
        }
    }
    const int moves_before = who->get_moves();
    const std::uint64_t act_gen_before = who->mind().activity.identity_generation();
    const int charges_before = loc->count_by_charges() ? loc->charges : 1;
    const auto ref = loc->get_safe_reference();
    const auto progressed = [&]( const bool destroyed ) -> bool {
        item *ref_ptr = ref.get();
        return destroyed || !ref_ptr || who->get_moves() != moves_before ||
        who->mind().activity.identity_generation() != act_gen_before ||
        ( ref_ptr->count_by_charges() && ref_ptr->charges != charges_before );
    };
    bool ok = false;
    if( has_native || has_lua || has_explicit_coord ) {
        const bool destroyed = use.method.empty()
                               ? who->invoke_item( loc.get_item(), pt )
                               : who->invoke_item( loc.get_item(), use.method, pt );
        ok = progressed( destroyed );
    } else {
        who->use( loc );
        ok = progressed( false );
    }
    if( !ok ) {
        return protocol::CommandResult::rejected(
                   "use_failed", "Item use did not execute or was cancelled: " + use.item_id );
    }
    const std::int64_t spent = moves_before > who->get_moves()
                               ? static_cast<std::int64_t>( moves_before - who->get_moves() )
                               : 0;
    emit_item_event( log, sim::DomainEventKind::item_transferred, *who,
                     who->pos_abs(), here->get_abs( pt ), spent, "use_item" );
    return protocol::CommandResult::applied( spent );
}

protocol::CommandResult handle_craft( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
                                      const protocol::WorldCommand &cmd,
                                      const protocol::CraftRecipeCmd &craft )
{
    Character *who = resolve_actor( rt, cmd.actor );
    if( who == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor unavailable" );
    }
    const recipe_id rid( craft.recipe_id );
    if( !rid.is_valid() ) {
        return protocol::CommandResult::rejected(
                   "invalid_recipe", "Invalid recipe_id: " + craft.recipe_id );
    }
    who->invalidate_crafting_inventory();
    const recipe &rec = *rid;
    const recipe_filter_flags f = recipe_filter_flags::no_rotten | recipe_filter_flags::no_favorite;
    const int batch = std::max( 1, craft.batch );
    if( !who->can_make( &rec, batch ) ||
        !ccb::domains::character::can_start_craft( *who,  &rec, f, batch ) ||
        !rec.character_has_required_proficiencies( *who ) ) {
        return protocol::CommandResult::rejected(
                   "cannot_craft", "Actor cannot start craft non-interactively: " + craft.recipe_id );
    }
    craft_command craft_cmd( &rec, batch, false, who, std::nullopt );
    if( !craft_cmd.prepare() ) {
        return protocol::CommandResult::rejected(
                   "craft_failed", "Craft preparation cancelled or incomplete: " + craft.recipe_id );
    }
    if( !craft_cmd.prepare_local_start() ) {
        return protocol::CommandResult::rejected(
                   "craft_failed", "Craft placement choice required or cancelled: " + craft.recipe_id );
    }
    *who->inventory_state().last_craft = std::move( craft_cmd );
    who->inventory_state().last_craft->execute_prepared();
    if( !who->mind().activity ) {
        return protocol::CommandResult::rejected(
                   "craft_failed", "Craft failed to start activity: " + craft.recipe_id );
    }
    emit_item_event( log, sim::DomainEventKind::activity_started, *who,
                     who->pos_abs(), who->pos_abs(), batch, "craft" );
    return protocol::CommandResult::applied( 0 );
}

} // namespace

void register_item_world_commands( sim::CommandDispatcher &dispatcher )
{
    dispatcher.register_handler<protocol::PickupCmd>( handle_pickup );
    dispatcher.register_handler<protocol::DropItemCmd>( handle_drop );
    dispatcher.register_handler<protocol::EquipItemCmd>( handle_equip );
    dispatcher.register_handler<protocol::WieldItemCmd>( handle_wield );
    dispatcher.register_handler<protocol::UseItemCmd>( handle_use_item );
    dispatcher.register_handler<protocol::CraftRecipeCmd>( handle_craft );
}

} // namespace ccb::domains::game
