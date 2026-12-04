#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "activity_type.h"
#include "addiction.h"
#include "auto_pickup.h"
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "cata_variant.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "clone_ptr.h"
#include "clzones.h"
#include "coordinates.h"
#include "craft_command.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue_chatbin.h"
#include "effect.h"
#include "enums.h"
#include "faction.h"
#include "flag.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_source.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "kill_tracker.h"
#include "magic.h"
#include "map_memory.h"
#include "mission.h"
#include "morale.h"
#include "mp_actor_binding.h"
#include "mutation.h"
#include "options.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "pimpl.h"
#include "player_activity.h"
#include "player_identity.h"
#include "point.h"
#include "profession.h"
#include "proficiency.h"
#include "radio_car_control.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "rng.h"
#include "scenario.h"
#include "skill.h"
#include "sim/world/world_runtime.h"
#include "stomach.h"
#include "temp_crafting_inventory.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "vitamin.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"

// Current character state crosses a player boundary; savegame world links do not.
// Keep the native writer, but deliberately avoid the save loader's migrations,
// activity restoration, wear/mutation hooks and world-identity rebinding.
namespace
{
bionic_uid read_bionic_weapon_binding( const JsonObject &data, const item &weapon,
                                       const bionic_collection &bionics, bool includes_inventory = true )
{
    bionic_uid identity = 0;
    if( data.read( "weapon_bionic_uid", identity ) ) {
        if( identity == 0 ) {
            return 0;
        }
        for( const bionic &bio : bionics ) {
            if( bio.get_uid() == identity && bio.powered && bio.has_weapon() &&
                ( !includes_inventory || bio.get_weapon().typeId() == weapon.typeId() ) ) {
                return identity;
            }
        }
        data.throw_error_at( "weapon_bionic_uid", "Bionic weapon identity does not match" );
    }
    // Older snapshots used the same native migration as ordinary saved characters.
    if( weapon.has_flag( flag_NO_UNWIELD ) && !weapon.ethereal &&
        ( weapon.has_flag( flag_BIONIC_WEAPON ) || weapon.has_flag( flag_BIONIC_GUN ) ) ) {
        for( const bionic &bio : bionics ) {
            if( bio.powered && bio.has_weapon() && bio.get_weapon().typeId() == weapon.typeId() ) {
                return bio.get_uid();
            }
        }
    }
    return 0;
}
} // namespace

void ccb::domains::character::store_player_state( const Character &char_self,  JsonOut &out )
{
    out.start_object();
    out.member( "schema", 1 );
    out.member( "character" );
    out.start_object();
    char_self.store( out );
    out.member( "weapon_bionic_uid", char_self.body_state().weapon_bionic_uid );
    out.end_object();
    out.end_object();
}

