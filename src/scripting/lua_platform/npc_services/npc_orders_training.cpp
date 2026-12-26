#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_npc_services.h"

#include "domains/character/character_id.h"
#include "domains/dialogue/dialogue_chatbin.h"

extern "C" {
#include <lua.h>
}
#include "domains/npc/npc_opinion.h"
#include "domains/character/pimpl.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/items/auto_pickup.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_martial_arts.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_conversions.h"
#include "domains/npc/faction.h"
#include "domains/items/item_location.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "scripting/lua_platform/lua_platform_missions.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "activities/player_activity.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "scripting/lua_platform/npc_services/npc_services_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_progression_social_ops.h"

static const activity_id ACT_TRAIN( "ACT_TRAIN" );

namespace cata::lua_platform::npc_services_detail
{
sol::table run_npc_order(
    sol::this_state lua, const game_handle &handle,
    const std::string &order,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    static const std::set<std::string> known_orders = {
        "dismount", "drop_carried_items", "drop_weapon",
        "wake", "clear_temporary_rules", "lead_to_safety"
    };
    if( known_orders.count( order ) == 0 ) {
        throw std::invalid_argument(
            "services.npcs.orders.run received an unknown order" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table before = provider_service_state(
                            state, *entry );
    const bool mounted_before = entry->is_mounted();
    const bool armed_before = entry->has_weapon();
    if( order == "drop_weapon" && !armed_before ) {
        return make_game_error_result( state, {
            "unarmed", "The NPC has no wielded weapon to drop"
        } );
    }
    if( order == "dismount" ) {
        talk_function::dismount( *entry );
    } else if( order == "drop_carried_items" ) {
        talk_function::drop_items_in_place( *entry );
    } else if( order == "drop_weapon" ) {
        talk_function::drop_weapon( *entry );
    } else if( order == "wake" ) {
        talk_function::wake_up( *entry );
    } else if( order == "clear_temporary_rules" ) {
        talk_function::clear_overrides( *entry );
    } else {
        talk_function::lead_to_safety( *entry );
    }
    sol::table value = state.create_table();
    value["order"] = order;
    value["mounted_before"] = mounted_before;
    value["mounted_after"] = entry->is_mounted();
    value["armed_before"] = armed_before;
    value["armed_after"] = entry->has_weapon();
    value["before"] = std::move( before );
    value["after"] = provider_service_state(
                         state, *entry );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table open_npc_pickup_rules(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool before = !entry->rules.pickup_whitelist->empty();
    talk_function::set_npc_pickup( *entry );
    sol::table value = state.create_table();
    value["had_rules_before"] = before;
    value["has_rules_after"] =
        !entry->rules.pickup_whitelist->empty();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table choose_npc_combat_style(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const matype_id before =
        entry->progression().martial_arts_data->selected_style();
    talk_function::pick_style( *entry );
    const matype_id after =
        entry->progression().martial_arts_data->selected_style();
    sol::table value = state.create_table();
    value["changed"] = before != after;
    value["before"] = script_game_id(
                          "martial_art", before.str() );
    value["after"] = script_game_id(
                         "martial_art", after.str() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table drop_npc_weapon(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const bool hallucination = entry->is_hallucination();
    item_location wielded = entry->get_wielded_item();
    const bool dropped = !hallucination && static_cast<bool>( wielded );
    if( dropped ) {
        retire_item_handle_identity( *wielded );
    }
    // Keep the native talk-effect behavior: hallucinations are ignored and
    // the NPC's weapon is removed directly onto its current map tile.  This
    // deliberately does not use orders.run(), whose public order rejects an
    // unarmed NPC before reaching the native remove-and-map-drop path.
    talk_function::drop_weapon( *entry );
    if( dropped ) {
        entry->invalidate_crafting_inventory();
    }
    if( !hallucination ) {
        // The legacy function also calls map::add_item_or_charges with the
        // null weapon on an unarmed NPC, so item-query continuations must be
        // invalidated for every non-hallucination call, not only real drops.
        bump_item_query_mutation_epoch();
    }

    sol::table value = state.create_table();
    value["dropped"] = dropped;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table drop_stolen_npc_items(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const ccb::sim::WorldRuntime *const world =
        entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime();
    if( world == nullptr || world->primary_character() == nullptr ) {
        throw std::runtime_error( "services.npcs.drop_stolen requires an active world runtime" );
    }
    Character &player_character = world->player();
    std::vector<item *> stolen_items;
    if( entry->get_faction() != nullptr ) {
        for( item *const candidate : player_character.inv_dump() ) {
            collect_stolen_item_identities( *candidate, *entry, stolen_items );
        }
    }
    const bool dropped = !stolen_items.empty();
    const bool had_claim = entry->known_stolen_item != nullptr;
    for( item *const stolen_item : stolen_items ) {
        retire_item_handle_identity( *stolen_item );
    }

    // Preserve the native operation as the single owner of item selection,
    // recursive removal, ownership transfer, map placement and NPC state.
    talk_function::drop_stolen_item( *entry );
    if( dropped ) {
        player_character.invalidate_crafting_inventory();
        bump_item_query_mutation_epoch();
    }

    sol::table value = state.create_table();
    value["dropped"] = dropped;
    value["claim_cleared"] = had_claim;
    value["attitude"] = npc_attitude_id(
                            entry->get_attitude() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table open_npc_character_sheet(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    talk_function::reveal_stats( *entry );
    sol::table value = state.create_table();
    value["completed"] = true;
    value["npc_id"] = entry->getID().get_value();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table npc_training_offerings(
    sol::this_state lua,
    const game_handle &teacher_handle,
    const game_handle &student_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *teacher = resolve_exact_character(
                             teacher_handle,
                             runtime_generation,
                             world_generation, error );
    if( teacher == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    Character *student = resolve_exact_character(
                             student_handle,
                             runtime_generation,
                             world_generation, error );
    if( student == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }

    const std::vector<skill_id> skills =
        ccb::domains::character::skills_offered_to( *teacher,  student );
    const std::vector<proficiency_id> proficiencies =
        ccb::domains::character::proficiencies_offered_to( *teacher,  student );
    const std::vector<matype_id> styles =
        ccb::domains::character::styles_offered_to( *teacher,  student );
    const std::vector<spell_id> spells =
        ccb::domains::character::spells_offered_to( *teacher,  student );
    sol::table value = state.create_table();
    value["teacher"] = teacher_handle;
    value["student"] = student_handle;
    value["skills"] = training_ids(
                          state, skills, "skill" );
    value["proficiencies"] = training_ids(
                                 state, proficiencies,
                                 "proficiency" );
    value["styles"] = training_ids(
                          state, styles, "martial_art" );
    value["spells"] = training_ids(
                          state, spells, "spell" );
    value["skill_count"] = skills.size();
    value["proficiency_count"] =
        proficiencies.size();
    value["style_count"] = styles.size();
    value["spell_count"] = spells.size();
    value["has_any"] =
        !skills.empty() ||
        !proficiencies.empty() ||
        !styles.empty() ||
        !spells.empty();
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table add_assigned_npc_mission(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &owner_handle,
    const script_game_id &requested_mission,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested_mission.kind() != "mission" ||
        !requested_mission.is_valid() ) {
        throw std::invalid_argument(
            "services.npcs.missions.add_assigned requires a valid GameId<mission>" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *owner = resolve_exact_avatar(
                           owner_handle, runtime_generation,
                           world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table before = npc_mission_provider_state(
                            state, *provider,
                            runtime_generation,
                            world_generation );
    const ccb::sim::WorldRuntime *const world =
        provider->world() != nullptr ? provider->world() :
        ( owner->world() != nullptr ? owner->world() : runtime_generation.world_runtime() );
    mission *created = ( world != nullptr && world->missions() != nullptr )
                       ? world->missions()->reserve_new(
                           mission_type_id( requested_mission.value() ),
                           provider->getID() )
                       : nullptr;
    if( created == nullptr ) {
        return make_game_error_result( state, {
            "rejected",
            "The engine rejected the NPC mission assignment"
        } );
    }
    std::vector<mission *> assigned_after;
    try {
        assigned_after = provider->chatbin.missions_assigned;
        assigned_after.push_back( created );
    } catch( const std::exception & ) {
        const bool rolled_back = world != nullptr && world->missions() != nullptr &&
                                 world->missions()->remove_unassigned( created->get_id() );
        return make_game_error_result( state, {
            rolled_back ? "rejected" : "rollback_failed",
            rolled_back ? "The NPC mission assignment could not be staged" :
            "The NPC mission assignment could not be staged and rollback failed"
        } );
    }
    const int created_uid = created->get_id();
    try {
        created->assign( *owner );
    } catch( ... ) {
        const bool rolled_back = created->is_assigned() ?
                                 rollback_new_assigned_mission( created, *owner ) :
                                 ( world != nullptr && world->missions() != nullptr &&
                                   world->missions()->remove_unassigned( created_uid ) );
        return make_game_error_result( state, {
            rolled_back ? "rejected" : "rollback_failed",
            rolled_back ? "The engine rejected explicit NPC mission assignment" :
            "The engine rejected explicit NPC mission assignment and rollback failed"
        } );
    }
    if( !created->is_assigned() ||
        created->get_assigned_player_id() != owner->getID() ) {
        const bool rolled_back = created->is_assigned() ?
                                 rollback_new_assigned_mission( created, *owner ) :
                                 ( world != nullptr && world->missions() != nullptr &&
                                   world->missions()->remove_unassigned( created_uid ) );
        return make_game_error_result( state, {
            rolled_back ? "rejected" : "rollback_failed",
            rolled_back ? "The engine rejected explicit NPC mission assignment" :
            "The engine rejected explicit NPC mission assignment and rollback failed"
        } );
    }
    provider->chatbin.missions_assigned.swap( assigned_after );
    sol::table value = state.create_table();
    value["mission"] = npc_mission_state(
                           state, *created,
                           runtime_generation,
                           world_generation );
    value["owner"] = owner_handle;
    value["before"] = std::move( before );
    value["after"] = npc_mission_provider_state(
                         state, *provider,
                         runtime_generation,
                         world_generation );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

bool configure_training_domain(
    Character &teacher, Character &student,
    const script_game_id &subject,
    talk_function::teach_domain &domain )
{
    if( subject.kind() == "skill" ) {
        const skill_id id( subject.value() );
        if( !id.is_valid() ||
            !contains_training_id(
                ccb::domains::character::skills_offered_to( teacher,  &student ), id ) ) {
            return false;
        }
        domain.skill = id;
        return true;
    }
    if( subject.kind() == "proficiency" ) {
        const proficiency_id id( subject.value() );
        if( !id.is_valid() ||
            !contains_training_id(
                ccb::domains::character::proficiencies_offered_to( teacher,  &student ), id ) ) {
            return false;
        }
        domain.prof = id;
        return true;
    }
    if( subject.kind() == "martial_art" ) {
        const matype_id id( subject.value() );
        if( !id.is_valid() ||
            !contains_training_id(
                ccb::domains::character::styles_offered_to( teacher,  &student ), id ) ) {
            return false;
        }
        domain.style = id;
        return true;
    }
    if( subject.kind() == "spell" ) {
        const spell_id id( subject.value() );
        if( !id.is_valid() ||
            !contains_training_id(
                ccb::domains::character::spells_offered_to( teacher,  &student ), id ) ) {
            return false;
        }
        domain.spell = id;
        return true;
    }
    throw std::invalid_argument(
        "services.npcs.training.start subject must be a skill, proficiency, martial_art, or spell GameId" );
}

sol::table start_npc_training(
    sol::this_state lua,
    const game_handle &teacher_handle,
    const sol::table &requested_students,
    const script_game_id &subject,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *teacher = resolve_exact_character(
                             teacher_handle,
                             runtime_generation,
                             world_generation, error );
    if( teacher == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }

    std::map<std::size_t, Character *> indexed_students;
    std::set<character_id> student_ids;
    for( const auto &entry : requested_students ) {
        if( !entry.first.is<lua_Integer>() ||
            !entry.second.is<game_handle>() ) {
            throw std::invalid_argument(
                "services.npcs.training.start students must be a dense GameHandle array" );
        }
        const lua_Integer raw_index =
            entry.first.as<lua_Integer>();
        if( raw_index <= 0 ||
            static_cast<std::uint64_t>( raw_index ) >
            maximum_training_students ) {
            throw std::invalid_argument(
                "services.npcs.training.start student index must be within 1..64" );
        }
        const game_handle handle =
            entry.second.as<game_handle>();
        Character *student = resolve_exact_character(
                                 handle, runtime_generation,
                                 world_generation, error );
        if( student == nullptr ) {
            return make_game_error_result(
                       state, *error );
        }
        if( student == teacher ||
            !student_ids.insert(
                student->getID() ).second ) {
            throw std::invalid_argument(
                "services.npcs.training.start students must be unique and cannot include the teacher" );
        }
        indexed_students.emplace(
            static_cast<std::size_t>( raw_index ),
            student );
    }
    if( indexed_students.empty() ||
        indexed_students.rbegin()->first !=
        indexed_students.size() ) {
        throw std::invalid_argument(
            "services.npcs.training.start requires a non-empty dense student array" );
    }

    std::vector<Character *> students;
    students.reserve( indexed_students.size() );
    talk_function::teach_domain domain;
    bool configured = false;
    for( const auto &[index, student] :
         indexed_students ) {
        static_cast<void>( index );
        talk_function::teach_domain candidate;
        if( !configure_training_domain(
                *teacher, *student,
                subject, candidate ) ) {
            return make_game_error_result(
            state, {
                "not_offered",
                "The requested training subject is not offered to every student"
            } );
        }
        if( !configured ) {
            domain = candidate;
            configured = true;
        }
        students.push_back( student );
    }

    const std::string activity_before =
        teacher->mind().activity ?
        teacher->mind().activity.id().str() :
        std::string();
    talk_function::start_training_gen(
        *teacher, students, domain );
    const std::string activity_after =
        teacher->mind().activity ?
        teacher->mind().activity.id().str() :
        std::string();
    sol::table value = state.create_table();
    value["started"] =
        teacher->mind().activity &&
        teacher->mind().activity.id() == ACT_TRAIN;
    value["teacher"] = teacher_handle;
    value["subject"] = subject;
    value["student_count"] = students.size();
    value["teacher_activity_before"] =
        activity_before.empty() ?
        sol::make_object( state, sol::nil ) :
        sol::make_object(
            state, script_game_id(
                "activity", activity_before ) );
    value["teacher_activity_after"] =
        activity_after.empty() ?
        sol::make_object( state, sol::nil ) :
        sol::make_object(
            state, script_game_id(
                "activity", activity_after ) );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table start_selected_npc_training(
    sol::this_state lua,
    const game_handle &provider_handle,
    const game_handle &student_handle,
    const std::string &mode,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle,
                        runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    if( mode != "player" && mode != "seminar" && mode != "npc" ) {
        return make_game_error_result( state, {
            "unsupported_target",
            "services.npcs.training.start_selected requires player, seminar or npc mode"
        } );
    }
    Character *student = resolve_exact_character(
                             student_handle, runtime_generation,
                             world_generation, error );
    if( student == nullptr ) {
        return make_game_error_result( state, *error );
    }
    ::dialogue *conversation = service_conversation( *provider, runtime_generation,
                               world_generation );
    const ccb::sim::WorldRuntime *const world =
        student->world() != nullptr ? student->world() :
        ( provider->world() != nullptr ? provider->world() : runtime_generation.world_runtime() );
    if( !owns_dialogue_service( conversation, *student ) ||
        ( !conversation &&
          ( world == nullptr || world->primary_avatar() == nullptr ||
            student != &world->u() ) ) ) {
        return make_game_error_result( state, {
            "invalid_patient", "Selected training requires the current player participant"
        } );
    }
    const character_action_guard student_lifetime( *student );
    const character_action_guard provider_lifetime( *provider );
    if( conversation ) {
        if( mode == "seminar" ) {
            mission_dialogue::start_selected_training_seminar( *conversation );
        } else if( mode == "npc" ) {
            mission_dialogue::start_selected_training_npc( *conversation );
        } else {
            mission_dialogue::start_selected_training( *conversation );
        }
    } else if( mode == "seminar" ) {
        talk_function::start_training_seminar( *provider );
    } else if( mode == "npc" ) {
        talk_function::start_training_npc( *provider );
    } else {
        talk_function::start_training( *provider );
    }
    sol::table value = state.create_table();
    value["mode"] = mode;
    value["provider"] = provider_handle;
    value["student"] = student_handle;
    value["provider_training"] =
        provider_lifetime && provider->mind().activity &&
        provider->mind().activity.id() ==
        ACT_TRAIN;
    value["player_training"] =
        student_lifetime && student->mind().activity &&
        student->mind().activity.id() ==
        ACT_TRAIN;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::npc_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
