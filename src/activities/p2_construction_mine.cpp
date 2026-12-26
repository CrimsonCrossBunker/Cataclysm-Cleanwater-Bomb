#include "activities/activity_host_context.h"
#include "activities/activity_actor.h"
#include "activities/actor_defs_build_camp.h"
#include "activities/activity_item_handling.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_tools_medical.h"
#include "activities/actor_defs_zone_multi.h"

#include <cmath>
#include <stdexcept>
#include <unordered_set>

#include "activities/activity_liquid_handling.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/crafting/construction.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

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

static const activity_id ACT_MULTIPLE_MINE( "ACT_MULTIPLE_MINE" );
static const ter_str_id ter_t_tree( "t_tree" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );
static const trait_id trait_STOCKY_TROGLO( "STOCKY_TROGLO" );

void tent_placement_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = moves_total;
    act.moves_left = moves_total;
}

void tent_placement_activity_actor::finish( player_activity &act, Character &p )
{
    map &here = target_map( p );
    const tripoint_bub_ms center = p.pos_bub() + point( ( radius + 1 ) * target.x(),
                                   ( radius + 1 ) * target.y() );

    // Make a square of floor surrounded by wall.
    for( const tripoint_bub_ms &dest : here.points_in_radius( center, radius ) ) {
        here.furn_set( dest, wall );
    }
    for( const tripoint_bub_ms &dest : here.points_in_radius( center, radius - 1 ) ) {
        here.furn_set( dest, floor );
    }
    // Place the center floor and the door.
    if( floor_center ) {
        here.furn_set( center, *floor_center );
    }
    here.furn_set( p.pos_bub() + target, door_closed );

    ccb::sim::messages::push( p.world(),  m_info, _( "You set up the %s on the ground." ), it.tname() );
    ccb::sim::messages::push( p.world(),  m_info,
                              _( "Examine the center square to pack it up again." ) );
    act.set_to_null();
}

void tent_placement_activity_actor::canceled( player_activity &, Character &p )
{
    map &here = target_map( p );
    here.add_item_or_charges( p.pos_bub() + target, it, true );
}

void tent_placement_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "moves_total", moves_total );
    jsout.member( "wall", wall );
    jsout.member( "floor", floor );
    jsout.member( "floor_center", floor_center );
    jsout.member( "door_closed", door_closed );
    jsout.member( "radius", radius );
    jsout.member( "it", it );
    jsout.member( "target", target );
    jsout.end_object();
}

std::unique_ptr<activity_actor> tent_placement_activity_actor::deserialize( JsonValue &jsin )
{
    item it;
    tent_placement_activity_actor actor( 0, {}, 0, it, {}, {}, {}, {} );
    JsonObject data = jsin.get_object();
    data.read( "moves_total", actor.moves_total );
    data.read( "wall", actor.wall );
    data.read( "floor", actor.floor );
    data.read( "floor_center", actor.floor_center );
    data.read( "door_closed", actor.door_closed );
    data.read( "radius", actor.radius );
    data.read( "it", actor.it );
    data.read( "target", actor.target );
    return actor.clone();
}

void tent_deconstruct_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = moves_total;
    act.moves_left = moves_total;
}

void tent_deconstruct_activity_actor::finish( player_activity &act, Character &who )
{
    map &here = target_map( who );
    for( const tripoint_bub_ms &pt : here.points_in_radius( target, radius ) ) {
        here.furn_set( pt, furn_str_id::NULL_ID() );
    }
    here.add_item_or_charges( target, item( tent,
                                            calendar::now( who.world() != nullptr ? who.world() : here.world() ) ) );
    act.set_to_null();
}

void tent_deconstruct_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "moves_total", moves_total );
    jsout.member( "radius", radius );
    jsout.member( "target", target );
    jsout.member( "tent", tent );
    jsout.end_object();
}

std::unique_ptr<activity_actor> tent_deconstruct_activity_actor::deserialize( JsonValue &jsin )
{
    tent_deconstruct_activity_actor actor( 0, 0, {}, {} );
    JsonObject data = jsin.get_object();
    data.read( "moves_total", actor.moves_total );
    data.read( "radius", actor.radius );
    data.read( "target", actor.target );
    data.read( "tent", actor.tent );

    return actor.clone();
}