void Character::store_turn_state( JsonOut &out ) const
{
    out.start_object();
    out.member( "schema", 1 );
    out.member( "kill_xp", identity_.kill_xp );
    ccb::domains::character::store_grab_state( *this,  out );
    out.member( "hauling", inventory_.hauling );
    out.member( "autohaul", inventory_.autohaul );
    out.member( "suppress_autohaul", inventory_.suppress_autohaul );
    out.member( "hauling_filter", inventory_.hauling_filter );
    std::vector<item_source> haul_sources;
    for( const item_location &loc : inventory_.haul_list ) {
        if( loc ) {
            haul_sources.push_back( capture_item_source( *this, loc ) );
        }
    }
    out.member( "haul_sources", haul_sources );
    out.member( "needs" );
    ccb::domains::character::store_needs_state( *this,  out );
    out.member( "mana", progression_.magic->available_mana() );
    out.member( "str_max", body_state_.str_max );
    out.member( "dex_max", body_state_.dex_max );
    out.member( "int_max", body_state_.int_max );
    out.member( "per_max", body_state_.per_max );
    out.member( "str_bonus", get_str_bonus() );
    out.member( "dex_bonus", get_dex_bonus() );
    out.member( "int_bonus", get_int_bonus() );
    out.member( "per_bonus", get_per_bonus() );
    out.member( "stamina", metabolism_.stamina );
    out.member( "cardio_acc", metabolism_.cardio_acc );
    out.member( "activity_history", metabolism_.activity_history );
    out.member( "daily_sleep", metabolism_.daily_sleep );
    out.member( "continuous_sleep", metabolism_.continuous_sleep );
    out.member( "radiation", metabolism_.radiation );
    out.member( "focus_pool", mind_.focus_pool );
    out.member( "oxygen", metabolism_.oxygen );
    out.member( "scent", body_state_.scent );
    out.member( "type_of_scent", body_state_.type_of_scent );
    out.member( "recoil", body_state_.recoil );
    out.member( "power_level", body_state_.power_level );
    out.member( "max_power_level_modifier", body_state_.max_power_level_modifier );
    out.member( "pain", get_pain() );
    out.member( "speed_base", speed_base );
    out.member( "speed_bonus", speed_bonus );
    out.member( "num_blocks", num_blocks );
    out.member( "num_dodges", num_dodges );
    out.member( "num_blocks_bonus", num_blocks_bonus );
    out.member( "num_dodges_bonus", num_dodges_bonus );
    out.member( "free_dodges_left", body_state_.free_dodges_left );
    out.member( "armor_bonus", armor_bonus );
    out.member( "dodge_bonus", dodge_bonus );
    out.member( "block_bonus", block_bonus );
    out.member( "hit_bonus", hit_bonus );
    out.member( "bash_bonus", bash_bonus );
    out.member( "cut_bonus", cut_bonus );
    out.member( "bash_mult", bash_mult );
    out.member( "cut_mult", cut_mult );
    out.member( "melee_quiet", melee_quiet );
    out.member( "throw_resist", throw_resist );
    out.member( "archery_aim_counter", archery_aim_counter );
    out.member( "underwater", underwater );
    out.member( "traits", body_state_.my_traits );
    out.member( "mutations", body_state_.my_mutations );
    out.member( "cached_mutations", body_state_.cached_mutations );
    out.member( "bionics", *body_state_.my_bionics );
    out.member( "weapon_bionic_uid", body_state_.weapon_bionic_uid );
    out.member( "radio_car" );
    if( world() != nullptr && world()->active_map_context() != nullptr ) {
        write_radio_car_binding( *this, world()->current_map(), out );
    } else {
        out.start_object();
        out.member( "car", 0 );
        out.end_object();
    }
    out.member( "next_bionic_uid", body_state_.next_bionic_uid );
    out.member( "martial_arts_data", progression_.martial_arts_data );
    out.member( "effects", *effects );
    out.member( "damage_over_time", damage_over_time_map );
    out.member( "body", body );
    out.end_object();
}

static void load_stat_bonuses_from_json( const JsonObject &data, Character &target,
        const char *missing_msg )
{
    const auto read_required = [&]( const char *member ) {
        int value = 0;
        if( !data.read( member, value, true ) ) {
            data.throw_error_at( member, missing_msg );
        }
        return value;
    };
    target.set_str_bonus( read_required( "str_bonus" ) );
    target.set_dex_bonus( read_required( "dex_bonus" ) );
    target.set_int_bonus( read_required( "int_bonus" ) );
    target.set_per_bonus( read_required( "per_bonus" ) );
}

