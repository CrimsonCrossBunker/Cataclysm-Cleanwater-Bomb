#include "activities/activity_actor.h"
#include "domains/systems/spell_casting_choice.h"
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "activities/activity_host_context.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_item_handling.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/coordinates.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/craft_command.h"
#include "domains/systems/debug.h"
#include "domains/systems/event.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_category.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/items/item_source.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/crafting/shearing.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace

reload_activity_actor::reload_activity_actor( item::reload_option &&opt, int extra_moves,
        bool owned ) : server_owned( owned )
{
    moves_total = opt.moves() + extra_moves;
    quantity = opt.qty();
    pocket_index = opt.pocket_index;
    target_loc = std::move( opt.target );
    ammo_loc = std::move( opt.ammo );
    seconds_per_round = opt.qty() ? std::min( 1, moves_total / quantity ) : 0;
    ammo_id = ammo_loc->type->id;
}

reload_activity_actor reload_activity_actor::client_view()
{
    reload_activity_actor result;
    result.view_only = true;
    return result;
}

std::optional<item> reload_activity_actor::preview_remaining() const
{
    return target_loc && ammo_loc && quantity > already_loaded ?
           preview_reload( *target_loc, ammo_loc, quantity - already_loaded, pocket_index ) :
           std::nullopt;
}

bool reload_activity_actor::prepare_owned_turn( Character &who )
{
    if( quantity == already_loaded ) {
        return true;
    }
    if( !target_loc || !ammo_loc ) {
        return false;
    }
    if( reload_would_fit( target_loc, ammo_loc, quantity - already_loaded, pocket_index ) ) {
        return true;
    }
    const auto loaded = preview_remaining();
    if( !loaded ) {
        return false;
    }
    // Move the original item only after finding a pocket that fits its loaded
    // form. Ammunition remains untouched until the native activity advances.
    auto destination = ccb::domains::character::best_pocket( who,  *loaded, target_loc.get_item(), false );
    if( !destination.second ) {
        return false;
    }
    const auto inserted = destination.second->insert_item( *target_loc );
    if( !inserted.success() ) {
        return false;
    }
    item_location relocated( destination.first, inserted.value() );
    const auto ammo_path = reload_item_path( *target_loc, *ammo_loc );
    target_loc.remove_item();
    target_loc = relocated;
    if( ammo_path ) {
        ammo_loc = reload_item_at( target_loc, *ammo_path );
    }
    destination.first.on_contents_changed();
    destination.second->on_contents_changed();
    who.invalidate_inventory_validity_cache();
    return true;
}

bool reload_activity_actor::place_target( Character &who, bool wield )
{
    if( !target_loc || !preview_remaining() ) {
        return false;
    }
    const auto ammo_path = reload_item_path( *target_loc, *ammo_loc );
    if( wield ) {
        const auto loaded = preview_remaining();
        if( !who.can_wield( *loaded ).success() || who.has_wield_conflicts( *loaded ) ) {
            return false;
        }
        if( !who.Character::wield( target_loc ) ) {
            return false;
        }
        target_loc = who.get_wielded_item();
    } else {
        map &here = target_map( who );
        item_location old = target_loc;
        target_loc = here.add_item_or_charges_ret_loc( old.pos_bub( here ), *old );
        old.remove_item();
    }
    if( target_loc && ammo_path ) {
        ammo_loc = reload_item_at( target_loc, *ammo_path );
    }
    return static_cast<bool>( target_loc );
}

bool reload_activity_actor::can_reload() const
{
    if( quantity <= 0 ) {
        debugmsg( "invalid arguments to ACT_RELOAD" );
        return false;
    }

    if( !target_loc ) {
        return false;
    }

    if( !ammo_loc ) {
        return false;
    }

    return true;
}

void reload_activity_actor::start( player_activity &act, Character &/*who*/ )
{
    act.moves_total = moves_total;
    act.moves_left = moves_total;
}

