#include <cassert>
#include <string>
#include <vector>

#include "protocol/handles.h"
#include "sim/world/message_sink.h"
#include "sim/world/mutation_scope.h"
#include "sim/world/world_mutation_log.h"

namespace
{

using namespace ccb::protocol;
using namespace ccb::sim;

void test_mutation_log_and_dedup()
{
    WorldMutationLog log;
    assert( log.empty() );

    // Invalid entity ref is ignored.
    log.entity_changed( entity_ref{} );
    assert( log.dirty_entities().empty() );

    const entity_ref player = entity_ref::from_character( 10 );
    const entity_ref npc = entity_ref::from_character( 20 );

    log.tile_changed( world_coord{ 1, 2, 0 } );
    log.tile_changed( world_coord{ 3, 4, 0 } );
    log.tile_changed( world_coord{ 1, 2, 0 } );
    assert( log.dirty_tiles().size() == 2 );
    assert( log.dirty_tiles()[0] == ( world_coord{ 1, 2, 0 } ) );
    assert( log.dirty_tiles()[1] == ( world_coord{ 3, 4, 0 } ) );

    log.entity_changed( player );
    log.entity_changed( npc );
    log.entity_changed( player );
    assert( log.dirty_entities().size() == 2 );

    DomainEvent move_ev;
    move_ev.turn = 5;
    move_ev.kind = DomainEventKind::entity_moved;
    move_ev.actor = player;
    move_ev.from_pos = world_coord{ 1, 2, 0 };
    move_ev.to_pos = world_coord{ 9, 9, 0 };
    const auto s1 = log.emit( move_ev );
    const auto s2 = log.emit_message( MessageSpec{
        "pick_up", MessageSeverity::good, player, entity_ref{},
        world_coord{ 9, 9, 0 },
        "You pick up {item}.", "{subject} picks up {item}.",
        { { "item", "crowbar" } }
    }, 5 );
    assert( s1 == 1 && s2 == 2 );
    assert( log.events().size() == 2 );
    assert( log.messages().size() == 1 );
    assert( log.dirty_tiles().size() == 3 );

    WorldMutationLog second;
    second.emit_message( MessageSpec{
        "hit", MessageSeverity::bad, npc, player,
        world_coord{ 30, 30, 0 },
        "You swing at {target}.", "{subject} swings at {target}.", {}
    }, 6 );
    log.merge_from( second );
    assert( log.events().size() == 3 );
    assert( log.events()[2].sequence == 3 );
    assert( log.messages().size() == 2 );

    log.clear();
    assert( log.empty() );
    assert( log.next_sequence() == 4 );

    log.reset();
    assert( log.next_sequence() == 1 );
}

void test_message_sink_observers()
{
    const entity_ref p1 = entity_ref::from_character( 1 );
    const entity_ref p2 = entity_ref::from_character( 2 );
    WorldMutationLog log;

    log.emit_message( MessageSpec{
        "reload", MessageSeverity::info, p1, entity_ref{},
        world_coord{ 10, 10, 0 },
        "{subject} reload the {gun}.", "{subject} reloads their {gun}.",
        { { "gun", "pistol" } }
    }, 10 );
    log.emit_message( MessageSpec{
        "far_shout", MessageSeverity::warning, p2, entity_ref{},
        world_coord{ 100, 100, 0 },
        "You shout loudly.", "{subject} shouts loudly.", {}
    }, 10 );

    MessageSink sink;
    sink.ingest( log );
    assert( sink.size() == 2 );

    auto resolver = [p1, p2]( const entity_ref r ) -> std::string {
        if( r == p1 ) {
            return "Alice";
        }
        if( r == p2 ) {
            return "Bob";
        }
        return {};
    };

    const ObserverContext obs_p1{ p1, "Someone", "something", world_coord{ 10, 10, 0 }, 24 };
    const auto p1_msgs = sink.render_for( obs_p1, resolver );
    assert( p1_msgs.size() == 1 );
    assert( p1_msgs[0].text == "you reload the pistol." );

    const ObserverContext obs_p2{ p2, "Someone", "something", world_coord{ 11, 10, 0 }, 24 };
    const auto p2_msgs = sink.render_for( obs_p2, resolver );
    assert( p2_msgs.size() == 2 );
    assert( p2_msgs[0].text == "Alice reloads their pistol." );
    assert( p2_msgs[1].text == "You shout loudly." );
}

void test_mutation_scope()
{
    const MutationScope actor = MutationScope::actor_only();
    assert( actor.touches( MutationDomain::actor_state ) );
    assert( !actor.mutates_actor_inventory );
    assert( !actor.mutates_world_tiles );

    const MutationScope both = MutationScope::tiles_and_inventory( { world_coord{ 1, 1, 0 } } );
    assert( both.touches( MutationDomain::inventory ) );
    assert( both.touches( MutationDomain::local_tiles ) );
    assert( both.mutates_actor_inventory );
    assert( both.mutates_world_tiles );
    assert( both.target_tiles.size() == 1 );
}

} // namespace

int main()
{
    test_mutation_log_and_dedup();
    test_message_sink_observers();
    test_mutation_scope();
    return 0;
}