namespace
{

template<typename T>
void read_required_turn_field( const JsonObject &data, const char *member, T &value )
{
    if( !data.read( member, value, true ) ) {
        data.throw_error_at( member, "Missing character turn state field" );
    }
}

void load_turn_hauling_traits_and_styles( Character &ch, const JsonObject &data )
{
    auto &inventory = ch.inventory_state();
    auto &body_state = ch.body_state();
    auto &progression = ch.progression();

    read_required_turn_field( data, "hauling", inventory.hauling );
    read_required_turn_field( data, "autohaul", inventory.autohaul );
    read_required_turn_field( data, "suppress_autohaul", inventory.suppress_autohaul );
    read_required_turn_field( data, "hauling_filter", inventory.hauling_filter );
    if( data.has_array( "haul_sources" ) ) {
        inventory.haul_list.clear();
        std::vector<item_source> sources;
        data.read( "haul_sources", sources, true );
        ccb::sim::WorldRuntime *const world = ch.world() != nullptr ? ch.world() : data.world();
        if( world != nullptr && world->active_map_context() != nullptr ) {
            map &here = world->current_map();
            for( const item_source &source : sources ) {
                if( const item_location loc = resolve_item_source( ch, here, source, 2 ) ) {
                    inventory.haul_list.push_back( loc );
                }
            }
        }
    }
    read_required_turn_field( data, "traits", body_state.my_traits );
    read_required_turn_field( data, "mutations", body_state.my_mutations );
    read_required_turn_field( data, "cached_mutations", body_state.cached_mutations );
    read_required_turn_field( data, "bionics", *body_state.my_bionics );
    body_state.weapon_bionic_uid = read_bionic_weapon_binding( data, inventory.weapon,
                                   *body_state.my_bionics, false );
    if( data.has_object( "radio_car" ) ) {
        apply_radio_car_binding( ch, data.get_object( "radio_car" ) );
    }
    // Older turn projections omit martial preferences; keep their existing value.
    data.read( "martial_arts_data", progression.martial_arts_data );
    if( !progression.martial_arts_data->selected_style().is_valid() ) {
        data.throw_error_at( "martial_arts_data", "Unknown selected martial style" );
    }
    for( const matype_id &style : progression.martial_arts_data->get_known_styles( false ) ) {
        if( !style.is_valid() ) {
            data.throw_error_at( "martial_arts_data", "Unknown learned martial style" );
        }
    }
}

void finalize_loaded_turn_state( Character &ch, const JsonObject &data )
{
    auto &body_state = ch.body_state();
    auto &mind = ch.mind();
    auto &identity = ch.identity();
    auto &metabolism = ch.metabolism();
    auto &progression = ch.progression();

    // Direct assignment avoids Character::set_pain/add_effect:
    // those can wake a character, cancel an activity, or run gameplay hooks.
    body_state.trait_flag_cache.clear();
    body_state.next_bionic_uid = 0;
    data.read( "next_bionic_uid", body_state.next_bionic_uid );
    ccb::domains::character::update_last_bionic_uid( ch );
    *mind.morale = player_morale();
    identity.kill_xp = data.get_int( "kill_xp", identity.kill_xp );
    const JsonObject needs = data.get_object( "needs" );
    ccb::domains::character::load_needs_state( ch, needs );
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( ch ) ) {
        mind.morale->on_mutation_gain( mut );
    }
    for( const effect &eff : ch.get_effects() ) {
        mind.morale->on_effect_int_change( eff.get_id(), eff.get_intensity(), eff.get_bp() );
    }
    ch.Creature::set_pain( data.get_int( "pain" ) );
    mind.morale->on_stat_change( "perceived_pain", ch.get_perceived_pain() );
    mind.morale->on_stat_change( "radiation", metabolism.radiation );
    // Cache reconstruction can change permanent bonuses. The owner-provided
    // points are authoritative and must be applied after those callbacks.
    mind.morale->load( needs );
    progression.magic->set_mana( data.get_int( "mana" ) );
    ch.recalculate_enchantment_cache( false );
    body_state.my_mutations_dirty.clear();
    body_state.old_mutation_cache->clear();
    body_state.old_mutation_cache->mutations = ch.enchantment_cache->mutations;
    body_state.new_mutation_cache->clear();
    ccb::domains::character::recalculate_size( ch );
    ccb::domains::character::calc_mutation_levels( ch );
    ccb::domains::character::update_bionic_power_capacity( ch );
    ccb::domains::character::flag_encumbrance( ch );
    ccb::domains::character::recalc_sight_limits( ch );
}

} // namespace