void reload_activity_actor::reload_msg( Character &who, bool finished )
{
    // Item may have been dropped from inventory between turns (e.g. pocket
    // overflow after the reload increased its size); the location is then
    // stale and dereferencing it would crash.
    if( !target_loc ) {
        return;
    }
    item &reloadable = *target_loc;
    const std::string reloadable_name = reloadable.tname();

    const int qty = finished ? quantity : already_loaded;
    const std::string ammo_name = ammo_id->nname( qty );

    const bool ammo_uses_speedloader = ammo_id->has_flag( flag_SPEEDLOADER );
    const bool ammo_uses_speedloader_clip = ammo_id->has_flag( flag_SPEEDLOADER_CLIP );

    if( reloadable.is_gun() ) {
        if( reloadable.has_flag( flag_RELOAD_ONE ) && !ammo_uses_speedloader &&
            !ammo_uses_speedloader_clip ) {

            ccb::sim::messages::push( who.world(),  m_neutral, _( "You insert %dx %s into the %s." ), qty,
                                      ammo_name, reloadable_name );
        }
        make_reload_sound( who, reloadable );
    } else if( ccb::domains::items::is_watertight_container( reloadable ) ) {
        ccb::sim::messages::push( who.world(),  m_neutral, _( "You refill the %s." ), reloadable_name );
    } else {
        ccb::sim::messages::push( who.world(),  m_neutral, _( "You reload the %1$s with %2$s." ),
                                  reloadable_name, ammo_name );
    }
}

void reload_activity_actor::resolve_reload_overflow( Character &who )
{
    if( !target_loc ) {
        awaiting_overflow_choice_ = false;
        return;
    }
    map &here = target_map( who );
    item_location loc = target_loc;
    item &reloadable = *target_loc;
    const std::string reloadable_name = reloadable.tname();

    // Build prompt
    const bool wield_check = who.can_wield( reloadable ).success();
    const std::string prompt_text = string_format( _( "The %s no longer fits in your inventory" ),
        reloadable_name );
    const std::string wield_label = who.has_wield_conflicts( reloadable )
                                    ? string_format( _( "Dispose of %s and wield %s" ),
                                        who.get_wielded_item()->display_name(), reloadable_name )
                                    : string_format( _( "Wield %s" ), reloadable_name );
    const std::string drop_label = string_format( _( "Drop %s" ), reloadable_name );

    int reload_ret = 2;
    if( server_owned ) {
        // Capacity was checked before this turn. A gameplay callback may have
        // changed the pockets since then; retain the item safely without a
        // remote operation opening a menu on the host.
        reload_ret = 2;
    } else {
        std::vector<ccb::protocol::ChoiceOption> options;
        options.reserve( 2 );
        options.push_back( { "wield", wield_label, wield_check } );
        options.push_back( { "drop", drop_label, true } );
        const std::optional<ccb::protocol::ChoiceAnswer> ans =
            ccb::sim::ChoiceSession::consume_active( who.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "activity::reload_overflow", prompt_text, std::move( options ) ) );
        if( !ans &&
            ccb::sim::active_choice_session( who.world() ) != nullptr &&
            ccb::sim::active_choice_session( who.world() )->has_pending_choice() ) {
            awaiting_overflow_choice_ = true;
            return;
        }
        reload_ret = ( ans && !ans->cancelled && ans->selected_id == "wield" && wield_check )
                     ? 1 : 2;
    }

    awaiting_overflow_choice_ = false;
    switch( reload_ret ) {
        case 1:
            // This case is only reachable if wield_check is true

            who.wield( target_loc );
            ccb::sim::messages::push( who.world(),  m_neutral,
                                      _( "The %s no longer fits in your inventory so you wield it instead." ),
                                      reloadable_name );
            target_loc = who.used_weapon();
            break;
        case 2:
        default:
            // In player inventory and player is wielding something.
            if( loc.carrier() ) {
                loc.carrier()->add_msg_if_player( m_neutral,
                                                  _( "The %s no longer fits in your inventory so you drop it instead." ),
                                                  reloadable_name );
            }
            target_loc = here.add_item_or_charges_ret_loc( loc.pos_bub( here ), reloadable );
            loc.remove_item();
            break;
    }
}

void reload_activity_actor::reload( player_activity &act, Character &who, int load_qty )
{
    if( awaiting_overflow_choice_ ) {
        resolve_reload_overflow( who );
        return;
    }
    if( load_qty == 0 ) {
        return;
    }

    if( !can_reload() ) {
        act.set_to_null();
        return;
    }

    item &reloadable = *target_loc;
    item &ammo = *ammo_loc;

    int qty = load_qty ? load_qty : quantity;

    const std::string reloadable_name = reloadable.tname();
    const bool ammo_is_filthy = ammo.is_filthy();

    if( !ccb::domains::items::reload( reloadable,  who, ammo_loc, qty, pocket_index ) ) {
        return;
    }

    if( ammo_is_filthy ) {
        reloadable.set_flag( flag_FILTHY );
    }

    if( reloadable.get_var( "dirt", 0 ) > 7800 ) {
        ccb::sim::messages::push( who.world(),  m_neutral,
                                  _( "You manage to loosen some debris and make your %s somewhat operational." ),
                                  reloadable_name );
        reloadable.set_var( "dirt", ( reloadable.get_var( "dirt",
                                      0 ) - ccb::sim::random::range( who.world(),  790, 2750 ) ) );
    }

    who.body_state().recoil = MAX_RECOIL;

    item_location loc = target_loc;
    // Reload may have caused the item to increase in size more than the pocket/location can contain.
    // We want to avoid this because items will be deleted on a save/load.
    if( loc.check_parent_capacity_recursive() ) {
        return;
    }

    // Attempt to put item in another pocket before prompting
    item_location new_loc = who.try_add( reloadable, nullptr, nullptr, false );
    if( new_loc != item_location::nowhere ) {
        // try_add copied the old item, so remove it now.
        loc.remove_item();
        target_loc = new_loc;
        return;
    }

    resolve_reload_overflow( who );
}

