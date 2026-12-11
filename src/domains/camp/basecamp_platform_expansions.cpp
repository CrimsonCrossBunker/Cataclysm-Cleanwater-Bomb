#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/camp/faction_camp.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_groups.h"
#include "sim/world/world_runtime.h"

using namespace ccb::internal::camp_split;

namespace
{

bool platform_expansion_name_is_valid( const std::string_view name )
{
    if( name.empty() || name.size() > 64 ) {
        return false;
    }
    return std::all_of( name.begin(), name.end(), []( const unsigned char value ) {
        return value >= 0x20U && value != 0x7fU;
    } );
}

bool platform_expansion_position_is_in_domain( const tripoint_abs_omt &camp,
        const tripoint_abs_omt &position )
{
    const point d( position.x() - camp.x(), position.y() - camp.y() );
    return position.z() == camp.z() && ( d.x != 0 || d.y != 0 ) &&
           d.x >= -1 && d.x <= 1 && d.y >= -1 && d.y <= 1;
}

} // namespace

std::vector<basecamp_platform_task> basecamp::platform_task_snapshot() const
{
    std::vector<basecamp_platform_task> result = platform_tasks;
    std::sort( result.begin(), result.end(), []( const basecamp_platform_task & lhs,
    const basecamp_platform_task & rhs ) {
        return lhs.task_id < rhs.task_id;
    } );
    return result;
}

std::vector<basecamp_platform_expansion> basecamp::platform_expansion_snapshot() const
{
    std::vector<basecamp_platform_expansion> result;
    result.reserve( platform_expansions_.size() );
    for( const auto &[expansion_id, stored] : platform_expansions_ ) {
        basecamp_platform_expansion snapshot = stored;
        const auto legacy = expansions.find( stored.direction );
        snapshot.work_in_progress = legacy != expansions.end() &&
                                    !legacy->second.in_progress.empty();
        snapshot.camp_id = platform_id_;
        result.push_back( std::move( snapshot ) );
        static_cast<void>( expansion_id );
    }
    return result;
}

bool basecamp::platform_validate_expansion_placement(
    const std::string &type, const tripoint_abs_omt &position, std::string &error ) const
{
    if( !is_valid() ) {
        error = "camp is not live";
        return false;
    }
    if( type.rfind( base_camps::prefix, 0 ) != 0 ) {
        error = "expansion type is not a Platform expansion recipe";
        return false;
    }
    if( !platform_expansion_position_is_in_domain( omt_pos, position ) ) {
        error = "expansion position is outside the camp expansion domain";
        return false;
    }

    const point_rel_omt direction = talk_function::om_simple_dir( omt_pos, position );
    if( expansions.find( direction ) != expansions.end() ||
        std::find( directions.begin(), directions.end(), direction ) != directions.end() ) {
        error = "an expansion already occupies the requested camp direction";
        return false;
    }
    if( std::any_of( platform_expansions_.begin(), platform_expansions_.end(),
    [&position]( const auto & entry ) {
    return entry.second.position == position;
} ) ) {
        error = "an expansion already occupies the requested position";
        return false;
    }

    // A Platform preflight must observe an existing OMT.  Calling the
    // overmapbuffer accessor that generates an OMT here would mutate the world
    // even when a later eligibility check rejects the request.
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        error = "camp world overmap service is not available";
        return false;
    }
    overmapbuffer &omb = *world()->overmaps();
    const overmap_with_local_coords target =
        omb.get_existing_om_global( position );
    if( !target.om ) {
        error = "the target OMT is not loaded for expansion placement";
        return false;
    }
    const oter_id &actual_terrain = target.om->ter( target.local );
    if( actual_terrain == oter_id() ) {
        error = "the target OMT has no valid terrain for expansion placement";
        return false;
    }

    // The recipe group owns the terrain and mapgen-parameter eligibility
    // rules.  The Platform path must select the requested recipe from that
    // exact result rather than approximating the accepted terrain set.
    const recipe_id requested_recipe( type );
    const std::optional<mapgen_arguments> *maybe_args =
        target.om->mapgen_args( target.local );
    const std::map<recipe_id, translation> eligible_expansions =
        recipe_group::get_recipes_by_id( "all_faction_base_expansions", actual_terrain,
                                         maybe_args );
    if( !requested_recipe.is_valid() ||
        eligible_expansions.find( requested_recipe ) == eligible_expansions.end() ) {
        error = "expansion type is not eligible for the target OMT terrain";
        return false;
    }

    // A stale faction-base terrain or an exact camp at the target is occupied
    // even if the legacy camp map has not been rebuilt yet.  Do not use the
    // broad overmapbuffer camp search: this check is for the supplied OMT.
    if( is_ot_match( "faction_base", actual_terrain, ot_match_type::contains ) ) {
        error = "the target OMT is already occupied by a faction camp terrain";
        return false;
    }
    if( target.om->find_camp( position.xy() ) ) {
        error = "the target OMT already contains a camp";
        return false;
    }

    error.clear();
    return true;
}

