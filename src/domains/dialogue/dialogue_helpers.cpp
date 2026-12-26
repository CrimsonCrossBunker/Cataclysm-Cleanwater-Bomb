#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "dialogue_internal.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

static const std::string EOC_CABLE_RELOCATION_TURN_VAR( "eoc_cable_relocation_turn" );

namespace
{

struct talk_topics_registry {
    std::map<std::string, json_talk_topic> topics;
};

talk_topics_registry g_talk_topics;

} // namespace

namespace ccb::internal::dialogue_split
{

std::map<std::string, json_talk_topic> &talk_topics_map()
{
    return g_talk_topics.topics;
}

std::string bye_message( const npc *npc_actor )
{
    // some dialogues do not have beta actor
    if( !npc_actor ) {
        return "";
    }
    const std::optional < std::string > bye_snippet = npc_actor->myclass->bye_message_override;
    // if no bye_snippet, use default bye snippet
    if( !bye_snippet.has_value() ) {
        return npc_actor->chat_snippets().snip_bye.translated();
    }
    // if null, we want npc to mute bye message
    // snippet categories do not have their own type,
    // therefore do not have type::NULL_ID(), so check it against plain string
    if( bye_snippet.value() == "null" ) {
        return "";
    }
    const std::optional < translation > &bye_message = SNIPPET.random_from_category(
                bye_snippet.value(), ( npc_actor != nullptr ? npc_actor->world() : nullptr ) );
    return bye_message.value_or( no_translation( string_format( "No snippet value for %s",
                                 bye_snippet.value() ) ) ).translated();
}

talk_topic load_inline_topic( const JsonObject &jo, std::string_view src )
{
    const std::string id = jo.get_string( "id" );
    talk_topics_map()[id].load( jo, src );
    return talk_topic( id );
}

Character *get_character_from_id( const std::string &id_str, ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    // Return the character with character_id, return nullptr if counldn't find the character with character_id
    Character *temp_guy = nullptr;

    character_id char_id;
    try {
        char_id = character_id( std::stoi( id_str ) );
    } catch( const std::exception & ) {
        return nullptr;
    }

    // Check Avatar
    if( world->primary_avatar() != nullptr ) {
        Character &player_character = world->u();
        if( char_id == player_character.getID() ) {
            return &player_character;
        }
    }

    // Check visible NPC
    if( world->creatures() != nullptr ) {
        for( npc *guy : world->creatures()->get_npcs_if( [char_id]( const npc & guy ) {
        return guy.getID() == char_id;
        } ) ) {
            temp_guy = guy;
        }
    }

    // Check NPC in the OverMapBuffer
    if( temp_guy == nullptr && world->overmaps() != nullptr ) {
        temp_guy = world->overmaps()->find_npc( char_id ).get();
    }
    return temp_guy;
}

void expand_dialogue_variable_tags( std::string &text, const dialogue &d )
{
    const Creature *actor_creature = d.has_alpha ? d.actor( false )->get_creature() :
                                     ( d.has_beta ? d.actor( true )->get_creature() : nullptr );
    ccb::sim::WorldRuntime *const rt =
        ( actor_creature != nullptr && actor_creature->world() != nullptr )
        ? actor_creature->world()
        : d.world();
    cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
    std::unique_ptr<talker> default_talker = talker::create( rt->player() );
    talker &alpha = d.has_alpha ? *d.actor( false ) : *default_talker;
    talker &beta = d.has_beta ? *d.actor( true ) : *default_talker;
    parse_tags( text, alpha, beta, d );
}

void popup_dialogue_message( ccb::sim::WorldRuntime *const world, const std::string &message,
                             const PopupFlags flags )
{
    notify_or_popup_dialogue( world, "npctalk::dialogue_message", message, flags );
    if( world != nullptr ) {
        ccb::domains::game::cancel_activity_or_ignore_query( *world, distraction_type::eoc, "" );
    }
}

void translate_submap_linked_items( submap &sm, const tripoint_rel_ms &offset )
{
    if( sm.is_uniform() ) {
        return;
    }
    for( int x = 0; x < SEEX; x++ ) {
        for( int y = 0; y < SEEY; y++ ) {
            for( item &it : sm.get_items( point_sm_ms( x, y ) ) ) {
                translate_linked_items( it, offset );
            }
        }
    }
}

void translate_linked_items( visitable &items, const tripoint_rel_ms &offset )
{
    items.visit_items( [&]( item * it, item * ) {
        if( ccb::domains::items::has_link_data( *( it ) ) &&
            !ccb::domains::items::has_no_links( *( it ) ) &&
            ccb::domains::items::link( *( it ) ).t_abs_pos != tripoint_abs_ms::invalid ) {
            ccb::domains::items::link( *( it ) ).t_abs_pos += offset;
            ccb::domains::items::link( *( it ) ).s_bub_pos = tripoint_bub_ms::invalid;
            it->set_var( EOC_CABLE_RELOCATION_TURN_VAR, -1 );
        }
        return VisitResponse::NEXT;
    } );
}

} // namespace ccb::internal::dialogue_split

void translate_vehicle_linked_items( vehicle &veh, const tripoint_rel_ms &offset )
{
    for( const vpart_reference &vpr : veh.get_all_parts() ) {
        for( item &it : veh.get_items( veh.part( vpr.part_index() ) ) ) {
            ccb::internal::dialogue_split::translate_linked_items( it, offset );
        }
    }
    for( const rider_data &rider : veh.get_riders() ) {
        if( rider.psg != nullptr ) {
            if( Character *character = rider.psg->as_character() ) {
                ccb::internal::dialogue_split::translate_linked_items( *character, offset );
            }
        }
    }
}
