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
#include "lua_platform_content.h"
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
#include "stomach.h"
#include "temp_crafting_inventory.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "vitamin.h"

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

void Character::store_player_state( JsonOut &out ) const
{
    out.start_object();
    out.member( "schema", 1 );
    out.member( "character" );
    out.start_object();
    store( out );
    out.member( "weapon_bionic_uid", weapon_bionic_uid );
    out.end_object();
    out.end_object();
}

void Character::store_turn_state( JsonOut &out ) const
{
    out.start_object();
    out.member( "schema", 1 );
    out.member( "kill_xp", kill_xp );
    store_grab_state( out );
    out.member( "hauling", hauling );
    out.member( "autohaul", autohaul );
    out.member( "suppress_autohaul", suppress_autohaul );
    out.member( "hauling_filter", hauling_filter );
    std::vector<item_source> haul_sources;
    for( const item_location &loc : haul_list ) {
        if( loc ) {
            haul_sources.push_back( capture_item_source( *this, loc ) );
        }
    }
    out.member( "haul_sources", haul_sources );
    out.member( "needs" );
    store_needs_state( out );
    out.member( "mana", magic->available_mana() );
    out.member( "str_max", str_max );
    out.member( "dex_max", dex_max );
    out.member( "int_max", int_max );
    out.member( "per_max", per_max );
    out.member( "str_bonus", get_str_bonus() );
    out.member( "dex_bonus", get_dex_bonus() );
    out.member( "int_bonus", get_int_bonus() );
    out.member( "per_bonus", get_per_bonus() );
    out.member( "stamina", stamina );
    out.member( "cardio_acc", cardio_acc );
    out.member( "activity_history", activity_history );
    out.member( "daily_sleep", daily_sleep );
    out.member( "continuous_sleep", continuous_sleep );
    out.member( "radiation", radiation );
    out.member( "focus_pool", focus_pool );
    out.member( "oxygen", oxygen );
    out.member( "scent", scent );
    out.member( "type_of_scent", type_of_scent );
    out.member( "recoil", recoil );
    out.member( "power_level", power_level );
    out.member( "max_power_level_modifier", max_power_level_modifier );
    out.member( "pain", get_pain() );
    out.member( "speed_base", speed_base );
    out.member( "speed_bonus", speed_bonus );
    out.member( "num_blocks", num_blocks );
    out.member( "num_dodges", num_dodges );
    out.member( "num_blocks_bonus", num_blocks_bonus );
    out.member( "num_dodges_bonus", num_dodges_bonus );
    out.member( "free_dodges_left", free_dodges_left );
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
    out.member( "traits", my_traits );
    out.member( "mutations", my_mutations );
    out.member( "cached_mutations", cached_mutations );
    out.member( "bionics", *my_bionics );
    out.member( "weapon_bionic_uid", weapon_bionic_uid );
    out.member( "radio_car" );
    write_radio_car_binding( *this, get_map(), out );
    out.member( "next_bionic_uid", next_bionic_uid );
    out.member( "martial_arts_data", martial_arts_data );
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

void Character::load_turn_state( const JsonObject &snapshot )
{
    if( snapshot.get_int( "schema" ) != 1 ) {
        snapshot.throw_error_at( "schema", "Unsupported character turn state" );
    }
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    // Back up only the projected body state. Carried items, activities and
    // identity are neither serialized nor replaced by an ordinary turn frame.
    std::ostringstream previous;
    JsonOut backup( previous );
    store_turn_state( backup );
    const auto restore = [&]( const JsonObject & data ) {
        data.allow_omitted_members();
        const auto read = [&]( const char *member, auto & value ) {
            if( !data.read( member, value, true ) ) {
                data.throw_error_at( member, "Missing character turn state field" );
            }
        };
        read( "str_max", str_max );
        read( "dex_max", dex_max );
        read( "int_max", int_max );
        read( "per_max", per_max );
        load_stat_bonuses_from_json( data, *this, "Missing character turn state field" );
        read( "stamina", stamina );
        read( "cardio_acc", cardio_acc );
        read( "activity_history", activity_history );
        read( "daily_sleep", daily_sleep );
        read( "continuous_sleep", continuous_sleep );
        read( "radiation", radiation );
        read( "focus_pool", focus_pool );
        read( "oxygen", oxygen );
        read( "scent", scent );
        read( "type_of_scent", type_of_scent );
        read( "recoil", recoil );
        read( "power_level", power_level );
        read( "max_power_level_modifier", max_power_level_modifier );
        read( "speed_base", speed_base );
        read( "speed_bonus", speed_bonus );
        read( "num_blocks", num_blocks );
        read( "num_dodges", num_dodges );
        read( "num_blocks_bonus", num_blocks_bonus );
        read( "num_dodges_bonus", num_dodges_bonus );
        read( "free_dodges_left", free_dodges_left );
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
            load_grab_state( data );
        }
        read( "hauling", hauling );
        read( "autohaul", autohaul );
        read( "suppress_autohaul", suppress_autohaul );
        read( "hauling_filter", hauling_filter );
        if( data.has_array( "haul_sources" ) ) {
            haul_list.clear();
            std::vector<item_source> sources;
            data.read( "haul_sources", sources, true );
            for( const item_source &source : sources ) {
                if( const item_location loc = resolve_item_source( *this, get_map(), source, 2 ) ) {
                    haul_list.push_back( loc );
                }
            }
        }
        read( "traits", my_traits );
        read( "mutations", my_mutations );
        read( "cached_mutations", cached_mutations );
        read( "bionics", *my_bionics );
        weapon_bionic_uid = read_bionic_weapon_binding( data, weapon, *my_bionics, false );
        if( data.has_object( "radio_car" ) ) {
            apply_radio_car_binding( *this, data.get_object( "radio_car" ) );
        }
        // Older turn projections omit martial preferences; keep their existing value.
        data.read( "martial_arts_data", martial_arts_data );
        if( !martial_arts_data->selected_style().is_valid() ) {
            data.throw_error_at( "martial_arts_data", "Unknown selected martial style" );
        }
        for( const matype_id &style : martial_arts_data->get_known_styles( false ) ) {
            if( !style.is_valid() ) {
                data.throw_error_at( "martial_arts_data", "Unknown learned martial style" );
            }
        }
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
        // Direct assignment avoids Character::set_pain/add_effect:
        // those can wake a character, cancel an activity, or run gameplay hooks.
        trait_flag_cache.clear();
        next_bionic_uid = 0;
        data.read( "next_bionic_uid", next_bionic_uid );
        update_last_bionic_uid();
        *morale = player_morale();
        kill_xp = data.get_int( "kill_xp", kill_xp );
        const JsonObject needs = data.get_object( "needs" );
        load_needs_state( needs );
        for( const trait_id &mut : get_functioning_mutations() ) {
            morale->on_mutation_gain( mut );
        }
        for( const effect &eff : get_effects() ) {
            morale->on_effect_int_change( eff.get_id(), eff.get_intensity(), eff.get_bp() );
        }
        Creature::set_pain( data.get_int( "pain" ) );
        morale->on_stat_change( "perceived_pain", get_perceived_pain() );
        morale->on_stat_change( "radiation", radiation );
        // Cache reconstruction can change permanent bonuses. The owner-provided
        // points are authoritative and must be applied after those callbacks.
        morale->load( needs );
        magic->set_mana( data.get_int( "mana" ) );
        recalculate_enchantment_cache( false );
        my_mutations_dirty.clear();
        old_mutation_cache->clear();
        old_mutation_cache->mutations = enchantment_cache->mutations;
        new_mutation_cache->clear();
        recalculate_size();
        calc_mutation_levels();
        update_bionic_power_capacity();
        flag_encumbrance();
        recalc_sight_limits();
    };
    try {
        restore( snapshot );
    } catch( const JsonError & ) {
        restore( json_loader::from_string( previous.str() ).get_object() );
        throw;
    }
}