bool basecamp::platform_validate_upgrade_target(
    const basecamp_platform_upgrade_work &work, std::string &error ) const
{
    if( !is_valid() ) {
        error = "camp is not live";
        return false;
    }
    if( !validate_basecamp_platform_upgrade_work( work, error ) ) {
        return false;
    }

    point_rel_omt direction = base_camps::base_dir;
    tripoint_abs_omt expected_position = omt_pos;
    if( work.target_kind == basecamp_platform_upgrade_target_kind::expansion ) {
        const auto expansion_it = platform_expansions_.find( work.target_expansion_id );
        if( expansion_it == platform_expansions_.end() ||
            expansion_it->second.identity_generation != work.target_expansion_generation ) {
            error = "upgrade_work target expansion token is stale";
            return false;
        }
        direction = expansion_it->second.direction;
        expected_position = expansion_it->second.position;
    } else if( platform_core_upgrade_generation_ != work.target_core_generation ) {
        error = "upgrade_work target core generation is stale";
        return false;
    }
    if( work.target_position != expected_position ) {
        error = "upgrade_work target position no longer matches its stable target identity";
        return false;
    }
    const auto legacy_it = expansions.find( direction );
    if( legacy_it == expansions.end() || legacy_it->second.pos != expected_position ) {
        error = "upgrade_work target expansion is no longer present in the camp domain";
        return false;
    }
    const expansion_data &target = legacy_it->second;
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        error = "camp world overmap service is not available";
        return false;
    }
    overmapbuffer &omb = *world()->overmaps();
    const oter_id &actual_terrain = omb.ter_existing( expected_position );
    if( !actual_terrain.is_valid() || actual_terrain.id().str() != work.target_terrain ) {
        error = "upgrade_work target terrain changed since the task was created";
        return false;
    }

    const ::recipe_id upgrade_ident( work.upgrade_id );
    const recipe &upgrade = upgrade_ident.obj();
    bool mirror_horizontal = false;
    bool mirror_vertical = false;
    int rotation = 0;
    if( !basecamp_upgrade_orientation_flags( upgrade.ident(), direction,
            mirror_horizontal, mirror_vertical, rotation,
            "upgrade_work has invalid orientation", "" ) ) {
        error = "upgrade_work blueprint orientation is ambiguous for the exact target direction";
        return false;
    }
    static_cast<void>( mirror_horizontal );
    static_cast<void>( mirror_vertical );
    static_cast<void>( rotation );
    const auto &required = upgrade.blueprint_requires();
    for( const auto &parent : required ) {
        const auto provided = target.provides.find( parent.first );
        if( provided == target.provides.end() || provided->second < parent.second ) {
            error = "upgrade_work parent or ordering requirement is not satisfied";
            return false;
        }
    }
    if( target.provides.find( work.upgrade_id ) != target.provides.end() ) {
        error = "upgrade_work target upgrade has already been applied";
        return false;
    }
    for( const auto &provided : upgrade.blueprint_provides() ) {
        const auto in_progress = target.in_progress.find( provided.first );
        if( in_progress != target.in_progress.end() && in_progress->second >= provided.second ) {
            error = "upgrade_work target has the same upgrade already in progress";
            return false;
        }
    }
    for( const auto &excluded : upgrade.blueprint_excludes() ) {
        const auto provided = target.provides.find( excluded.first );
        if( provided != target.provides.end() && provided->second >= excluded.second ) {
            error = "upgrade_work target is excluded by an already applied upgrade";
            return false;
        }
        const auto in_progress = target.in_progress.find( excluded.first );
        if( in_progress != target.in_progress.end() && in_progress->second >= excluded.second ) {
            error = "upgrade_work target conflicts with an upgrade already in progress";
            return false;
        }
    }
    if( oter_str_id( work.upgrade_id ).is_valid() &&
        oter_id( work.upgrade_id ) == actual_terrain ) {
        error = "upgrade_work target upgrade has already changed the terrain";
        return false;
    }
    error.clear();
    return true;
}

