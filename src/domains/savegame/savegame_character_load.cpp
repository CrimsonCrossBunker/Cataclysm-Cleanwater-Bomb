#include "domains/savegame/savegame_internal.h"
#include "domains/savegame/character_component_codec.h"
#include "domains/savegame/savegame.h"

#include <algorithm>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_type.h"
#include "domains/character/addiction.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/character/effect.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_source.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/map_memory.h"
#include "domains/missions/mission.h"
#include "domains/character/morale.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/character/player_identity.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/vehicles/radio_car_control.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/scenario.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/vitamin.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"

struct mutation_branch;

static const activity_id ACT_FETCH_REQUIRED( "ACT_FETCH_REQUIRED" );
static const efftype_id effect_riding( "riding" );

static const itype_id fuel_type_battery( "battery" );
static const itype_id fuel_type_chem_ethanol( "chem_ethanol" );
static const itype_id fuel_type_gasoline( "gasoline" );
static const itype_id fuel_type_motor_oil( "motor_oil" );
static const itype_id itype_internal_battery_compartment( "internal_battery_compartment" );
static const itype_id itype_internal_ethanol_tank( "internal_ethanol_tank" );
static const itype_id itype_internal_gasoline_tank( "internal_gasoline_tank" );
static const itype_id itype_internal_oil_tank( "internal_oil_tank" );
static const itype_id itype_medium_battery_cell( "medium_battery_cell" );
static const matype_id style_none( "style_none" );
static const skill_id skill_chemistry( "chemistry" );
static const skill_id skill_riding( "riding" );
static const skill_id skill_swimming( "swimming" );