build_construction_activity_actor::build_construction_activity_actor(
    const tripoint_abs_ms &location, Character *owner ) : construction_location( location ),
    server_owned( owner != nullptr ), owner_id( owner ? owner->getID() : character_id() )
{
}

build_construction_activity_actor build_construction_activity_actor::client_view()
{
    build_construction_activity_actor actor;
    actor.view_only = true;
    return actor;
}

void build_construction_activity_actor::start( player_activity &, Character &who )
{
    if( !server_owned || view_only ) {
        return;
    }
    map &here = target_map( who );
    partial_con *site = ccb::domains::maps::partial_con_at( here,
                        here.get_bub( construction_location ) );
    if( site ) {
        site_uid = site->uid;
        construction_type = site->id.obj().id;
    }
    if( !prepare_owned_turn( who ) ) {
        who.cancel_activity();
    }
}

void build_construction_activity_actor::canceled( player_activity &, Character &you )
{
    if( view_only && you.world() != nullptr && you.world()->mp_hooks() != nullptr ) {
        you.world()->mp_hooks()->client_cancel_inventory_activity( *you.world() );
    }
}

void build_construction_activity_actor::do_turn( player_activity &act, Character &you )
{
    if( view_only ) {
        if( you.world() != nullptr && you.world()->mp_hooks() != nullptr ) {
            you.world()->mp_hooks()->client_step_inventory_activity( *you.world() );
        }
        return;
    }
    if( server_owned ) {
        if( !prepare_owned_turn( you ) ) {
            you.cancel_activity();
            return;
        }
        if( !decision.empty() ) {
            return;
        }
    }
    map &here = target_map( you );
    const tripoint_bub_ms construction_bub = here.get_bub( construction_location );
    partial_con *pc = ccb::domains::maps::partial_con_at( here,  construction_bub );
    // Maybe the player and the NPC are working on the same construction at the same time
    if( !pc ) {
        if( !( you.world() != nullptr && you.world()->controls() != nullptr ?
               you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ) {
            // if player completes the work while NPC still in activity loop
            you.mind().activity = player_activity();
            you.set_moves( 0 );
        } else {
            you.cancel_activity();
        }
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "%s did not find an unfinished construction at the activity spot." ),
                                  you.disp_name() );
        return;
    }
    if( pc->counter >= 10000000 ) {
        if( !server_owned || ( prepare_owned_turn( you ) && decision.empty() ) ) {
            complete_construction( act, you );
        }
        return;
    }
    ccb::domains::character::set_activity_level( you,  pc->id->activity_level );
    // if you ( or NPC ) are finishing someone else's started construction...
    const construction &built = pc->id.obj();
    if( !you.has_trait( trait_DEBUG_HS ) && !you.meets_skill_requirements( built ) ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "%s can't work on this construction anymore." ),
                                  you.disp_name() );
        you.cancel_activity();
        if( !( you.world() != nullptr && you.world()->controls() != nullptr ?
               you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ) {
            you.mind().activity = player_activity();
            you.set_moves( 0 );
        }
        return;
    }
    // item_counter represents the percent progress relative to the base batch time
    // stored precise to 5 decimal places ( e.g. 67.32 percent would be stored as 6732000 )
    const int old_counter = pc->counter;

    // Base moves for construction with no speed modifier or assistants
    // Clamp to >= 100 to prevent division by 0 or int overflow on characters with high speed;
    const double base_total_moves = std::max( 100, built.time );
    // Current expected total moves, includes construction speed modifiers and assistants
    const double cur_total_moves = std::max( 100, built.adjusted_time( you ) );
    // Delta progress in moves adjusted for current crafting speed
    const double delta_progress = you.get_moves() * base_total_moves / cur_total_moves;
    // Current progress in moves
    const double current_progress = old_counter * base_total_moves / 10000000.0 +
                                    delta_progress;
    const int saved_moves = you.get_moves();
    you.set_moves( 0 );
    const std::uint64_t identity = you.mind().activity.identity_generation();
    const int64_t original_site = pc->uid;
    const safe_reference<Creature> lifetime = you.get_safe_reference();
    pc->id->do_turn_special( construction_bub, you );
    // A deconstruction refusal removes the site and cancels this actor.
    if( !lifetime || you.mind().activity.identity_generation() != identity ) {
        return;
    }
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( you.world() );
    if( cs != nullptr && cs->has_pending_choice() ) {
        you.set_moves( saved_moves );
        return;
    }
    pc = ccb::domains::maps::partial_con_at( here,  construction_bub );
    if( !pc || pc->uid != original_site ) {
        you.cancel_activity();
        return;
    }
    // Current progress as a percent of base_total_moves to 2 decimal places
    pc->counter = std::round( current_progress / base_total_moves * 10000000.0 );
    pc->counter = std::min( pc->counter, 10000000 );
    // If construction_progress has reached 100% or more
    if( pc->counter >= 10000000 ) {
        // Activity is canceled in complete_construction()
        if( !server_owned || ( prepare_owned_turn( you ) && decision.empty() ) ) {
            complete_construction( act, you );
        }
    }
}

