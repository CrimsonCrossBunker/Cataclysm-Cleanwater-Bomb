#include "domains/savegame/savegame_internal.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "calendar.h"
#include "cata_io.h"
#include "character.h"
#include "coordinates.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting_enums.h"
#include "debug.h"
#include "game.h"
#include "inventory.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "itype.h"
#include "json.h"
#include "map.h"
#include "memory_fast.h"
#include "point.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vpart_position.h"

static const char *step_choice_to_string( step_choice c )
{
    switch( c ) {
        case step_choice::do_wait:
            return "do_wait";
        case step_choice::do_something:
            return "do_something";
        case step_choice::set_timer:
            return "set_timer";
    }
    return "do_wait";
}

static step_choice step_choice_from_string( const std::string &s )
{
    if( s == "do_something" ) {
        return step_choice::do_something;
    }
    if( s == "set_timer" ) {
        return step_choice::set_timer;
    }
    return step_choice::do_wait;
}

void craft_result_state::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "stage", static_cast<int>( stage ) );
    out.member( "owner_selects_destination", owner_selects_destination );
    out.member( "components_pending", components_pending );
    out.member( "inventory_destination", inventory_destination );
    out.member( "pending", pending );
    out.member( "primary_had_results", primary_had_results );
    out.member( "allow_wield", allow_wield );
    out.end_object();
}

void craft_result_state::deserialize( const JsonObject &data )
{
    const int phase = data.get_int( "stage" );
    if( phase < 0 || phase > static_cast<int>( craft_completion_stage::done ) ) {
        data.throw_error_at( "stage", "Unknown craft completion stage" );
    }
    stage = static_cast<craft_completion_stage>( phase );
    owner_selects_destination = data.get_bool( "owner_selects_destination", false );
    components_pending = data.get_bool( "components_pending", false );
    inventory_destination = data.get_bool( "inventory_destination", false );
    data.read( "pending", pending, true );
    primary_had_results = data.get_bool( "primary_had_results" );
    allow_wield = data.get_bool( "allow_wield" );
}

void item::craft_data::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "making", making->ident().str() );
    jsout.member( "disassembly", disassembly );
    jsout.member( "comps_used", comps_used );
    jsout.member( "next_failure_point", next_failure_point );
    jsout.member( "tools_to_continue", tools_to_continue );
    jsout.member( "batch_size", batch_size );
    jsout.member( "step_tool_allocs", step_tool_allocs );
    if( completion.stage != craft_completion_stage::not_started ||
        completion.owner_selects_destination ) {
        jsout.member( "completion", completion );
    }
    jsout.member( "current_step", current_step );
    jsout.member( "step_progress", step_progress );
    if( !step_plans.empty() ) {
        jsout.member( "step_plans" );
        jsout.start_array();
        for( const attention_plan &p : step_plans ) {
            jsout.start_object();
            jsout.member( "choice", step_choice_to_string( p.choice ) );
            if( p.alarm_offset.has_value() ) {
                jsout.member( "alarm_offset", *p.alarm_offset );
            }
            jsout.end_object();
        }
        jsout.end_array();
    }
    if( passive_started_at != calendar::before_time_starts ) {
        jsout.member( "passive_started_at", passive_started_at );
    }
    if( ready_at != calendar::before_time_starts ) {
        jsout.member( "ready_at", ready_at );
    }
    if( alarm_at != calendar::before_time_starts ) {
        jsout.member( "alarm_at", alarm_at );
    }
    if( fail_at != calendar::before_time_starts ) {
        jsout.member( "fail_at", fail_at );
    }
    if( pause_started_at != calendar::before_time_starts ) {
        jsout.member( "pause_started_at", pause_started_at );
    }
    if( saved_ready_at != calendar::before_time_starts ) {
        jsout.member( "saved_ready_at", saved_ready_at );
    }
    if( saved_alarm_at != calendar::before_time_starts ) {
        jsout.member( "saved_alarm_at", saved_alarm_at );
    }
    if( saved_fail_at != calendar::before_time_starts ) {
        jsout.member( "saved_fail_at", saved_fail_at );
    }
    if( env_check_at != calendar::before_time_starts ) {
        jsout.member( "env_check_at", env_check_at );
    }
    if( crafter_id.is_valid() ) {
        jsout.member( "crafter_id", crafter_id );
    }
    if( passive_start_counter != 0 ) {
        jsout.member( "passive_start_counter", passive_start_counter );
    }
    if( passive_end_counter != 0 ) {
        jsout.member( "passive_end_counter", passive_end_counter );
    }
    if( awaiting_collection ) {
        jsout.member( "awaiting_collection", awaiting_collection );
    }
    if( !reservations.empty() ) {
        jsout.member( "reservations", reservations );
    }
    if( reserved_tile ) {
        jsout.member( "reserved_tile", reserved_tile );
    }
    if( reservation_owner != 0 ) {
        jsout.member( "reservation_owner", reservation_owner );
    }
    if( reservation_expires_at != calendar::before_time_starts ) {
        jsout.member( "reservation_expires_at", reservation_expires_at );
    }
    if( reservation_search_attempts != 0 ) {
        jsout.member( "reservation_search_attempts", reservation_search_attempts );
    }
    if( reservation_pool_fingerprint != 0 ) {
        jsout.member( "reservation_pool_fingerprint", reservation_pool_fingerprint );
    }
    if( reservation_pause_reason != 0 ) {
        jsout.member( "reservation_pause_reason", reservation_pause_reason );
    }
    jsout.end_object();
}

