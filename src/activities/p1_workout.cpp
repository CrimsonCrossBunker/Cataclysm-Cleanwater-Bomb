#include "activities/activity_actor.h"
#include <algorithm>
#include <cstdint>
#include <set>
#include "domains/systems/spell_casting_choice.h"
#include <stdexcept>
#include <string>
#include <vector>
#include "activities/activity_host_context.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_result_state.h"
#include "domains/crafting/crafting.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/systems/debug.h"
#include "domains/systems/event.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_location.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_combat_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/items/item_crafting_ops.h"

static const activity_id ACT_WORKOUT_ACTIVE( "ACT_WORKOUT_ACTIVE" );
static const activity_id ACT_WORKOUT_HARD( "ACT_WORKOUT_HARD" );
static const activity_id ACT_WORKOUT_LIGHT( "ACT_WORKOUT_LIGHT" );
static const activity_id ACT_WORKOUT_MODERATE( "ACT_WORKOUT_MODERATE" );
static const morale_type morale_feeling_good( "morale_feeling_good" );

bool workout_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character &who ) const
{
    const workout_activity_actor &w_actor = static_cast<const workout_activity_actor &>( other );
    return ( location == w_actor.location && calendar::now( who.world() ) - stop_time <= 10_minutes );
}

void workout_activity_actor::start( player_activity &act, Character &who )
{
    if( who.get_sleepiness() > sleepiness_levels::DEAD_TIRED ) {
        who.add_msg_if_player( _( "You are too tired to exercise." ) );
        act_id = activity_id::NULL_ID();
        act.set_to_null();
        return;
    }
    if( who.get_thirst() > 240 ) {
        who.add_msg_if_player( _( "You are too dehydrated to exercise." ) );
        act_id = activity_id::NULL_ID();
        act.set_to_null();
        return;
    }
    if( who.is_armed() ) {
        who.add_msg_if_player( _( "Empty your hands first." ) );
        act_id = activity_id::NULL_ID();
        act.set_to_null();
        return;
    }
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    map &here = who.world()->current_map();
    // free training requires all limbs intact, but specialized workout machines
    // train upper or lower parts of body only and may permit workout with
    // broken limbs as long as they are not involved by the machine
    bool hand_equipment = ccb::domains::maps::has_flag_furn( here, ter_furn_flag::TFLAG_WORKOUT_ARMS, location );
    bool leg_equipment = ccb::domains::maps::has_flag_furn( here, ter_furn_flag::TFLAG_WORKOUT_LEGS, location );

    if( hand_equipment && ( who.is_limb_broken( body_part_arm_l ) ||
                            who.is_limb_broken( body_part_arm_r ) ) ) {
        who.add_msg_if_player( _( "You cannot train here with a broken arm." ) );
        act_id = activity_id::NULL_ID();
        act.set_to_null();
        return;
    }
    if( leg_equipment && ( who.is_limb_broken( body_part_leg_l ) ||
                           who.is_limb_broken( body_part_leg_r ) ) ) {
        who.add_msg_if_player( _( "You cannot train here with a broken leg." ) );
        act_id = activity_id::NULL_ID();
        act.set_to_null();
        return;
    }
    if( !hand_equipment && !leg_equipment &&
        ( who.is_limb_broken( body_part_arm_l ) ||
          who.is_limb_broken( body_part_arm_r ) ||
          who.is_limb_broken( body_part_leg_l ) ||
          who.is_limb_broken( body_part_leg_r ) ) ) {
        who.add_msg_if_player( _( "You cannot train freely with a broken limb." ) );
        act_id = activity_id::NULL_ID();
        act.set_to_null();
        return;
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.desc_enabled = true;
    cfg.text = _( "Physical effort determines workout efficiency, but also rate of exhaustion." );
    cfg.title = _( "Choose training intensity:" );
    const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
        {
            1, "light", pgettext( "training intensity", "Light" ), true, 'l',
            _( "Light exercise comparable in intensity to walking, but more focused and methodical." ), {}
        },
        {
            2, "moderate", pgettext( "training intensity", "Moderate" ), true, 'm',
            _( "Moderate exercise without excessive exertion, but with enough effort to break a sweat." ), {}
        },
        {
            3, "active", pgettext( "training intensity", "Active" ), true, 'a',
            _( "Active exercise with full involvement.  Strenuous, but in a controlled manner." ), {}
        },
        {
            4, "high", pgettext( "training intensity", "High" ), true, 'h',
            _( "High intensity exercise with maximum effort and full power.  Exhausting in the long run." ), {}
        },
    };
    const int intensity_choice = ccb::sim::prompts::choose_item_menu(
                                     "p1_workout::intensity", cfg, options );
    switch( intensity_choice ) {
        case ccb::sim::prompts::PROMPT_CANCEL:
            act.set_to_null();
            act_id = activity_id::NULL_ID();
            return;
        case 4:
            act_id = ACT_WORKOUT_HARD;
            intensity_modifier = 4;
            break;
        case 3:
            act_id = ACT_WORKOUT_ACTIVE;
            intensity_modifier = 3;
            break;
        case 2:
            act_id = ACT_WORKOUT_MODERATE;
            intensity_modifier = 2;
            break;
        case 1:
        default:
            act_id = ACT_WORKOUT_LIGHT;
            intensity_modifier = 1;
            break;
    }
    const int length = ccb::sim::prompts::prompt_item_query_int(
                           "p1_workout::start_duration", _( "Train for how long (minutes): " ),
                           false ).value_or( 0 );
    if( length > 0 ) {
        duration = length * 1_minutes;
    } else {
        act_id = activity_id::NULL_ID();
        act.set_to_null();
        return;
    }
    act.moves_total = to_moves<int>( duration );
    act.moves_left = act.moves_total;
    if( who.identity().male ) {
        sfx::play_activity_sound( who.world(), "plmove", "sleepiness_m_med",
                                  sfx::get_heard_volume( who.world(), location ) );
    } else {
        sfx::play_activity_sound( who.world(), "plmove", "sleepiness_f_med",
                                  sfx::get_heard_volume( who.world(), location ) );
    }
    who.add_msg_if_player( _( "You start your workout session." ) );
}

