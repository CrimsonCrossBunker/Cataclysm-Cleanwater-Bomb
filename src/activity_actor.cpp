#include "activity_actor.h"
#include "activity_actor_definitions.h"

#include <algorithm>
#include <vector>

#include "activities/activity_host_context.h"
#include "calendar.h"
#include "character_action_guard.h"
#include "clzones.h"
#include "debug.h"
#include "item_location.h"
#include "item_move.h"
#include "json.h"
#include "liquid_transfer.h"
#include "mp_item_source.h"
#include "player_activity.h"
#include "string_formatter.h"
#include "activities/fill_liquid_activity.h"
#include "activities/repair_item_activity.h"
#include "activities/travel_activity.h"
#include "bionic_water_activity.h"
#include "remote_vehicle_activity.h"
#include "repair_activity.h"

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

static const activity_id ACT_AIM( "ACT_AIM" );
static const activity_id ACT_ATM( "ACT_ATM" );
static const activity_id ACT_AUTODRIVE( "ACT_AUTODRIVE" );
static const activity_id ACT_BASH( "ACT_BASH" );
static const activity_id ACT_BIKERACK_RACKING( "ACT_BIKERACK_RACKING" );
static const activity_id ACT_BIKERACK_UNRACKING( "ACT_BIKERACK_UNRACKING" );
static const activity_id ACT_BINDER_COPY_RECIPE( "ACT_BINDER_COPY_RECIPE" );
static const activity_id ACT_BIONIC_WATER( "ACT_BIONIC_WATER" );
static const activity_id ACT_BLEED( "ACT_BLEED" );
static const activity_id ACT_BOLTCUTTING( "ACT_BOLTCUTTING" );
static const activity_id ACT_BUILD( "ACT_BUILD" );
static const activity_id ACT_BUTCHER( "ACT_BUTCHER" );
static const activity_id ACT_BUTCHER_FULL( "ACT_BUTCHER_FULL" );
static const activity_id ACT_CHOP_LOGS( "ACT_CHOP_LOGS" );
static const activity_id ACT_CHOP_PLANKS( "ACT_CHOP_PLANKS" );
static const activity_id ACT_CHOP_TREE( "ACT_CHOP_TREE" );
static const activity_id ACT_CHURN( "ACT_CHURN" );
static const activity_id ACT_CLEAR_RUBBLE( "ACT_CLEAR_RUBBLE" );
static const activity_id ACT_CLOSE_TILE( "ACT_CLOSE_TILE" );
static const activity_id ACT_CONSUME( "ACT_CONSUME" );
static const activity_id ACT_CONTEXTUAL_ACTION( "ACT_CONTEXTUAL_ACTION" );
static const activity_id ACT_CRACKING( "ACT_CRACKING" );
static const activity_id ACT_CRAFT( "ACT_CRAFT" );
static const activity_id ACT_CRAFT_WAIT( "ACT_CRAFT_WAIT" );
static const activity_id ACT_DISABLE( "ACT_DISABLE" );
static const activity_id ACT_DISASSEMBLE( "ACT_DISASSEMBLE" );
static const activity_id ACT_DISMEMBER( "ACT_DISMEMBER" );
static const activity_id ACT_DISSECT( "ACT_DISSECT" );
static const activity_id ACT_DROP( "ACT_DROP" );
static const activity_id ACT_EBOOKSAVE( "ACT_EBOOKSAVE" );
static const activity_id ACT_E_FILE( "ACT_E_FILE" );
static const activity_id ACT_FERTILIZE_PLANT( "ACT_FERTILIZE_PLANT" );
static const activity_id ACT_FETCH_REQUIRED( "ACT_FETCH_REQUIRED" );
static const activity_id ACT_FIELD_DRESS( "ACT_FIELD_DRESS" );
static const activity_id ACT_FILL_LIQUID( "ACT_FILL_LIQUID" );
static const activity_id ACT_FIND_MOUNT( "ACT_FIND_MOUNT" );
static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );
static const activity_id ACT_FISH( "ACT_FISH" );
static const activity_id ACT_FORAGE( "ACT_FORAGE" );
static const activity_id ACT_FURNITURE_MOVE( "ACT_FURNITURE_MOVE" );
static const activity_id ACT_GAME( "ACT_GAME" );
static const activity_id ACT_GENERIC_GAME( "ACT_GENERIC_GAME" );
static const activity_id ACT_GLIDE( "ACT_GLIDE" );
static const activity_id ACT_GUNMOD_ADD( "ACT_GUNMOD_ADD" );
static const activity_id ACT_GUNMOD_REMOVE( "ACT_GUNMOD_REMOVE" );
static const activity_id ACT_HACKING( "ACT_HACKING" );
static const activity_id ACT_HACKSAW( "ACT_HACKSAW" );
static const activity_id ACT_HAIRCUT( "ACT_HAIRCUT" );
static const activity_id ACT_HAND_CRANK( "ACT_HAND_CRANK" );
static const activity_id ACT_HARVEST( "ACT_HARVEST" );
static const activity_id ACT_HEATING( "ACT_HEATING" );
static const activity_id ACT_HOTWIRE_CAR( "ACT_HOTWIRE_CAR" );
static const activity_id ACT_INSERT_ITEM( "ACT_INSERT_ITEM" );
static const activity_id ACT_INVOKE_ITEM( "ACT_INVOKE_ITEM" );
static const activity_id ACT_JACKHAMMER( "ACT_JACKHAMMER" );
static const activity_id ACT_LOCKPICK( "ACT_LOCKPICK" );
static const activity_id ACT_LONGSALVAGE( "ACT_LONGSALVAGE" );
static const activity_id ACT_MEDITATE( "ACT_MEDITATE" );
static const activity_id ACT_MEND_ITEM( "ACT_MEND_ITEM" );
static const activity_id ACT_MIGRATION_CANCEL( "ACT_MIGRATION_CANCEL" );
static const activity_id ACT_MILK( "ACT_MILK" );
static const activity_id ACT_MOP( "ACT_MOP" );
static const activity_id ACT_MOUNTED_CHARGE( "ACT_MOUNTED_CHARGE" );
static const activity_id ACT_MOVE_ITEMS( "ACT_MOVE_ITEMS" );
static const activity_id ACT_MOVE_LOOT( "ACT_MOVE_LOOT" );
static const activity_id ACT_MULTIPLE_BUTCHER( "ACT_MULTIPLE_BUTCHER" );
static const activity_id ACT_MULTIPLE_CHOP_PLANKS( "ACT_MULTIPLE_CHOP_PLANKS" );
static const activity_id ACT_MULTIPLE_CHOP_TREES( "ACT_MULTIPLE_CHOP_TREES" );
static const activity_id ACT_MULTIPLE_CONSTRUCTION( "ACT_MULTIPLE_CONSTRUCTION" );
static const activity_id ACT_MULTIPLE_CRAFT( "ACT_MULTIPLE_CRAFT" );
static const activity_id ACT_MULTIPLE_DIS( "ACT_MULTIPLE_DIS" );
static const activity_id ACT_MULTIPLE_FARM( "ACT_MULTIPLE_FARM" );
static const activity_id ACT_MULTIPLE_FISH( "ACT_MULTIPLE_FISH" );
static const activity_id ACT_MULTIPLE_MINE( "ACT_MULTIPLE_MINE" );
static const activity_id ACT_MULTIPLE_MOP( "ACT_MULTIPLE_MOP" );
static const activity_id ACT_MULTIPLE_READ( "ACT_MULTIPLE_READ" );
static const activity_id ACT_MULTIPLE_STUDY( "ACT_MULTIPLE_STUDY" );
static const activity_id ACT_OPEN_GATE( "ACT_OPEN_GATE" );
static const activity_id ACT_OPEN_TILE( "ACT_OPEN_TILE" );
static const activity_id ACT_OPERATION( "ACT_OPERATION" );
static const activity_id ACT_OXYTORCH( "ACT_OXYTORCH" );
static const activity_id ACT_PICKAXE( "ACT_PICKAXE" );
static const activity_id ACT_PICKUP( "ACT_PICKUP" );
static const activity_id ACT_PLANT_SEED( "ACT_PLANT_SEED" );
static const activity_id ACT_PLAY_WITH_PET( "ACT_PLAY_WITH_PET" );
static const activity_id ACT_PRYING( "ACT_PRYING" );
static const activity_id ACT_PULL_CREATURE( "ACT_PULL_CREATURE" );
static const activity_id ACT_PULP( "ACT_PULP" );
static const activity_id ACT_QUARTER( "ACT_QUARTER" );
static const activity_id ACT_READ( "ACT_READ" );
static const activity_id ACT_REEL_CABLE( "ACT_REEL_CABLE" );
static const activity_id ACT_RELOAD( "ACT_RELOAD" );
static const activity_id ACT_REMOTE_VEHICLE( "ACT_REMOTE_VEHICLE" );
static const activity_id ACT_REPAIR_ITEM( "ACT_REPAIR_ITEM" );
static const activity_id ACT_ROBOT_CONTROL( "ACT_ROBOT_CONTROL" );
static const activity_id ACT_SHAVE( "ACT_SHAVE" );
static const activity_id ACT_SHEARING( "ACT_SHEARING" );
static const activity_id ACT_SKIN( "ACT_SKIN" );
static const activity_id ACT_SOCIALIZE( "ACT_SOCIALIZE" );
static const activity_id ACT_SPELLCASTING( "ACT_SPELLCASTING" );
static const activity_id ACT_START_ENGINES( "ACT_START_ENGINES" );
static const activity_id ACT_START_FIRE( "ACT_START_FIRE" );
static const activity_id ACT_STASH( "ACT_STASH" );
static const activity_id ACT_STUDY_SPELL( "ACT_STUDY_SPELL" );
static const activity_id ACT_TARGET_PRACTICE( "ACT_TARGET_PRACTICE" );
static const activity_id ACT_TENT_DECONSTRUCT( "ACT_TENT_DECONSTRUCT" );
static const activity_id ACT_TENT_PLACE( "ACT_TENT_PLACE" );
static const activity_id ACT_TOOLMOD_ADD( "ACT_TOOLMOD_ADD" );
static const activity_id ACT_TRAIN( "ACT_TRAIN" );
static const activity_id ACT_TRAVELLING( "ACT_TRAVELLING" );
static const activity_id ACT_TREE_COMMUNION( "ACT_TREE_COMMUNION" );
static const activity_id ACT_TRY_SLEEP( "ACT_TRY_SLEEP" );
static const activity_id ACT_UNLOAD( "ACT_UNLOAD" );
static const activity_id ACT_UNLOAD_LOOT( "ACT_UNLOAD_LOOT" );
static const activity_id ACT_VEHICLE( "ACT_VEHICLE" );
static const activity_id ACT_VEHICLE_DECONSTRUCTION( "ACT_VEHICLE_DECONSTRUCTION" );
static const activity_id ACT_VEHICLE_FOLD( "ACT_VEHICLE_FOLD" );
static const activity_id ACT_VEHICLE_PART_INSTALL_SERVICE( "ACT_VEHICLE_PART_INSTALL_SERVICE" );
static const activity_id ACT_VEHICLE_PART_REMOVE_SERVICE( "ACT_VEHICLE_PART_REMOVE_SERVICE" );
static const activity_id ACT_VEHICLE_PART_REPAIR_SERVICE( "ACT_VEHICLE_PART_REPAIR_SERVICE" );
static const activity_id ACT_VEHICLE_REPAIR( "ACT_VEHICLE_REPAIR" );
static const activity_id ACT_VEHICLE_UNFOLD( "ACT_VEHICLE_UNFOLD" );
static const activity_id ACT_VIBE( "ACT_VIBE" );
static const activity_id ACT_WAIT( "ACT_WAIT" );
static const activity_id ACT_WAIT_FOLLOWERS( "ACT_WAIT_FOLLOWERS" );
static const activity_id ACT_WAIT_NPC( "ACT_WAIT_NPC" );
static const activity_id ACT_WAIT_STAMINA( "ACT_WAIT_STAMINA" );
static const activity_id ACT_WAIT_WEATHER( "ACT_WAIT_WEATHER" );
static const activity_id ACT_WASH( "ACT_WASH" );
static const activity_id ACT_WEAR( "ACT_WEAR" );
static const activity_id ACT_WIELD( "ACT_WIELD" );
static const activity_id ACT_WORKOUT_ACTIVE( "ACT_WORKOUT_ACTIVE" );
static const activity_id ACT_WORKOUT_HARD( "ACT_WORKOUT_HARD" );
static const activity_id ACT_WORKOUT_LIGHT( "ACT_WORKOUT_LIGHT" );
static const activity_id ACT_WORKOUT_MODERATE( "ACT_WORKOUT_MODERATE" );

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