static bool tool_in_group( const std::vector<tool_comp> &group,
                           const step_tool_alloc &a )
{
    for( const tool_comp &tc : group ) {
        if( tc.type == a.sel.comp.type && tc.count == a.sel.comp.count ) {
            return true;
        }
    }
    return false;
}

// A charged allocation must draw from a real source; a none/cancel source would
// let consumption mark its buckets without debiting any charge.  Non-charged
// presence tools (count <= 0) may legitimately be usage_from::none.
static bool alloc_source_valid( const step_tool_alloc &a )
{
    if( a.sel.comp.count <= 0 ) {
        return true;
    }
    return a.sel.use_from == usage_from::player || a.sel.use_from == usage_from::map ||
           a.sel.use_from == usage_from::both;
}

// True when saved allocations still line up with the recipe: one step-owned
// allocation per step tool group, then one root-derived allocation per root
// group on each timed step, each matching a tool type and count its group still
// offers.  Also rejects corrupt counters and units that disagree with the
// selected count, so a recipe edit or stale save forces a rebuild instead of
// A recipe edit can change a quality id, level, tool type or count without changing any
// index, so the recorded demand is compared rather than just the indices.  Batch size is
// absent because requirement_data::operator* leaves qualities alone.
static bool bindings_fit_recipe( const recipe &making, int step_index,
                                 const std::vector<craft_reservation::binding> &bindings )
{
    if( bindings.empty() ) {
        return true;
    }
    if( !making.has_steps() || step_index < 0 ||
        step_index >= static_cast<int>( making.steps().size() ) ) {
        return false;
    }
    const requirement_data &step_reqs = making.steps()[step_index].requirements;
    const std::vector<std::vector<quality_requirement>> &quals = step_reqs.get_qualities();
    const std::vector<std::vector<tool_comp>> &tools = step_reqs.get_tools();

    std::map<std::pair<int, int>, std::set<int >> slots_by_group;

    for( const craft_reservation::binding &b : bindings ) {
        if( b.group_index < 0 || b.alternative_index < 0 ) {
            return false;
        }
        const bool abstract_kind = b.kind == craft_reservation::provider_kind::intrinsic ||
                                   b.kind == craft_reservation::provider_kind::environment;
        if( abstract_kind != ( b.occurrence_slot >= 0 ) ) {
            return false;
        }
        // Keyed by capability, so a quality binding names no item type.
        if( b.kind == craft_reservation::provider_kind::intrinsic ) {
            const bool quality_req = b.req == craft_reservation::requirement_kind::quality;
            if( quality_req != b.pseudo_type.is_null() ) {
                return false;
            }
        }

        if( b.req == craft_reservation::requirement_kind::quality ) {
            if( b.group_index >= static_cast<int>( quals.size() ) ||
                b.alternative_index >= static_cast<int>( quals[b.group_index].size() ) ) {
                return false;
            }
            const quality_requirement &q = quals[b.group_index][b.alternative_index];
            if( q.type != b.qual || q.level != b.level || q.count != b.group_count ) {
                return false;
            }
        } else if( b.req == craft_reservation::requirement_kind::presence_tool ) {
            // Presence groups are numbered after the quality groups and follow the
            // step's allocation order, so the step's own tool groups come first and the
            // recipe-root ones after them.
            const std::vector<std::vector<tool_comp>> &root_tools =
                making.root_requirements().get_tools();
            int tool_group = b.group_index - static_cast<int>( quals.size() );
            if( tool_group < 0 ) {
                return false;
            }
            const std::vector<std::vector<tool_comp>> *groups = &tools;
            if( tool_group >= static_cast<int>( tools.size() ) ) {
                tool_group -= static_cast<int>( tools.size() );
                groups = &root_tools;
            }
            if( tool_group >= static_cast<int>( groups->size() ) ||
                b.alternative_index >= static_cast<int>( ( *groups )[tool_group].size() ) ) {
                return false;
            }
            const tool_comp &t = ( *groups )[tool_group][b.alternative_index];
            if( t.type != b.tool_type ||
                std::max( 1, std::abs( t.count ) ) != b.group_count ) {
                return false;
            }
        } else {
            return false;
        }

        if( b.occurrence_slot >= 0 &&
            !slots_by_group[ { static_cast<int>( b.req ), b.group_index } ].insert(
                b.occurrence_slot ).second ) {
            return false;
        }
    }
    return true;
}