namespace
{

void load_character_core_stats( Character &who, const JsonObject &data )
{
    auto &identity = who.identity();
    auto &body = who.body_state();
    auto &metabolism = who.metabolism();
    auto &mind = who.mind();
    auto &progression = who.progression();

    // Core scalar identity/body/metabolism components via versioned declarative codec
    int component_schema_ver = savegame_loading_version;
    if( data.has_member( "ccb_component_schema_version" ) ) {
        int explicit_ver = 0;
        data.read( "ccb_component_schema_version", explicit_ver );
        if( savegame_loading_version > 31 ) {
            component_schema_ver = explicit_ver;
        } else {
            component_schema_ver = std::min( savegame_loading_version, explicit_ver );
        }
    }
    const ccb::protocol::schema_version_t codec_ver =
        component_schema_ver > 0
        ? static_cast<ccb::protocol::schema_version_t>( component_schema_ver )
        : ccb::protocol::schema_version_t{ 0 };
    ccb::domains::savegame::read_schema_fields_json(
        ccb::domains::savegame::character_body_scalar_schema(), data, body, codec_ver );
    if( !data.read( "blood_type", body.my_blood_type ) || !data.has_member( "blood_rh_factor" ) ) {
        ccb::domains::character::randomize_blood( who );
    }

    int loaded_str_bonus = 0;
    int loaded_dex_bonus = 0;
    int loaded_per_bonus = 0;
    int loaded_int_bonus = 0;
    data.read( "str_bonus", loaded_str_bonus );
    data.read( "dex_bonus", loaded_dex_bonus );
    data.read( "per_bonus", loaded_per_bonus );
    data.read( "int_bonus", loaded_int_bonus );
    who.set_str_bonus( loaded_str_bonus );
    who.set_dex_bonus( loaded_dex_bonus );
    who.set_per_bonus( loaded_per_bonus );
    who.set_int_bonus( loaded_int_bonus );
    data.read( "omt_path", mind.omt_path );

    ccb::domains::savegame::read_schema_fields_json(
        ccb::domains::savegame::character_identity_scalar_schema(), data, identity, codec_ver );
    data.read( "play_name", identity.play_name );

    // sleep
    data.read( "daily_sleep", metabolism.daily_sleep );
    data.read( "continuous_sleep", metabolism.continuous_sleep );

    // needs (including declarative stored_calories <= 31 kcal -> cal migration)
    data.read( "activity_history", metabolism.activity_history );
    ccb::domains::savegame::read_schema_fields_json(
        ccb::domains::savegame::character_metabolism_scalar_schema(), data, metabolism, codec_ver );
    data.read( "type_of_scent", body.type_of_scent );
    data.read( "focus_pool", mind.focus_pool );

    if( data.has_array( "ma_styles" ) ) {
        std::vector<matype_id> temp_styles;
        data.read( "ma_styles", temp_styles );
        bool temp_keep_hands_free = false;
        data.read( "keep_hands_free", temp_keep_hands_free );
        matype_id temp_selected_style;
        data.read( "style_selected", temp_selected_style );
        if( !temp_selected_style.is_valid() ) {
            temp_selected_style = style_none;
        }
        *progression.martial_arts_data = character_martial_arts( temp_styles, temp_selected_style,
            temp_keep_hands_free );
    } else {
        data.read( "martial_arts_data", progression.martial_arts_data );
    }

    JsonObject vits = data.get_object( "vitamin_levels" );
    vits.allow_omitted_members();
    for( const vitamin &v : vitamin::all() ) {
        if( vits.has_member( v.id.str() ) ) {
            int lvl = vits.get_int( v.id.str() );
            metabolism.vitamin_levels[v.id] = clamp( lvl, v.min(), v.max() );
        }
    }
    JsonObject vits_daily = data.get_object( "daily_vitamins" );
    vits_daily.allow_omitted_members();
    for( const vitamin &v : vitamin::all() ) {
        if( vits_daily.has_member( v.id.str() ) ) {
            JsonArray vals = vits_daily.get_array( v.id.str() );
            int speculative = vals.next_int();
            int lvl = vals.next_int();
            metabolism.daily_vitamins[v.id] = { speculative, lvl };
        }
    }
    data.read( "consumption_history", metabolism.consumption_history );
}

void load_character_health_and_progression( Character &who, const JsonObject &data )
{
    auto &body = who.body_state();
    auto &mind = who.mind();
    auto &progression = who.progression();

    data.read( "destination_activity", mind.destination_activity );
    data.read( "stashed_outbounds_activity", mind.stashed_outbounds_activity );
    data.read( "stashed_outbounds_backlog", mind.stashed_outbounds_backlog );
    // npc activity on vehicles.
    data.read( "activity_vehicle_part_index", mind.activity_vehicle_part_index );

    data.read( "proficiencies", progression._proficiencies );
    data.read( "learned_recipes", *progression.learned_recipes );
    progression._proficiencies->migrate_proficiencies();
    // If the proficiency XP required has changed such that a proficiency is now known
    for( const proficiency_id &prof : progression._proficiencies->learning_profs() ) {
        if( progression._proficiencies->pct_practiced_time( prof ) >= prof->time_to_learn() ) {
            progression._proficiencies->learn( prof );
        }
    }

    if( data.has_member( "mental_metrics" ) ) {
        JsonObject mental_metrics = data.get_object( "mental_metrics" );
        mental_metrics.allow_omitted_members();
        ccb::domains::savegame::read_schema_fields_json(
            ccb::domains::savegame::character_mental_metrics_schema(),
            mental_metrics,
            mind,
            ccb::domains::savegame::CHARACTER_COMPONENT_SCHEMA_VERSION,
            false );
    }

    data.read( "moncams", body.moncams );
    data.read( "magic", progression.magic );
    progression.magic->migrate_spells();
}

void migrate_character_mutation_map(
    Character &who, std::unordered_map<trait_id, Character::trait_data> &muts, bool call_on_gain )
{
    std::map<trait_id, Character::trait_data> muts_to_add;
    for( auto it = muts.begin(); it != muts.end(); ) {
        const trait_id &mid = it->first;
        if( mid.is_valid() ) {
            ++it;
            continue;
        }
        const trait_replacement &rules = mutation_branch::trait_migration( mid );
        if( rules.prof ) {
            who.add_proficiency( *rules.prof );
        } else if( rules.trait ) {
            const trait_id &added = rules.trait->trait;
            const std::string &added_var = rules.trait->variant;
            auto add_it = muts_to_add.emplace( added, it->second ).first;
            add_it->second.variant = added->variant( added_var );
        } else if( rules.error ) {
            debugmsg( "character %s has invalid mutation %s, it will be ignored", who.get_name(), mid.str() );
        }
        it = muts.erase( it );
    }
    for( const std::pair<const trait_id, Character::trait_data> &add : muts_to_add ) {
        muts.emplace( add.first, add.second );
        if( call_on_gain ) {
            ccb::domains::character::on_mutation_gain( who, add.first );
        }
    }
}

void load_character_traits_and_bionics( Character &who, const JsonObject &data )
{
    auto &body = who.body_state();
    data.read( "traits", body.my_traits );
    // If a trait has been migrated, we'll need to add it.
    // Queue them up to add at the end, because adding and removing at the same time is hard
    std::set<trait_id> traits_to_add;
    for( auto it = body.my_traits.begin(); it != body.my_traits.end(); ) {
        const auto &tid = *it;
        if( tid.is_valid() ) {
            ++it;
            continue;
        }
        const trait_replacement &rules = mutation_branch::trait_migration( tid );
        if( rules.prof ) {
            who.add_proficiency( *rules.prof );
        } else if( rules.trait ) {
            traits_to_add.emplace( rules.trait->trait );
        } else if( rules.error ) {
            debugmsg( "character %s has invalid trait %s, it will be ignored", who.get_name(), tid.str() );
        }
        it = body.my_traits.erase( it );
    }
    for( const trait_id &add : traits_to_add ) {
        body.my_traits.emplace( add );
    }

    body.my_mutations.clear();
    data.read( "mutations", body.my_mutations );
    migrate_character_mutation_map( who, body.my_mutations, false );

    body.my_intrinsic_mutations.clear();
    data.read( "intrinsic_mutations", body.my_intrinsic_mutations );
    std::set<trait_id> intrinsic_to_add;
    for( auto it = body.my_intrinsic_mutations.begin();
         it != body.my_intrinsic_mutations.end(); ) {
        const trait_id &mid = *it;
        if( mid.is_valid() ) {
            ++it;
            continue;
        }
        const trait_replacement &rules = mutation_branch::trait_migration( mid );
        if( rules.trait ) {
            intrinsic_to_add.emplace( rules.trait->trait );
        }
        it = body.my_intrinsic_mutations.erase( it );
    }
    body.my_intrinsic_mutations.insert( intrinsic_to_add.begin(), intrinsic_to_add.end() );

    body.cached_mutations.clear();
    data.read( "cached_mutations", body.cached_mutations );
    migrate_character_mutation_map( who, body.cached_mutations, true );

    data.read( "my_bionics", *body.my_bionics );
    body.next_bionic_uid = 0;
    data.read( "next_bionic_uid", body.next_bionic_uid );
    ccb::domains::character::update_last_bionic_uid( who );
    body.my_bionics->erase( std::remove_if( body.my_bionics->begin(), body.my_bionics->end(),
    []( const bionic & it ) {
        return it.id.is_null(); // remove obsoleted bionics
    } ), body.my_bionics->end() );
    // We need to ensure that cached_mutations contains no invalid mutations before we do this
    // As every time we add a mutation, we rebuild the enchantment cache, causing errors if
    // we have invalid mutations.
    who.recalculate_enchantment_cache();
    ccb::domains::character::recalculate_size( who );
}

void load_character_inventory_and_skills( Character &who, const JsonObject &data )
{
    auto &identity = who.identity();
    auto &body = who.body_state();
    auto &metabolism = who.metabolism();
    auto &inventory = who.inventory_state();
    auto &progression = who.progression();
    auto &mind = who.mind();

    data.read( "known_monsters", progression.known_monsters );
    ccb::domains::character::invalidate_pseudo_items( who );
    ccb::domains::character::update_bionic_power_capacity( who );
    data.read( "death_eocs", identity.death_eocs );
    identity.lua_character_state = {};
    data.read( "lua_character_state", identity.lua_character_state );
    data.read( "lua_platform_death_mod", identity.lua_platform_death_mod );
    data.read( "lua_platform_death_handler", identity.lua_platform_death_handler );
    inventory.worn.on_takeoff( who );
    ccb::domains::character::clear_worn( who );
    // deprecate after 0.G
    if( data.has_array( "worn" ) ) {
        std::list<item> items;
        data.read( "worn", items );
        ccb::internal::savegame_split::split_loaded_stackable_container_contents( items );
        inventory.worn = outfit( items );
    } else {
        data.read( "worn", inventory.worn );
    }
    inventory.worn.on_item_wear( who );

    ccb::internal::savegame_split::load_legacy_character_body_parts( who, data );

    inventory.inv->clear();
    if( data.has_member( "inv" ) ) {
        inventory.inv->json_load_items( data.get_member( "inv" ) );
    }

    who.set_wielded_item( item() );
    data.read( "weapon", inventory.weapon );
    data.read( "move_mode", body.move_mode );
    if( !data.read( "desired_move_mode", body.desired_move_mode ) ) {
        body.desired_move_mode = body.move_mode;
    }

    if( who.has_effect( effect_riding ) ) {
        int temp_id;
        if( data.read( "mounted_creature", temp_id ) ) {
            body.mounted_creature_id = temp_id;
            ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : data.world();
            creature_tracker *const creatures = world != nullptr ? world->creatures() : nullptr;
            body.mounted_creature = creatures != nullptr ? creatures->from_temporary_id( temp_id ) : nullptr;
        } else {
            body.mounted_creature = nullptr;
        }
    }

    mind.morale->load( data );
    // morale->load() only restores morale points, not mutation active flags.
    // Activate mutations so update_masochist_bonus / update_constrained_penalty
    // compute correct values when stat changes or item equips fire below.
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( who ) ) {
        mind.morale->on_mutation_gain( mut );
    }

