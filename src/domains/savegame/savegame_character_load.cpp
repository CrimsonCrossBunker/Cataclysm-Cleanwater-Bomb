#include "domains/savegame/savegame_internal.h"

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
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/sim_world.h"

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

void Character::load( const JsonObject &data, const JsonObject *legacy_kills )
{
    data.allow_omitted_members();
    identity_.kill_statistics_.clear();
    if( data.has_member( "kill_tracker" ) ) {
        data.read( "kill_tracker", identity_.kill_statistics_ );
    } else if( legacy_kills ) {
        identity_.kill_statistics_.deserialize( *legacy_kills );
    }
    Creature::load( data );

    // stats
    data.read( "str_max", body_state_.str_max );
    data.read( "dex_max", body_state_.dex_max );
    data.read( "int_max", body_state_.int_max );
    data.read( "per_max", body_state_.per_max );

    int loaded_str_bonus = 0;
    int loaded_dex_bonus = 0;
    int loaded_per_bonus = 0;
    int loaded_int_bonus = 0;
    data.read( "str_bonus", loaded_str_bonus );
    data.read( "dex_bonus", loaded_dex_bonus );
    data.read( "per_bonus", loaded_per_bonus );
    data.read( "int_bonus", loaded_int_bonus );
    set_str_bonus( loaded_str_bonus );
    set_dex_bonus( loaded_dex_bonus );
    set_per_bonus( loaded_per_bonus );
    set_int_bonus( loaded_int_bonus );
    data.read( "omt_path", mind_.omt_path );

    data.read( "name", identity_.name );
    data.read( "play_name", identity_.play_name );
    data.read( "base_age", identity_.init_age );
    data.read( "base_height", identity_.init_height );
    if( !data.read( "blood_type", body_state_.my_blood_type ) ||
        !data.read( "blood_rh_factor", body_state_.blood_rh_factor ) ) {
        ccb::domains::character::randomize_blood( *this );
    }
    data.read( "avg_nat_bpm", body_state_.avg_nat_bpm );

    data.read( "custom_profession", identity_.custom_profession );

    // sleep
    data.read( "daily_sleep", metabolism_.daily_sleep );
    data.read( "continuous_sleep", metabolism_.continuous_sleep );

    // needs
    data.read( "thirst", metabolism_.thirst );
    data.read( "hunger", metabolism_.hunger );
    data.read( "sleepiness", metabolism_.sleepiness );
    data.read( "cardio_acc", metabolism_.cardio_acc );
    data.read( "activity_history", metabolism_.activity_history );
    data.read( "sleep_deprivation", metabolism_.sleep_deprivation );
    data.read( "stored_calories", metabolism_.stored_calories );
    // stored_calories was changed from being in kcal to being in just cal
    if( savegame_loading_version <= 31 ) {
        metabolism_.stored_calories *= 1000;
    }
    data.read( "radiation", metabolism_.radiation );
    data.read( "oxygen", metabolism_.oxygen );
    data.read( "pkill", metabolism_.pkill );

    data.read( "type_of_scent", body_state_.type_of_scent );
    data.read( "focus_pool", mind_.focus_pool );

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
        *progression_.martial_arts_data = character_martial_arts( temp_styles, temp_selected_style,
            temp_keep_hands_free );
    } else {
        data.read( "martial_arts_data", progression_.martial_arts_data );
    }

    JsonObject vits = data.get_object( "vitamin_levels" );
    vits.allow_omitted_members();
    for( const vitamin &v : vitamin::all() ) {
        if( vits.has_member( v.id.str() ) ) {
            int lvl = vits.get_int( v.id.str() );
            metabolism_.vitamin_levels[v.id] = clamp( lvl, v.min(), v.max() );
        }
    }
    JsonObject vits_daily = data.get_object( "daily_vitamins" );
    vits_daily.allow_omitted_members();
    for( const vitamin &v : vitamin::all() ) {
        if( vits_daily.has_member( v.id.str() ) ) {
            JsonArray vals = vits_daily.get_array( v.id.str() );
            int speculative = vals.next_int();
            int lvl = vals.next_int();
            metabolism_.daily_vitamins[v.id] = { speculative, lvl };
        }
    }
    data.read( "consumption_history", metabolism_.consumption_history );
    data.read( "destination_activity", mind_.destination_activity );
    data.read( "stashed_outbounds_activity", mind_.stashed_outbounds_activity );
    data.read( "stashed_outbounds_backlog", mind_.stashed_outbounds_backlog );

    // npc activity on vehicles.
    data.read( "activity_vehicle_part_index", mind_.activity_vehicle_part_index );
    // health
    data.read( "healthy", metabolism_.lifestyle );
    data.read( "healthy_mod", metabolism_.daily_health );
    data.read( "health_tally", metabolism_.health_tally );

    // sensitivity
    data.read( "sensitive", metabolism_.sensitive );
    data.read( "sensitive_mod", metabolism_.sensitive_mod );

    data.read( "proficiencies", progression_._proficiencies );
    data.read( "learned_recipes", *progression_.learned_recipes );

    progression_._proficiencies->migrate_proficiencies();

    // If the proficiency XP required has changed such that a proficiency is now known
    for( const proficiency_id &prof : progression_._proficiencies->learning_profs() ) {
        if( progression_._proficiencies->pct_practiced_time( prof ) >= prof->time_to_learn() ) {
            progression_._proficiencies->learn( prof );
        }
    }

    //energy
    data.read( "stim", metabolism_.stim );
    data.read( "stamina", metabolism_.stamina );

    //legacy value, maintained until kill_xp dependency removed from in-repo mods
    data.read( "kill_xp", identity_.kill_xp );

    if( data.has_member( "mental_metrics" ) ) {
        JsonObject mental_metrics = data.get_object( "mental_metrics" );
        mental_metrics.allow_omitted_members();
        mental_metrics.read( "guilt_kills", mind_.mental_metric_guilt_kills );
        mental_metrics.read( "human_dissections", mind_.mental_metric_human_dissections );
        mental_metrics.read( "cannibalism", mind_.mental_metric_cannibalism );
    }

    data.read( "moncams", body_state_.moncams );

    data.read( "magic", progression_.magic );
    progression_.magic->migrate_spells();

    data.read( "traits", body_state_.my_traits );
    // If a trait has been migrated, we'll need to add it.
    // Queue them up to add at the end, because adding and removing at the same time is hard
    std::set<trait_id> traits_to_add;
    for( auto it = body_state_.my_traits.begin(); it != body_state_.my_traits.end(); ) {
        const auto &tid = *it;
        if( tid.is_valid() ) {
            ++it;
            continue;
        }

        const trait_replacement &rules = mutation_branch::trait_migration( tid );
        if( rules.prof ) {
            add_proficiency( *rules.prof );
        } else if( rules.trait ) {
            traits_to_add.emplace( rules.trait->trait );
        } else {
            if( rules.error ) {
                debugmsg( "character %s has invalid trait %s, it will be ignored", get_name(), tid.str() );
            }
        }
        it = body_state_.my_traits.erase( it );
    }
    for( const trait_id &add : traits_to_add ) {
        body_state_.my_traits.emplace( add );
    }

    data.read( "mutations", body_state_.my_mutations );

    // Hold onto the mutations to add at the end...
    std::map<trait_id, trait_data> muts_to_add;
    for( auto it = body_state_.my_mutations.begin(); it != body_state_.my_mutations.end(); ) {
        const trait_id &mid = it->first;
        if( mid.is_valid() ) {
            ++it;
            continue;
        }

        const trait_replacement &rules = mutation_branch::trait_migration( mid );
        if( rules.prof ) {
            add_proficiency( *rules.prof );
        } else if( rules.trait ) {
            const trait_id &added = rules.trait->trait;
            const std::string &added_var = rules.trait->variant;
            auto add_it = muts_to_add.emplace( added, it->second ).first;
            add_it->second.variant = added->variant( added_var );
        } else {
            if( rules.error ) {
                debugmsg( "character %s has invalid mutation %s, it will be ignored", get_name(), mid.str() );
            }
        }
        it = body_state_.my_mutations.erase( it );
    }
    for( const std::pair<const trait_id, trait_data> &add : muts_to_add ) {
        body_state_.my_mutations.emplace( add.first, add.second );
    }

    data.read( "cached_mutations", body_state_.cached_mutations );

    std::map<trait_id, trait_data> caches_to_add;
    for( auto it = body_state_.cached_mutations.begin(); it != body_state_.cached_mutations.end(); ) {
        const trait_id &mid = it->first;
        if( mid.is_valid() ) {
            ++it;
            continue;
        }

        const trait_replacement &rules = mutation_branch::trait_migration( mid );
        if( rules.prof ) {
            add_proficiency( *rules.prof );
        } else if( rules.trait ) {
            const trait_id &added = rules.trait->trait;
            const std::string &added_var = rules.trait->variant;
            auto add_it = caches_to_add.emplace( added, it->second ).first;
            add_it->second.variant = added->variant( added_var );
        } else {
            if( rules.error ) {
                debugmsg( "character %s has invalid mutation %s, it will be ignored", get_name(), mid.str() );
            }
        }
        it = body_state_.cached_mutations.erase( it );
    }
    for( const std::pair<const trait_id, trait_data> &add : caches_to_add ) {
        body_state_.cached_mutations.emplace( add.first, add.second );
        ccb::domains::character::on_mutation_gain( *this,  add.first );
    }

    data.read( "my_bionics", *body_state_.my_bionics );
    body_state_.next_bionic_uid = 0;
    data.read( "next_bionic_uid", body_state_.next_bionic_uid );
    ccb::domains::character::update_last_bionic_uid( *this );
    body_state_.my_bionics->erase( std::remove_if( body_state_.my_bionics->begin(), body_state_.my_bionics->end(),
    []( const bionic & it ) {
        return it.id.is_null(); // remove obsoleted bionics
    } ), body_state_.my_bionics->end() );
    // We need to ensure that cached_mutations contains no invalid mutations before we do this
    // As every time we add a mutation, we rebuild the enchantment cache, causing errors if
    // we have invalid mutations.
    recalculate_enchantment_cache();
    ccb::domains::character::recalculate_size( *this );

    data.read( "known_monsters", progression_.known_monsters );

    ccb::domains::character::invalidate_pseudo_items( *this );
    ccb::domains::character::update_bionic_power_capacity( *this );
    data.read( "death_eocs", identity_.death_eocs );
    identity_.lua_character_state = {};
    data.read( "lua_character_state", identity_.lua_character_state );
    data.read( "lua_platform_death_mod", identity_.lua_platform_death_mod );
    data.read( "lua_platform_death_handler", identity_.lua_platform_death_handler );
    inventory_.worn.on_takeoff( *this );
    ccb::domains::character::clear_worn( *this );
    // deprecate after 0.G
    if( data.has_array( "worn" ) ) {
        std::list<item> items;
        data.read( "worn", items );
        ccb::internal::savegame_split::split_loaded_stackable_container_contents( items );
        inventory_.worn = outfit( items );
    } else {
        data.read( "worn", inventory_.worn );
    }
    inventory_.worn.on_item_wear( *this );

    ccb::internal::savegame_split::load_legacy_character_body_parts( *this, data );

    inventory_.inv->clear();
    if( data.has_member( "inv" ) ) {
        inventory_.inv->json_load_items( data.get_member( "inv" ) );
    }

    set_wielded_item( item() );
    data.read( "weapon", inventory_.weapon );
    data.read( "move_mode", body_state_.move_mode );
    if( !data.read( "desired_move_mode", body_state_.desired_move_mode ) ) {
        body_state_.desired_move_mode = body_state_.move_mode;
    }

    if( has_effect( effect_riding ) ) {
        int temp_id;
        if( data.read( "mounted_creature", temp_id ) ) {
            body_state_.mounted_creature_id = temp_id;
            body_state_.mounted_creature = g->sim_world().critter_tracker->from_temporary_id( temp_id );
        } else {
            body_state_.mounted_creature = nullptr;
        }
    }

    mind_.morale->load( data );

    // morale->load() only restores morale points, not mutation active flags.
    // Activate mutations so update_masochist_bonus / update_constrained_penalty
    // compute correct values when stat changes or item equips fire below.
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( *this ) ) {
        mind_.morale->on_mutation_gain( mut );
    }

    progression_._skills->clear();
    JsonObject skill_data = data.get_object( "skills" );
    skill_data.allow_omitted_members();
    for( const JsonMember member : skill_data ) {
        member.read( ( *progression_._skills )[skill_id( member.name() )] );
    }
    if( savegame_loading_version <= 28 ) {
        if( !skill_data.has_member( "chemistry" ) && skill_data.has_member( "cooking" ) ) {
            skill_data.get_member( "cooking" ).read( ( *progression_._skills )[skill_chemistry] );
        }
    }

    if( skill_data.has_member( "riding" ) ) {
        if( get_skill_level( skill_riding ) > get_skill_level( skill_swimming ) ) {
            set_skill_level( skill_swimming, get_skill_level( skill_riding ) );
        }
        if( get_knowledge_level( skill_riding ) > get_knowledge_level( skill_swimming ) ) {
            set_knowledge_level( skill_swimming, get_knowledge_level( skill_riding ) );
        }
    }

    on_stat_change( "thirst", metabolism_.thirst );
    on_stat_change( "hunger", metabolism_.hunger );
    on_stat_change( "sleepiness", metabolism_.sleepiness );
    on_stat_change( "sleep_deprivation", metabolism_.sleep_deprivation );
    on_stat_change( "pkill", metabolism_.pkill );
    on_stat_change( "perceived_pain", get_perceived_pain() );
    on_stat_change( "radiation", get_rad() );
    ccb::domains::character::recalc_sight_limits( *this );
    calc_encumbrance();

    // migration code, added in early 0.J
    if( data.has_int( "power_level" ) ) {
        body_state_.power_level = units::from_kilojoule( data.get_int64( "power_level" ) );
    } else {
        data.read( "power_level", body_state_.power_level );
    }
    // migration code, added in early 0.J
    if( data.has_int( "max_power_level_modifier" ) ) {
        body_state_.max_power_level_modifier = units::from_kilojoule( data.get_int64( "max_power_level_modifier" ) );
    } else {
        data.read( "max_power_level_modifier", body_state_.max_power_level_modifier );
    }

    // Bionic power should not be negative!
    if( body_state_.power_level < 0_mJ ) {
        body_state_.power_level = 0_mJ;
    }

    JsonArray overmap_time_array = data.get_array( "overmap_time" );
    progression_.overmap_time.clear();
    while( overmap_time_array.has_more() ) {
        point_abs_omt pt;
        overmap_time_array.read_next( pt );
        time_duration tdr = 0_turns;
        overmap_time_array.read_next( tdr );
        progression_.overmap_time[pt] = tdr;
    }
    data.read( "stomach", metabolism_.stomach );
    data.read( "guts", metabolism_.guts );
    data.read( "automoveroute", mind_.auto_move_route );

    progression_.known_traps.clear();
    for( JsonObject pmap : data.get_array( "known_traps" ) ) {
        pmap.allow_omitted_members();
        const tripoint p( pmap.get_int( "x" ), pmap.get_int( "y" ), pmap.get_int( "z" ) );
        const std::string t = pmap.get_string( "trap" );
        progression_.known_traps.insert( trap_map::value_type( p, t ) );
    }

    JsonArray parray;
    character_id tmpid;

    data.read( "slow_rad", metabolism_.slow_rad );
    data.read( "scent", body_state_.scent );
    data.read( "male", identity_.male );
    data.read( "free_dodges_left", body_state_.free_dodges_left );
    data.read( "cash", identity_.cash );
    data.read( "recoil", body_state_.recoil );
    data.read( "book_chapters", progression_.book_chapters );
    ccb::domains::character::load_grab_state( *this,  data );
    inventory_.items_identified.clear();
    data.read( "items_identified", inventory_.items_identified );
    data.read( "in_vehicle", body_state_.in_vehicle );
    data.read( "last_sleep_check", metabolism_.last_sleep_check );
    if( data.read( "id", tmpid ) && tmpid.is_valid() ) {
        // Templates have invalid ids, so we only assign here when valid.
        // When the game starts, a new valid id will be assigned if not already
        // present.
        ccb::domains::character::setID( *this,  tmpid );
    }
    ccb::domains::character::load_mission_state( *this,  data );
    identity_.faction_representatives.clear();
    data.read( "faction_representatives", identity_.faction_representatives );

    data.read( "activity", mind_.activity );
    if( data.has_array( "backlog" ) ) {
        data.read( "backlog", mind_.backlog );
    }
    if( !mind_.backlog.empty() && !mind_.backlog.front().str_values.empty() && ( ( mind_.activity &&
            mind_.activity.id() == ACT_FETCH_REQUIRED ) || ( mind_.destination_activity &&
                    mind_.destination_activity.id() == ACT_FETCH_REQUIRED ) ) ) {
        requirement_data fetch_reqs;
        data.read( "fetch_data", fetch_reqs );
        const requirement_id req_id( mind_.backlog.front().str_values.back() );
        requirement_data::save_requirement( fetch_reqs, req_id );
    }

    data.read( "addictions", metabolism_.addictions );

    for( bionic &bio : *body_state_.my_bionics ) {
        // Assign UID if missing before applying other migrations
        if( !bio.get_uid() ) {
            bio.set_uid( ccb::domains::character::generate_bionic_uid( *this ) );
            // Migrated bionics might not have their initial weapon yet
            if( !bio.has_weapon() && bio.id->fake_weapon.is_valid() ) {
                const item new_weapon = item( bio.id->fake_weapon );
                bio.install_weapon( new_weapon, true );
            }
        }
    }

    item_location weapon = get_wielded_item();
    bool has_old_bionic_weapon = !ccb::domains::character::is_using_bionic_weapon( *this ) && weapon &&
                                 ( weapon->has_flag( flag_BIONIC_WEAPON ) || weapon->has_flag( flag_BIONIC_GUN ) ) &&
                                 weapon->has_flag( flag_NO_UNWIELD ) && !weapon->ethereal;

    const auto find_parent = [this]( bionic_id & bio_id ) {
        for( const bionic &bio : *this->body_state().my_bionics ) {
            if( std::find( bio.id->included_bionics.begin(), bio.id->included_bionics.end(),
                           bio_id ) != bio.id->included_bionics.end() ) {
                return bio.get_uid();
            }
        }
        return bionic_uid( 0 );
    };

    // Migrations that depend on UIDs
    for( bionic &bio : *body_state_.my_bionics ) {
        if( has_old_bionic_weapon && bio.powered && bio.has_weapon() &&
            bio.get_weapon().typeId() == get_wielded_item()->typeId() ) {
            body_state_.weapon_bionic_uid = bio.get_uid();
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
        } else {
            if( bio.get_parent_uid() ) {
                // Previously integrated CBM is now standalone
                bio.set_parent_uid( 0 );
            }
        }
    }

    if( has_old_bionic_weapon ) {
        debugmsg( "Couldn't find the bionic UID for the current bionic weapon.  You will need to reactivate it." );
        set_wielded_item( item() );
    }

    // Add included bionics that somehow hadn't been added on install
    // or are missing after a save migration
    for( const bionic &bio : *body_state_.my_bionics ) {
        for( const bionic_id &bid : bio.id->included_bionics ) {
            if( !has_bionic( bid ) ) {
                add_bionic( bid, bio.get_uid() );
            }
        }
    }

    // Add missing pseudoitems
    std::vector<item_location> items = ccb::domains::character::top_items_loc( *this );
    for( const bionic &bio : *body_state_.my_bionics ) {
        for( const itype_id &b_it : bio.id->passive_pseudo_items ) {
            bool pseudo_found = false;
            for( item_location it : items ) {
                if( it->typeId() == b_it ) {
                    pseudo_found = true;
                    break;
                }
            }
            if( !pseudo_found ) {
                // No pseudoitem was found so add it.
                item pseudo( b_it );

                if( pseudo.has_flag( flag_INTEGRATED ) ) {
                    // Migrate old fuels to new system.
                    // Needed to be compatible with 0.F
                    if( b_it == itype_internal_gasoline_tank && !get_value( "gasoline" ).is_empty() ) {
                        item gasoline( fuel_type_gasoline );
                        gasoline.charges = get_value( "gasoline" ).dbl();
                        remove_value( "gasoline" );
                        pseudo.put_in( gasoline, pocket_type::CONTAINER );
                    } else if( b_it == itype_internal_ethanol_tank && !get_value( "alcohol" ).is_empty() ) {
                        item ethanol( fuel_type_chem_ethanol );
                        ethanol.charges = get_value( "alcohol" ).dbl();
                        remove_value( "alcohol" );
                        pseudo.put_in( ethanol, pocket_type::CONTAINER );
                    } else if( b_it == itype_internal_oil_tank && !get_value( "motor_oil" ).is_empty() ) {
                        item oil( fuel_type_motor_oil );
                        oil.charges = get_value( "motor_oil" ).dbl();
                        remove_value( "motor_oil" );
                        pseudo.put_in( oil, pocket_type::CONTAINER );
                    } else if( b_it == itype_internal_battery_compartment && !get_value( "battery" ).is_empty() ) {
                        item battery( itype_medium_battery_cell );
                        item battery_charge( fuel_type_battery );
                        battery_charge.charges = std::min( 500., get_value( "battery" ).dbl() );
                        battery.put_in( battery_charge, pocket_type::MAGAZINE );
                        remove_value( "battery" );
                        pseudo.put_in( battery, pocket_type::MAGAZINE_WELL );
                    }

                    wear_item( pseudo, false );
                }
            }
        }
    }

    // Fixes bugged characters for CBM's preventing mutations.
    for( const bionic_id &bid : ccb::domains::character::get_bionics( *this ) ) {
        for( const trait_id &mid : bid->canceled_mutations ) {
            if( has_trait( mid ) ) {
                ccb::domains::character::remove_mutation( *this,  mid );
            }
        }
    }

    if( data.has_array( "faction_warnings" ) ) {
        for( JsonObject warning_data : data.get_array( "faction_warnings" ) ) {
            warning_data.allow_omitted_members();
            std::string fac_id = warning_data.get_string( "fac_warning_id" );
            int warning_num = warning_data.get_int( "fac_warning_num" );
            time_point warning_time = calendar::before_time_starts;
            warning_data.read( "fac_warning_time", warning_time );
            identity_.warning_record[faction_id( fac_id )] = std::make_pair( warning_num, warning_time );
        }
    }

    int tmptar;
    int tmptartyp = 0;

    data.read( "last_target", tmptar );
    data.read( "last_target_type", tmptartyp );
    data.read( "last_target_pos", mind_.last_target_pos );
    data.read( "last_magic_target_pos", mind_.last_magic_target_pos );

    data.read( "ammo_location", inventory_.ammo_location );
    // Fixes savefile with invalid last_target_pos.
    if( mind_.last_target_pos && *mind_.last_target_pos == tripoint_abs_ms::min ) {
        mind_.last_target_pos = std::nullopt;
    }
    if( tmptartyp == +1 ) {
        // Use overmap_buffer because game::active_npc is not filled yet.
        mind_.last_target = overmap_buffer.find_npc( character_id( tmptar ) );
    } else if( tmptartyp == -1 ) {
        // Need to do this *after* the monsters have been loaded!
        mind_.last_target = g->sim_world().critter_tracker->from_temporary_id( tmptar );
    }
    data.read( "destination_point", mind_.destination_point );
    identity_.camps.clear();
    for( JsonObject bcdata : data.get_array( "camps" ) ) {
        bcdata.allow_omitted_members();
        tripoint_abs_omt bcpt;
        bcdata.read( "pos", bcpt );
        identity_.camps.insert( bcpt );
    }

    data.read( "hauling", inventory_.hauling );
    data.read( "autohaul", inventory_.autohaul );
    data.read( "hauling_filter", inventory_.hauling_filter );
    data.read( "haul_list", inventory_.haul_list );
    data.read( "suppress_autohaul", inventory_.suppress_autohaul );

    metabolism_.queued_effects.clear();
    if( data.has_array( "queued_effects" ) ) {
        for( JsonObject elem : data.get_array( "queued_effects" ) ) {
            delayed_effect temp;
            elem.read( "effect", temp.effect );
            temp.due = time_point( elem.get_int( "due" ) );
            temp.duration = time_duration::from_turns<int>( elem.get_int( "duration" ) );
            metabolism_.queued_effects.push_back( std::move( temp ) );
        }
    }

    identity_.lua_turn_tasks.clear();
    if( data.has_array( "lua_turn_tasks" ) ) {
        for( JsonObject elem : data.get_array( "lua_turn_tasks" ) ) {
            lua_turn_task temp;
            temp.due = time_point( elem.get_int( "due" ) );
            elem.read( "mod", temp.mod );
            elem.read( "handler", temp.handler );
            elem.read( "data", temp.data );
            identity_.lua_turn_tasks.push_back( std::move( temp ) );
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
    inventory_.inv->restack( *this );
}
