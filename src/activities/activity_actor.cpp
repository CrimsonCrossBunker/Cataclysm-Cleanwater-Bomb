#include "activities/activity_actor.h"

#include <vector>

#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_craft_farm.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_study_loot.h"
#include "activities/actor_defs_tools_medical.h"
#include "activities/actor_defs_vehicle_leisure.h"
#include "activities/actor_defs_wait_service.h"
#include "activities/actor_defs_zone_multi.h"
#include "activities/activity_host_context.h"
#include "activities/repair_item_activity.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/clzones.h"
#include "domains/items/item_location.h"
#include "domains/items/item_move.h"
#include "domains/systems/json.h"
#include "domains/items/liquid_transfer.h"
#include "activities/player_activity.h"
#include "activities/repair_activity.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/character.h"

ccb::sim::MutationScope activity_actor::declare_mutations() const
{
    return ccb::sim::MutationScope::actor_only();
}

void activity_actor::handle_host_operation(
    Character &who, map &/*here*/, const std::string &operation,
    const JsonObject &/*request*/, activity_host_op_context &/*ctx*/ )
{
    if( who.mind().activity.execution() == activity_execution::authoritative &&
        operation == "step" && who.get_moves() > 0 ) {
        who.mind().activity.do_turn( who );
    }
}

std::optional<zone_query_context> activity_actor::zone_query_for( const Character & ) const
{
    return std::nullopt;
}

std::optional<item> activity_actor::pop_heating_liquid( std::int64_t )
{
    return std::nullopt;
}

bool activity_actor::finish_heating_liquid( item &, bool &queue_empty )
{
    queue_empty = false;
    return false;
}

bool activity_actor::on_bionic_water_transfer_result( Character &, bool, units::energy )
{
    return false;
}

bool activity_actor::prepare_bionic_water_turn( Character &, std::optional<item> &, std::int64_t & )
{
    return false;
}

bool activity_actor::apply_bionic_water_choice( Character &, const unload_liquid_choice &, bool )
{
    return false;
}

std::optional<int> activity_actor::zone_sort_viewport_restore_zoom( bool ) const
{
    return std::nullopt;
}

bool activity_actor::collect_zone_sort_viewport_tiles(
    std::unordered_set<tripoint_abs_ms> &, bool &has_active_viewport ) const
{
    has_active_viewport = false;
    return false;
}

std::optional<bool> activity_actor::owned_construction_confirmation( const std::string & ) const
{
    return std::nullopt;
}

std::optional<int> activity_actor::target_vehicle_part_index( const vehicle & ) const
{
    return std::nullopt;
}

void activity_actor::allow_remote_start( Character &, const item_location &, std::int64_t ) {}

void activity_actor::allow_bionic_remote_start( unsigned int, std::int64_t ) {}

void activity_actor::answer_security( Character &, bool ) {}

void activity_actor::append_liquid_transfer_changes(
    std::vector<tripoint_abs_ms> &, std::vector<std::int64_t> & ) const {}

bool activity_actor::matches_training_assignment( const training_activity_actor & ) const
{
    return false;
}

std::optional<zone_query_context> zone_activity_actor::zone_query_for( const Character &who ) const
{
    return query_for( who );
}

void zone_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative ) {
        tracking.refresh_observers = true;
    }
}

std::optional<zone_query_context> multi_zone_activity_actor::zone_query_for(
    const Character &who ) const
{
    return query_for( who );
}

void multi_zone_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative ) {
        tracking.refresh_observers = true;
    }
}

bool aim_activity_actor::resolve_aim_weapon( Character &who, item_location &out )
{
    out = get_weapon( who );
    return true;
}

bool aim_activity_actor::apply_bionic_weapon_preview( unsigned int uid, const item &preview )
{
    if( bionic_uid == uid ) {
        update_bionic_weapon( uid, preview );
        return true;
    }
    return false;
}

void bash_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative && owned_target ) {
        tracking.refresh_observers = true;
        tracking.changed_tiles.push_back( *owned_target );
    }
}

