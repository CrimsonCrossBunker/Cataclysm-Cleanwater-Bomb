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
    write_radio_car_binding( *this, get_map(), out );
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
        read( "hauling", inventory_.hauling );
        read( "autohaul", inventory_.autohaul );
        read( "suppress_autohaul", inventory_.suppress_autohaul );
        read( "hauling_filter", inventory_.hauling_filter );
        if( data.has_array( "haul_sources" ) ) {
            inventory_.haul_list.clear();
            std::vector<item_source> sources;
            data.read( "haul_sources", sources, true );
            for( const item_source &source : sources ) {
                if( const item_location loc = resolve_item_source( *this, get_map(), source, 2 ) ) {
                    inventory_.haul_list.push_back( loc );
                }
            }
        }
        read( "traits", body_state_.my_traits );
        read( "mutations", body_state_.my_mutations );
        read( "cached_mutations", body_state_.cached_mutations );
        read( "bionics", *body_state_.my_bionics );
        body_state_.weapon_bionic_uid = read_bionic_weapon_binding( data, inventory_.weapon, *body_state_.my_bionics, false );
        if( data.has_object( "radio_car" ) ) {
            apply_radio_car_binding( *this, data.get_object( "radio_car" ) );
        }
        // Older turn projections omit martial preferences; keep their existing value.
        data.read( "martial_arts_data", progression_.martial_arts_data );
        if( !progression_.martial_arts_data->selected_style().is_valid() ) {
            data.throw_error_at( "martial_arts_data", "Unknown selected martial style" );
        }
        for( const matype_id &style : progression_.martial_arts_data->get_known_styles( false ) ) {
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
        body_state_.trait_flag_cache.clear();
        body_state_.next_bionic_uid = 0;
        data.read( "next_bionic_uid", body_state_.next_bionic_uid );
        ccb::domains::character::update_last_bionic_uid( *this );
        *mind_.morale = player_morale();
        identity_.kill_xp = data.get_int( "kill_xp", identity_.kill_xp );
        const JsonObject needs = data.get_object( "needs" );
        ccb::domains::character::load_needs_state( *this,  needs );
        for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( *this ) ) {
            mind_.morale->on_mutation_gain( mut );
        }
        for( const effect &eff : get_effects() ) {
            mind_.morale->on_effect_int_change( eff.get_id(), eff.get_intensity(), eff.get_bp() );
        }
        Creature::set_pain( data.get_int( "pain" ) );
        mind_.morale->on_stat_change( "perceived_pain", get_perceived_pain() );
        mind_.morale->on_stat_change( "radiation", metabolism_.radiation );
        // Cache reconstruction can change permanent bonuses. The owner-provided
        // points are authoritative and must be applied after those callbacks.
        mind_.morale->load( needs );
        progression_.magic->set_mana( data.get_int( "mana" ) );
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
    ccb::domains::character::store_player_state( *this,  backup );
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
        read( "str_max", body_state_.str_max );
        read( "dex_max", body_state_.dex_max );
        read( "int_max", body_state_.int_max );
        read( "per_max", body_state_.per_max );
        load_stat_bonuses_from_json( data, *this, "Missing player character state field" );
        read( "name", identity_.name );
        read( "play_name", identity_.play_name );
        read( "base_age", identity_.init_age );
        read( "base_height", identity_.init_height );
        read( "blood_type", body_state_.my_blood_type );
        read( "blood_rh_factor", body_state_.blood_rh_factor );
        read( "avg_nat_bpm", body_state_.avg_nat_bpm );
        read( "custom_profession", identity_.custom_profession );
        read( "healthy", metabolism_.lifestyle );
        read( "healthy_mod", metabolism_.daily_health );
        read( "health_tally", metabolism_.health_tally );
        read( "sensitive", metabolism_.sensitive );
        read( "sensitive_mod", metabolism_.sensitive_mod );
        read( "daily_sleep", metabolism_.daily_sleep );
        read( "continuous_sleep", metabolism_.continuous_sleep );
        read( "thirst", metabolism_.thirst );
        read( "hunger", metabolism_.hunger );
        read( "sleepiness", metabolism_.sleepiness );
        read( "cardio_acc", metabolism_.cardio_acc );
        read( "activity_history", metabolism_.activity_history );
        read( "sleep_deprivation", metabolism_.sleep_deprivation );
        read( "stored_calories", metabolism_.stored_calories );
        read( "radiation", metabolism_.radiation );
        read( "stamina", metabolism_.stamina );
        read( "vitamin_levels", metabolism_.vitamin_levels );
        read( "daily_vitamins", metabolism_.daily_vitamins );
        read( "pkill", metabolism_.pkill );
        read( "consumption_history", metabolism_.consumption_history );
        read( "stim", metabolism_.stim );
        read( "type_of_scent", body_state_.type_of_scent );
        read( "focus_pool", mind_.focus_pool );
        read( "kill_xp", identity_.kill_xp );
        // Personal history travels with an initially imported character. This
        // loader is not an in-session client authority update path.
        read( "kill_tracker", identity_.kill_statistics_ );
        read( "oxygen", metabolism_.oxygen );
        read( "traits", body_state_.my_traits );
        read( "mutations", body_state_.my_mutations );
        read( "cached_mutations", body_state_.cached_mutations );
        body_state_.trait_flag_cache.clear();
        read( "my_bionics", *body_state_.my_bionics );
        body_state_.next_bionic_uid = 0;
        data.read( "next_bionic_uid", body_state_.next_bionic_uid );
        ccb::domains::character::update_last_bionic_uid( *this );
        read( "move_mode", body_state_.move_mode );
        read( "known_monsters", progression_.known_monsters );
        read( "power_level", body_state_.power_level );
        read( "max_power_level_modifier", body_state_.max_power_level_modifier );
        read( "stomach", metabolism_.stomach );
        read( "guts", metabolism_.guts );
        read( "last_sleep_check", metabolism_.last_sleep_check );
        read( "slow_rad", metabolism_.slow_rad );
        read( "scent", body_state_.scent );
        read( "male", identity_.male );
        read( "free_dodges_left", body_state_.free_dodges_left );
        read( "cash", identity_.cash );
        read( "recoil", body_state_.recoil );
        read( "book_chapters", progression_.book_chapters );
        ccb::domains::character::load_grab_state( *this,  data );
        inventory_.items_identified.clear();
        // Old schema-1 projections predate per-player book discovery.
        if( data.has_member( "items_identified" ) ) {
            read( "items_identified", inventory_.items_identified );
        }
        read( "addictions", metabolism_.addictions );
        read( "death_eocs", identity_.death_eocs );
        read( "lua_character_state", identity_.lua_character_state );
        read( "lua_platform_death_mod", identity_.lua_platform_death_mod );
        read( "lua_platform_death_handler", identity_.lua_platform_death_handler );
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
        mind_.mental_metric_guilt_kills = metrics.get_int( "guilt_kills" );
        mind_.mental_metric_human_dissections = metrics.get_int( "human_dissections" );
        mind_.mental_metric_cannibalism = metrics.get_int( "cannibalism" );
        // These loaders have legacy merge behavior; start from empty owners.
        *progression_.magic = known_magic();
        read( "magic", progression_.magic );
        read( "martial_arts_data", progression_.martial_arts_data );
        read( "proficiencies", progression_._proficiencies );
        read( "learned_recipes", *progression_.learned_recipes );
        progression_._skills->clear();
        for( const JsonMember member : data.get_object( "skills" ) ) {
            const skill_id id( member.name() );
            if( !id.is_valid() ) {
                data.throw_error_at( "skills", "Unknown skill in player character state" );
            }
            member.read( ( *progression_._skills )[id] );
        }
        *mind_.morale = player_morale();
        for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( *this ) ) {
            mind_.morale->on_mutation_gain( mut );
        }
        for( const effect &eff : get_effects() ) {
            mind_.morale->on_effect_int_change( eff.get_id(), eff.get_intensity(), eff.get_bp() );
        }
        Creature::set_pain( data.get_int( "pain" ) );
        mind_.morale->on_stat_change( "perceived_pain", get_perceived_pain() );
        mind_.morale->on_stat_change( "radiation", metabolism_.radiation );
        mind_.morale->load( data );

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
        metabolism_.queued_effects.clear();
        if( data.has_array( "queued_effects" ) ) {
            for( JsonObject entry : data.get_array( "queued_effects" ) ) {
                delayed_effect value;
                entry.read( "effect", value.effect );
                value.due = time_point( entry.get_int( "due" ) );
                value.duration = time_duration::from_turns<int>( entry.get_int( "duration" ) );
                metabolism_.queued_effects.push_back( std::move( value ) );
            }
        }
        identity_.lua_turn_tasks.clear();
        if( data.has_array( "lua_turn_tasks" ) ) {
            for( JsonObject entry : data.get_array( "lua_turn_tasks" ) ) {
                lua_turn_task value;
                value.due = time_point( entry.get_int( "due" ) );
                entry.read( "mod", value.mod );
                entry.read( "handler", value.handler );
                entry.read( "data", value.data );
                identity_.lua_turn_tasks.push_back( std::move( value ) );
            }
        }
        outfit restored_outfit;
        read( "worn", restored_outfit );
        inventory restored_inventory;
        restored_inventory.json_load_items( data.get_array( "inv" ) );
        item restored_weapon;
        data.read( "weapon", restored_weapon );
        inventory_.worn = std::move( restored_outfit );
        *inventory_.inv = std::move( restored_inventory );
        inventory_.weapon = std::move( restored_weapon );
        body_state_.weapon_bionic_uid = read_bionic_weapon_binding( data, inventory_.weapon, *body_state_.my_bionics );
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
        original.allow_omitted_members();
        restore( original.get_object( "character" ) );
        throw;
    }
}