void reload_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( view_only ) {
        if( who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
            who.world()->mp_hooks()->client_step_inventory_activity( *who.world() );
        }
        return;
    }
    if( awaiting_overflow_choice_ ) {
        resolve_reload_overflow( who );
        if( !awaiting_overflow_choice_ ) {
            already_loaded++;
        }
        return;
    }
    if( seconds_per_round != 0
        && already_loaded < quantity
        && ( act.moves_left / 100 ) % seconds_per_round == 0 ) {
        reload( act, who );
        if( !awaiting_overflow_choice_ ) {
            already_loaded++;
        }
    }
}

void reload_activity_actor::make_reload_sound( Character &who, item &reloadable )
{
    if( reloadable.type->gun->reload_noise_volume > 0 ) {
        sfx::play_variant_sound( who.world(), "reload", reloadable.typeId().str(),
                                 sfx::get_heard_volume( who.world(), who.pos_bub() ) );
        sounds::ambient_sound( who.world(), who.pos_bub(), reloadable.type->gun->reload_noise_volume,
                               sounds::sound_t::activity, reloadable.type->gun->reload_noise.translated() );
    }
}

void reload_activity_actor::finish( player_activity &act, Character &who )
{
    if( view_only ) {
        return;
    }
    reload( act, who, quantity - already_loaded );
    if( awaiting_overflow_choice_ ) {
        return;
    }
    already_loaded += quantity - already_loaded;
    reload_msg( who, true );
    act.set_to_null();

    // Auto-chain sibling wells so the player is not prompted once per well.
    // Inventory only - map items were not part of the player's original pick
    // and walking them can surface debugmsgs on unrelated nearby items.
    if( !target_loc || !ccb::domains::items::uses_firing_requirements( *(target_loc) ) ) {
        return;
    }
    const std::vector<item_location> candidates =
        ccb::domains::character::find_ammo( who,  *target_loc, /*empty=*/false, /*radius=*/ -1 );
    if( candidates.empty() ) {
        return;
    }
    int chain_pocket = -1;
    item_location chain_ammo;
    int idx = 0;
    for( const item_pocket *p : ccb::domains::items::get_pockets( *(target_loc),  []( const item_pocket & ) {
    return true;
} ) ) {
        if( p->is_type( pocket_type::MAGAZINE_WELL ) && p->magazine_current() == nullptr ) {
            item_location match;
            for( const item_location &cand : candidates ) {
                if( p->can_reload_with( *cand, true ) ) {
                    if( match ) {
                        match = item_location();
                        break;
                    }
                    match = cand;
                }
            }
            if( match ) {
                chain_pocket = idx;
                chain_ammo = match;
                break;
            }
        }
        ++idx;
    }
    if( !chain_ammo || chain_pocket < 0 ) {
        return;
    }
    const int extra_moves = target_loc->get_var( "dirt", 0 ) > 7800 ? 2500 : 0;
    item::reload_option chain_opt( &who, target_loc, chain_ammo, chain_pocket );
    who.assign_activity( reload_activity_actor( std::move( chain_opt ), extra_moves, server_owned ) );
}

void reload_activity_actor::canceled( player_activity &act, Character &who )
{
    if( view_only ) {
        if( who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
            who.world()->mp_hooks()->client_cancel_inventory_activity( *who.world() );
        }
        return;
    }
    who.body_state().recoil = MAX_RECOIL;
    act.moves_total = 0;
    act.moves_left = 0;
    reload_msg( who );
}

void reload_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "server_owned", server_owned );
    jsout.member( "view_only", view_only );
    jsout.member( "moves_total", moves_total );
    jsout.member( "qty", quantity );
    jsout.member( "pocket_index", pocket_index );
    jsout.member( "target_loc", target_loc );
    jsout.member( "ammo_loc", ammo_loc );
    jsout.member( "ammo_id", ammo_id );
    jsout.member( "seconds_per_round", seconds_per_round );
    jsout.member( "already_loaded", already_loaded );

    jsout.end_object();
}