    progression._skills->clear();
    JsonObject skill_data = data.get_object( "skills" );
    skill_data.allow_omitted_members();
    for( const JsonMember member : skill_data ) {
        member.read( ( *progression._skills )[skill_id( member.name() )] );
    }
    if( savegame_loading_version <= 28 ) {
        if( !skill_data.has_member( "chemistry" ) && skill_data.has_member( "cooking" ) ) {
            skill_data.get_member( "cooking" ).read( ( *progression._skills )[skill_chemistry] );
        }
    }
    if( skill_data.has_member( "riding" ) ) {
        if( who.get_skill_level( skill_riding ) > who.get_skill_level( skill_swimming ) ) {
            who.set_skill_level( skill_swimming, who.get_skill_level( skill_riding ) );
        }
        if( who.get_knowledge_level( skill_riding ) > who.get_knowledge_level( skill_swimming ) ) {
            who.set_knowledge_level( skill_swimming, who.get_knowledge_level( skill_riding ) );
        }
    }

    who.on_stat_change( "thirst", metabolism.thirst );
    who.on_stat_change( "hunger", metabolism.hunger );
    who.on_stat_change( "sleepiness", metabolism.sleepiness );
    who.on_stat_change( "sleep_deprivation", metabolism.sleep_deprivation );
    who.on_stat_change( "pkill", metabolism.pkill );
    who.on_stat_change( "perceived_pain", who.get_perceived_pain() );
    who.on_stat_change( "radiation", who.get_rad() );
    ccb::domains::character::recalc_sight_limits( who );
    who.calc_encumbrance();