namespace activity_actors
{

// Please keep this alphabetically sorted
const std::unordered_map<activity_id, std::unique_ptr<activity_actor>( * )( JsonValue & )>
deserialize_functions = {
    { ACT_AIM, &aim_activity_actor::deserialize },
    { ACT_ATM, &atm_activity_actor::deserialize },
    { ACT_AUTODRIVE, &autodrive_activity_actor::deserialize },
    { ACT_BASH, &bash_activity_actor::deserialize },
    { ACT_BIKERACK_RACKING, &bikerack_racking_activity_actor::deserialize },
    { ACT_BIKERACK_UNRACKING, &bikerack_unracking_activity_actor::deserialize },
    { ACT_BINDER_COPY_RECIPE, &bookbinder_copy_activity_actor::deserialize },
    { ACT_BLEED, &butchery_activity_actor::deserialize },
    { ACT_BOLTCUTTING, &boltcutting_activity_actor::deserialize },
    { ACT_BUILD, &build_construction_activity_actor::deserialize },
    { ACT_BUTCHER, &butchery_activity_actor::deserialize },
    { ACT_BUTCHER_FULL, &butchery_activity_actor::deserialize },
    { ACT_CHOP_LOGS, &chop_logs_activity_actor::deserialize },
    { ACT_CHOP_PLANKS, &chop_planks_activity_actor::deserialize },
    { ACT_CHOP_TREE, &chop_tree_activity_actor::deserialize },
    { ACT_CHURN, &churn_activity_actor::deserialize },
    { ACT_CLEAR_RUBBLE, &clear_rubble_activity_actor::deserialize },
    { ACT_CLOSE_TILE, &close_tile_activity_actor::deserialize },
    { ACT_CONSUME, &consume_activity_actor::deserialize },
    { ACT_CONTEXTUAL_ACTION, &contextual_action_activity_actor::deserialize },
    { ACT_CRACKING, &safecracking_activity_actor::deserialize },
    { ACT_CRAFT, &craft_activity_actor::deserialize },
    { ACT_CRAFT_WAIT, &craft_activity_actor::deserialize },
    { ACT_DISABLE, &disable_activity_actor::deserialize },
    { ACT_DISASSEMBLE, &disassemble_activity_actor::deserialize },
    { ACT_DISMEMBER, &butchery_activity_actor::deserialize },
    { ACT_DISSECT, &butchery_activity_actor::deserialize },
    { ACT_DROP, &drop_activity_actor::deserialize },
    { ACT_E_FILE, &efile_activity_actor::deserialize },
    { ACT_EBOOKSAVE, &ebooksave_activity_actor::deserialize },
    { ACT_FERTILIZE_PLANT, &fertilize_plant_activity_actor::deserialize },
    { ACT_FETCH_REQUIRED, &fetch_required_activity_actor::deserialize },
    { ACT_FIELD_DRESS, &butchery_activity_actor::deserialize },
    { ACT_FILL_LIQUID, &fill_liquid_activity_actor::deserialize },
    { ACT_FIND_MOUNT, &find_mount_activity_actor::deserialize },
    { ACT_FIRSTAID, &firstaid_activity_actor::deserialize },
    { ACT_FISH, &fish_activity_actor::deserialize },
    { ACT_FORAGE, &forage_activity_actor::deserialize },
    { ACT_FURNITURE_MOVE, &move_furniture_activity_actor::deserialize },
    { ACT_GAME, &portable_game_activity_actor::deserialize },
    { ACT_GENERIC_GAME, &tabletop_game_activity_actor::deserialize },
    { ACT_GLIDE, &glide_activity_actor::deserialize },
    { ACT_GUNMOD_ADD, &gunmod_add_activity_actor::deserialize },
    { ACT_GUNMOD_REMOVE, &gunmod_remove_activity_actor::deserialize },
    { ACT_HACKING, &hacking_activity_actor::deserialize },
    { ACT_HACKSAW, &hacksaw_activity_actor::deserialize },
    { ACT_HAIRCUT, &haircut_activity_actor::deserialize },
    { ACT_HAND_CRANK, &hand_crank_activity_actor::deserialize },
    { ACT_HARVEST, &harvest_activity_actor::deserialize},
    { ACT_HEATING, &heat_activity_actor::deserialize },
    { ACT_REPAIR_ITEM, &repair_item_activity_actor::deserialize },
    { ACT_HOTWIRE_CAR, &hotwire_car_activity_actor::deserialize },
    { ACT_INSERT_ITEM, &insert_item_activity_actor::deserialize },
    { ACT_INVOKE_ITEM, &invoke_item_activity_actor::deserialize },
    { ACT_BIONIC_WATER, &bionic_water_activity_actor::deserialize },
    { ACT_REMOTE_VEHICLE, &remote_vehicle_activity_actor::deserialize },
    { ACT_JACKHAMMER, &jackhammer_activity_actor::deserialize },
    { ACT_LOCKPICK, &lockpick_activity_actor::deserialize },
    { ACT_LONGSALVAGE, &longsalvage_activity_actor::deserialize },
    { ACT_MEDITATE, &meditate_activity_actor::deserialize },
    { ACT_MEND_ITEM, &mend_item_activity_actor::deserialize },
    { ACT_MIGRATION_CANCEL, &migration_cancel_activity_actor::deserialize },
    { ACT_MILK, &milk_activity_actor::deserialize },
    { ACT_MOP, &mop_activity_actor::deserialize },
    { ACT_MOUNTED_CHARGE, &mounted_charge_activity_actor::deserialize },
    { ACT_MOVE_ITEMS, &move_items_activity_actor::deserialize },
    { ACT_MOVE_LOOT, &zone_sort_activity_actor::deserialize },
    { ACT_MULTIPLE_BUTCHER, &multi_butchery_activity_actor::deserialize },
    { ACT_MULTIPLE_CHOP_PLANKS, &multi_chop_planks_activity_actor::deserialize },
    { ACT_MULTIPLE_CHOP_TREES, &multi_chop_trees_activity_actor::deserialize },
    { ACT_MULTIPLE_CONSTRUCTION, &multi_build_construction_activity_actor::deserialize },
    { ACT_MULTIPLE_CRAFT, &multi_craft_activity_actor::deserialize },
    { ACT_MULTIPLE_DIS, &multi_disassemble_activity_actor::deserialize },
    { ACT_MULTIPLE_FARM, &multi_farm_activity_actor::deserialize },
    { ACT_MULTIPLE_FISH, &multi_fish_activity_actor::deserialize },
    { ACT_MULTIPLE_MINE, &multi_mine_activity_actor::deserialize },
    { ACT_MULTIPLE_MOP, &multi_mop_activity_actor::deserialize },
    { ACT_MULTIPLE_READ, &multi_read_activity_actor::deserialize },
    { ACT_MULTIPLE_STUDY, &multi_study_activity_actor::deserialize },
    { ACT_OPEN_GATE, &open_gate_activity_actor::deserialize },
    { ACT_OPEN_TILE, &open_tile_activity_actor::deserialize },
    { ACT_OPERATION, &bionic_operation_activity_actor::deserialize },
    { ACT_OXYTORCH, &oxytorch_activity_actor::deserialize },
    { ACT_PICKAXE, &pickaxe_activity_actor::deserialize },
    { ACT_PICKUP, &pickup_activity_actor::deserialize },
    { ACT_PLANT_SEED, &plant_seed_activity_actor::deserialize },
    { ACT_PLAY_WITH_PET, &play_with_pet_activity_actor::deserialize },
    { ACT_PRYING, &prying_activity_actor::deserialize },
    { ACT_PULL_CREATURE, &pull_creature_activity_actor::deserialize },
    { ACT_PULP, &pulp_activity_actor::deserialize },
    { ACT_QUARTER, &butchery_activity_actor::deserialize },
    { ACT_READ, &read_activity_actor::deserialize },
    { ACT_REEL_CABLE, &reel_cable_activity_actor::deserialize },
    { ACT_RELOAD, &reload_activity_actor::deserialize },
    { ACT_ROBOT_CONTROL, &robot_control_activity_actor::deserialize },
    { ACT_SHAVE, &shave_activity_actor::deserialize },
    { ACT_SHEARING, &shearing_activity_actor::deserialize },
    { ACT_SKIN, &butchery_activity_actor::deserialize },
    { ACT_SOCIALIZE, &socialize_activity_actor::deserialize },
    { ACT_SPELLCASTING, &spellcasting_activity_actor::deserialize },
    { ACT_START_ENGINES, &start_engines_activity_actor::deserialize },
    { ACT_START_FIRE, &fire_start_activity_actor::deserialize },
    { ACT_STASH, &stash_activity_actor::deserialize },
    { ACT_STUDY_SPELL, &study_spell_activity_actor::deserialize },
    { ACT_TARGET_PRACTICE, &target_practice_activity_actor::deserialize },
    { ACT_TENT_DECONSTRUCT, &tent_deconstruct_activity_actor::deserialize },
    { ACT_TENT_PLACE, &tent_placement_activity_actor::deserialize },
    { ACT_TOOLMOD_ADD, &toolmod_add_activity_actor::deserialize },
    { ACT_TRAIN, &training_activity_actor::deserialize },
    { ACT_TRAVELLING, &travel_activity_actor::deserialize },
    { ACT_TREE_COMMUNION, &tree_communion_activity_actor::deserialize },
    { ACT_TRY_SLEEP, &try_sleep_activity_actor::deserialize },
    { ACT_UNLOAD, &unload_activity_actor::deserialize },
    { ACT_UNLOAD_LOOT, &unload_loot_activity_actor::deserialize },
    { ACT_VEHICLE, &vehicle_activity_actor::deserialize },
    { ACT_VEHICLE_DECONSTRUCTION, &multi_vehicle_deconstruct_activity_actor::deserialize },
    { ACT_VEHICLE_FOLD, &vehicle_folding_activity_actor::deserialize },
    {
        ACT_VEHICLE_PART_INSTALL_SERVICE,
        &vehicle_part_install_service_activity_actor::deserialize
    },
    {
        ACT_VEHICLE_PART_REMOVE_SERVICE,
        &vehicle_part_remove_service_activity_actor::deserialize
    },
    {
        ACT_VEHICLE_PART_REPAIR_SERVICE,
        &vehicle_part_repair_service_activity_actor::deserialize
    },
    { ACT_VEHICLE_REPAIR, &multi_vehicle_repair_activity_actor::deserialize },
    { ACT_VEHICLE_UNFOLD, &vehicle_unfolding_activity_actor::deserialize },
    { ACT_VIBE, &vibe_activity_actor::deserialize },
    { ACT_WAIT, &wait_activity_actor::deserialize },
    { ACT_WAIT_FOLLOWERS, &wait_followers_activity_actor::deserialize },
    { ACT_WAIT_NPC, &wait_npc_activity_actor::deserialize },
    { ACT_WAIT_STAMINA, &wait_stamina_activity_actor::deserialize },
    { ACT_WAIT_WEATHER, &wait_weather_activity_actor::deserialize },
    { ACT_WASH, &wash_activity_actor::deserialize },
    { ACT_WEAR, &wear_activity_actor::deserialize },
    { ACT_WIELD, &wield_activity_actor::deserialize},
    { ACT_WORKOUT_ACTIVE, &workout_activity_actor::deserialize },
    { ACT_WORKOUT_HARD, &workout_activity_actor::deserialize },
    { ACT_WORKOUT_LIGHT, &workout_activity_actor::deserialize },
    { ACT_WORKOUT_MODERATE, &workout_activity_actor::deserialize },
};
} // namespace activity_actors

void serialize( const cata::clone_ptr<activity_actor> &actor, JsonOut &jsout )
{
    if( !actor ) {
        jsout.write_null();
    } else {
        jsout.start_object();

        jsout.member( "actor_type", actor->get_type() );
        jsout.member( "actor_data", *actor );

        jsout.end_object();
    }
}

void deserialize( cata::clone_ptr<activity_actor> &actor, const JsonValue &jsin )
{
    if( jsin.test_null() ) {
        actor = nullptr;
    } else {
        JsonObject data = jsin.get_object();
        if( data.has_member( "actor_data" ) ) {
            activity_id actor_type;
            data.read( "actor_type", actor_type );
            auto deserializer = activity_actors::deserialize_functions.find( actor_type );
            if( deserializer != activity_actors::deserialize_functions.end() ) {
                JsonValue jv = data.get_member( "actor_data" );
                actor = deserializer->second( jv );
            } else {
                debugmsg( "Failed to find activity actor deserializer for type \"%s\"", actor_type.c_str() );
                actor = nullptr;
            }
        } else {
            debugmsg( "Failed to load activity actor" );
            actor = nullptr;
        }
    }
}