void bash_activity_actor::handle_host_operation(
    Character &who, map &here, const std::string &operation,
    const JsonObject &request, activity_host_op_context &/*ctx*/ )
{
    if( !can_smash_at( who, here ) ) {
        who.cancel_activity();
    } else if( operation == "choose" && needs_confirmation() && request.has_bool( "confirm" ) ) {
        if( request.get_bool( "confirm" ) ) {
            confirm_continuation();
        } else {
            who.cancel_activity();
        }
    } else if( operation == "step" && who.get_moves() > 0 && !needs_confirmation() ) {
        who.mind().activity.do_turn( who );
    }
}

void bash_activity_actor::write_host_status(
    Character &/*who*/, const player_activity &/*act*/,
    bool active, bool /*needs_placement*/, JsonOut &out ) const
{
    if( active && needs_confirmation() ) {
        out.member( "smash_prompt", "continue" );
    }
}

void spellcasting_activity_actor::handle_host_operation(
    Character &who, map &/*here*/, const std::string &operation,
    const JsonObject &request, activity_host_op_context &/*ctx*/ )
{
    if( operation == "choose" && who.get_moves() > 0 && request.has_object( "spell_choice" ) ) {
        spell_casting_choice choice;
        request.read( "spell_choice", choice, true );
        apply_choice( who, std::move( choice ) );
    } else if( operation == "step" && who.get_moves() > 0 && !pending_choice() ) {
        who.mind().activity.do_turn( who );
    }
}

void spellcasting_activity_actor::write_host_status(
    Character &/*who*/, const player_activity &/*act*/,
    bool /*active*/, bool /*needs_placement*/, JsonOut &out ) const
{
    if( pending_choice() ) {
        out.member( "spell_prompt", *pending_choice() );
    }
}

void move_items_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative && owned_selection ) {
        append_item_move_tiles( *owned_selection, tracking.changed_tiles );
    }
}

void consume_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative && ground_continuation ) {
        tracking.refresh_observers = true;
        tracking.changed_tiles.push_back( ground_continuation->position );
    }
    if( server_owned && !view_only ) {
        tracking.tracks_needs = true;
        tracking.refresh_observers = tracking.refresh_observers || consumes_vehicle_water();
        if( const auto position = ground_source() ) {
            tracking.refresh_observers = true;
            tracking.changed_tiles.push_back( *position );
        }
    }
}

void consume_activity_actor::handle_host_operation(
    Character &who, map &here, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( !server_owned || view_only ) {
        activity_actor::handle_host_operation( who, here, operation, request, ctx );
        return;
    }
    if( !prepare_owned_turn( who ) ) {
        who.cancel_activity();
    } else if( who.get_moves() > 0 && operation == "step" ) {
        who.mind().activity.do_turn( who );
    }
}

void safecracking_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative ) {
        if( const auto work = work_location() ) {
            tracking.refresh_observers = true;
            tracking.changed_tiles.push_back( *work );
        }
    }
}

void unload_activity_actor::handle_host_operation(
    Character &who, map &here, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( !is_server_owned() || is_client_view() ) {
        activity_actor::handle_host_operation( who, here, operation, request, ctx );
        return;
    }
    const item_location resolved = unload_target( who );
    if( !resolved ||
        resolve_item_source( who, here, capture_item_source( who, resolved ) ) != resolved ) {
        who.cancel_activity();
    } else if( who.get_moves() > 0 && operation == "step" ) {
        who.mind().activity.do_turn( who );
    }
}

void disassemble_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative ) {
        tracking.refresh_observers = true;
    }
}

void disassemble_activity_actor::handle_host_operation(
    Character &who, map &/*here*/, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( operation == "choose" && who.get_moves() > 0 && request.has_object( "disassembly_choice" ) ) {
        disassembly_preparation choice;
        request.read( "disassembly_choice", choice, true );
        ctx.refresh_observers = true;
        apply_preparation( who, std::move( choice ) );
    } else if( operation == "choose" && who.get_moves() > 0 && request.has_object( "liquid" ) ) {
        unload_liquid_choice choice;
        request.read( "liquid", choice, true );
        ctx.refresh_observers = true;
        apply_liquid_choice( who, choice, request.get_bool( "allow_consequences", false ) );
    } else if( operation == "step" && who.get_moves() > 0 &&
               !pending_preparation( who ) && !pending_liquid( who ) ) {
        who.mind().activity.do_turn( who );
    }
}