void Character::load_turn_state( const JsonObject &snapshot )
{
    if( world() != nullptr && snapshot.world() == nullptr ) {
        snapshot.bind_world( world() );
    } else if( world() == nullptr && snapshot.world() != nullptr ) {
        bind_world( snapshot.world() );
    }
    if( snapshot.get_int( "schema" ) != 1 ) {
        snapshot.throw_error_at( "schema", "Unsupported character turn state" );
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( world() ) );
    // Back up only the projected body state. Carried items, activities and
    // identity are neither serialized nor replaced by an ordinary turn frame.
    std::ostringstream previous;
    JsonOut backup( previous );
    store_turn_state( backup );
    const auto restore = [&]( const JsonObject & data ) {
        data.allow_omitted_members();
        const auto read = [&]( const char *member, auto & value ) {
            read_required_turn_field( data, member, value );
        };
        read( "str_max", body_state_.str_max );
        read( "dex_max", body_state_.dex_max );
        read( "int_max", body_state_.int_max );
        read( "per_max", body_state_.per_max );
        load_stat_bonuses_from_json( data, *this, "Missing character turn state field" );
        read( "stamina", metabolism_.stamina );
        read( "cardio_acc", metabolism_.cardio_acc );
        read( "activity_history", metabolism_.activity_history );
        read( "daily_sleep", metabolism_.daily_sleep );
        read( "continuous_sleep", metabolism_.continuous_sleep );
        read( "radiation", metabolism_.radiation );
        read( "focus_pool", mind_.focus_pool );
        read( "oxygen", metabolism_.oxygen );
        read( "scent", body_state_.scent );
        read( "type_of_scent", body_state_.type_of_scent );
        read( "recoil", body_state_.recoil );
        read( "power_level", body_state_.power_level );
        read( "max_power_level_modifier", body_state_.max_power_level_modifier );
        read( "speed_base", speed_base );
        read( "speed_bonus", speed_bonus );
        read( "num_blocks", num_blocks );
        read( "num_dodges", num_dodges );
        read( "num_blocks_bonus", num_blocks_bonus );
        read( "num_dodges_bonus", num_dodges_bonus );
        read( "free_dodges_left", body_state_.free_dodges_left );
        read( "armor_bonus", armor_bonus );
        read( "dodge_bonus", dodge_bonus );
        read( "block_bonus", block_bonus );
        read( "hit_bonus", hit_bonus );
        read( "bash_bonus", bash_bonus );
        read( "cut_bonus", cut_bonus );
        read( "bash_mult", bash_mult );
        read( "cut_mult", cut_mult );
        read( "melee_quiet", melee_quiet );
        read( "throw_resist", throw_resist );
        read( "archery_aim_counter", archery_aim_counter );
        read( "underwater", underwater );
        if( data.has_member( "grab_type" ) ) {
            ccb::domains::character::load_grab_state( *this,  data );
        }
        load_turn_hauling_traits_and_styles( *this, data );
        read( "effects", *effects );
        read( "damage_over_time", damage_over_time_map );
        read( "body", body );
        if( body.empty() ) {
            data.throw_error_at( "body", "Character turn state requires a body" );
        }
        for( const auto &part : body ) {
            if( !part.first.is_valid() ) {
                data.throw_error_at( "body", "Unknown body part in character turn state" );
            }
        }
        finalize_loaded_turn_state( *this, data );
    };
    try {
        restore( snapshot );
    } catch( const JsonError & ) {
        const JsonValue original = json_loader::from_string( previous.str() );
        original.bind_world( world() );
        restore( original.get_object() );
        throw;
    }
}