    // migration code, added in early 0.J
    if( data.has_int( "power_level" ) ) {
        body.power_level = units::from_kilojoule( data.get_int64( "power_level" ) );
    } else {
        data.read( "power_level", body.power_level );
    }
    // migration code, added in early 0.J
    if( data.has_int( "max_power_level_modifier" ) ) {
        body.max_power_level_modifier = units::from_kilojoule( data.get_int64( "max_power_level_modifier" ) );
    } else {
        data.read( "max_power_level_modifier", body.max_power_level_modifier );
    }
    // Bionic power should not be negative!
    if( body.power_level < 0_mJ ) {
        body.power_level = 0_mJ;
    }
}

void load_character_world_state( Character &who, const JsonObject &data )
{
    auto &identity = who.identity();
    auto &body = who.body_state();
    auto &metabolism = who.metabolism();
    auto &inventory = who.inventory_state();
    auto &progression = who.progression();
    auto &mind = who.mind();

    JsonArray overmap_time_array = data.get_array( "overmap_time" );
    progression.overmap_time.clear();
    while( overmap_time_array.has_more() ) {
        point_abs_omt pt;
        overmap_time_array.read_next( pt );
        time_duration tdr = 0_turns;
        overmap_time_array.read_next( tdr );
        progression.overmap_time[pt] = tdr;
    }
    data.read( "stomach", metabolism.stomach );
    data.read( "guts", metabolism.guts );
    data.read( "automoveroute", mind.auto_move_route );

    progression.known_traps.clear();
    for( JsonObject pmap : data.get_array( "known_traps" ) ) {
        pmap.allow_omitted_members();
        const tripoint p( pmap.get_int( "x" ), pmap.get_int( "y" ), pmap.get_int( "z" ) );
        const std::string t = pmap.get_string( "trap" );
        progression.known_traps.insert( Character::trap_map::value_type( p, t ) );
    }

    character_id tmpid;
    data.read( "slow_rad", metabolism.slow_rad );
    data.read( "scent", body.scent );
    data.read( "male", identity.male );
    if( !data.read( "char_blocks_left", body.blocks_left ) ) {
        body.blocks_left = who.get_num_blocks();
    }
    if( !data.read( "char_dodges_left", body.dodges_left ) ) {
        body.dodges_left = who.get_num_dodges();
    }
    data.read( "free_dodges_left", body.free_dodges_left );
    data.read( "cash", identity.cash );
    if( !data.read( "death_drops", identity.death_drops ) ) {
        identity.death_drops = true;
    }
    if( !data.read( "time_died", identity.time_died ) ) {
        identity.time_died = calendar::before_time_starts;
    }
    if( !data.read( "old_weary_level", metabolism.old_weary_level ) ) {
        metabolism.old_weary_level = 0;
    }
    data.read( "recoil", body.recoil );
    data.read( "book_chapters", progression.book_chapters );
    progression.map_revealed_omts.clear();
    data.read( "map_revealed_omts", progression.map_revealed_omts );
    ccb::domains::character::load_grab_state( who, data );
    inventory.items_identified.clear();
    data.read( "items_identified", inventory.items_identified );
    data.read( "in_vehicle", body.in_vehicle );
    data.read( "last_sleep_check", metabolism.last_sleep_check );
    if( data.read( "id", tmpid ) && tmpid.is_valid() ) {
        // Templates have invalid ids, so we only assign here when valid.
        // When the game starts, a new valid id will be assigned if not already
        // present.
        ccb::domains::character::setID( who, tmpid );
    }
    ccb::domains::character::load_mission_state( who, data );
    identity.faction_representatives.clear();
    data.read( "faction_representatives", identity.faction_representatives );

    data.read( "activity", mind.activity );
    if( data.has_array( "backlog" ) ) {
        data.read( "backlog", mind.backlog );
    }
    if( !mind.backlog.empty() && !mind.backlog.front().str_values.empty() && ( ( mind.activity &&
            mind.activity.id() == ACT_FETCH_REQUIRED ) || ( mind.destination_activity &&
                    mind.destination_activity.id() == ACT_FETCH_REQUIRED ) ) ) {
        requirement_data fetch_reqs;
        data.read( "fetch_data", fetch_reqs );
        const requirement_id req_id( mind.backlog.front().str_values.back() );
        requirement_data::save_requirement( fetch_reqs, req_id );
    }
    data.read( "addictions", metabolism.addictions );
    metabolism.last_addiction_dream.clear();
    if( data.has_array( "last_addiction_dream" ) ) {
        for( JsonArray entry : data.get_array( "last_addiction_dream" ) ) {
            const int kind = entry.get_int( 0 );
            time_point when = calendar::before_time_starts;
            entry.read( 1, when );
            metabolism.last_addiction_dream[kind] = when;
        }
    }
}

