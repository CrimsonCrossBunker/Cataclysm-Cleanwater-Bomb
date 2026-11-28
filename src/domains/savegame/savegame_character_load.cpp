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
    kill_statistics_.clear();
    if( data.has_member( "kill_tracker" ) ) {
        data.read( "kill_tracker", kill_statistics_ );
    } else if( legacy_kills ) {
        kill_statistics_.deserialize( *legacy_kills );
    }
    Creature::load( data );

    // stats
    data.read( "str_max", str_max );
    data.read( "dex_max", dex_max );
    data.read( "int_max", int_max );
    data.read( "per_max", per_max );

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
    data.read( "omt_path", omt_path );

    data.read( "name", name );
    data.read( "play_name", play_name );
    data.read( "base_age", init_age );
    data.read( "base_height", init_height );
    if( !data.read( "blood_type", my_blood_type ) ||
        !data.read( "blood_rh_factor", blood_rh_factor ) ) {
        randomize_blood();
    }
    data.read( "avg_nat_bpm", avg_nat_bpm );

    data.read( "custom_profession", custom_profession );

    // sleep
    data.read( "daily_sleep", daily_sleep );
    data.read( "continuous_sleep", continuous_sleep );

    // needs
    data.read( "thirst", thirst );
    data.read( "hunger", hunger );
    data.read( "sleepiness", sleepiness );
    data.read( "cardio_acc", cardio_acc );
    data.read( "activity_history", activity_history );
    data.read( "sleep_deprivation", sleep_deprivation );
    data.read( "stored_calories", stored_calories );
    // stored_calories was changed from being in kcal to being in just cal
    if( savegame_loading_version <= 31 ) {
        stored_calories *= 1000;
    }
    data.read( "radiation", radiation );
    data.read( "oxygen", oxygen );
    data.read( "pkill", pkill );

    data.read( "type_of_scent", type_of_scent );
    data.read( "focus_pool", focus_pool );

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
        *martial_arts_data = character_martial_arts( temp_styles, temp_selected_style,
            temp_keep_hands_free );
    } else {
        data.read( "martial_arts_data", martial_arts_data );
    }

    JsonObject vits = data.get_object( "vitamin_levels" );
    vits.allow_omitted_members();
    for( const vitamin &v : vitamin::all() ) {
        if( vits.has_member( v.id.str() ) ) {
            int lvl = vits.get_int( v.id.str() );
            vitamin_levels[v.id] = clamp( lvl, v.min(), v.max() );
        }
    }
    JsonObject vits_daily = data.get_object( "daily_vitamins" );
    vits_daily.allow_omitted_members();
    for( const vitamin &v : vitamin::all() ) {
        if( vits_daily.has_member( v.id.str() ) ) {
            JsonArray vals = vits_daily.get_array( v.id.str() );
            int speculative = vals.next_int();
            int lvl = vals.next_int();
            daily_vitamins[v.id] = { speculative, lvl };
        }
    }
    data.read( "consumption_history", consumption_history );
    data.read( "destination_activity", destination_activity );
    data.read( "stashed_outbounds_activity", stashed_outbounds_activity );
    data.read( "stashed_outbounds_backlog", stashed_outbounds_backlog );

    // npc activity on vehicles.
    data.read( "activity_vehicle_part_index", activity_vehicle_part_index );
    // health
    data.read( "healthy", lifestyle );
    data.read( "healthy_mod", daily_health );
    data.read( "health_tally", health_tally );

    // sensitivity
    data.read( "sensitive", sensitive );
    data.read( "sensitive_mod", sensitive_mod );

    data.read( "proficiencies", _proficiencies );
    data.read( "learned_recipes", *learned_recipes );

    _proficiencies->migrate_proficiencies();

    // If the proficiency XP required has changed such that a proficiency is now known
    for( const proficiency_id &prof : _proficiencies->learning_profs() ) {
        if( _proficiencies->pct_practiced_time( prof ) >= prof->time_to_learn() ) {
            _proficiencies->learn( prof );
        }
    }

    //energy
    data.read( "stim", stim );
    data.read( "stamina", stamina );

    //legacy value, maintained until kill_xp dependency removed from in-repo mods
    data.read( "kill_xp", kill_xp );

    if( data.has_member( "mental_metrics" ) ) {
        JsonObject mental_metrics = data.get_object( "mental_metrics" );
        mental_metrics.allow_omitted_members();
        mental_metrics.read( "guilt_kills", mental_metric_guilt_kills );
        mental_metrics.read( "human_dissections", mental_metric_human_dissections );
        mental_metrics.read( "cannibalism", mental_metric_cannibalism );
    }

    data.read( "moncams", moncams );

    data.read( "magic", magic );
    magic->migrate_spells();

    data.read( "traits", my_traits );
    // If a trait has been migrated, we'll need to add it.
    // Queue them up to add at the end, because adding and removing at the same time is hard
    std::set<trait_id> traits_to_add;
    for( auto it = my_traits.begin(); it != my_traits.end(); ) {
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
        it = my_traits.erase( it );
    }
    for( const trait_id &add : traits_to_add ) {
        my_traits.emplace( add );
    }

    data.read( "mutations", my_mutations );

    // Hold onto the mutations to add at the end...
    std::map<trait_id, trait_data> muts_to_add;
    for( auto it = my_mutations.begin(); it != my_mutations.end(); ) {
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
        it = my_mutations.erase( it );
    }
    for( const std::pair<const trait_id, trait_data> &add : muts_to_add ) {
        my_mutations.emplace( add.first, add.second );
    }

    data.read( "cached_mutations", cached_mutations );

    std::map<trait_id, trait_data> caches_to_add;
    for( auto it = cached_mutations.begin(); it != cached_mutations.end(); ) {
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
        it = cached_mutations.erase( it );
    }
    for( const std::pair<const trait_id, trait_data> &add : caches_to_add ) {
        cached_mutations.emplace( add.first, add.second );
        on_mutation_gain( add.first );
    }

    data.read( "my_bionics", *my_bionics );
    next_bionic_uid = 0;
    data.read( "next_bionic_uid", next_bionic_uid );
    update_last_bionic_uid();
    my_bionics->erase( std::remove_if( my_bionics->begin(), my_bionics->end(),
    []( const bionic & it ) {
        return it.id.is_null(); // remove obsoleted bionics
    } ), my_bionics->end() );
    // We need to ensure that cached_mutations contains no invalid mutations before we do this
    // As every time we add a mutation, we rebuild the enchantment cache, causing errors if
    // we have invalid mutations.
    recalculate_enchantment_cache();
    recalculate_size();

    data.read( "known_monsters", known_monsters );

    invalidate_pseudo_items();
    update_bionic_power_capacity();
    data.read( "death_eocs", death_eocs );
    lua_character_state = {};
    data.read( "lua_character_state", lua_character_state );
    data.read( "lua_platform_death_mod", lua_platform_death_mod );
    data.read( "lua_platform_death_handler", lua_platform_death_handler );
    worn.on_takeoff( *this );
    clear_worn();
    // deprecate after 0.G
    if( data.has_array( "worn" ) ) {
        std::list<item> items;
        data.read( "worn", items );
        ccb::internal::savegame_split::split_loaded_stackable_container_contents( items );
        worn = outfit( items );
    } else {
        data.read( "worn", worn );
    }
    worn.on_item_wear( *this );

    ccb::internal::savegame_split::load_legacy_character_body_parts( *this, data );

    inv->clear();
    if( data.has_member( "inv" ) ) {
        inv->json_load_items( data.get_member( "inv" ) );
    }

    set_wielded_item( item() );
    data.read( "weapon", weapon );
    data.read( "move_mode", move_mode );
    if( !data.read( "desired_move_mode", desired_move_mode ) ) {
        desired_move_mode = move_mode;
    }

    if( has_effect( effect_riding ) ) {
        int temp_id;
        if( data.read( "mounted_creature", temp_id ) ) {
            mounted_creature_id = temp_id;
            mounted_creature = g->critter_tracker->from_temporary_id( temp_id );
        } else {
            mounted_creature = nullptr;
        }
    }

    morale->load( data );

    // morale->load() only restores morale points, not mutation active flags.
    // Activate mutations so update_masochist_bonus / update_constrained_penalty
    // compute correct values when stat changes or item equips fire below.
    for( const trait_id &mut : get_functioning_mutations() ) {
        morale->on_mutation_gain( mut );
    }

    _skills->clear();
    JsonObject skill_data = data.get_object( "skills" );
    skill_data.allow_omitted_members();
    for( const JsonMember member : skill_data ) {
        member.read( ( *_skills )[skill_id( member.name() )] );
    }
    if( savegame_loading_version <= 28 ) {
        if( !skill_data.has_member( "chemistry" ) && skill_data.has_member( "cooking" ) ) {
            skill_data.get_member( "cooking" ).read( ( *_skills )[skill_chemistry] );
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

    on_stat_change( "thirst", thirst );
    on_stat_change( "hunger", hunger );
    on_stat_change( "sleepiness", sleepiness );
    on_stat_change( "sleep_deprivation", sleep_deprivation );
    on_stat_change( "pkill", pkill );
    on_stat_change( "perceived_pain", get_perceived_pain() );
    on_stat_change( "radiation", get_rad() );
    recalc_sight_limits();
    calc_encumbrance();

    // migration code, added in early 0.J
    if( data.has_int( "power_level" ) ) {
        power_level = units::from_kilojoule( data.get_int64( "power_level" ) );
    } else {
        data.read( "power_level", power_level );
    }
    // migration code, added in early 0.J
    if( data.has_int( "max_power_level_modifier" ) ) {
        max_power_level_modifier = units::from_kilojoule( data.get_int64( "max_power_level_modifier" ) );
    } else {
        data.read( "max_power_level_modifier", max_power_level_modifier );
    }

    // Bionic power should not be negative!
    if( power_level < 0_mJ ) {
        power_level = 0_mJ;
    }

    JsonArray overmap_time_array = data.get_array( "overmap_time" );
    overmap_time.clear();
    while( overmap_time_array.has_more() ) {
        point_abs_omt pt;
        overmap_time_array.read_next( pt );
        time_duration tdr = 0_turns;
        overmap_time_array.read_next( tdr );
        overmap_time[pt] = tdr;
    }
    data.read( "stomach", stomach );
    data.read( "guts", guts );
    data.read( "automoveroute", auto_move_route );

    known_traps.clear();
    for( JsonObject pmap : data.get_array( "known_traps" ) ) {
        pmap.allow_omitted_members();
        const tripoint p( pmap.get_int( "x" ), pmap.get_int( "y" ), pmap.get_int( "z" ) );
        const std::string t = pmap.get_string( "trap" );
        known_traps.insert( trap_map::value_type( p, t ) );
    }

    JsonArray parray;
    character_id tmpid;

    data.read( "slow_rad", slow_rad );
    data.read( "scent", scent );
    data.read( "male", male );
    data.read( "free_dodges_left", free_dodges_left );
    data.read( "cash", cash );
    data.read( "recoil", recoil );
    data.read( "book_chapters", book_chapters );
    load_grab_state( data );
    items_identified.clear();
    data.read( "items_identified", items_identified );
    data.read( "in_vehicle", in_vehicle );
    data.read( "last_sleep_check", last_sleep_check );
    if( data.read( "id", tmpid ) && tmpid.is_valid() ) {
        // Templates have invalid ids, so we only assign here when valid.
        // When the game starts, a new valid id will be assigned if not already
        // present.
        setID( tmpid );
    }
    load_mission_state( data );
    faction_representatives.clear();
    data.read( "faction_representatives", faction_representatives );

    data.read( "activity", activity );
    if( data.has_array( "backlog" ) ) {
        data.read( "backlog", backlog );
    }
    if( !backlog.empty() && !backlog.front().str_values.empty() && ( ( activity &&
            activity.id() == ACT_FETCH_REQUIRED ) || ( destination_activity &&
                    destination_activity.id() == ACT_FETCH_REQUIRED ) ) ) {
        requirement_data fetch_reqs;
        data.read( "fetch_data", fetch_reqs );
        const requirement_id req_id( backlog.front().str_values.back() );
        requirement_data::save_requirement( fetch_reqs, req_id );
    }

    data.read( "addictions", addictions );

    for( bionic &bio : *my_bionics ) {
        // Assign UID if missing before applying other migrations
        if( !bio.get_uid() ) {
            bio.set_uid( generate_bionic_uid() );
            // Migrated bionics might not have their initial weapon yet
            if( !bio.has_weapon() && bio.id->fake_weapon.is_valid() ) {
                const item new_weapon = item( bio.id->fake_weapon );
                bio.install_weapon( new_weapon, true );
            }
        }
    }

    item_location weapon = get_wielded_item();
    bool has_old_bionic_weapon = !is_using_bionic_weapon() && weapon &&
                                 ( weapon->has_flag( flag_BIONIC_WEAPON ) || weapon->has_flag( flag_BIONIC_GUN ) ) &&
                                 weapon->has_flag( flag_NO_UNWIELD ) && !weapon->ethereal;

    const auto find_parent = [this]( bionic_id & bio_id ) {
        for( const bionic &bio : *this->my_bionics ) {
            if( std::find( bio.id->included_bionics.begin(), bio.id->included_bionics.end(),
                           bio_id ) != bio.id->included_bionics.end() ) {
                return bio.get_uid();
            }
        }
        return bionic_uid( 0 );
    };

    // Migrations that depend on UIDs
    for( bionic &bio : *my_bionics ) {
        if( has_old_bionic_weapon && bio.powered && bio.has_weapon() &&
            bio.get_weapon().typeId() == get_wielded_item()->typeId() ) {
            weapon_bionic_uid = bio.get_uid();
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
    for( const bionic &bio : *my_bionics ) {
        for( const bionic_id &bid : bio.id->included_bionics ) {
            if( !has_bionic( bid ) ) {
                add_bionic( bid, bio.get_uid() );
            }
        }
    }

    // Add missing pseudoitems
    std::vector<item_location> items = top_items_loc();
    for( const bionic &bio : *my_bionics ) {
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
    for( const bionic_id &bid : get_bionics() ) {
        for( const trait_id &mid : bid->canceled_mutations ) {
            if( has_trait( mid ) ) {
                remove_mutation( mid );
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
            warning_record[faction_id( fac_id )] = std::make_pair( warning_num, warning_time );
        }
    }

    int tmptar;
    int tmptartyp = 0;

    data.read( "last_target", tmptar );
    data.read( "last_target_type", tmptartyp );
    data.read( "last_target_pos", last_target_pos );
    data.read( "last_magic_target_pos", last_magic_target_pos );

    data.read( "ammo_location", ammo_location );
    // Fixes savefile with invalid last_target_pos.
    if( last_target_pos && *last_target_pos == tripoint_abs_ms::min ) {
        last_target_pos = std::nullopt;
    }
    if( tmptartyp == +1 ) {
        // Use overmap_buffer because game::active_npc is not filled yet.
        last_target = overmap_buffer.find_npc( character_id( tmptar ) );
    } else if( tmptartyp == -1 ) {
        // Need to do this *after* the monsters have been loaded!
        last_target = g->critter_tracker->from_temporary_id( tmptar );
    }
    data.read( "destination_point", destination_point );
    camps.clear();
    for( JsonObject bcdata : data.get_array( "camps" ) ) {
        bcdata.allow_omitted_members();
        tripoint_abs_omt bcpt;
        bcdata.read( "pos", bcpt );
        camps.insert( bcpt );
    }

    data.read( "hauling", hauling );
    data.read( "autohaul", autohaul );
    data.read( "hauling_filter", hauling_filter );
    data.read( "haul_list", haul_list );
    data.read( "suppress_autohaul", suppress_autohaul );

    queued_effects.clear();
    if( data.has_array( "queued_effects" ) ) {
        for( JsonObject elem : data.get_array( "queued_effects" ) ) {
            delayed_effect temp;
            elem.read( "effect", temp.effect );
            temp.due = time_point( elem.get_int( "due" ) );
            temp.duration = time_duration::from_turns<int>( elem.get_int( "duration" ) );
            queued_effects.push_back( std::move( temp ) );
        }
    }

    lua_turn_tasks.clear();
    if( data.has_array( "lua_turn_tasks" ) ) {
        for( JsonObject elem : data.get_array( "lua_turn_tasks" ) ) {
            lua_turn_task temp;
            temp.due = time_point( elem.get_int( "due" ) );
            elem.read( "mod", temp.mod );
            elem.read( "handler", temp.handler );
            elem.read( "data", temp.data );
            lua_turn_tasks.push_back( std::move( temp ) );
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
    inv->restack( *this );
}
