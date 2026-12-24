#include "scripting/lua_platform/creatures/creatures_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::creatures_service_detail
{

namespace
{
static const json_character_flag json_flag_SEESLEEP( "SEESLEEP" );

sol::table character_needs_state( sol::state_view lua, const Character &character )
{
    sol::table needs = lua.create_table();
    needs["stamina"] = character.get_stamina();
    needs["stamina_max"] = character.get_stamina_max();
    needs["hunger"] = character.get_hunger();
    needs["thirst"] = character.get_thirst();
    needs["sleepiness"] = character.get_sleepiness();
    needs["sleep_deprivation"] = character.get_sleep_deprivation();
    needs["instant_thirst"] = character.get_instant_thirst();
    needs["oxygen"] = character.metabolism().oxygen;
    needs["oxygen_max"] = ccb::domains::character::get_oxygen_max( character );
    needs["stimulant"] = character.get_stim();
    needs["stored_kcal"] = character.get_stored_kcal();
    needs["healthy_kcal"] = character.get_healthy_kcal();
    needs["kcal_percent"] = character.get_kcal_percent();
    needs["focus"] = character.get_focus();
    needs["effective_focus"] = character.get_effective_focus();
    needs["morale"] = character.get_morale_level();
    needs["radiation"] = character.get_rad();
    needs["painkiller"] = character.get_painkiller();
    needs["lifestyle"] = character.get_lifestyle();
    needs["daily_health"] = ccb::domains::character::get_daily_health( character );
    needs["health_tally"] = ccb::domains::character::get_health_tally( character );
    return needs;
}

sol::table character_senses_state( sol::state_view lua, const Character &character )
{
    sol::table senses = lua.create_table();
    senses["blind"] = character.is_blind();
    senses["deaf"] = character.is_deaf();
    senses["invisible"] = ccb::domains::character::is_invisible( character );
    senses["quiet"] = ccb::domains::character::is_quiet( character );
    senses["stealthy"] = ccb::domains::character::is_stealthy( character );
    senses["can_see"] = !character.is_blind() &&
                        ( !character.in_sleep_state() ||
                          character.has_flag( json_flag_SEESLEEP ) );
    senses["has_watch"] = ccb::domains::character::has_watch( character );
    senses["has_alarm_clock"] = ccb::domains::character::has_alarm_clock( character );
    senses["fine_detail_vision_modifier"] =
        character.fine_detail_vision_mod();
    senses["fine_detail_vision_legacy"] = static_cast<int>(
            std::ceil( character.fine_detail_vision_mod() ) );
    return senses;
}

sol::table character_combat_state( sol::state_view lua, const Character &character )
{
    sol::table combat = lua.create_table();
    combat["dodge"] = character.get_dodge();
    combat["dodge_base"] = character.get_dodge_base();
    combat["hit"] = character.get_hit();
    combat["hit_base"] = character.get_hit_base();
    combat["melee"] = character.get_melee();
    combat["blocks_left"] = character.get_num_blocks();
    combat["dodges_left"] = ccb::domains::character::get_dodges_left( character );
    combat["working_arms"] = ccb::domains::character::get_working_arm_count( character );
    combat["working_legs"] = ccb::domains::character::get_working_leg_count( character );
    const item_location weapon_location = character.used_weapon();
    const item current_weapon = weapon_location ? *weapon_location : null_item_reference();
    combat["attack_speed"] = character.attack_speed( current_weapon );
    combat["artifact_resonance"] =
        character.enchantment_cache->get_value_add(
            enchant_vals::mod::ARTIFACT_RESONANCE );
    combat["ugliness"] = character.ugliness();
    combat["vision_range"] = ccb::domains::character::unimpaired_range( character );
    return combat;
}

sol::table character_movement_state(
    sol::state_view lua, const Character &character,
    const ccb::sim::WorldRuntime *world )
{
    const move_mode_id movement_mode = character.current_movement_mode();
    sol::table movement = lua.create_table();
    movement["id"] = movement_mode.str();
    movement["name"] = movement_mode.is_valid() ?
                       movement_mode->name() : movement_mode.str();
    movement["speed"] = character.get_speed();
    movement["speed_base"] = character.get_speed_base();
    movement["speed_bonus"] = character.get_speed_bonus();
    movement["mounted"] = character.is_mounted();
    movement["driving"] = ccb::domains::character::is_driving( character );
    movement["in_vehicle"] = character.body_state().in_vehicle;
    const ccb::sim::WorldRuntime *const rt =
        character.world() != nullptr ? character.world() : world;
    bool controlling_vehicle = false;
    if( rt != nullptr && rt->active_map_context() != nullptr ) {
        const map &here = rt->current_map();
        const optional_vpart_position vehicle_position =
            here.veh_at( character.pos_bub() );
        controlling_vehicle = vehicle_position &&
                              vehicle_position->vehicle().player_in_control(
                                  here, character );
    }
    movement["controlling_vehicle"] = controlling_vehicle;
    return movement;
}

} // namespace

static sol::table snapshot_character(
    sol::state_view lua, const Character &character,
    const int requested_body_part_limit,
    const ccb::sim::WorldRuntime *world )
{
    sol::table result = lua.create_table();
    result["creature"] = snapshot_creature( lua, character, nullptr, world );
    result["id"] = character.getID().get_value();
    result["name"] = character.get_name();
    result["avatar"] = character.script_actor_kind() == "avatar";
    result["npc"] = character.trade_party_kind() == "npc";
    result["male"] = character.get_gender();
    result["cash"] = character.identity().cash;
    result["faction_id"] = character.get_faction_id().str();

    result["demographics"] = character_demographic_state( lua, character );
    result["stats"] = character_attribute_state( lua, character );

    sol::table progression = lua.create_table();
    progression["kill_xp"] = character.identity().kill_xp;
    result["progression"] = std::move( progression );

    result["needs"] = character_needs_state( lua, character );
    result["senses"] = character_senses_state( lua, character );
    result["combat"] = character_combat_state( lua, character );

    sol::table carrying = lua.create_table();
    carrying["weight_grams"] = units::to_gram( character.weight_carried() );
    carrying["weight_capacity_grams"] = units::to_gram( character.weight_capacity() );
    carrying["free_weight_capacity_grams"] =
        units::to_gram( ccb::domains::character::free_weight_capacity( character ) );
    carrying["volume_ml"] = units::to_milliliter( character.volume_carried() );
    result["carrying"] = std::move( carrying );

    result["movement"] = character_movement_state( lua, character, world );

    sol::table activity = lua.create_table();
    activity["active"] = !character.mind().activity.is_null();
    activity["level_index"] = ccb::domains::character::activity_level_index( character );
    if( !character.mind().activity.is_null() ) {
        activity["id"] = script_game_id(
                             "activity", character.mind().activity.id().str() );
    }
    result["activity"] = std::move( activity );

    sol::table environment = lua.create_table();
    environment["outside"] = is_creature_outside( character );
    const ccb::sim::WorldRuntime *const rt =
        character.world() != nullptr ? character.world() : world;
    overmapbuffer *const omb = rt != nullptr ? rt->overmaps() : nullptr;
    environment["safe_space"] =
        omb != nullptr && omb->is_safe( character.pos_abs_omt() ) &&
        character.is_in_safe_space();
    const std::pair<int, int> climate_control = ccb::domains::character::climate_control_strength(
                character );
    environment["climate_control_heat"] = climate_control.first;
    environment["climate_control_chill"] = climate_control.second;
    result["environment"] = std::move( environment );

    result["temperature"] = character_temperature_state( lua, character );

    sol::table npc_state = lua.create_table();
    if( const npc *person = character.as_npc() ) {
        npc_state["present"] = true;
        npc_state["enemy"] = person->is_enemy();
        npc_state["following"] = person->is_following();
        npc_state["player_ally"] = person->is_player_ally();
        npc_state["marked_for_death"] = person->marked_for_death;
    } else {
        npc_state["present"] = false;
    }
    result["npc_state"] = std::move( npc_state );

    sol::table travel = lua.create_table();
    travel["has_path"] = !character.mind().omt_path.empty();
    result["travel"] = std::move( travel );

    result["body_parts"] = character_body_parts(
                               lua, character, requested_body_part_limit );
    return result;
}

sol::table character_snapshot_result(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<int> &requested_body_part_limit,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_character(
                       state, *character,
                       body_part_limit( requested_body_part_limit ),
                       runtime_generation.world_runtime() ) ) );
}