std::string build_construction_activity_actor::get_progress_message( const player_activity &,
        const Character &who ) const
{
    if( view_only ) {
        return view_progress;
    }
    map &here = target_map( who );

    const partial_con *pc =
        ccb::domains::maps::partial_con_at( here, here.get_bub( construction_location ) );
    if( pc ) {
        int counter = std::min( pc->counter, 10000000 );
        const int percentage = counter / 100000;

        return string_format( "%d%%", percentage );
    }
    return "";
}

void build_construction_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "construction_location", construction_location );
    jsout.member( "server_owned", server_owned );
    jsout.member( "view_only", view_only );
    jsout.member( "owner_id", owner_id );
    jsout.member( "site_uid", site_uid );
    jsout.member( "construction", construction_type );
    jsout.member( "answers", answers );
    jsout.member( "decision", decision );
    jsout.member( "prompt", prompt );
    jsout.member( "text_choice", text_choice );
    jsout.member( "view_progress", view_progress );
    jsout.end_object();
}

std::unique_ptr<activity_actor> build_construction_activity_actor::deserialize( JsonValue &jsin )
{
    build_construction_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "construction_location", actor.construction_location );
    data.read( "server_owned", actor.server_owned );
    data.read( "view_only", actor.view_only );
    data.read( "owner_id", actor.owner_id );
    data.read( "site_uid", actor.site_uid );
    data.read( "construction", actor.construction_type );
    data.read( "answers", actor.answers );
    data.read( "decision", actor.decision );
    data.read( "prompt", actor.prompt );
    data.read( "text_choice", actor.text_choice );
    data.read( "view_progress", actor.view_progress );

    return actor.clone();
}

std::unique_ptr<activity_actor> multi_build_construction_activity_actor::deserialize(
    JsonValue &jsin )
{
    multi_build_construction_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

void clear_rubble_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = moves;
    act.moves_left = moves;
    if( target ) {
        act.placement = *target;
    }
}

bool clear_rubble_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character & ) const
{
    const clear_rubble_activity_actor &next =
        static_cast<const clear_rubble_activity_actor &>( other );
    return target && next.target && *target == *next.target;
}

void clear_rubble_activity_actor::finish( player_activity &act, Character &who )
{
    map &here = target_map( who );
    const tripoint_bub_ms &pos = here.get_bub( act.placement );
    who.add_msg_if_player( m_info, _( "You clear up the %s." ), here.furnname( pos ) );
    here.furn_set( pos, furn_str_id::NULL_ID() );

    act.set_to_null();

    ccb::domains::maps::maybe_trigger_trap( here,  pos, who, true );
}

void clear_rubble_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves", moves );
    jsout.member( "target", target );

    jsout.end_object();
}

