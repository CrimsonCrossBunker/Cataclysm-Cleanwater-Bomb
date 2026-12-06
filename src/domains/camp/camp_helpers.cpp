#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <limits>
#include <set>
#include <sstream>

#include "domains/systems/debug.h"
#include "domains/npc/faction.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/npc/npc.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_groups.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/character/stomach.h"

namespace ccb::internal::camp_split
{

namespace
{
std::atomic<std::uint64_t> next_platform_expansion_id { 1 };
} // namespace

std::uint64_t allocate_platform_expansion_id()
{
    const std::uint64_t result = next_platform_expansion_id.fetch_add(
                                     1, std::memory_order_relaxed );
    if( result == 0 || result == std::numeric_limits<std::uint64_t>::max() ) {
        std::terminate();
    }
    return result;
}

void reserve_platform_expansion_id_impl( const std::uint64_t id )
{
    if( id == 0 ) {
        return;
    }
    if( id == std::numeric_limits<std::uint64_t>::max() ) {
        std::terminate();
    }
    std::uint64_t next = next_platform_expansion_id.load( std::memory_order_relaxed );
    while( next <= id && !next_platform_expansion_id.compare_exchange_weak(
               next, id + 1, std::memory_order_relaxed ) ) {
    }
}


bool platform_task_is_active( const basecamp_platform_task &task )
{
    return task.state == basecamp_platform_task_state::pending ||
           task.state == basecamp_platform_task_state::running;
}

void retire_platform_task_record( basecamp_platform_task &task, const time_point now )
{
    if( !platform_task_is_active( task ) ) {
        return;
    }
    if( task.identity_generation < std::numeric_limits<std::uint64_t>::max() ) {
        ++task.identity_generation;
    }
    task.state = basecamp_platform_task_state::cancelled;
    task.finished_at = now;
}


bool resource_change_sets_equal(
    const std::vector<basecamp_platform_resource_change> &lhs,
    const std::vector<basecamp_platform_resource_change> &rhs )
{
    if( lhs.size() != rhs.size() ) {
        return false;
    }
    std::vector<bool> matched( rhs.size(), false );
    for( const basecamp_platform_resource_change &left : lhs ) {
        const auto right = std::find_if( rhs.begin(), rhs.end(),
        [&left, &rhs, &matched]( const basecamp_platform_resource_change & candidate ) {
            const std::size_t index = static_cast<std::size_t>( &candidate - rhs.data() );
            return !matched[index] && candidate.resource_id == left.resource_id &&
                   candidate.delta == left.delta;
        } );
        if( right == rhs.end() ) {
            return false;
        }
        matched[static_cast<std::size_t>( right - rhs.begin() )] = true;
    }
    return true;
}


bool apply_platform_resource_availability(
    std::vector<basecamp_resource> &resources,
    const std::vector<basecamp_platform_resource_change> &changes,
    const bool add, std::string &error,
    const std::vector<basecamp_platform_resource_change> *outstanding_liability )
{
    std::vector<basecamp_resource> normalized;
    if( !basecamp::platform_normalize_resources( resources, normalized, error ) ) {
        return false;
    }
    for( const basecamp_platform_resource_change &change : changes ) {
        const auto found = std::find_if( normalized.begin(), normalized.end(),
        [&change]( const basecamp_resource & resource ) {
            return resource.fake_id == change.resource_id;
        } );
        if( found == normalized.end() ) {
            error = "resource_work refers to an unknown camp resource";
            return false;
        }
        const std::uint64_t amount = static_cast<std::uint64_t>( change.delta );
        if( add ) {
            std::uint64_t reserved = 0;
            if( outstanding_liability != nullptr ) {
                const auto liability = std::find_if(
                                           outstanding_liability->begin(),
                                           outstanding_liability->end(), [&change](
                const basecamp_platform_resource_change & candidate ) {
                    return candidate.resource_id == change.resource_id;
                } );
                if( liability != outstanding_liability->end() ) {
                    reserved = static_cast<std::uint64_t>( liability->delta );
                }
            }
            if( reserved > static_cast<std::uint64_t>( std::numeric_limits<int>::max() ) -
                static_cast<std::uint64_t>( found->available ) ||
                amount > static_cast<std::uint64_t>( std::numeric_limits<int>::max() ) -
                static_cast<std::uint64_t>( found->available ) - reserved ) {
                error = "resource_work output or refund exceeds resource capacity";
                return false;
            }
            found->available += static_cast<int>( amount );
        } else if( amount > static_cast<std::uint64_t>( found->available ) ) {
            error = "resource_work input exceeds available resource quantity";
            return false;
        } else {
            found->available -= static_cast<int>( amount );
        }
    }

    for( const basecamp_platform_resource_change &change : changes ) {
        std::uint64_t remaining = static_cast<std::uint64_t>( change.delta );
        for( basecamp_resource &resource : resources ) {
            if( resource.fake_id != change.resource_id || remaining == 0 ) {
                continue;
            }
            if( add ) {
                const std::uint64_t room = static_cast<std::uint64_t>(
                                               std::numeric_limits<int>::max() - resource.available );
                const std::uint64_t applied = std::min( remaining, room );
                resource.available += static_cast<int>( applied );
                remaining -= applied;
            } else {
                const std::uint64_t applied = std::min( remaining,
                                                        static_cast<std::uint64_t>( resource.available ) );
                resource.available -= static_cast<int>( applied );
                remaining -= applied;
            }
        }
        if( remaining != 0 ) {
            error = add ? "resource_work could not apply the complete resource amount" :
                    "resource_work input exceeds available resource quantity";
            return false;
        }
    }
    return true;
}


faction *platform_task_owner( basecamp &camp, std::string &error )
{
    if( camp.world() == nullptr || camp.world()->factions() == nullptr ||
        camp.get_owner().is_null() ) {
        error = "resource_work owner faction is not available";
        return nullptr;
    }
    faction *owner = camp.world()->factions()->get( camp.get_owner(), false );
    if( owner == nullptr ) {
        error = "resource_work owner faction is not available";
        return nullptr;
    }
    return owner;
}

bool validate_platform_food_delta( const faction &owner, const std::int64_t delta,
                                   std::string &error,
                                   const std::int64_t outstanding_liability_kcal )
{
    if( delta == 0 ) {
        return true;
    }
    if( !owner.consumes_food ) {
        error = "resource_work food deltas require a consuming owner faction";
        return false;
    }
    const std::int64_t maximum_micro = maximum_platform_resource_work_amount * 1000;
    const std::int64_t current_micro = owner.food_supply().calories;
    if( current_micro < 0 || ( delta < 0 &&
                               -delta > current_micro / 1000 ) ) {
        error = "resource_work food input exceeds the owner supply";
        return false;
    }
    if( outstanding_liability_kcal < 0 ||
        outstanding_liability_kcal > maximum_platform_resource_work_amount ) {
        error = "resource_work outstanding food reservation exceeds owner capacity";
        return false;
    }
    const std::int64_t liability_micro = outstanding_liability_kcal * 1000;
    if( liability_micro > maximum_micro ||
        current_micro > maximum_micro - liability_micro ) {
        error = "resource_work outstanding food reservation exceeds owner capacity";
        return false;
    }
    if( delta > 0 && ( current_micro > maximum_micro - liability_micro ||
                       delta > ( maximum_micro - liability_micro - current_micro ) / 1000 ) ) {
        error = "resource_work food output or refund exceeds owner capacity";
        return false;
    }
    return true;
}

bool apply_platform_food_delta( faction &owner, const std::int64_t delta,
                                std::string &error,
                                const std::int64_t outstanding_liability_kcal )
{
    if( !validate_platform_food_delta( owner, delta, error,
                                       outstanding_liability_kcal ) ) {
        return false;
    }
    if( delta == 0 ) {
        return true;
    }
    const auto before = owner.debug_food_supply();
    if( delta < 0 ) {
        nutrients requested;
        requested.calories = ( -delta ) * 1000;
        const nutrients left = owner.consume_food_supply( requested );
        if( left.calories != 0 || !left.vitamins().empty() ) {
            owner.debug_food_supply() = before;
            error = "resource_work food reservation could not be applied atomically";
            return false;
        }
    } else {
        nutrients added;
        added.calories = delta * 1000;
        const nutrients applied = owner.add_to_food_supply(
        { { calendar::turn_zero, added } } );
        if( applied.calories != added.calories ) {
            owner.debug_food_supply() = before;
            error = "resource_work food output or refund was not applied atomically";
            return false;
        }
    }
    return true;
}


bool recipe_holders_equal( const basecamp_platform_recipe_holder &lhs,
                           const basecamp_platform_recipe_holder &rhs )
{
    return lhs.kind == rhs.kind && lhs.character == rhs.character &&
           lhs.identity_generation == rhs.identity_generation && lhs.slot == rhs.slot;
}

bool validate_recipe_holder( const basecamp_platform_recipe_holder &holder,
                             const char *label, std::string &error )
{
    if( holder.kind != basecamp_platform_recipe_holder_kind::character ||
        !holder.character.is_valid() || holder.identity_generation == 0 ||
        ( holder.slot != "inventory" && holder.slot != "worn" &&
          holder.slot != "wielded" ) ) {
        error = std::string( label ) +
                " must be a live generation-bound Character inventory holder";
        return false;
    }
    return true;
}

bool deserialize_platform_recipe_item( const std::string &serialized, item &result,
                                       std::string &error )
{
    if( serialized.empty() ) {
        error = "recipe_work escrow item serialization is empty";
        return false;
    }
    try {
        const JsonValue parsed = json_loader::from_string( serialized );
        if( !parsed.test_object() ) {
            error = "recipe_work escrow item is not a native item value";
            return false;
        }
        result.deserialize( parsed.get_object() );
    } catch( const std::exception &exception ) {
        error = std::string( "recipe_work escrow item cannot be restored: " ) +
                exception.what();
        return false;
    }
    if( result.is_null() || !result.uid().is_valid() ) {
        error = "recipe_work escrow item has no stable UID";
        return false;
    }
    return true;
}

bool serialize_platform_recipe_item( const item &value, std::string &serialized,
                                     std::string &error )
{
    if( value.is_null() || !value.uid().is_valid() ) {
        error = "recipe_work result has no stable Item UID";
        return false;
    }
    std::ostringstream buffer;
    JsonOut json( buffer );
    value.serialize( json );
    serialized = buffer.str();
    if( serialized.empty() ) {
        error = "recipe_work result serialization is empty";
        return false;
    }
    return true;
}


bool recipe_escrow_shape_matches_work(
    const basecamp_platform_recipe_work &work,
    const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
    std::string &error )
{
    if( escrow.empty() || escrow.size() > maximum_platform_recipe_escrow_items ) {
        error = "recipe_work requires a bounded non-empty exact Item escrow";
        return false;
    }
    std::set<std::int64_t> seen_uids;
    for( const basecamp_platform_recipe_escrow_item &entry : escrow ) {
        if( entry.stable_uid <= 0 || entry.identity_generation == 0 ||
            entry.charges <= 0 || !seen_uids.insert( entry.stable_uid ).second ) {
            error = "recipe_work escrow contains a duplicate or invalid Item identity";
            return false;
        }
        const auto holder = std::find_if( work.source_holders.begin(),
        work.source_holders.end(), [&entry]( const basecamp_platform_recipe_holder & candidate ) {
            return recipe_holders_equal( entry.source_holder, candidate );
        } );
        const bool is_output_holder = !entry.tool && recipe_holders_equal(
                                          entry.source_holder, work.destination_holder );
        if( holder == work.source_holders.end() && !is_output_holder ) {
            error = "recipe_work escrow source holder is not in its descriptor";
            return false;
        }
        item value;
        std::string item_error;
        if( !deserialize_platform_recipe_item( entry.serialized_item, value, item_error ) ) {
            error = item_error;
            return false;
        }
        if( value.uid().get_value() != entry.stable_uid ||
            ( value.count_by_charges() ? value.charges : 1 ) != entry.charges ) {
            error = "recipe_work escrow Item identity or charges do not match its value";
            return false;
        }
        if( entry.tool && entry.charges != ( value.count_by_charges() ? value.charges : 1 ) ) {
            error = "recipe_work tool escrow must retain the complete owning Item";
            return false;
        }
    }
    return true;
}

bool recipe_escrow_matches_work( const basecamp_platform_recipe_work &work,
                                 const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
                                 const Character *worker, std::string &error )
{
    if( worker == nullptr || !recipe_escrow_shape_matches_work( work, escrow, error ) ) {
        return false;
    }
    const ::recipe_id recipe_ident( work.recipe_id );
    if( !recipe_ident.is_valid() ) {
        error = "recipe_work refers to an unknown recipe";
        return false;
    }
    const recipe &making = recipe_ident.obj();
    if( making.result().is_null() || making.is_blueprint() || making.is_nested() ||
        making.is_practice() || making.obsolete || making.is_blacklisted() ) {
        error = "recipe_work recipe is not a craftable concrete recipe";
        return false;
    }
    if( !worker->knows_recipe( &making ) ||
        !worker->meets_skill_requirements( making.required_skills ) ) {
        error = "recipe_work worker does not know or meet the recipe skills";
        return false;
    }
    for( const proficiency_id &proficiency : making.required_proficiencies() ) {
        if( !worker->has_proficiency( proficiency ) ) {
            error = "recipe_work worker lacks a required recipe proficiency";
            return false;
        }
    }
    const time_duration expected_duration = making.batch_duration(
            *worker,
            crafting_cost_context::for_recipe( *worker, making ),
            work.batch );
    if( to_turns<std::int64_t>( expected_duration ) != work.duration_turns ) {
        error = "recipe_work duration does not match the authoritative recipe duration";
        return false;
    }

    temp_crafting_inventory escrow_inventory;
    for( const basecamp_platform_recipe_escrow_item &entry : escrow ) {
        item value;
        std::string item_error;
        if( !deserialize_platform_recipe_item( entry.serialized_item, value, item_error ) ) {
            error = item_error;
            return false;
        }
        escrow_inventory.add_item_copy( value );
    }
    if( !making.deduped_requirements().can_make_with_inventory(
            worker, escrow_inventory, making.get_component_filter(), work.batch ) ) {
        error = "recipe_work escrow does not satisfy authoritative recipe requirements";
        return false;
    }
    return true;
}

bool upgrade_escrow_shape_matches_work(
    const basecamp_platform_upgrade_work &work,
    const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
    std::string &error )
{
    if( escrow.empty() || escrow.size() > maximum_platform_recipe_escrow_items ) {
        error = "upgrade_work requires a bounded non-empty exact Item escrow";
        return false;
    }
    std::set<std::int64_t> seen_uids;
    for( const basecamp_platform_recipe_escrow_item &entry : escrow ) {
        if( entry.stable_uid <= 0 || entry.identity_generation == 0 ||
            entry.charges <= 0 || !seen_uids.insert( entry.stable_uid ).second ) {
            error = "upgrade_work escrow contains a duplicate or invalid Item identity";
            return false;
        }
        const bool known_holder = std::any_of( work.source_holders.begin(),
        work.source_holders.end(), [&entry]( const basecamp_platform_recipe_holder & holder ) {
            return recipe_holders_equal( entry.source_holder, holder );
        } );
        if( !known_holder ) {
            error = "upgrade_work escrow source holder is not in its descriptor";
            return false;
        }
        item value;
        std::string item_error;
        if( !deserialize_platform_recipe_item( entry.serialized_item, value, item_error ) ) {
            error = item_error;
            return false;
        }
        if( value.uid().get_value() != entry.stable_uid ||
            ( value.count_by_charges() ? value.charges : 1 ) != entry.charges ) {
            error = "upgrade_work escrow Item identity or charges do not match its value";
            return false;
        }
        if( entry.tool && entry.charges != ( value.count_by_charges() ? value.charges : 1 ) ) {
            error = "upgrade_work tool escrow must retain the complete owning Item";
            return false;
        }
    }
    return true;
}

bool upgrade_escrow_matches_work( const basecamp_platform_upgrade_work &work,
                                  const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
                                  const Character *worker, std::string &error )
{
    if( worker == nullptr || !upgrade_escrow_shape_matches_work( work, escrow, error ) ) {
        return false;
    }
    const ::recipe_id upgrade_ident( work.upgrade_id );
    if( !upgrade_ident.is_valid() ) {
        error = "upgrade_work refers to an unknown blueprint recipe";
        return false;
    }
    const recipe &upgrade = upgrade_ident.obj();
    const auto requirements = upgrade.blueprint_build_reqs().reqs_by_parameters.find(
                                  work.mapgen_args );
    if( requirements == upgrade.blueprint_build_reqs().reqs_by_parameters.end() ) {
        error = "upgrade_work has no authoritative requirements for its mapgen arguments";
        return false;
    }
    if( !worker->meets_skill_requirements( requirements->second.skills ) ) {
        error = "upgrade_work worker does not meet the blueprint skills";
        return false;
    }
    temp_crafting_inventory escrow_inventory;
    for( const basecamp_platform_recipe_escrow_item &entry : escrow ) {
        item value;
        std::string item_error;
        if( !deserialize_platform_recipe_item( entry.serialized_item, value, item_error ) ) {
            error = item_error;
            return false;
        }
        escrow_inventory.add_item_copy( value );
    }
    if( !requirements->second.consolidated_reqs.can_make_with_inventory(
            worker, escrow_inventory, upgrade.get_component_filter(), 1 ) ) {
        error = "upgrade_work escrow does not satisfy authoritative blueprint requirements";
        return false;
    }
    return true;
}


bool recipe_escrow_equal(
    const std::vector<basecamp_platform_recipe_escrow_item> &lhs,
    const std::vector<basecamp_platform_recipe_escrow_item> &rhs )
{
    if( lhs.size() != rhs.size() ) {
        return false;
    }
    for( std::size_t index = 0; index < lhs.size(); ++index ) {
        const basecamp_platform_recipe_escrow_item &left = lhs[index];
        const basecamp_platform_recipe_escrow_item &right = rhs[index];
        if( left.stable_uid != right.stable_uid ||
            left.identity_generation != right.identity_generation ||
            left.charges != right.charges || left.tool != right.tool ||
            left.serialized_item != right.serialized_item ||
            !recipe_holders_equal( left.source_holder, right.source_holder ) ) {
            return false;
        }
    }
    return true;
}


bool stage_platform_task_refund(
    const basecamp &, const basecamp_platform_task &task,
    std::vector<basecamp_resource> &staged_resources,
    std::int64_t &food_refund_kcal, std::string &error )
{
    if( task.kind != basecamp_platform_resource_work_kind ||
        task.state != basecamp_platform_task_state::running ) {
        return true;
    }
    if( !task.resource_work ||
        !validate_basecamp_platform_resource_work( *task.resource_work, error ) ||
        !resource_change_sets_equal( task.reserved_resources,
                                     task.resource_work->resource_inputs ) ||
        task.reserved_food_kcal != task.resource_work->food_input_kcal.value_or( 0 ) ) {
        error = "resource_work reservation cannot be refunded safely";
        return false;
    }
    if( !apply_platform_resource_availability(
            staged_resources, task.reserved_resources, true, error ) ) {
        return false;
    }
    if( task.reserved_food_kcal >
        std::numeric_limits<std::int64_t>::max() - food_refund_kcal ) {
        error = "resource_work refund total overflows";
        return false;
    }
    food_refund_kcal += task.reserved_food_kcal;
    return true;
}

std::map<std::string, comp_list> companion_per_recipe_building_type( comp_list &npc_list )
{
    std::map<std::string, comp_list> result;

    for( const npc_ptr &comp : npc_list ) {
        const mission_id miss_id = comp->get_companion_mission().miss_id;
        const std::string bldg = recipe_group::get_building_of_recipe( miss_id.parameters );

        if( result[bldg].empty() ) {
            comp_list temp;
            result.insert( std::pair<std::string, comp_list>( bldg, temp ) );
        }
        result[bldg].emplace_back( comp );
    }
    return result;
}


bool extract_and_check_orientation_flags( const recipe_id &recipe,
        const point_rel_omt &dir,
        bool &mirror_horizontal,
        bool &mirror_vertical,
        int &rotation,
        std::string_view base_error_message,
        const std::string &actor )
{
    mirror_horizontal = recipe->has_flag( "MAP_MIRROR_HORIZONTAL" );
    mirror_vertical = recipe->has_flag( "MAP_MIRROR_VERTICAL" );
    rotation = 0;
    std::string dir_string;

    const auto check_rotation = [&]( const std::string & flag, int rotation_value ) {
        if( recipe->has_flag( flag ) ) {
            if( rotation != 0 ) {
                debugmsg(
                    "%s, the blueprint specifies multiple concurrent rotations, which is not "
                    "supported",
                    string_format( base_error_message, actor, recipe->get_blueprint().str() ) );
                return false;
            }
            rotation = rotation_value;
        }
        return true;
    };

    if( !check_rotation( "MAP_ROTATE_90", 1 ) ) {
        return false;
    }

    if( !check_rotation( "MAP_ROTATE_180", 2 ) ) {
        return false;
    }

    if( !check_rotation( "MAP_ROTATE_270", 3 ) ) {
        return false;
    }

    if( dir == point_rel_omt::north_west ) {
        dir_string = "NW";
    } else if( dir == point_rel_omt::north ) {
        dir_string = "N";
    } else if( dir == point_rel_omt::north_east ) {
        dir_string = "NE";
    } else if( dir == point_rel_omt::west ) {
        dir_string = "W";
    } else if( dir == point_rel_omt::zero ) {
        dir_string.clear();  //  Will result in "hidden" flags that can actually affect the core.
    } else if( dir == point_rel_omt::east ) {
        dir_string = "E";
    } else if( dir == point_rel_omt::south_west ) {
        dir_string = "SW";
    } else if( dir == point_rel_omt::south ) {
        dir_string = "S";
    } else if( dir == point_rel_omt::south_east ) {
        dir_string = "SE";
    }

    if( recipe->has_flag( "MAP_MIRROR_HORIZONTAL_IF_" + dir_string ) ) {
        if( mirror_horizontal ) {
            debugmsg(
                "%s, the blueprint specifies multiple concurrent horizontal mirroring, which is "
                "not supported",
                string_format( base_error_message, actor, recipe->get_blueprint().str() ) );
            return false;
        }
        mirror_horizontal = true;
    }

    if( recipe->has_flag( "MAP_MIRROR_VERTICAL_IF_" + dir_string ) ) {
        if( mirror_vertical ) {
            debugmsg(
                "%s, the blueprint specifies multiple concurrent vertical mirroring, which is not "
                "supported",
                string_format( base_error_message, actor, recipe->get_blueprint().str() ) );
            return false;
        }
        mirror_vertical = true;
    }

    if( !check_rotation( "MAP_ROTATE_90_IF_" + dir_string, 1 ) ) {
        return false;
    }

    if( !check_rotation( "MAP_ROTATE_180_IF_" + dir_string, 2 ) ) {
        return false;
    }

    if( !check_rotation( "MAP_ROTATE_270_IF_" + dir_string, 3 ) ) {
        return false;
    }

    return true;
}


int salt_water_pipe_segment_of( const recipe &making )
{
    int segment_number = -1;
    const auto &requirements = making.blueprint_requires();
    for( auto const &element : requirements ) {
        if( element.first.substr( 0, salt_water_pipe_string_base.length() ) == salt_water_pipe_string_base
            &&
            element.first.substr( element.first.length() - salt_water_pipe_string_suffix.length(),
                                  salt_water_pipe_string_suffix.length() ) == salt_water_pipe_string_suffix ) {
            try {
                segment_number = stoi( element.first.substr( salt_water_pipe_string_base.length(),
                    element.first.length() - salt_water_pipe_string_suffix.length() - 1 ) );
            } catch( ... ) {
                std::string msg = "Recipe 'blueprint_requires' that matches the hard coded '";
                msg += salt_water_pipe_string_base;
                msg += "#";
                msg += salt_water_pipe_string_suffix;
                msg += "' pattern without having a number in the # position";
                debugmsg( msg );
                return -1;
            }
            if( segment_number < 1 || segment_number >= max_salt_water_pipe_length ) {
                std::string msg = "Recipe 'blueprint_requires' that matches the hard coded '";
                msg += salt_water_pipe_string_base;
                msg += "#";
                msg += salt_water_pipe_string_suffix;
                msg += "' pattern with a number outside the ones supported and generated by the code";
                debugmsg( msg );
                return -1;
            }
        }
    }
    if( segment_number == -1 ) {
        debugmsg( "Failed to find recipe 'blueprint_requires' that matches the hard coded '" +
                  salt_water_pipe_string_base + "#" + salt_water_pipe_string_suffix + "' pattern" );
    }

    return segment_number;
}


void salt_water_pipe_orientation_adjustment( const point_rel_omt &dir, bool &orthogonal,
        bool &mirror_vertical, bool &mirror_horizontal, int &rotation )
{
    orthogonal = true;
    mirror_horizontal = false;
    mirror_vertical = false;
    rotation = 0;

    switch( base_camps::all_directions.at( dir ).tab_order ) {
        case base_camps::tab_mode::TAB_MAIN: //  Should not happen. We would have had to define the same point twice.
        case base_camps::tab_mode::TAB_N:    //  This is the reference direction for orthogonal orientations.
            break;

        case base_camps::tab_mode::TAB_NE:
            orthogonal = false;
            break;  //  This is the reference direction for diagonal orientations.

        case base_camps::tab_mode::TAB_E:
            rotation = 1;
            break;

        case base_camps::tab_mode::TAB_SE:
            orthogonal = false;
            rotation = 1;
            break;

        case base_camps::tab_mode::TAB_S:
            mirror_vertical = true;
            break;

        case base_camps::tab_mode::TAB_SW:
            orthogonal = false;
            rotation = 2;
            break;

        case base_camps::tab_mode::TAB_W:
            rotation = 1;
            mirror_vertical = true;
            break;

        case base_camps::tab_mode::TAB_NW:
            orthogonal = false;
            rotation = 3;
            break;
    }
}


} // namespace ccb::internal::camp_split