void migrate_integrated_pseudo_fuel( Character &who, item &pseudo, const itype_id &b_it )
{
    if( b_it == itype_internal_gasoline_tank && !who.get_value( "gasoline" ).is_empty() ) {
        item gasoline( fuel_type_gasoline );
        gasoline.charges = who.get_value( "gasoline" ).dbl();
        who.remove_value( "gasoline" );
        pseudo.put_in( gasoline, pocket_type::CONTAINER );
    } else if( b_it == itype_internal_ethanol_tank && !who.get_value( "alcohol" ).is_empty() ) {
        item ethanol( fuel_type_chem_ethanol );
        ethanol.charges = who.get_value( "alcohol" ).dbl();
        who.remove_value( "alcohol" );
        pseudo.put_in( ethanol, pocket_type::CONTAINER );
    } else if( b_it == itype_internal_oil_tank && !who.get_value( "motor_oil" ).is_empty() ) {
        item oil( fuel_type_motor_oil );
        oil.charges = who.get_value( "motor_oil" ).dbl();
        who.remove_value( "motor_oil" );
        pseudo.put_in( oil, pocket_type::CONTAINER );
    } else if( b_it == itype_internal_battery_compartment && !who.get_value( "battery" ).is_empty() ) {
        item battery( itype_medium_battery_cell );
        item battery_charge( fuel_type_battery );
        battery_charge.charges = std::min( 500., who.get_value( "battery" ).dbl() );
        battery.put_in( battery_charge, pocket_type::MAGAZINE );
        who.remove_value( "battery" );
        pseudo.put_in( battery, pocket_type::MAGAZINE_WELL );
    }
}