// metering off an inconsistent allocation.
static bool step_tool_allocs_fit_recipe(
    const recipe &making, int batch, const std::vector<std::vector<step_tool_alloc>> &allocs )
{
    if( allocs.size() != making.steps().size() ) {
        return false;
    }
    const int batch_mult = std::max( batch, 1 );
    const std::vector<std::vector<tool_comp>> &root_groups =
        making.root_requirements().get_tools();
    int64_t total_time = 0;
    for( const recipe_step &step : making.steps() ) {
        total_time += std::max<int64_t>( step.time, 0 );
    }
    // Root shares are crafter-dependent per step but always sum to the tool's
    // whole-craft total; check that invariant rather than the per-step split.
    std::vector<int> root_unit_sum( root_groups.size(), 0 );
    std::vector<int> root_unit_expected( root_groups.size(), -1 );
    for( size_t s = 0; s < allocs.size(); ++s ) {
        const recipe_step &step = making.steps()[s];
        const std::vector<std::vector<tool_comp>> &step_groups =
            step.requirements.get_tools();
        const bool step_timed = total_time > 0 && step.time > 0;
        std::vector<const step_tool_alloc *> owned;
        std::vector<const step_tool_alloc *> root;
        for( const step_tool_alloc &a : allocs[s] ) {
            if( a.consumed_buckets < 0 || a.consumed_buckets > 20 || a.step_count_units < 0 ||
                !alloc_source_valid( a ) ) {
                return false;
            }
            ( a.root_derived ? root : owned ).push_back( &a );
        }
        if( owned.size() != step_groups.size() ||
            root.size() != ( step_timed ? root_groups.size() : 0u ) ) {
            return false;
        }
        for( size_t i = 0; i < owned.size(); ++i ) {
            if( !tool_in_group( step_groups[i], *owned[i] ) ||
                owned[i]->step_count_units != std::max( 0, owned[i]->sel.comp.count ) * batch_mult ) {
                return false;
            }
        }
        for( size_t j = 0; j < root.size(); ++j ) {
            if( !tool_in_group( root_groups[j], *root[j] ) ) {
                return false;
            }
            root_unit_sum[j] += root[j]->step_count_units;
            root_unit_expected[j] = std::max( 0, root[j]->sel.comp.count ) * batch_mult;
        }
    }
    for( size_t j = 0; j < root_groups.size(); ++j ) {
        if( root_unit_expected[j] >= 0 && root_unit_sum[j] != root_unit_expected[j] ) {
            return false;
        }
    }
    return true;
}