void disassemble_activity_actor::write_host_status(
    Character &who, const player_activity &/*act*/,
    bool /*active*/, bool /*needs_placement*/, JsonOut &out ) const
{
    if( const auto selection = pending_preparation( who ) ) {
        out.member( "disassembly_prompt", *selection );
    }
    if( const item *liquid = pending_liquid( who ) ) {
        out.member( "liquid_source_uid", liquid->uid().get_value() );
        out.member( "liquid_preview", *liquid );
    }
}

void insert_item_activity_actor::handle_host_operation(
    Character &who, map &here, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( !server_owned || view_only ) {
        activity_actor::handle_host_operation( who, here, operation, request, ctx );
        return;
    }
    if( !prepare_owned_turn( who ) ) {
        who.cancel_activity();
    } else if( who.get_moves() > 0 && operation == "step" ) {
        who.mind().activity.do_turn( who );
    }
}

void vehicle_activity_actor::collect_host_replication_hints(
    const Character &who, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative ) {
        if( const auto pos = owned_work_position() ) {
            tracking.refresh_observers = true;
            tracking.changed_tiles.push_back( *pos );
            tracking.changed_tiles.push_back( who.pos_abs() );
        }
    }
}

void vehicle_activity_actor::handle_host_operation(
    Character &who, map &here, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( !owned_work_position() ) {
        activity_actor::handle_host_operation( who, here, operation, request, ctx );
        return;
    }
    if( !can_continue_owned_work( who, here ) ) {
        who.cancel_activity();
    } else if( operation == "step" && who.get_moves() > 0 ) {
        const int64_t changed_vehicle = changed_vehicle_snapshot();
        const auto generation = who.mind().activity.identity_generation();
        who.mind().activity.do_turn( who );
        if( ctx.lifetime && who.mind().activity.identity_generation() != generation ) {
            ctx.refresh_vehicle_snapshots.push_back( changed_vehicle );
        }
    }
}

void fire_start_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative ) {
        append_work_tiles( tracking.changed_tiles );
        tracking.refresh_vehicles_at_tiles = true;
    }
}

void chop_tree_activity_actor::handle_host_operation(
    Character &who, map &/*here*/, const std::string &operation,
    const JsonObject &request, activity_host_op_context &/*ctx*/ )
{
    if( operation == "choose" && who.get_moves() > 0 && request.has_member( "tree_direction" ) ) {
        tripoint_rel_ms choice;
        request.read( "tree_direction", choice, true );
        if( apply_direction( who, choice ) ) {
            who.mind().activity.do_turn( who );
        }
    } else if( operation == "step" && who.get_moves() > 0 && !pending_direction() ) {
        who.mind().activity.do_turn( who );
    }
}

void chop_tree_activity_actor::write_host_status(
    Character &/*who*/, const player_activity &/*act*/,
    bool /*active*/, bool /*needs_placement*/, JsonOut &out ) const
{
    out.member( "tree_direction_prompt", pending_direction() );
}

void firstaid_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( server_owned && !view_only ) {
        tracking.tracks_body = true;
        tracking.healing_patient = patientID;
    }
}

void firstaid_activity_actor::handle_host_operation(
    Character &who, map &here, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( !server_owned || view_only ) {
        activity_actor::handle_host_operation( who, here, operation, request, ctx );
        return;
    }
    if( !prepare_owned_turn( who ) ) {
        who.cancel_activity();
    } else if( who.get_moves() > 0 && operation == "step" ) {
        who.mind().activity.do_turn( who );
    }
}