std::unique_ptr<activity_actor> clear_rubble_activity_actor::deserialize( JsonValue &jsin )
{
    clear_rubble_activity_actor actor( {} );

    JsonObject data = jsin.get_object();

    data.read( "moves", actor.moves );
    data.read( "target", actor.target );

    return actor.clone();
}

void pickaxe_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !continue_owned_tool_activity( act, who, mining_tool, owned_target ) ) {
        return;
    }
    const tripoint_bub_ms &pos = target_map( who ).get_bub( mined_location );
    sfx::play_activity_sound( who.world(), "tool", "pickaxe", sfx::get_heard_volume( who.world(),
                              pos ) );
    // each turn is too much
    if( calendar::once_every( who.world(), 1_minutes ) ) {
        //~ Sound of a Pickaxe at work!
        sounds::sound( who.world(), pos, 30, sounds::sound_t::destructive_activity,
                       _( "CHNK!  CHNK!  CHNK!" ) );
    }
}

void jackhammer_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !continue_owned_tool_activity( act, who, mining_tool, owned_target ) ) {
        return;
    }
    const tripoint_bub_ms &pos = target_map( who ).get_bub( mined_location );
    sfx::play_activity_sound( who.world(), "tool", "pickaxe", sfx::get_heard_volume( who.world(),
                              pos ) );
    // each turn is too much
    if( calendar::once_every( who.world(), 1_minutes ) ) {
        //~ Sound of a Pickaxe at work!
        sounds::sound( who.world(), pos, 30, sounds::sound_t::destructive_activity,
                       _( "CHNK!  CHNK!  CHNK!" ) );
    }
}

void pickaxe_activity_actor::mining_strain( Character &who )
{
    if( who.world() != nullptr && who.world()->controls() != nullptr ?
        who.world()->controls()->controlled( who ) : who.has_native_player_control() ) {
        map &here = target_map( who );
        const tripoint_bub_ms mined_location_bub = here.get_bub( mined_location );
        const int helpersize = ccb::domains::character::get_num_crafting_helpers( who,  3 );
        if( ccb::domains::maps::is_bashable( here,  mined_location_bub ) &&
            here.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, mined_location_bub ) &&
            here.ter( mined_location_bub ) != ter_t_tree ) {
            // Tunneling through solid rock is sweaty, backbreaking work
            // Betcha wish you'd opted for the J-Hammer
            if( who.has_trait( trait_STOCKY_TROGLO ) ) {
                who.mod_pain( std::max( 0, ( 1 * static_cast<int>( ccb::sim::random::range( who.world(),  0,
                                             3 ) ) ) - helpersize ) );
            } else {
                who.mod_pain( std::max( 0, ( 2 * static_cast<int>( ccb::sim::random::range( who.world(),  1,
                                             3 ) ) ) - helpersize ) );
            }
        }
    }
}

void mine_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = act.moves_left = to_moves<int>( mining_duration );
    start_owned_tool_activity( act, who, mining_tool, mined_location, owned_target );
}

bool mine_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character &who ) const
{
    const mine_activity_actor &next = static_cast<const mine_activity_actor &>( other );
    return ( !owned_target || ( owned_target->matches( target_map( who ) ) &&
                                owned_target->position == next.mined_location ) ) &&
           mined_location == next.mined_location && mining_tool == next.mining_tool &&
           mining_duration == next.mining_duration;
}

void mine_activity_actor::set_resume_values_internal( const activity_actor &other,
        const Character &who )
{
    const mine_activity_actor &next = static_cast<const mine_activity_actor &>( other );
    mining_tool = next.mining_tool;
    mining_duration = next.mining_duration;
    if( owned_target ) {
        owned_target->tool_source = mining_tool ?
                                    std::make_optional( capture_item_source( who, mining_tool ) ) : std::nullopt;
    } else {
        owned_target = next.owned_target;
    }
}