basecamp_platform_upgrade_commit_state basecamp::platform_upgrade_commit_state(
    const basecamp_platform_upgrade_work &work,
    const std::uint64_t task_identity_generation,
    const std::uint64_t applying_marker,
    const std::uint64_t commit_marker,
    std::string &error ) const
{
    error.clear();
    // This helper is only valid for a save observed between the applying and
    // terminal markers.  A marker mismatch is not evidence of either outcome:
    // it is an ambiguous/corrupt recovery boundary and must be retained.
    if( task_identity_generation == 0 || applying_marker == 0 ||
        applying_marker != task_identity_generation || commit_marker != 0 ) {
        error = "upgrade_work applying markers are not internally consistent";
        return basecamp_platform_upgrade_commit_state::unknown;
    }
    if( !is_valid() || !validate_basecamp_platform_upgrade_work( work, error ) ) {
        return basecamp_platform_upgrade_commit_state::unknown;
    }

    point_rel_omt direction = base_camps::base_dir;
    bool generation_pristine = true;
    bool generation_committed = false;
    if( work.target_kind == basecamp_platform_upgrade_target_kind::camp_core ) {
        if( platform_core_upgrade_generation_ == work.target_core_generation ) {
            generation_pristine = true;
        } else if( work.target_core_generation !=
                   std::numeric_limits<std::uint64_t>::max() &&
                   platform_core_upgrade_generation_ == work.target_core_generation + 1 ) {
            generation_pristine = false;
            generation_committed = true;
        } else {
            error = "upgrade_work applying marker observes an unknown core generation";
            return basecamp_platform_upgrade_commit_state::unknown;
        }
    } else if( work.target_kind == basecamp_platform_upgrade_target_kind::expansion ) {
        const auto expansion_it = platform_expansions_.find( work.target_expansion_id );
        if( expansion_it == platform_expansions_.end() ) {
            error = "upgrade_work applying marker refers to an unknown expansion";
            return basecamp_platform_upgrade_commit_state::unknown;
        }
        if( expansion_it->second.identity_generation == work.target_expansion_generation ) {
            generation_pristine = true;
        } else if( work.target_expansion_generation !=
                   std::numeric_limits<std::uint64_t>::max() &&
                   expansion_it->second.identity_generation ==
                   work.target_expansion_generation + 1 ) {
            generation_pristine = false;
            generation_committed = true;
        } else {
            error = "upgrade_work applying marker observes an unknown expansion generation";
            return basecamp_platform_upgrade_commit_state::unknown;
        }
        direction = expansion_it->second.direction;
    } else if( work.target_expansion_id != 0 || work.target_expansion_generation != 0 ) {
        error = "upgrade_work camp-core recovery carries an expansion generation";
        return basecamp_platform_upgrade_commit_state::unknown;
    }

    const auto legacy_it = expansions.find( direction );
    if( legacy_it == expansions.end() || legacy_it->second.pos != work.target_position ) {
        error = "upgrade_work applying marker has no authoritative target metadata";
        return basecamp_platform_upgrade_commit_state::unknown;
    }
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        error = "camp world overmap service is not available";
        return basecamp_platform_upgrade_commit_state::unknown;
    }
    overmapbuffer &omb = *world()->overmaps();
    const overmap_with_local_coords target =
        omb.get_existing_om_global( work.target_position );
    if( !target.om ) {
        error = "upgrade_work applying marker target terrain is not loaded";
        return basecamp_platform_upgrade_commit_state::unknown;
    }
    const oter_id actual_terrain = target.om->ter( target.local );
    const oter_id expected_old_terrain( work.target_terrain );
    if( !actual_terrain.is_valid() || !expected_old_terrain.is_valid() ) {
        error = "upgrade_work applying marker target terrain is not authoritative";
        return basecamp_platform_upgrade_commit_state::unknown;
    }

    const recipe &upgrade = ::recipe_id( work.upgrade_id ).obj();
    const auto &provides = legacy_it->second.provides;
    const auto &in_progress = legacy_it->second.in_progress;
    bool metadata_untouched = true;
    bool metadata_committed = !upgrade.blueprint_provides().empty();
    for( const auto &[provide_id, amount] : upgrade.blueprint_provides() ) {
        const auto provided = provides.find( provide_id );
        const auto pending = in_progress.find( provide_id );
        if( provided != provides.end() || pending != in_progress.end() ) {
            metadata_untouched = false;
        }
        if( amount <= 0 || provided == provides.end() || provided->second != amount ||
            pending != in_progress.end() ) {
            metadata_committed = false;
        }
    }

    std::optional<oter_id> expected_new_terrain;
    if( oter_str_id( work.upgrade_id ).is_valid() ) {
        expected_new_terrain = oter_id( work.upgrade_id );
        if( *expected_new_terrain == expected_old_terrain ) {
            error = "upgrade_work applying marker has no distinct committed terrain";
            return basecamp_platform_upgrade_commit_state::unknown;
        }
    }
    const bool terrain_pristine = actual_terrain == expected_old_terrain;
    const bool terrain_committed = expected_new_terrain ?
                                   actual_terrain == *expected_new_terrain : terrain_pristine;

    // Retryable means every observable value is still exactly at its pre-apply
    // value.  A partial provides/in_progress edit, a generation advance, or a
    // terrain change is never safe to replay.
    if( terrain_pristine && generation_pristine && metadata_untouched ) {
        return basecamp_platform_upgrade_commit_state::not_committed;
    }

    // Committed means all evidence agrees: exact post-upgrade terrain (or the
    // unchanged terrain for a terrain-neutral blueprint), complete provides,
    // no residual in-progress entry, and the one expected expansion generation
    // retirement.  The task marker was checked above before these domain facts.
    if( terrain_committed && metadata_committed &&
        ( ( expected_new_terrain && !terrain_pristine && generation_committed ) ||
          ( !expected_new_terrain && generation_committed ) ) ) {
        return basecamp_platform_upgrade_commit_state::committed;
    }

    error = "upgrade_work applying marker observes a partial or ambiguous state";
    return basecamp_platform_upgrade_commit_state::unknown;
}