void workout_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( who.get_sleepiness() > sleepiness_levels::DEAD_TIRED ) {
        who.add_msg_if_player( _( "You are exhausted so you finish your workout early." ) );
        act.set_to_null();
        return;
    }
    if( who.get_thirst() > 240 ) {
        who.add_msg_if_player( _( "You are dehydrated so you finish your workout early." ) );
        act.set_to_null();
        return;
    }
    if( !rest_mode && who.get_stamina() > who.get_stamina_max() / 3 ) {
        who.mod_stamina( -25 - intensity_modifier );
        if( ccb::sim::random::chance( who.world(),  180 / intensity_modifier ) ) {
            who.mod_sleepiness( 1 );
            who.mod_thirst( 1 );
        }
        if( calendar::once_every( who.world(), 16_minutes / intensity_modifier ) ) {
            //~ heavy breathing when exercising
            std::string huff = _( "yourself huffing and puffing!" );
            sounds::sound( who.world(), location + tripoint::east, 2 * intensity_modifier,
                           sounds::sound_t::speech, huff, true );
        }
        // morale bonus kicks in gradually after 5 minutes of exercise
        if( calendar::once_every( who.world(), 2_minutes ) &&
            ( ( elapsed + act.moves_total - act.moves_left ) * 1_turns / 100 ) > 5_minutes ) {
            who.add_morale( morale_feeling_good, intensity_modifier, 20, 6_hours, 30_minutes );
        }
        if( calendar::once_every( who.world(), 2_minutes ) ) {
            const bool is_primary_player =
                who.world() != nullptr && &who == who.world()->primary_character();
            add_msg_debug_if( is_primary_player,
                              debugmode::DF_ACT_WORKOUT, ccb::domains::character::activity_level_str( who ) );
            add_msg_debug_if( is_primary_player,
                              debugmode::DF_ACT_WORKOUT, act.id().c_str() );
        }
    } else if( !rest_mode ) {
        rest_mode = true;
        who.add_msg_if_player( _( "You catch your breath for few moments." ) );
    } else if( who.get_stamina() >= who.get_stamina_max() ) {
        rest_mode = false;
        who.add_msg_if_player( _( "You get back to your training." ) );
    }
}

void workout_activity_actor::finish( player_activity &act, Character &who )
{
    if( !query_keep_training( act, who ) ) {
        act.set_to_null();
        who.add_msg_if_player( _( "You finish your workout session." ) );
    }
}

void workout_activity_actor::canceled( player_activity &/*act*/, Character &who )
{
    stop_time = calendar::now( who.world() );
}

bool workout_activity_actor::query_keep_training( player_activity &act, Character &who )
{
    if( disable_query || who.world() == nullptr || &who != who.world()->primary_character() ) {
        elapsed += act.moves_total - act.moves_left;
        act.moves_total = to_moves<int>( 60_minutes );
        act.moves_left = act.moves_total;
        return true;
    }
    int length = 0;
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "You have finished your training cycle, keep training?" );
    cfg.text = _( "You have finished your training cycle, keep training?" );
    const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
        { 1, "stop", _( "Stop training." ), true, 'S', {}, {} },
        { 2, "continue", _( "Continue training." ), true, 'c', {}, {} },
        { 3, "continue_always", _( "Continue training and don't ask again." ), true, 'C', {}, {} },
    };
    const int keep_choice = ccb::sim::prompts::choose_item_menu(
                                "p1_workout::keep_training", cfg, options );
    switch( keep_choice ) {
        case ccb::sim::prompts::PROMPT_CANCEL:
        case 1:
            act_id = activity_id::NULL_ID();
            act.set_to_null();
            return false;
        case 3:
            disable_query = true;
            elapsed += act.moves_total - act.moves_left;
            act.moves_total = to_moves<int>( 60_minutes );
            act.moves_left = act.moves_total;
            return true;
        case 2:
        default:
            length = ccb::sim::prompts::prompt_item_query_int(
                         "p1_workout::continue_duration", _( "Train for how long (minutes): " ),
                         false ).value_or( 0 );
            elapsed += act.moves_total - act.moves_left;
            duration = 0_minutes;
            if( length > 0 ) {
                duration = length * 1_minutes;
            }
            act.moves_total = to_moves<int>( duration );
            act.moves_left = act.moves_total;
            return true;
    }
}

