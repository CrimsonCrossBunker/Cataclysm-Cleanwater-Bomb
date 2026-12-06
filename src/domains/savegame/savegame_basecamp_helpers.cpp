#include "domains/savegame/savegame_internal.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "sim/world/world_runtime.h"

namespace ccb::internal::savegame_split
{

static bool read_platform_resource_changes(
    const JsonObject &source, const char *member,
    std::vector<basecamp_platform_resource_change> &changes )
{
    if( !source.has_array( member ) ) {
        return false;
    }
    for( JsonObject change_data : source.get_array( member ) ) {
        change_data.allow_omitted_members();
        std::string resource_id;
        std::int64_t amount = 0;
        if( !change_data.read( "id", resource_id ) ||
            !change_data.read( "amount", amount ) ) {
            return false;
        }
        changes.push_back( { itype_id( resource_id ), amount } );
    }
    return true;
}

static bool resource_change_sets_match(
    const std::vector<basecamp_platform_resource_change> &lhs,
    const std::vector<basecamp_platform_resource_change> &rhs )
{
    if( lhs.size() != rhs.size() ) {
        return false;
    }
    std::vector<bool> matched( rhs.size(), false );
    for( const basecamp_platform_resource_change &left : lhs ) {
        const auto found = std::find_if( rhs.begin(), rhs.end(),
        [&left, &rhs, &matched]( const basecamp_platform_resource_change & right ) {
            const std::size_t index = static_cast<std::size_t>( &right - rhs.data() );
            return !matched[index] && left.resource_id == right.resource_id &&
                   left.delta == right.delta;
        } );
        if( found == rhs.end() ) {
            return false;
        }
        matched[static_cast<std::size_t>( found - rhs.begin() )] = true;
    }
    return true;
}

static bool read_recipe_holder( const JsonObject &source,
                                basecamp_platform_recipe_holder &holder )
{
    source.allow_omitted_members();
    std::string kind;
    holder = {};
    if( !source.read( "kind", kind ) || kind != "character" ||
        !source.read( "character_id", holder.character ) ||
        !source.read( "identity_generation", holder.identity_generation ) ||
        !source.read( "slot", holder.slot ) ) {
        return false;
    }
    holder.kind = basecamp_platform_recipe_holder_kind::character;
    return true;
}

static bool read_recipe_holder_member(
    const JsonObject &source, const char *member,
    basecamp_platform_recipe_holder &holder )
{
    if( !source.has_object( member ) ) {
        return false;
    }
    JsonObject holder_data = source.get_object( member );
    return read_recipe_holder( holder_data, holder );
}

void read_recipe_escrow(
    const JsonObject &source, std::vector<basecamp_platform_recipe_escrow_item> &escrow,
    bool &structurally_valid )
{
    structurally_valid = source.has_array( "recipe_escrow" );
    if( !structurally_valid ) {
        return;
    }
    for( JsonObject entry_data : source.get_array( "recipe_escrow" ) ) {
        entry_data.allow_omitted_members();
        basecamp_platform_recipe_escrow_item entry;
        bool entry_valid =
            entry_data.read( "stable_uid", entry.stable_uid ) &&
            entry_data.read( "identity_generation", entry.identity_generation ) &&
            entry_data.read( "charges", entry.charges ) &&
            entry_data.read( "tool", entry.tool ) &&
            entry_data.read( "serialized_item", entry.serialized_item ) &&
            entry_data.has_object( "source_holder" );
        if( entry_data.has_object( "source_holder" ) ) {
            JsonObject holder_data = entry_data.get_object( "source_holder" );
            entry_valid = read_recipe_holder( holder_data, entry.source_holder ) && entry_valid;
        }
        // Keep even a malformed value in the isolated task record.  A
        // later recovery boundary can report/repair it; dropping an item
        // value here would make a save-format error destructive.
        escrow.push_back( std::move( entry ) );
        structurally_valid = structurally_valid && entry_valid;
    }
}

static bool recipe_holder_equal(
    const basecamp_platform_recipe_holder &lhs,
    const basecamp_platform_recipe_holder &rhs )
{
    return lhs.kind == rhs.kind && lhs.character == rhs.character &&
           lhs.identity_generation == rhs.identity_generation && lhs.slot == rhs.slot;
}

static bool validate_saved_item_escrow(
    const std::vector<basecamp_platform_recipe_holder> &source_holders,
    const basecamp_platform_recipe_holder &destination_holder,
    const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
    const std::string_view label,
    std::string &error,
    ccb::sim::WorldRuntime *world )
{
    if( escrow.empty() || escrow.size() > 256 ) {
        error = std::string( label ) + " escrow is empty or exceeds its bound";
        return false;
    }
    std::set<std::int64_t> seen_uids;
    for( const basecamp_platform_recipe_escrow_item &entry : escrow ) {
        if( entry.stable_uid <= 0 || entry.identity_generation == 0 ||
            entry.charges <= 0 || !seen_uids.insert( entry.stable_uid ).second ) {
            error = std::string( label ) +
                    " save contains a duplicate or invalid Item identity";
            return false;
        }
        bool holder_known = std::any_of( source_holders.begin(),
                                         source_holders.end(), [&entry](
        const basecamp_platform_recipe_holder & holder ) {
            return recipe_holder_equal( entry.source_holder, holder );
        } );
        holder_known = holder_known || ( !entry.tool && recipe_holder_equal(
                                             entry.source_holder, destination_holder ) );
        if( !holder_known ) {
            error = std::string( label ) + " save contains an unknown escrow holder";
            return false;
        }
        try {
            const JsonValue parsed = json_loader::from_string( entry.serialized_item );
            parsed.bind_world( world );
            if( !parsed.test_object() ) {
                error = std::string( label ) +
                        " save contains a non-object Item value";
                return false;
            }
            item restored;
            restored.deserialize( parsed.get_object() );
            if( restored.is_null() || restored.uid().get_value() != entry.stable_uid ||
                ( restored.count_by_charges() ? restored.charges : 1 ) != entry.charges ) {
                error = std::string( label ) +
                        " save Item UID or charges do not match escrow";
                return false;
            }
        } catch( const std::exception &exception ) {
            error = std::string( label ) + " save Item cannot be restored: " +
                    exception.what();
            return false;
        }
    }
    return true;
}

namespace
{

void read_resource_work_task_payload( const JsonObject &task_data, basecamp_platform_task &task,
                                      bool &valid )
{
    if( !task_data.has_object( "resource_work" ) ) {
        valid = false;
        return;
    }
    JsonObject work_data = task_data.get_object( "resource_work" );
    work_data.allow_omitted_members();
    basecamp_platform_resource_work work;
    valid = read_platform_resource_changes(
                work_data, "resource_inputs", work.resource_inputs ) &&
            read_platform_resource_changes(
                work_data, "resource_outputs", work.resource_outputs ) &&
            work_data.read( "duration_turns", work.duration_turns );
    if( valid && work_data.has_member( "food_input_kcal" ) ) {
        std::int64_t calories = 0;
        valid = work_data.read( "food_input_kcal", calories );
        if( valid ) {
            work.food_input_kcal = calories;
        }
    }
    if( valid && work_data.has_member( "food_output_kcal" ) ) {
        std::int64_t calories = 0;
        valid = work_data.read( "food_output_kcal", calories );
        if( valid ) {
            work.food_output_kcal = calories;
        }
    }
    if( valid ) {
        task.resource_work = work;
        valid = task_data.has_array( "reserved_resources" ) &&
                read_platform_resource_changes(
                    task_data, "reserved_resources",
                    task.reserved_resources ) &&
                task_data.read( "reserved_food_kcal",
                                task.reserved_food_kcal );
        if( valid && task_data.has_member( "reservation_discarded" ) ) {
            valid = task_data.read( "reservation_discarded",
                                    task.reservation_discarded );
        }
        if( valid ) {
            std::string resource_error;
            valid = validate_basecamp_platform_resource_work(
                        work, resource_error );
        }
    }
}

void read_recipe_work_task_payload( const JsonObject &task_data, basecamp_platform_task &task,
                                    bool &valid )
{
    bool recipe_structurally_valid = task_data.has_object( "recipe_work" );
    if( recipe_structurally_valid ) {
        JsonObject work_data = task_data.get_object( "recipe_work" );
        work_data.allow_omitted_members();
        basecamp_platform_recipe_work work;
        recipe_structurally_valid =
            work_data.read( "recipe_id", work.recipe_id ) &&
            work_data.read( "batch", work.batch ) &&
            work_data.read( "duration_turns", work.duration_turns ) &&
            work_data.has_array( "source_holders" ) &&
            read_recipe_holder_member( work_data, "destination_holder",
                                       work.destination_holder );
        if( work_data.has_array( "source_holders" ) ) {
            for( JsonObject holder_data : work_data.get_array( "source_holders" ) ) {
                basecamp_platform_recipe_holder holder;
                const bool holder_valid = read_recipe_holder( holder_data, holder );
                work.source_holders.push_back( std::move( holder ) );
                recipe_structurally_valid = recipe_structurally_valid && holder_valid;
            }
        }
        task.recipe_work = work;
        std::string recipe_error;
        recipe_structurally_valid = recipe_structurally_valid &&
                                    validate_basecamp_platform_recipe_work( work, recipe_error );
    }
    bool escrow_structurally_valid = false;
    read_recipe_escrow( task_data, task.recipe_escrow, escrow_structurally_valid );
    if( recipe_structurally_valid && escrow_structurally_valid ) {
        if( task_data.has_member( "recipe_commit_marker" ) ) {
            recipe_structurally_valid = task_data.read(
                                            "recipe_commit_marker", task.recipe_commit_marker );
        }
        if( task_data.has_member( "recipe_recovery_required" ) ) {
            recipe_structurally_valid = task_data.read(
                                            "recipe_recovery_required", task.recipe_recovery_required );
        }
        valid = recipe_structurally_valid;
    } else {
        valid = false;
    }
}

void read_upgrade_work_task_payload(
    const JsonObject &task_data, basecamp_platform_task &task, bool upgrade_payload_present,
    const std::vector<basecamp_platform_recipe_escrow_item> &preserved_upgrade_escrow,
    bool preserved_upgrade_escrow_structurally_valid, bool &valid )
{
    bool upgrade_structurally_valid = task_data.has_object( "upgrade_work" );
    if( upgrade_structurally_valid ) {
        JsonObject work_data = task_data.get_object( "upgrade_work" );
        work_data.allow_omitted_members();
        basecamp_platform_upgrade_work work;
        std::string target_kind;
        upgrade_structurally_valid =
            work_data.read( "upgrade_id", work.upgrade_id ) &&
            work_data.read( "blueprint_id", work.blueprint_id ) &&
            work_data.read( "target_kind", target_kind ) &&
            work_data.read( "target_core_generation", work.target_core_generation ) &&
            work_data.read( "target_expansion_id", work.target_expansion_id ) &&
            work_data.read( "target_expansion_generation", work.target_expansion_generation ) &&
            work_data.read( "target_position", work.target_position ) &&
            work_data.read( "target_terrain", work.target_terrain ) &&
            work_data.has_member( "mapgen_args" ) &&
            work_data.read( "duration_turns", work.duration_turns ) &&
            work_data.has_array( "source_holders" ) &&
            read_recipe_holder_member( work_data, "destination_holder", work.destination_holder );
        if( upgrade_structurally_valid ) {
            if( target_kind == "camp_core" ) {
                work.target_kind = basecamp_platform_upgrade_target_kind::camp_core;
            } else if( target_kind == "expansion" ) {
                work.target_kind = basecamp_platform_upgrade_target_kind::expansion;
            } else {
                upgrade_structurally_valid = false;
            }
        }
        if( upgrade_structurally_valid ) {
            try {
                work.mapgen_args.deserialize( work_data.get_member( "mapgen_args" ) );
            } catch( const std::exception &exception ) {
                upgrade_structurally_valid = false;
                debugmsg( "Invalid upgrade_work mapgen arguments in camp save: %s",
                          exception.what() );
            }
        }
        if( work_data.has_array( "source_holders" ) ) {
            for( JsonObject holder_data : work_data.get_array( "source_holders" ) ) {
                basecamp_platform_recipe_holder holder;
                const bool holder_valid = read_recipe_holder( holder_data, holder );
                work.source_holders.push_back( std::move( holder ) );
                upgrade_structurally_valid = upgrade_structurally_valid && holder_valid;
            }
        }
        task.upgrade_work = work;
        std::string upgrade_error;
        upgrade_structurally_valid = upgrade_structurally_valid &&
                                     validate_basecamp_platform_upgrade_work( work, upgrade_error );
    }
    bool escrow_structurally_valid = false;
    if( upgrade_payload_present ) {
        task.recipe_escrow = preserved_upgrade_escrow;
        escrow_structurally_valid = preserved_upgrade_escrow_structurally_valid;
    } else {
        read_recipe_escrow( task_data, task.recipe_escrow, escrow_structurally_valid );
    }
    if( upgrade_structurally_valid && escrow_structurally_valid ) {
        if( task_data.has_member( "upgrade_commit_marker" ) ) {
            upgrade_structurally_valid = task_data.read(
                                             "upgrade_commit_marker", task.upgrade_commit_marker );
        }
        if( task_data.has_member( "upgrade_applying_marker" ) ) {
            upgrade_structurally_valid = task_data.read(
                                             "upgrade_applying_marker", task.upgrade_applying_marker );
        }
        if( task_data.has_member( "recipe_recovery_required" ) ) {
            upgrade_structurally_valid = task_data.read(
                                             "recipe_recovery_required", task.recipe_recovery_required );
        }
        valid = upgrade_structurally_valid;
    } else {
        valid = false;
    }
}

} // namespace

void read_basecamp_platform_task_work(
    const JsonObject &task_data, basecamp_platform_task &task,
    bool upgrade_payload_present,
    const std::vector<basecamp_platform_recipe_escrow_item> &preserved_upgrade_escrow,
    bool preserved_upgrade_escrow_structurally_valid, bool &valid )
{
    if( valid && task.kind == basecamp_platform_resource_work_kind ) {
        read_resource_work_task_payload( task_data, task, valid );
    } else if( valid && task.kind == basecamp_platform_recipe_work_kind ) {
        read_recipe_work_task_payload( task_data, task, valid );
    } else if( valid && task.kind == basecamp_platform_upgrade_work_kind ) {
        read_upgrade_work_task_payload(
            task_data, task, upgrade_payload_present, preserved_upgrade_escrow,
            preserved_upgrade_escrow_structurally_valid, valid );
    } else if( valid && ( task_data.has_member( "resource_work" ) ||
                          task_data.has_member( "reserved_resources" ) ||
                          task_data.has_member( "reserved_food_kcal" ) ||
                          task_data.has_member( "recipe_work" ) ||
                          task_data.has_member( "recipe_escrow" ) ||
                          task_data.has_member( "upgrade_work" ) ||
                          task_data.has_member( "upgrade_commit_marker" ) ||
                          task_data.has_member( "upgrade_applying_marker" ) ) ) {
        valid = false;
    }
}

void validate_basecamp_platform_task_work_state(
    const basecamp_platform_task &task, bool escrow_terminal, bool &valid,
    ccb::sim::WorldRuntime *world )
{
    if( valid && task.kind == basecamp_platform_resource_work_kind &&
        task.resource_work ) {
        if( task.state == basecamp_platform_task_state::running ) {
            valid = resource_change_sets_match(
                        task.reserved_resources,
                        task.resource_work->resource_inputs ) &&
                    task.reserved_food_kcal ==
                    task.resource_work->food_input_kcal.value_or( 0 ) &&
                    !task.reservation_discarded;
        } else {
            valid = task.reserved_resources.empty() &&
                    task.reserved_food_kcal == 0;
        }
    } else if( valid && task.kind == basecamp_platform_recipe_work_kind &&
               task.recipe_work ) {
        const bool has_escrow = !task.recipe_escrow.empty();
        const bool commit_marker_valid =
            task.state == basecamp_platform_task_state::completed_unclaimed ?
            task.recipe_commit_marker != 0 :
            ( task.state == basecamp_platform_task_state::pending ||
              task.state == basecamp_platform_task_state::running ||
              task.state == basecamp_platform_task_state::refund_pending ||
              task.state == basecamp_platform_task_state::cancelled ) ?
            task.recipe_commit_marker == 0 : true;
        valid = valid && commit_marker_valid;
        if( task.state == basecamp_platform_task_state::pending ||
            task.state == basecamp_platform_task_state::completed ||
            task.state == basecamp_platform_task_state::cancelled ) {
            valid = !has_escrow;
        } else if( task.state == basecamp_platform_task_state::running ||
                   escrow_terminal ) {
            std::string escrow_error;
            valid = has_escrow && !task.recipe_recovery_required;
            if( valid ) {
                // A save must not resurrect a value under a
                // different UID or duplicate it in the ledger.
                std::set<std::int64_t> escrow_uids;
                for( const basecamp_platform_recipe_escrow_item &entry :
                     task.recipe_escrow ) {
                    item restored;
                    valid = entry.stable_uid > 0 &&
                            entry.identity_generation > 0 && entry.charges > 0 &&
                            escrow_uids.insert( entry.stable_uid ).second &&
                    [&entry, &restored, &escrow_error, world]() {
                        try {
                            const JsonValue parsed = json_loader::from_string(
                                                         entry.serialized_item );
                            parsed.bind_world( world );
                            if( !parsed.test_object() ) {
                                return false;
                            }
                            restored.deserialize( parsed.get_object() );
                            return true;
                        } catch( const std::exception &exception ) {
                            escrow_error = exception.what();
                            return false;
                        }
                    }
                    () &&
                    restored.uid().get_value() == entry.stable_uid &&
                            ( restored.count_by_charges() ? restored.charges : 1 ) ==
                            entry.charges;
                    if( !valid ) {
                        break;
                    }
                }
                if( valid ) {
                    valid = validate_saved_item_escrow(
                                task.recipe_work->source_holders,
                                task.recipe_work->destination_holder,
                                task.recipe_escrow, "recipe_work", escrow_error, world );
                }
            }
        } else {
            valid = false;
        }
    } else if( valid && task.kind == basecamp_platform_upgrade_work_kind &&
               task.upgrade_work ) {
        const bool has_escrow = !task.recipe_escrow.empty();
        const bool applying_marker_valid =
            task.upgrade_applying_marker == 0 ||
            ( task.state == basecamp_platform_task_state::running &&
              task.upgrade_commit_marker == 0 &&
              task.upgrade_applying_marker == task.identity_generation );
        bool commit_marker_valid = false;
        if( task.state == basecamp_platform_task_state::completed_unclaimed ||
            task.state == basecamp_platform_task_state::completed ) {
            commit_marker_valid =
                task.upgrade_applying_marker == 0 &&
                task.upgrade_commit_marker != 0 &&
                task.identity_generation > 0 &&
                task.upgrade_commit_marker == task.identity_generation - 1;
        } else {
            commit_marker_valid = task.upgrade_commit_marker == 0;
        }
        valid = valid && applying_marker_valid && commit_marker_valid;
        if( task.state == basecamp_platform_task_state::pending ) {
            valid = valid && !has_escrow &&
                    task.upgrade_applying_marker == 0;
        } else if( task.state == basecamp_platform_task_state::running ||
                   task.state == basecamp_platform_task_state::refund_pending ||
                   task.state == basecamp_platform_task_state::completed_unclaimed ) {
            std::string escrow_error;
            valid = valid && has_escrow &&
                    ( task.recipe_recovery_required ||
                      validate_saved_item_escrow(
                          task.upgrade_work->source_holders,
                          task.upgrade_work->destination_holder,
                          task.recipe_escrow, "upgrade_work", escrow_error, world ) );
        } else if( task.state == basecamp_platform_task_state::completed ||
                   task.state == basecamp_platform_task_state::cancelled ) {
            valid = valid && !has_escrow;
        } else {
            valid = false;
        }
    }
}

} // namespace ccb::internal::savegame_split