void migrate_character_bionic_uids( Character &who )
{
    auto &body = who.body_state();
    for( bionic &bio : *body.my_bionics ) {
        // Assign UID if missing before applying other migrations
        if( !bio.get_uid() ) {
            bio.set_uid( ccb::domains::character::generate_bionic_uid( who ) );
            // Migrated bionics might not have their initial weapon yet
            if( !bio.has_weapon() && bio.id->fake_weapon.is_valid() ) {
                const item new_weapon = item( bio.id->fake_weapon );
                bio.install_weapon( new_weapon, true );
            }
        }
    }

    item_location weapon = who.get_wielded_item();
    bool has_old_bionic_weapon = !ccb::domains::character::is_using_bionic_weapon( who ) && weapon &&
                                 ( weapon->has_flag( flag_BIONIC_WEAPON ) || weapon->has_flag( flag_BIONIC_GUN ) ) &&
                                 weapon->has_flag( flag_NO_UNWIELD ) && !weapon->ethereal;

    const auto find_parent = [&who]( bionic_id & bio_id ) {
        for( const bionic &bio : *who.body_state().my_bionics ) {
            if( std::find( bio.id->included_bionics.begin(), bio.id->included_bionics.end(),
                           bio_id ) != bio.id->included_bionics.end() ) {
                return bio.get_uid();
            }
        }
        return bionic_uid( 0 );
    };

    // Migrations that depend on UIDs
    for( bionic &bio : *body.my_bionics ) {
        if( has_old_bionic_weapon && bio.powered && bio.has_weapon() &&
            bio.get_weapon().typeId() == who.get_wielded_item()->typeId() ) {
            body.weapon_bionic_uid = bio.get_uid();
            has_old_bionic_weapon = false;
        }
        // Assign parent if missing
        if( bio.id->included ) {
            if( !bio.get_parent_uid() ) {
                if( bionic_uid parent_uid = find_parent( bio.id ) ) {
                    bio.set_parent_uid( parent_uid );
                } else {
                    debugmsg( "Migration failed when trying to find a candidate parent bionic for \"%s\"",
                              bio.id.str() );
                }
            }
        } else if( bio.get_parent_uid() ) {
            // Previously integrated CBM is now standalone
            bio.set_parent_uid( 0 );
        }
    }

    if( has_old_bionic_weapon ) {
        debugmsg( "Couldn't find the bionic UID for the current bionic weapon.  You will need to reactivate it." );
        who.set_wielded_item( item() );
    }

    // Add included bionics that somehow hadn't been added on install
    // or are missing after a save migration
    for( const bionic &bio : *body.my_bionics ) {
        for( const bionic_id &bid : bio.id->included_bionics ) {
            if( !who.has_bionic( bid ) ) {
                who.add_bionic( bid, bio.get_uid() );
            }
        }
    }
}

