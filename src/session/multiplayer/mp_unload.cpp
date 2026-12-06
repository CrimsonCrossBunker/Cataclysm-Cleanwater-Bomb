#include "session/multiplayer/mp_unload.h"

#include <set>

#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/items/flag.h"
#include "item.h"
#include "domains/items/item_uid.h"
#include "domains/systems/json.h"
#include "sim/map/map_world_access.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vpart_position.h"

namespace cata_mp
{
void unload_intent::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "root", root );
    out.member( "target", target );
    out.member( "destination", destination );
    out.member( "sources", sources );
    out.member( "liquids", liquids );
    out.end_object();
}

void unload_intent::deserialize( const JsonObject &object )
{
    object.read( "root", root, true );
    object.read( "target", target, true );
    object.read( "destination", destination );
    object.read( "sources", sources, true );
    object.read( "liquids", liquids, true );
}

unload_intent make_unload_intent( const Character &who, const item_location &root,
                                  const unload_selection &selection,
                                  const std::vector<unload_liquid_choice> &liquids )
{
    unload_intent intent;
    intent.root = capture_item_source( who, root );
    intent.target = capture_item_source( who, selection.target );
    intent.sources = selection.sources;
    intent.liquids = liquids;
    return intent;
}

bool start_owned_unload( Character &who, map &here, const JsonObject &request )
{
    if( who.mind().activity || who.is_dead_state() || who.get_moves() <= 0 ) {
        return false;
    }
    unload_intent intent;
    request.read( "unload", intent, true );
    item_location root = resolve_item_source( who, here, intent.root );
    unload_selection selection{ resolve_item_source( who, here, intent.target ), intent.sources };
    if( !valid_unload_selection( root, selection ) ) {
        return false;
    }
    std::set<int64_t> available;
    {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
        visit_unload_liquids( selection, calendar::now( ccb::sim::map_world( here ) ), [&]( int64_t identity,
        const item & ) {
            available.insert( identity );
        } );
    }
    std::set<int64_t> seen;
    std::vector<unload_liquid_choice> choices;
    for( const unload_liquid_choice &choice : intent.liquids ) {
        if( !available.count( choice.source ) || !seen.insert( choice.source ).second ||
            choice.kind < LD_NULL || choice.kind > LD_GROUND || choice.kind == LD_CONSUME ) {
            return false;
        }
        if( choice.kind == LD_ITEM ) {
            if( !resolve_item_source( who, here, choice.container ) ) {
                return false;
            }
        }
        choices.push_back( choice );
    }
    item_location destination;
    if( !intent.destination.path.empty() ) {
        destination = resolve_item_source( who, here, intent.destination );
        if( !destination || !root->is_container() ) {
            return false;
        }
    }
    return start_item_unload( who, root, selection, false, destination, choices );
}

void client_select_unload( const item_location &root, const item_location &new_container )
{
    ccb::sim::WorldRuntime *const world = root.world() != nullptr ? root.world() :
                                          new_container.world();
    if( world == nullptr || world->primary_avatar() == nullptr ) {
        return;
    }
    Character &u = world->u();
    world_session &session = *world->multiplayer_session();
    if( !is_client_mode( session ) || is_client_waiting_for_ack( session ) || u.get_moves() <= 0 ) {
        return;
    }
    if( new_container ) {
        unload_intent intent = make_unload_intent( u, root, { root, {} }, {} );
        intent.destination = capture_item_source( u, new_container );
        client_start_unload( *world, intent );
        return;
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( u.world() ) );
    const auto selection = query_unload_selection( root );
    if( !selection ) {
        return;
    }
    std::vector<unload_liquid_choice> choices;
    visit_unload_liquids( *selection, calendar::now( u.world() ), [&]( int64_t identity,
    const item & liquid ) {
        item preview = liquid;
        if( !selection->target->is_container() && selection->target->is_filthy() ) {
            preview.set_flag( flag_FILTHY );
        }
        choices.push_back( query_liquid_destination( u, preview, &*selection->target, identity ) );
    } );
    client_start_unload( *world, make_unload_intent( u, root, *selection, choices ) );
}
} // namespace cata_mp