sol::table character_by_id(
    sol::this_state lua, const std::int64_t id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    Character *match = nullptr;
    ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
    if( rt != nullptr && rt->creatures() != nullptr ) {
        const std::vector<Character *> matches =
        rt->creatures()->get_characters_if( [id]( const Character & candidate ) {
            return candidate.getID().get_value() == id &&
                   !candidate.is_dead_state();
        } );
        if( !matches.empty() ) {
            match = matches.front();
        }
    }
    if( match == nullptr ) {
        return make_game_error_result(
                   state, { "not_found", "No active character has that id" } );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, make_creature_handle(
                       *match, runtime_generation, world_generation ) ) );
}

template<typename Id>
static sol::table training_id_list(
    sol::state_view lua, const std::vector<Id> &ids,
    const std::string &kind )
{
    const std::size_t returned = std::min(
                                     ids.size(), maximum_training_offers );
    sol::table result = lua.create_table(
                            static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        result[index + 1] = script_game_id(
                                kind, ids[index].str() );
    }
    return result;
}

sol::table character_training_offers(
    sol::this_state lua, const game_handle &trainer_handle,
    const game_handle &student_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *trainer = resolve_exact_character(
                                   trainer_handle, runtime_generation,
                                   world_generation, error );
    if( trainer == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const Character *student = resolve_exact_character(
                                   student_handle, runtime_generation,
                                   world_generation, error );
    if( student == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::vector<skill_id> skills =
        ccb::domains::character::skills_offered_to( *trainer,  student );
    const std::vector<proficiency_id> proficiencies =
        ccb::domains::character::proficiencies_offered_to( *trainer,  student );
    const std::vector<matype_id> styles =
        ccb::domains::character::styles_offered_to( *trainer,  student );
    const std::vector<spell_id> spells =
        ccb::domains::character::spells_offered_to( *trainer,  student );
    sol::table value = state.create_table();
    value["skills"] = training_id_list(
                          state, skills, "skill" );
    value["proficiencies"] = training_id_list(
                                 state, proficiencies, "proficiency" );
    value["styles"] = training_id_list(
                          state, styles, "martial_art" );
    value["spells"] = training_id_list(
                          state, spells, "spell" );
    value["skill_count"] = skills.size();
    value["proficiency_count"] = proficiencies.size();
    value["style_count"] = styles.size();
    value["spell_count"] = spells.size();
    value["truncated"] = skills.size() > maximum_training_offers ||
                         proficiencies.size() > maximum_training_offers ||
                         styles.size() > maximum_training_offers ||
                         spells.size() > maximum_training_offers;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

static sol::table monster_disposition_state(
    sol::state_view lua, const monster &entry )
{
    sol::table result = lua.create_table();
    result["anger"] = entry.anger;
    result["morale"] = entry.morale;
    result["friendly"] = static_cast<int>( entry.friendly );
    result["friendly_active"] = entry.friendly != 0;
    return result;
}

struct monster_disposition_updates {
    std::optional<int> anger;
    std::optional<int> morale;
    std::optional<int> friendly;
};

static monster_disposition_updates read_monster_disposition_updates(
    const sol::table &requested, const std::string &api_name )
{
    monster_disposition_updates result;
    for( const auto &entry : requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " field names must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "anger" && key != "morale" &&
            key != "friendly" ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " received unknown field '" ).append( key ).append( "'" ) );
        }
        if( !entry.second.is<lua_Integer>() ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " field '" ).append( key ).append( "' must be an integer" ) );
        }
        const lua_Integer value = entry.second.as<lua_Integer>();
        if( value < std::numeric_limits<int>::min() ||
            value > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " field '" ).append(
                    key ).append( "' is outside native integer bounds" ) );
        }
        if( key == "anger" ) {
            result.anger = static_cast<int>( value );
        } else if( key == "morale" ) {
            result.morale = static_cast<int>( value );
        } else {
            result.friendly = static_cast<int>( value );
        }
    }
    if( !result.anger && !result.morale && !result.friendly ) {
        throw std::invalid_argument(
            api_name + " requires anger, morale, or friendly" );
    }
    return result;
}