void item::craft_data::deserialize( const JsonObject &obj )
{
    obj.allow_omitted_members();
    std::string recipe_string = obj.get_string( "making" );
    disassembly = obj.get_bool( "disassembly", false );
    if( disassembly ) {
        making = &recipe_dictionary::get_uncraft( itype_id( recipe_string ) );
    } else {
        recipe_id rid( recipe_string );
        if( !rid.is_valid() ) {
            DebugLog( DebugLevel::D_WARNING, DebugClass::D_MAIN )
                    << "item::craft_data deserialized invalid recipe_id '" << recipe_string << "'";
            rid = recipe_id::NULL_ID();
        }
        making = &rid.obj();
    }
    completion = {};
    obj.read( "completion", completion );
    obj.read( "comps_used", comps_used );
    next_failure_point = obj.get_int( "next_failure_point", -1 );
    tools_to_continue = obj.get_bool( "tools_to_continue", false );
    batch_size = obj.get_int( "batch_size", -1 );
    if( obj.has_member( "step_tool_allocs" ) ) {
        obj.read( "step_tool_allocs", step_tool_allocs );
    } else if( making && !making->has_steps() ) {
        // A stepless save carries a single flat whole-recipe selection list;
        // migrate it into the one implicit step.  Step recipes instead rebuild
        // per-step on resume (handled by the shape check below).
        std::vector<comp_selection<tool_comp>> legacy;
        obj.read( "cached_tool_selections", legacy );
        step_tool_allocs.clear();
        if( !legacy.empty() ) {
            std::vector<step_tool_alloc> step0;
            step0.reserve( legacy.size() );
            for( const comp_selection<tool_comp> &sel : legacy ) {
                step_tool_alloc alloc;
                alloc.sel = sel;
                alloc.step_count_units = std::max( 0, sel.comp.count ) * std::max( batch_size, 1 );
                step0.push_back( alloc );
            }
            step_tool_allocs.push_back( std::move( step0 ) );
        }
    }
    current_step = obj.get_int( "current_step", 0 );
    step_progress = obj.get_float( "step_progress", 0.0 );
    bool allocs_cleared = false;
    bool bindings_stale = false;
    // Validate step index against the recipe's actual step count.
    if( making && making->has_steps() ) {
        int max_step = static_cast<int>( making->steps().size() ) - 1;
        current_step = std::clamp( current_step, 0, max_step );
        // A legacy or recipe-edited save whose allocations no longer fit the
        // recipe is dropped and rebuilt per-step on resume.
        if( !step_tool_allocs_fit_recipe( *making, batch_size, step_tool_allocs ) ) {
            step_tool_allocs.clear();
            tools_to_continue = false;
            allocs_cleared = true;
        }
    } else if( making ) {
        current_step = 0;
        step_progress = 0.0;
        // A stepless craft carries a single implicit-step allocation; drop it on
        // a corrupt counter, units that disagree with the selected count, or a
        // tool shape that no longer covers the recipe's tool groups, so a resume
        // rebuilds it rather than metering off stale data and skipping a group.
        bool stepless_ok = step_tool_allocs.size() <= 1;
        if( stepless_ok ) {
            const int batch_mult = std::max( batch_size, 1 );
            const std::vector<std::vector<tool_comp>> &tool_groups =
                making->simple_requirements().get_tools();
            // An empty list means no implicit-step row; treat it as a zero-length
            // row so the bijection below rejects it when the recipe has tools.
            const std::vector<step_tool_alloc> empty_row;
            const std::vector<step_tool_alloc> &step0 =
                step_tool_allocs.empty() ? empty_row : step_tool_allocs[0];
            for( const step_tool_alloc &a : step0 ) {
                if( a.consumed_buckets < 0 || a.consumed_buckets > 20 ||
                    a.step_count_units != std::max( 0, a.sel.comp.count ) * batch_mult ||
                    !alloc_source_valid( a ) ) {
                    stepless_ok = false;
                    break;
                }
            }
            // Require one allocation per tool group, each matching a distinct
            // group, so a stale shape cannot leave a group unmetered.
            if( stepless_ok && step0.size() != tool_groups.size() ) {
                stepless_ok = false;
            }
            if( stepless_ok ) {
                std::vector<bool> alloc_used( step0.size(), false );
                for( const std::vector<tool_comp> &grp : tool_groups ) {
                    bool matched = false;
                    for( size_t k = 0; k < step0.size(); ++k ) {
                        if( !alloc_used[k] && tool_in_group( grp, step0[k] ) ) {
                            alloc_used[k] = true;
                            matched = true;
                            break;
                        }
                    }
                    if( !matched ) {
                        stepless_ok = false;
                        break;
                    }
                }
            }
        }
        if( !stepless_ok ) {
            step_tool_allocs.clear();
            tools_to_continue = false;
            allocs_cleared = true;
        }
    } else {
        current_step = 0;
        step_progress = 0.0;
    }
    step_plans.clear();
    if( obj.has_array( "step_plans" ) ) {
        for( JsonObject row : obj.get_array( "step_plans" ) ) {
            row.allow_omitted_members();
            attention_plan p;
            p.choice = step_choice_from_string( row.get_string( "choice", "do_wait" ) );
            if( row.has_member( "alarm_offset" ) ) {
                time_duration d;
                row.read( "alarm_offset", d );
                p.alarm_offset = d;
            }
            step_plans.push_back( p );
        }
    }
    if( obj.has_member( "passive_started_at" ) ) {
        obj.read( "passive_started_at", passive_started_at );
    }
    if( obj.has_member( "ready_at" ) ) {
        obj.read( "ready_at", ready_at );
    }
    if( obj.has_member( "alarm_at" ) ) {
        obj.read( "alarm_at", alarm_at );
    }
    if( obj.has_member( "fail_at" ) ) {
        obj.read( "fail_at", fail_at );
    }
    if( obj.has_member( "pause_started_at" ) ) {
        obj.read( "pause_started_at", pause_started_at );
    }
    if( obj.has_member( "saved_ready_at" ) ) {
        obj.read( "saved_ready_at", saved_ready_at );
    }
    if( obj.has_member( "saved_alarm_at" ) ) {
        obj.read( "saved_alarm_at", saved_alarm_at );
    }
    if( obj.has_member( "saved_fail_at" ) ) {
        obj.read( "saved_fail_at", saved_fail_at );
    }
    if( obj.has_member( "env_check_at" ) ) {
        obj.read( "env_check_at", env_check_at );
    }
    if( obj.has_member( "crafter_id" ) ) {
        obj.read( "crafter_id", crafter_id );
    }
    passive_start_counter = obj.get_int( "passive_start_counter", 0 );
    passive_end_counter = obj.get_int( "passive_end_counter", 0 );
    awaiting_collection = obj.get_bool( "awaiting_collection", false );
    if( obj.has_member( "reservations" ) ) {
        obj.read( "reservations", reservations );
    }
    if( obj.has_member( "reserved_tile" ) ) {
        obj.read( "reserved_tile", reserved_tile );
    }
    reservation_owner = 0;
    obj.read( "reservation_owner", reservation_owner );
    if( obj.has_member( "reservation_expires_at" ) ) {
        obj.read( "reservation_expires_at", reservation_expires_at );
    }
    reservation_search_attempts = obj.get_int( "reservation_search_attempts", 0 );
    reservation_pool_fingerprint = 0;
    obj.read( "reservation_pool_fingerprint", reservation_pool_fingerprint );
    reservation_pause_reason = obj.get_int( "reservation_pause_reason", 0 );
    if( making && making->has_steps() &&
        !bindings_fit_recipe( *making, current_step, reservations ) ) {
        bindings_stale = true;
    }
    // Recipe-edit migration: drop stale passive runtime on shape mismatch.
    bool stale = false;
    if( making && !disassembly ) {
        // Scrubbed allocs leave nothing to meter; drop the passive runtime too so
        // an in-flight unattended step freezes for rebuild instead of finishing
        // unmetered on load.
        if( allocs_cleared ) {
            stale = true;
        }
        if( !step_plans.empty() && making->has_steps() &&
            step_plans.size() != making->steps().size() ) {
            stale = true;
        }
        if( !stale && passive_started_at != calendar::before_time_starts ) {
            const bool no_steps = !making->has_steps();
            const bool current_step_attended = making->has_steps()
                                               && current_step >= 0
                                               && current_step < static_cast<int>( making->steps().size() )
                                               && making->steps()[current_step].attention != step_attention::unattended;
            if( no_steps || current_step_attended ) {
                stale = true;
            }
        }
    }
    if( stale ) {
        step_plans.clear();
        passive_started_at = calendar::before_time_starts;
        ready_at = calendar::before_time_starts;
        alarm_at = calendar::before_time_starts;
        fail_at = calendar::before_time_starts;
        pause_started_at = calendar::before_time_starts;
        saved_ready_at = calendar::before_time_starts;
        saved_alarm_at = calendar::before_time_starts;
        saved_fail_at = calendar::before_time_starts;
        env_check_at = calendar::before_time_starts;
        passive_start_counter = 0;
        passive_end_counter = 0;
    }
    if( stale || bindings_stale ) {
        // reservation_owner is kept so reconciliation can still find and clean this
        // craft's index record; clearing the expiry makes that record inert.
        reservations.clear();
        reserved_tile.reset();
        reservation_expires_at = calendar::before_time_starts;
        reservation_search_attempts = 0;
        reservation_pool_fingerprint = 0;
        reservation_pause_reason = 0;
    }
}

