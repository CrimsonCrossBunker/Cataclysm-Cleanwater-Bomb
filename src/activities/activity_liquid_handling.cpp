#include "activities/activity_liquid_handling.h"

#include <optional>
#include <utility>

#include "activities/activity_actor.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/finite_water.h"
#include "domains/items/handle_liquid.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/liquid_transfer.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_selector.h"
#include "sim/world/world_session_hooks.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_items_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Creature &who )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    return wr->current_map();
}
} // namespace

namespace activity_liquid_handling
{
const item *pending_activity_liquid( Character &who, const std::vector<item_location> &pending )
{
    if( pending.empty() ) {
        return nullptr;
    }
    const item_location &source = pending.back();
    if( !source || !source->made_of( phase_id::LIQUID ) || source->charges <= 0 ||
        source.where() != item_location::type::map ||
        resolve_item_source( who, target_map( who ), capture_item_source( who, source ) ) != source ) {
        return nullptr;
    }
    return source.get_item();
}

bool apply_activity_liquid_choice( Character &who, std::vector<item_location> &pending,
                                   const unload_liquid_choice &choice, bool allow_consequences )
{
    const item *preview = pending_activity_liquid( who, pending );
    if( !preview || choice.source != preview->uid().get_value() ) {
        return false;
    }
    if( choice.kind == LD_NULL ) {
        who.cancel_activity();
        return false;
    }
    if( choice.kind == LD_CONSUME && ( !ccb::domains::character::can_eat( who,  *preview ).success() ||
                                       ( !allow_consequences && !ccb::domains::character::will_eat( who,  *preview, false ).success() ) ) ) {
        return false;
    }
    liquid_dest_opt destination;
    std::optional<int> tank;
    if( choice.kind != LD_CONSUME &&
        !resolve_liquid_destination( who, choice, *preview, destination, tank ) ) {
        return false;
    }
    const character_action_guard lifetime( who );
    map &here = target_map( who );
    const auto context = ccb::domains::maps::get_context_reference( here );
    const auto generation = who.mind().activity.identity_generation();
    const activity_actor *const actor = who.mind().activity.actor.get();
    item_location source = pending.back();
    const auto position = source.pos_abs();
    const int before = source->charges;
    if( choice.kind == LD_GROUND && !finite_water::can_pour_into( here, choice.position ) ) {
        const int moved = ccb::domains::maps::transfer_item_or_charges( here,  destination.pos, source, item( *source ), who, 1,
            true );
        if( moved > 0 && lifetime && context ) {
            who.mod_moves( -100 );
        }
        return moved > 0;
    }
    // Detach before consuming/transferring: destination callbacks cannot expose
    // both the original stack and the already received portion.
    item liquid( *source );
    pending.pop_back();
    source.remove_item();
    if( choice.kind == LD_CONSUME ) {
        const int moves = to_moves<int>( ccb::domains::character::get_consume_time( who,  liquid ) );
        if( ccb::domains::character::consume( who,  liquid, true, true ) != trinary::NONE && lifetime ) {
            who.mod_moves( -moves );
        }
    } else {
        liquid_handler::transfer_liquid( who, liquid, destination, tank );
    }
    const bool handled = liquid.charges < before;
    item_location remainder;
    if( context && liquid.charges > 0 ) {
        item &placed = ccb::domains::maps::add_item_unprocessed( here,  ccb::domains::maps::get_bub( here, position ), std::move( liquid ), true );
        if( !placed.is_null() ) {
            remainder = item_location( map_cursor( here, position ), &placed );
        }
    }
    if( lifetime && context && who.mind().activity.identity_generation() == generation &&
        who.mind().activity.actor.get() == actor ) {
        if( remainder ) {
            pending.push_back( remainder );
        }
    }
    return handled;
}


bool process_activity_liquids( Character &who, std::vector<item_location> &pending )
{
    while( !pending.empty() && !pending_activity_liquid( who, pending ) ) {
        pending.pop_back(); // Missing, moved or frozen results remain at their actual location.
    }
    if( pending.empty() ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = who.world();
    if( !( wr != nullptr && wr->controls() != nullptr ?
           wr->controls()->controlled( who ) : who.has_native_player_control() ) ) {
        item_location source = pending.back();
        pending.pop_back();
        liquid_handler::handle_npc_liquid( source, who );
    } else if( !( wr != nullptr && wr->mp_hooks() != nullptr &&
                  wr->mp_hooks()->is_client_mode( *wr ) ) &&
               wr != nullptr && wr->primary_avatar() != nullptr && &who == &wr->u() ) {
        const character_action_guard lifetime( who );
        const auto context = ccb::domains::maps::get_context_reference( target_map( who ) );
        const auto generation = who.mind().activity.identity_generation();
        const activity_actor *const actor = who.mind().activity.actor.get();
        const item liquid( *pending.back() );
        const auto choice = query_liquid_destination( who, liquid, nullptr,
                            pending.back()->uid().get_value(), true );
        if( lifetime && context && who.mind().activity.identity_generation() == generation &&
            who.mind().activity.actor.get() == actor ) {
            const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( wr );
            if( cs != nullptr && cs->has_pending_choice() ) {
                return true;
            }
            if( choice.kind == LD_NULL ) {
                who.cancel_activity();
            } else if( choice.kind != LD_CONSUME || ccb::domains::character::will_eat( who,  liquid, true ).success() ) {
                if( cs != nullptr && cs->has_pending_choice() ) {
                    return true;
                }
                apply_activity_liquid_choice( who, pending, choice, true );
            }
        }
    }
    return true;
}
} // namespace activity_liquid_handling