void migrate_character_bionic_items( Character &who )
{
    // Add missing pseudoitems
    std::vector<item_location> items = ccb::domains::character::top_items_loc( who );
    for( const bionic &bio : *who.body_state().my_bionics ) {
        for( const itype_id &b_it : bio.id->passive_pseudo_items ) {
            const bool pseudo_found = std::any_of( items.begin(), items.end(),
            [&b_it]( const item_location & it ) {
                return it->typeId() == b_it;
            } );
            if( pseudo_found ) {
                continue;
            }
            // No pseudoitem was found so add it.
            item pseudo( b_it );
            if( pseudo.has_flag( flag_INTEGRATED ) ) {
                migrate_integrated_pseudo_fuel( who, pseudo, b_it );
                who.wear_item( pseudo, false );
            }
        }
    }

    // Fixes bugged characters for CBM's preventing mutations.
    for( const bionic_id &bid : ccb::domains::character::get_bionics( who ) ) {
        for( const trait_id &mid : bid->canceled_mutations ) {
            if( who.has_trait( mid ) ) {
                ccb::domains::character::remove_mutation( who, mid );
            }
        }
    }
}

void load_character_misc_tail( Character &who, const JsonObject &data )
{
    auto &identity = who.identity();
    auto &metabolism = who.metabolism();
    auto &inventory = who.inventory_state();
    auto &mind = who.mind();

    if( data.has_array( "faction_warnings" ) ) {
        for( JsonObject warning_data : data.get_array( "faction_warnings" ) ) {
            warning_data.allow_omitted_members();
            std::string fac_id = warning_data.get_string( "fac_warning_id" );
            int warning_num = warning_data.get_int( "fac_warning_num" );
            time_point warning_time = calendar::before_time_starts;
            warning_data.read( "fac_warning_time", warning_time );
            identity.warning_record[faction_id( fac_id )] = std::make_pair( warning_num, warning_time );
        }
    }

    int tmptar;
    int tmptartyp = 0;
    data.read( "last_target", tmptar );
    data.read( "last_target_type", tmptartyp );
    data.read( "last_target_pos", mind.last_target_pos );
    data.read( "last_magic_target_pos", mind.last_magic_target_pos );
    data.read( "ammo_location", inventory.ammo_location );
    // Fixes savefile with invalid last_target_pos.
    if( mind.last_target_pos && *mind.last_target_pos == tripoint_abs_ms::min ) {
        mind.last_target_pos = std::nullopt;
    }
    ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : data.world();
    if( tmptartyp == +1 ) {
        // Use overmap_buffer because active_npc is not filled yet.
        if( world != nullptr && world->overmaps() != nullptr ) {
            mind.last_target = world->overmaps()->find_npc( character_id( tmptar ) );
        } else {
            mind.last_target.reset();
        }
    } else if( tmptartyp == -1 ) {
        // Need to do this *after* the monsters have been loaded!
        creature_tracker *const creatures = world != nullptr ? world->creatures() : nullptr;
        mind.last_target = creatures != nullptr ? creatures->from_temporary_id( tmptar ) : nullptr;
    }
    data.read( "destination_point", mind.destination_point );
    identity.camps.clear();
    for( JsonObject bcdata : data.get_array( "camps" ) ) {
        bcdata.allow_omitted_members();
        tripoint_abs_omt bcpt;
        bcdata.read( "pos", bcpt );
        identity.camps.insert( bcpt );
    }

    data.read( "hauling", inventory.hauling );
    data.read( "autohaul", inventory.autohaul );
    data.read( "hauling_filter", inventory.hauling_filter );
    data.read( "haul_list", inventory.haul_list );
    data.read( "suppress_autohaul", inventory.suppress_autohaul );

    metabolism.queued_effects.clear();
    if( data.has_array( "queued_effects" ) ) {
        for( JsonObject elem : data.get_array( "queued_effects" ) ) {
            delayed_effect temp;
            elem.read( "effect", temp.effect );
            temp.due = time_point( elem.get_int( "due" ) );
            temp.duration = time_duration::from_turns<int>( elem.get_int( "duration" ) );
            metabolism.queued_effects.push_back( std::move( temp ) );
        }
    }

    identity.lua_turn_tasks.clear();
    if( data.has_array( "lua_turn_tasks" ) ) {
        for( JsonObject elem : data.get_array( "lua_turn_tasks" ) ) {
            lua_turn_task temp;
            temp.due = time_point( elem.get_int( "due" ) );
            elem.read( "mod", temp.mod );
            elem.read( "handler", temp.handler );
            elem.read( "data", temp.data );
            identity.lua_turn_tasks.push_back( std::move( temp ) );
        }
    }

    // D1 save compatibility: gracefully skip legacy EOC queue/inactive keys from old saves
    for( const char *legacy_key : {
             "queued_effect_on_conditions", "queued_eocs",
             "inactive_eocs", "inactive_effect_on_condition_vector"
         } ) {
        if( data.has_member( legacy_key ) ) {
            static_cast<void>( data.get_member( legacy_key ) );
        }
    }

    // Merge stackable items that older saves stored as separate entries, so a
    // stackable field change takes effect after loading the character.
    inventory.inv->restack( who );
}

} // namespace