void Character::load_player_state( const JsonObject &snapshot )
{
    if( snapshot.get_int( "schema" ) != 1 ) {
        snapshot.throw_error_at( "schema", "Unsupported player character state" );
    }
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    // Restore the old state if an incomplete/invalid packet fails after parsing
    // some fields. No gameplay callbacks run in either direction.
    std::ostringstream previous;
    JsonOut backup( previous );
    store_player_state( backup );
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
        const auto read = [&]( const char *member, auto & value ) {
            if( !data.read( member, value, true ) ) {
                data.throw_error_at( member, "Missing player character state field" );
            }
        };
        read( "str_max", str_max );
        read( "dex_max", dex_max );
        read( "int_max", int_max );
        read( "per_max", per_max );
        load_stat_bonuses_from_json( data, *this, "Missing player character state field" );
        read( "name", name );
        read( "play_name", play_name );
        read( "base_age", init_age );
        read( "base_height", init_height );
        read( "blood_type", my_blood_type );
        read( "blood_rh_factor", blood_rh_factor );
        read( "avg_nat_bpm", avg_nat_bpm );
        read( "custom_profession", custom_profession );
        read( "healthy", lifestyle );
        read( "healthy_mod", daily_health );
        read( "health_tally", health_tally );
        read( "sensitive", sensitive );
        read( "sensitive_mod", sensitive_mod );
        read( "daily_sleep", daily_sleep );
        read( "continuous_sleep", continuous_sleep );
        read( "thirst", thirst );
        read( "hunger", hunger );
        read( "sleepiness", sleepiness );
        read( "cardio_acc", cardio_acc );
        read( "activity_history", activity_history );
        read( "sleep_deprivation", sleep_deprivation );
        read( "stored_calories", stored_calories );
        read( "radiation", radiation );
        read( "stamina", stamina );
        read( "vitamin_levels", vitamin_levels );
        read( "daily_vitamins", daily_vitamins );
        read( "pkill", pkill );
        read( "consumption_history", consumption_history );
        read( "stim", stim );
        read( "type_of_scent", type_of_scent );
        read( "focus_pool", focus_pool );
        read( "kill_xp", kill_xp );
        // Personal history travels with an initially imported character. This
        // loader is not an in-session client authority update path.
        read( "kill_tracker", kill_statistics_ );
        read( "oxygen", oxygen );
        read( "traits", my_traits );
        read( "mutations", my_mutations );
        read( "cached_mutations", cached_mutations );
        trait_flag_cache.clear();
        read( "my_bionics", *my_bionics );
        next_bionic_uid = 0;
        data.read( "next_bionic_uid", next_bionic_uid );
        update_last_bionic_uid();
        read( "move_mode", move_mode );
        read( "known_monsters", known_monsters );
        read( "power_level", power_level );
        read( "max_power_level_modifier", max_power_level_modifier );
        read( "stomach", stomach );
        read( "guts", guts );
        read( "last_sleep_check", last_sleep_check );
        read( "slow_rad", slow_rad );
        read( "scent", scent );
        read( "male", male );
        read( "free_dodges_left", free_dodges_left );
        read( "cash", cash );
        read( "recoil", recoil );
        read( "book_chapters", book_chapters );
        load_grab_state( data );
        items_identified.clear();
        // Old schema-1 projections predate per-player book discovery.
        if( data.has_member( "items_identified" ) ) {
            read( "items_identified", items_identified );
        }
        read( "addictions", addictions );
        read( "death_eocs", death_eocs );
        read( "lua_character_state", lua_character_state );
        read( "lua_platform_death_mod", lua_platform_death_mod );
        read( "lua_platform_death_handler", lua_platform_death_handler );
        read( "effects", *effects );
        read( "damage_over_time_map", damage_over_time_map );
        read( "blocks_left", num_blocks );
        read( "dodges_left", num_dodges );
        read( "num_blocks_bonus", num_blocks_bonus );
        read( "num_dodges_bonus", num_dodges_bonus );
        read( "armor_bonus", armor_bonus );
        read( "speed", speed_base );
        read( "speed_bonus", speed_bonus );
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
        read( "body", body );
        if( body.empty() ) {
            data.throw_error_at( "body", "Player character state requires a body" );
        }
        const JsonObject metrics = data.get_object( "mental_metrics" );
        mental_metric_guilt_kills = metrics.get_int( "guilt_kills" );
        mental_metric_human_dissections = metrics.get_int( "human_dissections" );
        mental_metric_cannibalism = metrics.get_int( "cannibalism" );
        // These loaders have legacy merge behavior; start from empty owners.
        *magic = known_magic();
        read( "magic", magic );
        read( "martial_arts_data", martial_arts_data );
        read( "proficiencies", _proficiencies );
        read( "learned_recipes", *learned_recipes );
        _skills->clear();
        for( const JsonMember member : data.get_object( "skills" ) ) {
            const skill_id id( member.name() );
            if( !id.is_valid() ) {
                data.throw_error_at( "skills", "Unknown skill in player character state" );
            }
            member.read( ( *_skills )[id] );
        }
        *morale = player_morale();
        for( const trait_id &mut : get_functioning_mutations() ) {
            morale->on_mutation_gain( mut );
        }
        for( const effect &eff : get_effects() ) {
            morale->on_effect_int_change( eff.get_id(), eff.get_intensity(), eff.get_bp() );
        }
        Creature::set_pain( data.get_int( "pain" ) );
        morale->on_stat_change( "perceived_pain", get_perceived_pain() );
        morale->on_stat_change( "radiation", radiation );
        morale->load( data );

        global_variables::impl_t restored_values = values;
        read( "values", restored_values );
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
        queued_effects.clear();
        if( data.has_array( "queued_effects" ) ) {
            for( JsonObject entry : data.get_array( "queued_effects" ) ) {
                delayed_effect value;
                entry.read( "effect", value.effect );
                value.due = time_point( entry.get_int( "due" ) );
                value.duration = time_duration::from_turns<int>( entry.get_int( "duration" ) );
                queued_effects.push_back( std::move( value ) );
            }
        }
        lua_turn_tasks.clear();
        if( data.has_array( "lua_turn_tasks" ) ) {
            for( JsonObject entry : data.get_array( "lua_turn_tasks" ) ) {
                lua_turn_task value;
                value.due = time_point( entry.get_int( "due" ) );
                entry.read( "mod", value.mod );
                entry.read( "handler", value.handler );
                entry.read( "data", value.data );
                lua_turn_tasks.push_back( std::move( value ) );
            }
        }
        outfit restored_outfit;
        read( "worn", restored_outfit );
        inventory restored_inventory;
        restored_inventory.json_load_items( data.get_array( "inv" ) );
        item restored_weapon;
        data.read( "weapon", restored_weapon );
        worn = std::move( restored_outfit );
        *inv = std::move( restored_inventory );
        weapon = std::move( restored_weapon );
        weapon_bionic_uid = read_bionic_weapon_binding( data, weapon, *my_bionics );
        invalidate_pseudo_items();
        invalidate_leak_level_cache();
        invalidate_weight_carried_cache();
        invalidate_inventory_validity_cache();
        invalidate_crafting_inventory();
        recalculate_enchantment_cache( false );
        my_mutations_dirty.clear();
        old_mutation_cache->clear();
        old_mutation_cache->mutations = enchantment_cache->mutations;
        new_mutation_cache->clear();
        recalculate_size();
        calc_mutation_levels();
        update_bionic_power_capacity();
        flag_encumbrance();
        recalc_sight_limits();
    };
    try {
        restore( snapshot.get_object( "character" ) );
    } catch( const JsonError & ) {
        const JsonObject original = json_loader::from_string( previous.str() ).get_object();
        original.allow_omitted_members();
        restore( original.get_object( "character" ) );
        throw;
    }
}