bool basecamp::platform_get_expansion(
    const std::uint64_t expansion_id, const std::uint64_t identity_generation,
    basecamp_platform_expansion &result, std::string &error ) const
{
    const auto found = platform_expansions_.find( expansion_id );
    if( found == platform_expansions_.end() ) {
        error = platform_retired_expansion_generations_.count( expansion_id ) != 0 ?
                "expansion token refers to a retired generation" :
                "expansion was not found";
        return false;
    }
    if( found->second.identity_generation != identity_generation ) {
        error = "expansion token refers to a retired generation";
        return false;
    }
    result = found->second;
    const auto legacy = expansions.find( found->second.direction );
    result.work_in_progress = legacy != expansions.end() &&
                              !legacy->second.in_progress.empty();
    result.camp_id = platform_id_;
    error.clear();
    return true;
}

bool basecamp::platform_create_expansion(
    const std::string &type, const std::string &expansion_name,
    const tripoint_abs_omt &position, basecamp_platform_expansion &result,
    std::string &error )
{
    if( !is_valid() ) {
        error = "camp is not live";
        return false;
    }
    if( !platform_expansion_name_is_valid( expansion_name ) ) {
        error = "expansion name is empty, too long, or contains a control character";
        return false;
    }
    if( !platform_validate_expansion_placement( type, position, error ) ) {
        return false;
    }
    const point_rel_omt direction = talk_function::om_simple_dir( omt_pos, position );

    expansion_data legacy;
    legacy.type = type;
    legacy.pos = position;
    legacy.cur_level = -1;
    basecamp_platform_expansion created;
    created.expansion_id = allocate_platform_expansion_id();
    created.identity_generation = 1;
    created.camp_id = platform_id_;
    created.direction = direction;
    created.position = position;
    created.type = type;
    created.name = expansion_name;
    created.work_in_progress = false;

    // Prepare every allocating operation on detached containers before the
    // three native maps/vectors are published.  A failed allocation or an
    // unexpected duplicate therefore cannot leave a half-created expansion.
    std::map<point_rel_omt, expansion_data> staged_expansions = expansions;
    std::vector<point_rel_omt> staged_directions = directions;
    std::map<std::uint64_t, basecamp_platform_expansion> staged_platform_expansions =
        platform_expansions_;
    staged_expansions.emplace( direction, legacy );
    if( std::find( staged_directions.begin(), staged_directions.end(), direction ) ==
        staged_directions.end() ) {
        staged_directions.push_back( direction );
    }
    if( !staged_platform_expansions.emplace( created.expansion_id, created ).second ) {
        error = "the allocated expansion identity is already in use";
        return false;
    }
    expansions.swap( staged_expansions );
    directions.swap( staged_directions );
    platform_expansions_.swap( staged_platform_expansions );
    result = created;
    error.clear();
    return true;
}

