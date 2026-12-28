#include "activities/activity_actor.h"
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/player_activity.h"
#include "domains/character/character.h"
#include "domains/crafting/recipe.h"
#include "item.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/translations.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

craft_activity_actor::craft_activity_actor( item_location &it, const bool is_long,
        Character *owner, bool resuming ) : craft_item( it ), is_long( is_long ),
    resume_planning( resuming )
{
    cached_crafting_speed = 0;
    cached_assistants = 0;
    cached_base_total_moves = 1;
    cached_cur_total_moves = 1;
    cached_workbench_multiplier = 0;
    use_cached_workbench_multiplier = false;
    if( owner ) {
        server_owned = true;
        owner_id = owner->getID();
        owned_source = capture_item_source( *owner, it );
    }
}

craft_activity_actor craft_activity_actor::client_view()
{
    craft_activity_actor actor;
    actor.view_only = true;
    return actor;
}

void craft_activity_actor::check_failure( Character &crafter )
{
    item_location target = craft_item;
    if( !target || target->item_counter < ccb::domains::items::get_next_failure_point( *(target) ) ) {
        return;
    }
    cached_continuation_requirements.reset();
    const safe_reference<Creature> lifetime = crafter.get_safe_reference();
    // The local continuation prompt may cancel and destroy this actor.
    const bool destroy = ccb::domains::items::handle_craft_failure( *(target), crafter, !server_owned );
    if( !lifetime ) {
        return;
    }
    if( destroy && target ) {
        crafter.add_msg_player_or_npc( _( "There is nothing left of the %s to craft from." ),
                                       _( "There is nothing left of the %s <npcname> was crafting." ), target->tname() );
        target.remove_item();
        crafter.cancel_activity();
        return;
    }
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( crafter.world() );
    if( !destroy && cs != nullptr && cs->has_pending_choice() ) {
        pending_continue_craft_query_ = true;
    }
}

void craft_activity_actor::finish( player_activity &act, Character & )
{
    if( !view_only && !server_owned ) {
        act.set_to_null();
    }
}

void craft_activity_actor::canceled( player_activity &, Character &who )
{
    if( view_only ) {
        if( who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
            who.world()->mp_hooks()->client_cancel_inventory_activity( *who.world() );
        }
        return;
    }
    item *craft = craft_item.get_item();
    if( !craft ) {
        return;
    }
    const recipe item_recipe = ccb::domains::items::get_making( *( craft ) );
    const craft_completion_stage stage = ccb::domains::items::get_craft_results( *( craft ) ).stage;
    // Remove either a fully completed workpiece (all results/byproducts already delivered,
    // e.g. a practice craft interrupted while prompting for continuation) or an empty
    // unstarted practice/resultless craft with no components.
    if( stage == craft_completion_stage::done ||
        ( stage == craft_completion_stage::not_started &&
          item_recipe.result() == itype_id::NULL_ID() && craft->components.empty() ) ) {
        craft_item.remove_item();
    }
}

std::string craft_activity_actor::get_progress_message( const player_activity &,
        const Character & ) const
{
    if( view_only ) {
        return view_progress;
    }
    if( !craft_item ) {
        return "";
    }
    const item *it = craft_item.get_item();
    const recipe &making = ccb::domains::items::get_making( *(it) );
    if( making.has_steps() ) {
        const int step_idx = std::clamp( ccb::domains::items::get_current_step( *(it) ), 0,
                                         static_cast<int>( making.steps().size() ) - 1 );
        return string_format( "%s - %s", it->tname(), making.steps()[step_idx].name.translated() );
    }
    return it->tname();
}

float craft_activity_actor::exertion_level() const
{
    if( craft_item ) {
        if( const item *it = craft_item.get_item() ) {
            const recipe &rec = ccb::domains::items::get_making( *(it) );
            if( rec.has_steps() ) {
                const int step = std::clamp( ccb::domains::items::get_current_step( *(it) ), 0,
                                             static_cast<int>( rec.steps().size() ) - 1 );
                return rec.steps()[step].exertion;
            }
        }
    }
    return activity_override;
}

void craft_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "craft_loc", craft_item );
    jsout.member( "long", is_long );
    jsout.member( "activity_override", activity_override );
    jsout.member( "server_owned", server_owned );
    jsout.member( "view_only", view_only );
    jsout.member( "owner_id", owner_id );
    jsout.member( "owned_source", owned_source );
    jsout.member( "input_needed", input_needed );
    jsout.member( "practice_choice_made", practice_choice_made );
    jsout.member( "resume_planning", resume_planning );
    jsout.member( "view_progress", view_progress );
    jsout.member( "next_recipe", next_recipe );
    jsout.member( "next_batch", next_batch );
    jsout.member( "next_location", next_location );
    if( mode_ == mode::waiting ) {
        jsout.member( "mode", "waiting" );
    }
    jsout.end_object();
}

std::unique_ptr<activity_actor> craft_activity_actor::deserialize( JsonValue &jsin )
{
    JsonObject data = jsin.get_object();
    craft_activity_actor actor = craft_activity_actor();
    data.read( "craft_loc", actor.craft_item );
    data.read( "long", actor.is_long );
    data.read( "activity_override", actor.activity_override );
    data.read( "server_owned", actor.server_owned );
    data.read( "view_only", actor.view_only );
    data.read( "owner_id", actor.owner_id );
    data.read( "owned_source", actor.owned_source );
    data.read( "input_needed", actor.input_needed );
    data.read( "practice_choice_made", actor.practice_choice_made );
    data.read( "resume_planning", actor.resume_planning );
    data.read( "view_progress", actor.view_progress );
    data.read( "next_recipe", actor.next_recipe );
    data.read( "next_batch", actor.next_batch );
    data.read( "next_location", actor.next_location );
    std::string mode_str;
    if( data.read( "mode", mode_str ) && mode_str == "waiting" ) {
        actor.mode_ = mode::waiting;
    }
    return actor.clone();
}

std::unique_ptr<activity_actor> multi_craft_activity_actor::deserialize( JsonValue &jsin )
{
    multi_craft_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}