namespace
{

template<typename T>
void read_required_player_field( const JsonObject &data, const char *member, T &value )
{
    if( !data.read( member, value, true ) ) {
        data.throw_error_at( member, "Missing player character state field" );
    }
}

void load_player_core_fields( Character &ch, const JsonObject &data )
{
    auto &body_state = ch.body_state();
    auto &identity = ch.identity();
    auto &metabolism = ch.metabolism();
    auto &mind = ch.mind();
    auto &progression = ch.progression();
    auto &inventory = ch.inventory_state();

    read_required_player_field( data, "str_max", body_state.str_max );
    read_required_player_field( data, "dex_max", body_state.dex_max );
    read_required_player_field( data, "int_max", body_state.int_max );
    read_required_player_field( data, "per_max", body_state.per_max );
    load_stat_bonuses_from_json( data, ch, "Missing player character state field" );
    read_required_player_field( data, "name", identity.name );
    read_required_player_field( data, "play_name", identity.play_name );
    read_required_player_field( data, "base_age", identity.init_age );
    read_required_player_field( data, "base_height", identity.init_height );
    read_required_player_field( data, "blood_type", body_state.my_blood_type );
    read_required_player_field( data, "blood_rh_factor", body_state.blood_rh_factor );
    read_required_player_field( data, "avg_nat_bpm", body_state.avg_nat_bpm );
    read_required_player_field( data, "custom_profession", identity.custom_profession );
    read_required_player_field( data, "healthy", metabolism.lifestyle );
    read_required_player_field( data, "healthy_mod", metabolism.daily_health );
    read_required_player_field( data, "health_tally", metabolism.health_tally );
    read_required_player_field( data, "sensitive", metabolism.sensitive );
    read_required_player_field( data, "sensitive_mod", metabolism.sensitive_mod );
    read_required_player_field( data, "daily_sleep", metabolism.daily_sleep );
    read_required_player_field( data, "continuous_sleep", metabolism.continuous_sleep );
    read_required_player_field( data, "thirst", metabolism.thirst );
    read_required_player_field( data, "hunger", metabolism.hunger );
    read_required_player_field( data, "sleepiness", metabolism.sleepiness );
    read_required_player_field( data, "cardio_acc", metabolism.cardio_acc );
    read_required_player_field( data, "activity_history", metabolism.activity_history );
    read_required_player_field( data, "sleep_deprivation", metabolism.sleep_deprivation );
    read_required_player_field( data, "stored_calories", metabolism.stored_calories );
    read_required_player_field( data, "radiation", metabolism.radiation );
    read_required_player_field( data, "stamina", metabolism.stamina );
    read_required_player_field( data, "vitamin_levels", metabolism.vitamin_levels );
    read_required_player_field( data, "daily_vitamins", metabolism.daily_vitamins );
    read_required_player_field( data, "pkill", metabolism.pkill );
    read_required_player_field( data, "consumption_history", metabolism.consumption_history );
    read_required_player_field( data, "stim", metabolism.stim );
    read_required_player_field( data, "type_of_scent", body_state.type_of_scent );
    read_required_player_field( data, "focus_pool", mind.focus_pool );
    read_required_player_field( data, "kill_xp", identity.kill_xp );
    // Personal history travels with an initially imported character. This
    // loader is not an in-session client authority update path.
    read_required_player_field( data, "kill_tracker", identity.kill_statistics_ );
    read_required_player_field( data, "oxygen", metabolism.oxygen );
    read_required_player_field( data, "traits", body_state.my_traits );
    read_required_player_field( data, "mutations", body_state.my_mutations );
    read_required_player_field( data, "cached_mutations", body_state.cached_mutations );
    body_state.trait_flag_cache.clear();
    read_required_player_field( data, "my_bionics", *body_state.my_bionics );
    body_state.next_bionic_uid = 0;
    data.read( "next_bionic_uid", body_state.next_bionic_uid );
    ccb::domains::character::update_last_bionic_uid( ch );
    read_required_player_field( data, "move_mode", body_state.move_mode );
    read_required_player_field( data, "known_monsters", progression.known_monsters );
    read_required_player_field( data, "power_level", body_state.power_level );
    read_required_player_field( data, "max_power_level_modifier", body_state.max_power_level_modifier );
    read_required_player_field( data, "stomach", metabolism.stomach );
    read_required_player_field( data, "guts", metabolism.guts );
    read_required_player_field( data, "last_sleep_check", metabolism.last_sleep_check );
    read_required_player_field( data, "slow_rad", metabolism.slow_rad );
    read_required_player_field( data, "scent", body_state.scent );
    read_required_player_field( data, "male", identity.male );
    read_required_player_field( data, "free_dodges_left", body_state.free_dodges_left );
    read_required_player_field( data, "cash", identity.cash );
    read_required_player_field( data, "recoil", body_state.recoil );
    read_required_player_field( data, "book_chapters", progression.book_chapters );
    ccb::domains::character::load_grab_state( ch, data );
    inventory.items_identified.clear();
    // Old schema-1 projections predate per-player book discovery.
    if( data.has_member( "items_identified" ) ) {
        read_required_player_field( data, "items_identified", inventory.items_identified );
    }
    read_required_player_field( data, "addictions", metabolism.addictions );
    read_required_player_field( data, "death_eocs", identity.death_eocs );
    read_required_player_field( data, "lua_character_state", identity.lua_character_state );
    read_required_player_field( data, "lua_platform_death_mod", identity.lua_platform_death_mod );
    read_required_player_field( data, "lua_platform_death_handler",
                                identity.lua_platform_death_handler );
}

void load_player_progression_and_morale( Character &ch, const JsonObject &data )
{
    auto &mind = ch.mind();
    auto &progression = ch.progression();
    const JsonObject metrics = data.get_object( "mental_metrics" );
    mind.mental_metric_guilt_kills = metrics.get_int( "guilt_kills" );
    mind.mental_metric_human_dissections = metrics.get_int( "human_dissections" );
    mind.mental_metric_cannibalism = metrics.get_int( "cannibalism" );
    // These loaders have legacy merge behavior; start from empty owners.
    *progression.magic = known_magic();
    read_required_player_field( data, "magic", progression.magic );
    read_required_player_field( data, "martial_arts_data", progression.martial_arts_data );
    read_required_player_field( data, "proficiencies", progression._proficiencies );
    read_required_player_field( data, "learned_recipes", *progression.learned_recipes );
    progression._skills->clear();
    for( const JsonMember member : data.get_object( "skills" ) ) {
        const skill_id id( member.name() );
        if( !id.is_valid() ) {
            data.throw_error_at( "skills", "Unknown skill in player character state" );
        }
        member.read( ( *progression._skills )[id] );
    }
    *mind.morale = player_morale();
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( ch ) ) {
        mind.morale->on_mutation_gain( mut );
    }
    for( const effect &eff : ch.get_effects() ) {
        mind.morale->on_effect_int_change( eff.get_id(), eff.get_intensity(), eff.get_bp() );
    }
    ch.Creature::set_pain( data.get_int( "pain" ) );
    mind.morale->on_stat_change( "perceived_pain", ch.get_perceived_pain() );
    mind.morale->on_stat_change( "radiation", ch.metabolism().radiation );
    mind.morale->load( data );
}