static std::optional<int> adjusted_monster_disposition(
    const int current, const int delta )
{
    const std::int64_t adjusted =
        static_cast<std::int64_t>( current ) + delta;
    if( adjusted < std::numeric_limits<int>::min() ||
        adjusted > std::numeric_limits<int>::max() ) {
        return std::nullopt;
    }
    return static_cast<int>( adjusted );
}

sol::table change_monster_disposition(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested, const bool relative,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::string api_name = relative ?
                                 "services.monsters.modify_disposition" :
                                 "services.monsters.set_disposition";
    const monster_disposition_updates updates =
        read_monster_disposition_updates( requested, api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *entry = resolve_exact_monster(
                         handle, runtime_generation,
                         world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }

    std::optional<int> anger = updates.anger;
    std::optional<int> morale = updates.morale;
    std::optional<int> friendly = updates.friendly;
    if( relative ) {
        if( updates.anger ) {
            anger = adjusted_monster_disposition(
                        entry->anger, *updates.anger );
        }
        if( updates.morale ) {
            morale = adjusted_monster_disposition(
                         entry->morale, *updates.morale );
        }
        if( updates.friendly ) {
            friendly = adjusted_monster_disposition(
                           entry->friendly, *updates.friendly );
        }
        if( ( updates.anger && !anger ) ||
            ( updates.morale && !morale ) ||
            ( updates.friendly && !friendly ) ) {
            return make_game_error_result( state, {
                "numeric_overflow",
                api_name + " would overflow native monster state"
            } );
        }
    }

    sol::table before = monster_disposition_state(
                            state, *entry );
    if( anger ) {
        entry->anger = *anger;
    }
    if( morale ) {
        entry->morale = *morale;
    }
    if( friendly ) {
        entry->friendly = *friendly;
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = monster_disposition_state(
                         state, *entry );
    value["relative"] = relative;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table set_monster_friendly(
    sol::this_state lua, const game_handle &handle,
    const bool friendly,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *entry = resolve_exact_monster(
                         handle, runtime_generation,
                         world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int before = entry->friendly;
    entry->friendly = friendly ? -1 : 0;
    sol::table value = state.create_table();
    value["before"] = before != 0;
    value["after"] = entry->friendly != 0;
    value["changed"] = before != entry->friendly;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table configure_monster_summon(
    sol::this_state lua, const game_handle &handle,
    const script_time_duration &lifespan,
    const sol::optional<game_handle> &summoner_handle,
    const sol::optional<bool> &temporary_drop_items,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const time_duration native_lifespan = lifespan.to_native();
    if( native_lifespan <= 0_turns ||
        native_lifespan > 10000_days ) {
        throw std::invalid_argument(
            "services.monsters.set_summon lifespan must be within 1 turn..10000 days" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *entry = resolve_exact_monster(
                         handle, runtime_generation,
                         world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Creature *summoner = nullptr;
    if( summoner_handle ) {
        const native_handle_result<Creature> resolved_summoner =
            summoner_handle->resolve_creature(
                runtime_generation, world_generation );
        if( !resolved_summoner ) {
            return make_game_error_result(
                       state, *resolved_summoner.error );
        }
        if( resolved_summoner.value == entry ) {
            throw std::invalid_argument(
                "services.monsters.set_summon summoner cannot be the summoned monster" );
        }
        summoner = resolved_summoner.value;
    }
    entry->set_summon_time( native_lifespan );
    entry->set_summoner( summoner );
    const bool drop_items =
        temporary_drop_items.value_or( false );
    entry->no_extra_death_drops = !drop_items;
    entry->no_corpse_quiet = !drop_items;
    sol::table value = state.create_table();
    value["lifespan"] = lifespan;
    value["has_summoner"] = summoner != nullptr;
    value["temporary_drop_items"] = drop_items;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