bool basecamp::platform_remove_expansion(
    const std::uint64_t expansion_id, const std::uint64_t identity_generation,
    std::string &error )
{
    const auto found = platform_expansions_.find( expansion_id );
    if( found == platform_expansions_.end() ) {
        error = "expansion was not found";
        return false;
    }
    if( found->second.identity_generation != identity_generation ) {
        error = "expansion token refers to a retired generation";
        return false;
    }
    if( found->second.direction == base_camps::base_dir ) {
        error = "the base expansion cannot be removed independently";
        return false;
    }
    const auto legacy = expansions.find( found->second.direction );
    if( legacy != expansions.end() && !legacy->second.in_progress.empty() ) {
        error = "expansion work is still in progress";
        return false;
    }
    for( const basecamp_platform_task &task : platform_tasks ) {
        if( !task.upgrade_work ||
            task.upgrade_work->target_kind != basecamp_platform_upgrade_target_kind::expansion ||
            task.upgrade_work->target_expansion_id != expansion_id ||
            task.upgrade_work->target_expansion_generation != identity_generation ) {
            continue;
        }
        const bool recoverable =
            task.state == basecamp_platform_task_state::pending ||
            task.state == basecamp_platform_task_state::running ||
            task.state == basecamp_platform_task_state::refund_pending ||
            task.state == basecamp_platform_task_state::completed_unclaimed ||
            !task.recipe_escrow.empty() || task.upgrade_applying_marker != 0;
        if( recoverable ) {
            error = "upgrade_work still targets this expansion";
            return false;
        }
    }
    const point_rel_omt direction = found->second.direction;
    platform_retire_expansion_identity( expansion_id );
    expansions.erase( direction );
    directions.erase( std::remove( directions.begin(), directions.end(), direction ),
                      directions.end() );
    error.clear();
    return true;
}

bool basecamp::platform_can_remove( std::string &error ) const
{
    if( !is_valid() ) {
        error = "camp is not live";
        return false;
    }
    if( !assigned_npcs.empty() ) {
        error = "camp still has assigned workers";
        return false;
    }
    for( const auto &[direction, expansion] : expansions ) {
        static_cast<void>( direction );
        if( !expansion.in_progress.empty() ) {
            error = "camp still has unresolved expansion work";
            return false;
        }
    }
    for( const basecamp_platform_task &task : platform_tasks ) {
        const bool active = task.state == basecamp_platform_task_state::pending ||
                            task.state == basecamp_platform_task_state::running ||
                            task.state == basecamp_platform_task_state::refund_pending ||
                            task.state == basecamp_platform_task_state::completed_unclaimed;
        if( active || !task.recipe_escrow.empty() || task.upgrade_commit_marker != 0 ||
            task.upgrade_applying_marker != 0 || !task.reserved_resources.empty() ||
            task.reserved_food_kcal != 0 ) {
            error = "camp still has active or recoverable Platform task state";
            return false;
        }
    }
    for( const auto &[expansion_id, expansion] : platform_expansions_ ) {
        if( expansion.direction != base_camps::base_dir ) {
            error = "camp still has child expansions";
            return false;
        }
        static_cast<void>( expansion_id );
        if( expansion.work_in_progress ) {
            error = "camp still has unresolved Platform expansion work";
            return false;
        }
    }
    error.clear();
    return true;
}