void load_player_queues_and_inventory( Character &ch, const JsonObject &data )
{
    auto &metabolism = ch.metabolism();
    auto &identity = ch.identity();
    auto &inventory = ch.inventory_state();
    auto &body_state = ch.body_state();

    metabolism.queued_effects.clear();
    if( data.has_array( "queued_effects" ) ) {
        for( JsonObject entry : data.get_array( "queued_effects" ) ) {
            delayed_effect value;
            entry.read( "effect", value.effect );
            value.due = time_point( entry.get_int( "due" ) );
            value.duration = time_duration::from_turns<int>( entry.get_int( "duration" ) );
            metabolism.queued_effects.push_back( std::move( value ) );
        }
    }
    identity.lua_turn_tasks.clear();
    if( data.has_array( "lua_turn_tasks" ) ) {
        for( JsonObject entry : data.get_array( "lua_turn_tasks" ) ) {
            lua_turn_task value;
            value.due = time_point( entry.get_int( "due" ) );
            entry.read( "mod", value.mod );
            entry.read( "handler", value.handler );
            entry.read( "data", value.data );
            identity.lua_turn_tasks.push_back( std::move( value ) );
        }
    }
    outfit restored_outfit;
    read_required_player_field( data, "worn", restored_outfit );
    ::inventory restored_inventory;
    restored_inventory.json_load_items( data.get_array( "inv" ) );
    item restored_weapon;
    data.read( "weapon", restored_weapon );
    inventory.worn = std::move( restored_outfit );
    *inventory.inv = std::move( restored_inventory );
    inventory.weapon = std::move( restored_weapon );
    body_state.weapon_bionic_uid = read_bionic_weapon_binding(
                                       data, inventory.weapon, *body_state.my_bionics );
}

} // namespace