std::unique_ptr<activity_actor> reload_activity_actor::deserialize( JsonValue &jsin )
{
    reload_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "server_owned", actor.server_owned );
    data.read( "view_only", actor.view_only );
    data.read( "moves_total", actor.moves_total );
    data.read( "qty", actor.quantity );
    // Saves missing the key route through the first-compatible-well path.
    // TODO(multimag): backwards-compat default; remove after a stable release.
    actor.pocket_index = -1;
    data.read( "pocket_index", actor.pocket_index );
    data.read( "target_loc", actor.target_loc );
    data.read( "ammo_loc", actor.ammo_loc );
    data.read( "seconds_per_round", actor.seconds_per_round );
    data.read( "already_loaded", actor.already_loaded );
    if( !data.read( "ammo_id", actor.ammo_id ) ) {
        if( actor.ammo_loc ) {
            actor.ammo_id = actor.ammo_loc->type->id;
        } else if( actor.target_loc ) {
            // Older saves may have consumed the source before their activity
            // time elapsed. Recover the loaded ammo name where possible.
            actor.ammo_id = actor.target_loc->ammo_current();
        }
    }

    return actor.clone();
}

namespace
{
bool reload_actor_locations_accessible( Character &who, map &here,
                                        const reload_activity_actor &actor )
{
    const auto reachable = [&]( const item_location & location ) {
        return location &&
               resolve_item_source( who, here, capture_item_source( who, location ) ) == location;
    };
    return reachable( actor.target() ) && ( !actor.needs_ammunition() ||
                                            reachable( actor.ammunition() ) );
}

bool reload_actor_wield_allowed( const Character &who, const reload_activity_actor &actor,
                                 const item &preview )
{
    if( !who.can_wield( preview ).success() ) {
        return false;
    }
    const item_location weapon = who.get_wielded_item();
    return !weapon || ( !weapon->has_flag( flag_NO_UNWIELD ) &&
                        !( actor.target() && weapon->has_item( *actor.target() ) ) &&
                        !( actor.ammunition() && weapon->has_item( *actor.ammunition() ) ) );
}
} // namespace

void reload_activity_actor::handle_host_operation(
    Character &who, map &here, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( !server_owned || view_only ) {
        activity_actor::handle_host_operation( who, here, operation, request, ctx );
        return;
    }
    if( !reload_actor_locations_accessible( who, here, *this ) ) {
        who.cancel_activity();
        ctx.needs_placement = false;
    } else if( who.get_moves() > 0 && operation == "step" ) {
        const std::uint64_t identity = who.mind().activity.identity_generation();
        const bool ready = prepare_owned_turn( who );
        if( ctx.lifetime && who.mind().activity.identity_generation() == identity ) {
            ctx.needs_placement = !ready;
            if( ready ) {
                who.mind().activity.do_turn( who );
            } else if( !preview_remaining() ) {
                who.cancel_activity();
                ctx.needs_placement = false;
            }
        }
    } else if( who.get_moves() > 0 && operation == "place" && ctx.needs_placement ) {
        const std::string placement = request.get_string( "placement" );
        const std::uint64_t identity = who.mind().activity.identity_generation();
        const auto preview = preview_remaining();
        bool ready = preview &&
                     ( placement != "wield" || reload_actor_wield_allowed( who, *this, *preview ) );
        if( ready && placement == "wield" && who.has_wield_conflicts( *preview ) ) {
            const item_location weapon = who.get_wielded_item();
            ready = who.can_wield( *preview ).success() && request.has_object( "disposition" );
            if( ready ) {
                const JsonObject selected = request.get_object( "disposition" );
                const item_disposition choice{ selected.get_string( "action" ),
                                               selected.get_int64( "container" ),
                                               selected.get_int64( "pocket" ) };
                ready = execute_item_disposition( who, weapon, choice );
            }
        }
        if( ctx.lifetime && who.mind().activity.identity_generation() == identity && ready &&
            ( placement == "wield" || placement == "drop" ) &&
            place_target( who, placement == "wield" ) ) {
            ctx.needs_placement = false;
        }
    }
}

void reload_activity_actor::write_host_status(
    Character &who, const player_activity &/*act*/,
    bool /*active*/, bool needs_placement, JsonOut &out ) const
{
    if( !server_owned || view_only || !needs_placement ) {
        return;
    }
    const auto preview = preview_remaining();
    if( preview ) {
        out.member( "preview", *preview );
        out.member( "can_wield", reload_actor_wield_allowed( who, *this, *preview ) );
    }
}