void mine_activity_actor::finish( player_activity &act, Character &who )
{
    if( !continue_owned_tool_activity( act, who, mining_tool, owned_target ) ) {
        return;
    }
    if( act.execution() == activity_execution::authoritative &&
        !ccb::domains::items::ammo_sufficient( *( mining_tool ),  &who ) ) {
        act.set_to_null();
        return;
    }
    const character_action_guard lifetime( who );
    act.set_to_null();
    map &here = target_map( who );
    const tripoint_bub_ms &pos = here.get_bub( mined_location );

    ccb::domains::maps::destroy( here,  pos, true );
    if( !lifetime ) {
        return;
    }

    who.add_msg_player_or_npc( m_good,
                               _( "You finish digging." ),
                               _( "<npcname> finishes digging." ) );
    mining_strain( who );

    if( mining_tool && ccb::domains::items::needs_charges_to_use( *( mining_tool ) ) ) {
        ccb::domains::items::consume_tool_uses( *( mining_tool ),  1, here, tripoint_bub_ms::zero, &who );
    }

    if( !lifetime ) {
        return;
    }
    if( !who.mind().backlog.empty() && who.mind().backlog.front().id() == ACT_MULTIPLE_MINE ) {
        for( item &elem : here.i_at( pos ) ) {
            activity_helpers::mark_activity_item( elem, who );
            who.inventory_state().may_activity_occupancy_after_end_items_loc.emplace_back(
                map_cursor{ here, here.get_abs( pos ) }, &elem );
        }
    }
}

void mine_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "mining_tool", mining_tool );
    jsout.member( "mined_location", mined_location );
    jsout.member( "mining_duration", mining_duration );
    jsout.member( "owned_target", owned_target );

    jsout.end_object();
}

JsonObject mine_activity_actor::deserialize_base( JsonValue &jsin )
{
    JsonObject data = jsin.get_object();

    data.read( "mining_tool", mining_tool );
    data.read( "mined_location", mined_location );
    data.read( "mining_duration", mining_duration );
    data.read( "owned_target", owned_target );

    return data;
}

std::unique_ptr<activity_actor> pickaxe_activity_actor::deserialize( JsonValue &jsin )
{
    pickaxe_activity_actor actor;
    actor.deserialize_base( jsin );
    return actor.clone();
}

std::unique_ptr<activity_actor> jackhammer_activity_actor::deserialize( JsonValue &jsin )
{
    jackhammer_activity_actor actor;
    actor.deserialize_base( jsin );
    return actor.clone();
}

std::unordered_set<tripoint_abs_ms> multi_mine_activity_actor::multi_activity_locations(
    Character &you )
{
    const zone_query_context query = query_for( you );
    return multi_activity_actor::no_same_tile_locations( you, get_type(), &query );
}

std::optional<int> build_construction_activity_actor::explicit_progress_counter(
    const map &here ) const
{
    if( view_only ) {
        return std::nullopt;
    }
    if( const partial_con *site =
            ccb::domains::maps::partial_con_at( const_cast<map &>( here ),
                    here.get_bub( construction_location ) ) ) {
        return site->counter;
    }
    return std::nullopt;
}

void build_construction_activity_actor::apply_client_view_progress( const JsonObject &response )
{
    set_view_progress( response.get_string( "construction_progress", "" ) );
}

void build_construction_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( server_owned && !view_only ) {
        tracking.tracks_body = true;
        tracking.tracks_needs = true;
    }
}

void build_construction_activity_actor::handle_host_operation(
    Character &who, map &here, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( !server_owned || view_only ) {
        activity_actor::handle_host_operation( who, here, operation, request, ctx );
        return;
    }
    if( !prepare_owned_turn( who ) ) {
        who.cancel_activity();
    } else if( operation == "choose" ) {
        apply_owned_choice( who, request );
    } else if( operation == "step" && who.get_moves() > 0 && waiting_for().empty() ) {
        who.mind().activity.do_turn( who );
    }
}

void build_construction_activity_actor::write_host_status(
    Character &who, const player_activity &act,
    bool /*active*/, bool /*needs_placement*/, JsonOut &out ) const
{
    if( !server_owned || view_only ) {
        return;
    }
    out.member( "construction_progress", get_progress_message( act, who ) );
    out.member( "construction_decision", waiting_for() );
    out.member( "construction_prompt", choice_prompt() );
    out.member( "construction_text", choice_is_text() );
}

