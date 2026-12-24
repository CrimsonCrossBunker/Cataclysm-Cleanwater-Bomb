#include "activities/hacksaw_activity.h"

#include <algorithm>
#include <optional>

#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/itype.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/map/map_query_ops.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"

namespace
{
std::optional<player_activity> proposed_work( Character &who, const item_location &portable,
        const tripoint_abs_ms &target, const mounted_tool_source *mounted, const item &tool )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( who.is_dead_state() || who.has_effect( efftype_id( "incorporeal" ) ) ||
        !valid_adjacent_tool_target( adjacent_tool_action::saw, who, here, tool, target ) ||
        !ccb::domains::items::ammo_sufficient( tool,  mounted ? nullptr : &who, "HACKSAW" ) ||
        ( !mounted && ( !portable || portable->is_broken() ||
                        resolve_item_source( who, here, capture_item_source( who, portable ) ) != portable ) ) ) {
        return std::nullopt;
    }
    hacksaw_activity_actor actor( ccb::domains::maps::get_bub( here, target ), portable );
    actor.bind_owned_work( who, target, mounted );
    player_activity activity( actor );
    activity.set_execution( activity_execution::authoritative );
    return activity;
}
} // namespace

bool query_hacksaw_work( Character &who, const item &tool, const tripoint_abs_ms &target,
                         const mounted_tool_source *mounted )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    const item_location source = mounted ? item_location::nowhere :
                                 locate_cutting_tool( who, const_cast<item &>( tool ) );
    auto proposed = proposed_work( who, source, target, mounted, tool );
    if( !proposed ) {
        return false;
    }
    // Call only the duration calculation, never start_or_resume's gameplay events.
    proposed->actor->start( *proposed, who );
    if( !*proposed ) {
        return false;
    }
    const bool resume = !who.mind().backlog.empty() &&
                        who.mind().backlog.front().can_resume_with( *proposed, who );
    player_activity preview = resume ? who.mind().backlog.front() : *proposed;
    if( resume ) {
        preview.set_resume_values( *proposed, who );
    }
    const int remaining = static_cast<const hacksaw_activity_actor &>( *preview.actor ).moves_left;
    std::string query = string_format( resume ? _( "Resume cutting up metal using your %1$s?" ) :
                                       _( "Cut up metal using your %1$s?" ), tool.tname() );
    const float weariness = ccb::domains::character::exertion_adjusted_move_multiplier( who,
                            preview.exertion_level() );
    const time_duration duration = time_duration::from_turns( remaining * weariness / who.get_speed() );
    query += "\n" + std::string( _( "Time to complete: " ) ) +
             colorize( to_string( who.world(), duration, true ), c_light_gray );
    const auto scale = tool.type->ammo_scale.find( "HACKSAW" );
    const int scale_factor = scale == tool.type->ammo_scale.end() ? 1 : scale->second;
    if( scale_factor > 0 ) {
        if( ccb::domains::items::uses_firing_requirements( tool ) ) {
            const int per_turn = std::max( 1, static_cast<int>( who.get_speed() * weariness ) );
            const int first = std::min( remaining, std::max( 1,
                                        static_cast<int>( who.get_moves() * weariness ) ) );
            const int rest = std::max( 0, remaining - first );
            const int turns = 1 + ( rest + per_turn - 1 ) / per_turn;
            const std::string req = ccb::domains::items::format_consumption_requirements(
                                        tool, "HACKSAW", gun_mode_id( "DEFAULT" ), turns );
            if( !req.empty() ) {
                query += "\n" + string_format( _( "This will require: %s." ), req );
            }
        } else if( ccb::domains::items::ammo_required( tool ) ) {
            const int charges = ccb::domains::items::ammo_required( tool ) * scale_factor * remaining / 100;
            if( charges > 0 ) {
                const itype_id ammo_id = tool.ammo_current();
                if( !ammo_id.is_null() && ammo_id->ammo ) {
                    query += "\n" + ( ammo_id->ammo->type == ammotype( "battery" ) ?
                                      string_format( _( "This will require %d kJ." ), charges ) :
                                      string_format( _( "This will require %d %s." ), charges, ammo_id->nname( charges ) ) );
                }
            }
        }
    }
    if( !ccb::sim::prompts::confirm_actor_yn_or_decline(
            who, "hacksaw_activity::confirm", query ) ) {
        who.add_msg_if_player( m_info, _( "You decide not to cut up this metal." ) );
        return false;
    }
    return true;
}

bool start_hacksaw_work( Character &who, const item_location &tool,
                         const tripoint_abs_ms &target, const mounted_tool_source *mounted )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const auto proxy = mounted ? mounted_tool_item( who, here, *mounted ) : std::nullopt;
    const item *used = mounted ? ( proxy ? &*proxy : nullptr ) : ( tool ? tool.get_item() : nullptr );
    if( !used || who.mind().activity ) {
        return false;
    }
    auto proposed = proposed_work( who, tool, target, mounted, *used );
    if( !proposed ) {
        return false;
    }
    if( !ccb::domains::items::activation_success( *( used ), who.world() ) ) {
        who.add_msg_if_player( m_bad,
                               _( "The blade of your %s disconnects at one end, so you put it back into place." ), used->tname() );
        return false;
    }
    const character_action_guard lifetime( who );
    who.assign_activity( *proposed );
    if( !lifetime ) {
        return false;
    }
    return who.mind().activity.id() == activity_id( "ACT_HACKSAW" );
}