void workout_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "disable_query", disable_query );
    jsout.member( "act_id", act_id );
    jsout.member( "duration", duration );
    jsout.member( "location", location );
    jsout.member( "stop_time", stop_time );
    jsout.member( "elapsed", elapsed );
    jsout.member( "intensity_modifier", intensity_modifier );
    jsout.member( "rest_mode", rest_mode );

    jsout.end_object();
}

std::unique_ptr<activity_actor> workout_activity_actor::deserialize( JsonValue &jsin )
{
    workout_activity_actor actor{ tripoint_bub_ms::invalid };

    JsonObject data = jsin.get_object();

    data.read( "disable_query", actor.disable_query );
    data.read( "act_id", actor.act_id );
    data.read( "duration", actor.duration );
    data.read( "location", actor.location );
    data.read( "stop_time", actor.stop_time );
    data.read( "elapsed", actor.elapsed );
    data.read( "intensity_modifier", actor.intensity_modifier );
    data.read( "rest_mode", actor.rest_mode );

    return actor.clone();
}

bool craft_activity_actor::suppresses_practice_sync() const
{
    return server_owned && !view_only && input_needed != "repeat" &&
           !( craft_item &&
              ccb::domains::items::get_craft_results( *(craft_item) ).stage >= craft_completion_stage::byproducts );
}

std::optional<int> craft_activity_actor::explicit_progress_counter( const map &/*here*/ ) const
{
    if( server_owned && !view_only && craft_item ) {
        return craft_item->item_counter;
    }
    return std::nullopt;
}

void craft_activity_actor::apply_client_view_progress( const JsonObject &response )
{
    if( view_only ) {
        update_view_progress( response.get_string( "craft_progress", "" ) );
    }
}

void craft_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( server_owned && !view_only ) {
        tracking.tracks_crafting = true;
        tracking.tracks_body = true;
        tracking.tracks_needs = true;
    }
}

void craft_activity_actor::handle_host_operation(
    Character &who, map &here, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( !server_owned || view_only ) {
        activity_actor::handle_host_operation( who, here, operation, request, ctx );
        return;
    }
    if( operation == "restart" ) {
        if( who.is_dead_state() || who.get_moves() <= 0 || waiting_for() != "repeat" ) {
            return;
        }
        const JsonObject selection = request.get_object( "selection" );
        if( selection.get_string( "recipe" ) != repeat_recipe().str() ||
            selection.get_int( "batch" ) != repeat_batch() ||
            !selection.get_bool( "long" ) ) {
            return;
        }
        auto command = craft_command::from_selection( who, selection );
        if( !command || !command->is_owned_start() ) {
            return;
        }
        who.cancel_activity();
        if( !ctx.lifetime || who.mind().activity ) {
            return;
        }
        *who.inventory_state().last_craft = std::move( *command );
        who.inventory_state().last_craft->execute_prepared();
    } else if( !prepare_owned_turn( who ) ) {
        who.cancel_activity();
    } else if( who.get_moves() > 0 && operation == "step" && waiting_for().empty() ) {
        who.mind().activity.do_turn( who );
    } else if( operation == "choose" ) {
        apply_owned_choice( who, request );
    } else if( who.get_moves() > 0 && operation == "results" &&
               ( waiting_for() == "results" || waiting_for() == "components" ) ) {
        std::vector<unload_liquid_choice> liquids;
        request.read( "liquids", liquids, true );
        std::set<int64_t> seen;
        const bool valid = std::all_of( liquids.begin(), liquids.end(),
        [&]( const unload_liquid_choice & choice ) {
            return seen.insert( choice.source ).second && choice.kind >= LD_NULL &&
                   choice.kind <= LD_GROUND && choice.kind != LD_CONSUME;
        } );
        if( valid ) {
            deliver_owned_results( who, liquids );
        }
    }
}

void craft_activity_actor::write_host_status(
    Character &who, const player_activity &act,
    bool /*active*/, bool /*needs_placement*/, JsonOut &out ) const
{
    if( !server_owned || view_only ) {
        return;
    }
    out.member( "craft_progress", get_progress_message( act, who ) );
    out.member( "craft_decision", waiting_for() );
    if( !waiting_for().empty() && craft_item ) {
        out.member( "craft_preview", *craft_item );
    }
    if( waiting_for() == "repeat" ) {
        out.member( "craft_recipe", repeat_recipe() );
        out.member( "craft_batch", repeat_batch() );
        out.member( "craft_location", repeat_location() );
    }
}