void Character::load( const JsonObject &data, const JsonObject *legacy_kills )
{
    data.allow_omitted_members();
    if( world() != nullptr && data.world() == nullptr ) {
        data.bind_world( world() );
    } else if( world() == nullptr && data.world() != nullptr ) {
        bind_world( data.world() );
    }
    const bool player_session_active = ccb::domains::character::has_player_session( *this );
    const player_id restored_player =
        player_session_active ? ccb::internal::savegame_split::validate_restored_player_id( data )
        : player_id();
    identity_.kill_statistics_.clear();
    if( data.has_member( "kill_tracker" ) ) {
        data.read( "kill_tracker", identity_.kill_statistics_ );
    } else if( legacy_kills ) {
        identity_.kill_statistics_.deserialize( *legacy_kills );
    }
    Creature::load( data );

    load_character_core_stats( *this, data );
    load_character_health_and_progression( *this, data );
    load_character_traits_and_bionics( *this, data );
    load_character_inventory_and_skills( *this, data );
    load_character_world_state( *this, data );
    migrate_character_bionic_uids( *this );
    migrate_character_bionic_items( *this );
    load_character_misc_tail( *this, data );
    if( player_session_active ) {
        ccb::internal::savegame_split::load_player_session_fields( *this, restored_player, data );
    }
}