void Character::load_player_state( const JsonObject &snapshot )
{
    if( world() != nullptr && snapshot.world() == nullptr ) {
        snapshot.bind_world( world() );
    } else if( world() == nullptr && snapshot.world() != nullptr ) {
        bind_world( snapshot.world() );
    }
    if( snapshot.get_int( "schema" ) != 1 ) {
        snapshot.throw_error_at( "schema", "Unsupported player character state" );
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( world() ) );
    // Restore the old state if an incomplete/invalid packet fails after parsing
    // some fields. No gameplay callbacks run in either direction.
    std::ostringstream previous;
    JsonOut backup( previous );
    ccb::domains::character::store_player_state( *this, backup );
    const auto restore = [&]( const JsonObject & data ) {
        data.allow_omitted_members();
        for( const char *member : {
                 "skills", "mental_metrics"
             } ) {
            if( !data.has_object( member ) ) {
                data.throw_error_at( member, "Player character state requires an object" );
            }
        }
        for( const char *member : {
                 "inv"
             } ) {
            if( !data.has_array( member ) ) {
                data.throw_error_at( member, "Player character state requires an array" );
            }
        }
        load_player_core_fields( *this, data );
        read_required_player_field( data, "effects", *effects );
        read_required_player_field( data, "damage_over_time_map", damage_over_time_map );
        read_required_player_field( data, "blocks_left", num_blocks );
        read_required_player_field( data, "dodges_left", num_dodges );
        read_required_player_field( data, "num_blocks_bonus", num_blocks_bonus );
        read_required_player_field( data, "num_dodges_bonus", num_dodges_bonus );
        read_required_player_field( data, "armor_bonus", armor_bonus );
        read_required_player_field( data, "speed", speed_base );
        read_required_player_field( data, "speed_bonus", speed_bonus );
        read_required_player_field( data, "dodge_bonus", dodge_bonus );
        read_required_player_field( data, "block_bonus", block_bonus );
        read_required_player_field( data, "hit_bonus", hit_bonus );
        read_required_player_field( data, "bash_bonus", bash_bonus );
        read_required_player_field( data, "cut_bonus", cut_bonus );
        read_required_player_field( data, "bash_mult", bash_mult );
        read_required_player_field( data, "cut_mult", cut_mult );
        read_required_player_field( data, "melee_quiet", melee_quiet );
        read_required_player_field( data, "throw_resist", throw_resist );
        read_required_player_field( data, "archery_aim_counter", archery_aim_counter );
        read_required_player_field( data, "body", body );
        if( body.empty() ) {
            data.throw_error_at( "body", "Player character state requires a body" );
        }
        load_player_progression_and_morale( *this, data );

        global_variables::impl_t restored_values = values;
        read_required_player_field( data, "values", restored_values );
        // Session ownership belongs to the destination, never to a snapshot.
        for( const std::string key : {
                 "mp_proxy", "mp_player_id"
             } ) {
            restored_values.erase( key );
            const auto owned = values.find( key );
            if( owned != values.end() ) {
                restored_values.insert( *owned );
            }
        }
        values = std::move( restored_values );
        load_player_queues_and_inventory( *this, data );

        ccb::domains::character::invalidate_pseudo_items( *this );
        ccb::domains::character::invalidate_leak_level_cache( *this );
        invalidate_weight_carried_cache();
        invalidate_inventory_validity_cache();
        invalidate_crafting_inventory();
        recalculate_enchantment_cache( false );
        body_state_.my_mutations_dirty.clear();
        body_state_.old_mutation_cache->clear();
        body_state_.old_mutation_cache->mutations = enchantment_cache->mutations;
        body_state_.new_mutation_cache->clear();
        ccb::domains::character::recalculate_size( *this );
        ccb::domains::character::calc_mutation_levels( *this );
        ccb::domains::character::update_bionic_power_capacity( *this );
        ccb::domains::character::flag_encumbrance( *this );
        ccb::domains::character::recalc_sight_limits( *this );
    };
    try {
        restore( snapshot.get_object( "character" ) );
    } catch( const JsonError & ) {
        const JsonObject original = json_loader::from_string( previous.str() ).get_object();
        original.bind_world( world() );
        original.allow_omitted_members();
        restore( original.get_object( "character" ) );
        throw;
    }
}