void mend_item_activity_actor::handle_host_operation(
    Character &who, map &here, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( !owned_selection() ) {
        activity_actor::handle_host_operation( who, here, operation, request, ctx );
        return;
    }
    if( operation == "step" && who.get_moves() > 0 ) {
        const item_source target = owned_selection()->target.source;
        const auto generation = who.mind().activity.identity_generation();
        who.mind().activity.do_turn( who );
        if( ctx.lifetime && who.mind().activity.identity_generation() != generation ) {
            ctx.mark_repaired_item( target );
        }
    }
}

void pulp_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative && owned_target ) {
        tracking.refresh_observers = true;
        tracking.changed_tiles.push_back( *owned_target );
    }
}

void pulp_activity_actor::handle_host_operation(
    Character &who, map &/*here*/, const std::string &operation,
    const JsonObject &request, activity_host_op_context &/*ctx*/ )
{
    if( operation == "choose" && needs_confirmation() && request.has_bool( "confirm" ) ) {
        confirm_long_pulp( request.get_bool( "confirm" ) );
    } else if( operation == "step" && who.get_moves() > 0 && !needs_confirmation() ) {
        who.mind().activity.do_turn( who );
    }
}

void pulp_activity_actor::write_host_status(
    Character &/*who*/, const player_activity &/*act*/,
    bool active, bool /*needs_placement*/, JsonOut &out ) const
{
    if( active && needs_confirmation() ) {
        out.member( "smash_prompt", "long_pulp" );
    }
}

void butchery_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative ) {
        tracking.refresh_observers = true;
    }
}

void butchery_activity_actor::handle_host_operation(
    Character &who, map &/*here*/, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( operation == "choose" && who.get_moves() > 0 && request.has_object( "liquid" ) ) {
        unload_liquid_choice choice;
        request.read( "liquid", choice, true );
        ctx.refresh_observers = true;
        apply_liquid_choice( who, choice, request.get_bool( "allow_consequences", false ) );
    } else if( operation == "step" && who.get_moves() > 0 && !pending_liquid( who ) ) {
        who.mind().activity.do_turn( who );
    }
}

void butchery_activity_actor::write_host_status(
    Character &who, const player_activity &/*act*/,
    bool /*active*/, bool /*needs_placement*/, JsonOut &out ) const
{
    if( const item *liquid = pending_liquid( who ) ) {
        out.member( "liquid_source_uid", liquid->uid().get_value() );
        out.member( "liquid_preview", *liquid );
    }
}

void repair_activity_actor::collect_host_replication_hints(
    const Character &/*who*/, const map &/*here*/, activity_host_tracking &tracking ) const
{
    if( tracking.authoritative ) {
        tracking.refresh_observers = true;
    }
}

void repair_activity_actor::handle_host_operation(
    Character &who, map &/*here*/, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( operation == "choose" && who.get_moves() > 0 && request.has_object( "repair_choice" ) ) {
        repair_activity_choice selected;
        request.read( "repair_choice", selected, true );
        if( apply_choice( who, selected ) && selected.target.kind == "vehicle_part" ) {
            ctx.mark_repaired_item( selected.target );
        }
    } else if( operation == "step" && who.get_moves() > 0 && !waiting ) {
        const auto target = choice ? std::make_optional( choice->target ) : std::nullopt;
        const auto generation = who.mind().activity.identity_generation();
        const int remaining = who.mind().activity.moves_left;
        who.mind().activity.do_turn( who );
        if( target && ctx.lifetime &&
            ( who.mind().activity.identity_generation() != generation || waiting ||
              who.mind().activity.moves_left >= remaining ) ) {
            ctx.mark_repaired_item( *target );
        }
    }
}

void repair_activity_actor::write_host_status(
    Character &/*who*/, const player_activity &/*act*/,
    bool /*active*/, bool /*needs_placement*/, JsonOut &out ) const
{
    if( waiting ) {
        out.member( "repair_prompt", *this );
    }
}

std::string activity_actor::get_progress_message( const player_activity &act,
        const Character &/*who*/ ) const
{
    if( act.moves_total > 0 && act.moves_total != calendar::INDEFINITELY_LONG * 100 ) {
        const int pct = ( ( act.moves_total - act.moves_left ) * 100 ) / act.moves_total;
        return string_format( "%d%%", pct );
    } else {
        return std::string();
    }
}