void item::link_data::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "link_i_state", source );
    jsout.member( "link_t_state", target );
    jsout.member( "link_t_abs_pos", t_abs_pos );
    jsout.member( "link_t_mount", t_mount.xy() );
    jsout.member( "link_t_mount_level", t_mount.z() );
    if( t_part_uid > 0 ) {
        jsout.member( "link_t_part_uid", t_part_uid );
    }
    if( s_item_uid > 0 ) {
        jsout.member( "link_s_item_uid", s_item_uid );
    }
    jsout.member( "link_length", length );
    jsout.member( "link_max_length", max_length );
    jsout.member( "link_last_processed", last_processed );
    jsout.member( "link_charge_rate", charge_rate );
    jsout.member( "link_charge_efficiency", efficiency );
    jsout.member( "link_charge_interval", charge_interval );
    jsout.end_object();
}

void item::link_data::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();

    data.read( "link_i_state", source );
    data.read( "link_t_state", target );
    data.read( "link_t_abs_pos", t_abs_pos );
    point_rel_ms mount;
    data.read( "link_t_mount", mount );
    t_mount = tripoint_rel_ms( mount, data.get_int( "link_t_mount_level", 0 ) );
    t_part_uid = data.has_member( "link_t_part_uid" ) ? data.get_int64( "link_t_part_uid" ) : 0;
    s_item_uid = data.has_member( "link_s_item_uid" ) ? data.get_int64( "link_s_item_uid" ) : 0;
    data.read( "link_length", length );
    data.read( "link_max_length", max_length );
    data.read( "link_last_processed", last_processed );
    data.read( "link_charge_rate", charge_rate );
    data.read( "link_charge_efficiency", efficiency );
    data.read( "link_charge_interval", charge_interval );
}
