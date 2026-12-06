#include "domains/character/bionics.h"
#include "domains/systems/systems_internal.h"

#include "domains/vehicles/radio_car_control.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <forward_list>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/items/item_disposition.h"
#include "domains/character/bionic_water_activity.h"
#include "domains/character/bionic_world_effects.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/combat/dispersion.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"

static const json_character_flag json_flag_BIONIC_FAULTY( "BIONIC_FAULTY" );
static const json_character_flag json_flag_BIONIC_GUN( "BIONIC_GUN" );
static const json_character_flag json_flag_BIONIC_REMOVABLE( "BIONIC_REMOVABLE" );
static const json_character_flag json_flag_BIONIC_TOGGLED( "BIONIC_TOGGLED" );
static const json_character_flag json_flag_BIONIC_WEAPON( "BIONIC_WEAPON" );

namespace
{
generic_factory<bionic_data> bionic_factory( "bionic" );
std::vector<bionic_id> faulty_bionics;
} //namespace

generic_factory<bionic_data> &ccb::domains::registries::bionic_registry()
{
    return bionic_factory;
}

void ccb::domains::registries::refresh_bionic_registry_cache()
{
    faulty_bionics.clear();
    for( const bionic_data &value : bionic_factory.get_all() ) {
        if( value.has_flag( json_flag_BIONIC_FAULTY ) ) {
            faulty_bionics.push_back( value.id );
        }
    }
}

template<>
const bionic_data &string_id<bionic_data>::obj() const
{
    return bionic_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<bionic_data>::is_valid() const
{
    return bionic_factory.is_valid( *this );
}

std::vector<bodypart_id> get_occupied_bodyparts( const bionic_id &bid )
{
    std::vector<bodypart_id> parts;
    for( const std::pair<const string_id<body_part_type>, size_t> &element : bid->occupied_bodyparts ) {
        if( element.second > 0 ) {
            parts.push_back( element.first.id() );
        }
    }
    return parts;
}

bool bionic_data::has_flag( const json_character_flag &flag ) const
{
    return flags.count( flag ) > 0;
}

bool bionic_data::has_active_flag( const json_character_flag &flag ) const
{
    return active_flags.count( flag ) > 0;
}

bool bionic_data::has_inactive_flag( const json_character_flag &flag ) const
{
    return inactive_flags.count( flag ) > 0;
}

itype_id bionic_data::itype() const
{
    // For now we just assume that the bionic id matches the corresponding item
    // id (as strings).
    return itype_id( id.str() );
}

static social_modifiers load_bionic_social_mods( const JsonObject &jo )
{
    social_modifiers ret;
    jo.read( "lie", ret.lie );
    jo.read( "persuade", ret.persuade );
    jo.read( "intimidate", ret.intimidate );
    return ret;
}

void bionic_data::load( const JsonObject &jsobj, std::string_view src )
{

    mandatory( jsobj, was_loaded, "id", id );
    mandatory( jsobj, was_loaded, "name", name );
    mandatory( jsobj, was_loaded, "description", description );

    optional( jsobj, was_loaded, "cant_remove_reason", cant_remove_reason );
    optional( jsobj, was_loaded, "react_cost", power_over_time,
              units_bound_reader<units::energy>( 0_kJ ), 0_kJ );
    optional( jsobj, was_loaded, "capacity", capacity, 0_kJ );
    optional( jsobj, was_loaded, "act_cost", power_activate,
              units_bound_reader<units::energy>( 0_kJ ), 0_kJ );
    optional( jsobj, was_loaded, "deact_cost", power_deactivate,
              units_bound_reader<units::energy>( 0_kJ ), 0_kJ );
    optional( jsobj, was_loaded, "trigger_cost", power_trigger,
              units_bound_reader<units::energy>( 0_kJ ), 0_kJ );

    optional( jsobj, was_loaded, "time", charge_time, 0_turns );

    optional( jsobj, was_loaded, "flags", flags );
    optional( jsobj, was_loaded, "active_flags", active_flags );
    optional( jsobj, was_loaded, "inactive_flags", inactive_flags );

    optional( jsobj, was_loaded, "fuel_efficiency", fuel_efficiency, 0 );
    optional( jsobj, was_loaded, "passive_fuel_efficiency", passive_fuel_efficiency, 0 );

    optional( jsobj, was_loaded, "passive_pseudo_items", passive_pseudo_items );
    optional( jsobj, was_loaded, "toggled_pseudo_items", toggled_pseudo_items );
    optional( jsobj, was_loaded, "fake_weapon", fake_weapon, itype_id() );
    optional( jsobj, was_loaded, "installable_weapon_flags", installable_weapon_flags );

    optional( jsobj, was_loaded, "spell_on_activation", spell_on_activate );

    optional( jsobj, was_loaded, "exothermic_power_gen", exothermic_power_gen );
    optional( jsobj, was_loaded, "power_gen_emission", power_gen_emission );
    optional( jsobj, was_loaded, "coverage_power_gen_penalty", coverage_power_gen_penalty );
    optional( jsobj, was_loaded, "is_remote_fueled", is_remote_fueled );

    optional( jsobj, was_loaded, "known_ma_styles", ma_styles );
    optional( jsobj, was_loaded, "learned_spells", learned_spells );
    optional( jsobj, was_loaded, "learned_proficiencies", proficiencies );
    optional( jsobj, was_loaded, "canceled_mutations", canceled_mutations );
    optional( jsobj, was_loaded, "replaced_bodyparts", replaced_bodyparts );
    optional( jsobj, was_loaded, "mutation_conflicts", mutation_conflicts );
    optional( jsobj, was_loaded, "give_mut_on_removal", give_mut_on_removal );
    optional( jsobj, was_loaded, "included_bionics", included_bionics );
    optional( jsobj, was_loaded, "included", included );
    optional( jsobj, was_loaded, "upgraded_bionic", upgraded_bionic );
    optional( jsobj, was_loaded, "required_bionic", required_bionic );
    optional( jsobj, was_loaded, "fuel_options", fuel_opts );
    optional( jsobj, was_loaded, "activated_on_install", activated_on_install, false );

    optional( jsobj, was_loaded, "available_upgrades", available_upgrades );

    optional( jsobj, was_loaded, "installation_requirement", installation_requirement );

    optional( jsobj, was_loaded, "dupes_allowed", dupes_allowed, false );

    optional( jsobj, was_loaded, "auto_deactivates", autodeactivated_bionics );

    optional( jsobj, was_loaded, "activated_close_ui", activated_close_ui, false );

    optional( jsobj, was_loaded, "deactivated_close_ui", deactivated_close_ui, false );

    optional( jsobj, was_loaded, "activate_remove_cbm", activate_remove_cbm, false );
    if( activate_remove_cbm ) {
        activated_close_ui = true;
    }
    for( const char *key : {
             "activated_eocs", "processed_eocs", "deactivated_eocs"
         } ) {
        if( jsobj.has_member( key ) ) {
            static_cast<void>( jsobj.get_member( key ) );
        }
    }

    int enchant_num = 0;
    for( JsonValue jv : jsobj.get_array( "enchantments" ) ) {
        std::string enchant_name = "INLINE_ENCH_" + name + "_" + std::to_string( enchant_num++ );
        enchantments.push_back( enchantment::load_inline_enchantment( jv, src, enchant_name ) );
    }

    if( jsobj.has_array( "encumbrance" ) ) {
        // clear data first so that copy-from can override it
        encumbrance.clear();
        for( JsonArray ja : jsobj.get_array( "encumbrance" ) ) {
            encumbrance.emplace( bodypart_str_id( ja.get_string( 0 ) ),
                                 ja.get_int( 1 ) );
        }
    }
    if( jsobj.has_array( "occupied_bodyparts" ) ) {
        // clear data first so that copy-from can override it
        occupied_bodyparts.clear();
        for( JsonArray ja : jsobj.get_array( "occupied_bodyparts" ) ) {
            occupied_bodyparts.emplace( bodypart_str_id( ja.get_string( 0 ) ),
                                        ja.get_int( 1 ) );
        }
    }
    if( jsobj.has_array( "env_protec" ) ) {
        // clear data first so that copy-from can override it
        env_protec.clear();
        for( JsonArray ja : jsobj.get_array( "env_protec" ) ) {
            env_protec.emplace( bodypart_str_id( ja.get_string( 0 ) ), ja.get_int( 1 ) );
        }
    }
    if( jsobj.has_array( "protec" ) ) {
        protec.clear();
        for( JsonArray ja : jsobj.get_array( "protec" ) ) {
            protec.emplace( bodypart_str_id( ja.get_string( 0 ) ),
                            load_resistances_instance( ja.get_object( 1 ) ) );
        }
    }
    if( jsobj.has_object( "social_modifiers" ) ) {
        JsonObject sm = jsobj.get_object( "social_modifiers" );
        social_mods = load_bionic_social_mods( sm );
    }

    activated = has_flag( json_flag_BIONIC_TOGGLED ) ||
                has_flag( json_flag_BIONIC_REMOVABLE ) ||
                has_flag( json_flag_BIONIC_GUN ) ||
                power_activate > 0_kJ ||
                spell_on_activate ||
                charge_time > 0_turns;

    if( has_flag( json_flag_BIONIC_FAULTY ) ) {
        faulty_bionics.push_back( id );
    }

    if( has_flag( json_flag_BIONIC_GUN ) && power_activate != 0_kJ ) {
        debugmsg( "Bionic %s attribute power_activate is ignored due to BIONIC_GUN flag.", id.c_str() );
    }
}

void bionic_data::finalize()
{
    for( auto &p : protec ) {
        finalize_damage_map( p.second.resist_vals );
    }
}

void bionic_data::load_bionic( const JsonObject &jo, const std::string &src )
{
    bionic_factory.load( jo, src );
}

std::map<bionic_id, bionic_id> bionic_data::migrations;

void bionic_data::load_bionic_migration( const JsonObject &jo, std::string_view )
{
    const bionic_id from( jo.get_string( "from" ) );
    const bionic_id to = jo.has_string( "to" )
                         ? bionic_id( jo.get_string( "to" ) )
                         : bionic_id::NULL_ID();
    migrations[ from ] = to;
    // if delete bionics id before migration, cant migration
    // if key showed once, and its null, delete previous null one
    auto iter = migrations.find( from );
    if( iter != migrations.end() && ( *iter ).second.is_null() ) {
        migrations.erase( iter );
    }
}

void ccb::domains::registries::insert_platform_bionic_migration(
    const ccb::domains::registries::PlatformMigrationData &value )
{
    bionic_data::migrations[bionic_id( value.from_id )] =
        bionic_id( value.to_id );
}

void ccb::domains::registries::erase_platform_bionic_migration(
    const ccb::domains::registries::PlatformMigrationData &value )
{
    bionic_data::migrations.erase( bionic_id( value.from_id ) );
}

void bionic_data::finalize_bionic()
{
    bionic_factory.finalize();
}

const std::vector<bionic_data> &bionic_data::get_all()
{
    return bionic_factory.get_all();
}

void bionic_data::check_bionic_consistency()
{
    for( const bionic_data &bio : get_all() ) {

        if( !bio.installation_requirement.is_empty() && !bio.installation_requirement.is_valid() ) {
            debugmsg( "Bionic %s uses undefined requirement_id %s", bio.id.c_str(),
                      bio.installation_requirement.c_str() );
        }
        if( bio.has_flag( json_flag_BIONIC_GUN ) && bio.has_flag( json_flag_BIONIC_WEAPON ) ) {
            debugmsg( "Bionic %s specified as both gun and weapon bionic", bio.id.c_str() );
        }
        if( ( bio.has_flag( json_flag_BIONIC_GUN ) || bio.has_flag( json_flag_BIONIC_WEAPON ) ) &&
            bio.fake_weapon.is_empty() ) {
            debugmsg( "Bionic %s specified as gun or weapon bionic is missing its fake_weapon id",
                      bio.id.c_str() );
        }
        if( bio.has_flag( json_flag_BIONIC_WEAPON ) && !bio.has_flag( flag_BIONIC_TOGGLED ) ) {
            debugmsg( "Bionic \"%s\" specified as weapon bionic is not flagged as \"BIONIC_TOGGLED\"",
                      bio.id.c_str() );
        }

        for( const itype_id &pseudo : bio.passive_pseudo_items ) {
            if( pseudo.is_empty() ) {
                debugmsg( "Bionic \"%s\" has an empty passive_pseudo_item",
                          bio.id.c_str() );
            } else if( !item::type_is_defined( pseudo ) ) {
                debugmsg( "Bionic \"%s\" has unknown passive_pseudo_item \"%s\"",
                          bio.id.c_str(), pseudo.c_str() );
            }
        }

        for( const itype_id &pseudo : bio.toggled_pseudo_items ) {
            if( pseudo.is_empty() ) {
                debugmsg( "Bionic %s has an empty toggled_pseudo_item",
                          bio.id.c_str() );
            } else if( !item::type_is_defined( pseudo ) ) {
                debugmsg( "Bionic \"%s\" has unknown toggled_pseudo_item \"%s\"",
                          bio.id.c_str(), pseudo.c_str() );
            }
        }
        for( const trait_id &mid : bio.mutation_conflicts ) {
            if( !mid.is_valid() ) {
                debugmsg( "Bionic %s conflicts with undefined mutation %s", bio.id.c_str(), mid.c_str() );
            }
        }
        for( const trait_id &mid : bio.canceled_mutations ) {
            if( !mid.is_valid() ) {
                debugmsg( "Bionic %s cancels undefined mutation %s", bio.id.c_str(), mid.c_str() );
            }
        }
        for( const enchantment_id &eid : bio.id->enchantments ) {
            if( !eid.is_valid() ) {
                debugmsg( "Bionic %s uses undefined enchantment %s", bio.id.c_str(), eid.c_str() );
            }
        }
        for( const bionic_id &bid : bio.included_bionics ) {
            if( !bid.is_valid() ) {
                debugmsg( "Bionic %s includes undefined bionic %s",
                          bio.id.c_str(), bid.c_str() );
            }
            if( !bid->occupied_bodyparts.empty() ) {
                debugmsg( "Bionic %s (included by %s) consumes slots, those should be part of the containing bionic instead.",
                          bid.c_str(), bio.id.c_str() );
            }
        }
        for( const bionic_id &bid : bio.autodeactivated_bionics ) {
            if( !bid.is_valid() ) {
                debugmsg( "Bionic \"%s\" has auto_deactivated bionic with invalid id \"%s\"", bio.id.c_str(),
                          bid.c_str() );
            }
        }
        if( bio.upgraded_bionic ) {
            if( bio.upgraded_bionic == bio.id ) {
                debugmsg( "Bionic %s is upgraded with itself", bio.id.c_str() );
            } else if( !bio.upgraded_bionic.is_valid() ) {
                debugmsg( "Bionic %s upgrades undefined bionic %s",
                          bio.id.c_str(), bio.upgraded_bionic.c_str() );
            }
        }
        if( bio.required_bionic ) {
            if( bio.required_bionic == bio.id ) {
                debugmsg( "Bionic %s requires itself as a prerequisite for installation", bio.id.c_str() );
            } else if( !bio.required_bionic.is_valid() ) {
                debugmsg( "Bionic %s requires undefined bionic %s",
                          bio.id.c_str(), bio.required_bionic.c_str() );
            }
        }
        if( !item::type_is_defined( bio.itype() ) && !bio.included ) {
            debugmsg( "Bionic %s has no defined item version", bio.id.c_str() );
        }
        for( const std::pair<const bodypart_str_id, resistances> &bprot : bio.protec ) {
            for( const std::pair<const damage_type_id, float> &dt : bprot.second.resist_vals ) {
                if( !dt.first.is_valid() ) {
                    debugmsg( "Invalid protection type \"%s\" for bionic %s", dt.first.c_str(), bio.id.c_str() );
                }
            }
        }
    }
}

bionic_data::bionic_data() : name( no_translation( "bad bionic" ) ),
    description( no_translation( "This bionic was not set up correctly, this is a bug" ) )
{
}

void reset_bionics()
{
    bionic_data::migrations.clear();
    faulty_bionics.clear();
    bionic_factory.reset();
}

void bionic::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "id", id );
    json.member( "invlet", static_cast<int>( invlet ) );
    json.member( "powered", powered );
    json.member( "charge", charge_timer );
    json.member( "bionic_tags", bionic_tags );
    json.member( "bionic_uid", uid );
    json.member( "parent_uid", parent_uid );
    if( incapacitated_time > 0_turns ) {
        json.member( "incapacitated_time", incapacitated_time );
    }
    if( is_safe_fuel_on() ) {
        json.member( "safe_fuel_threshold", safe_fuel_threshold );
    }
    json.member( "show_sprite", show_sprite );
    json.member( "auto_shutdown", auto_shutdown );

    if( has_weapon() ) {
        json.member( "weapon", weapon );
    }
    if( source_item ) {
        json.member( "source_item", *source_item );
    }

    json.end_object();
}

static bionic_id migrate_bionic_id( const bionic_id &original )
{
    bionic_id bid = original;

    // limit up to 10 migrations per bionic (guard in case of accidental loops)
    for( int i = 0; i < 10; i++ ) {
        const auto &migration_it = bionic_data::migrations.find( bid );
        if( migration_it == bionic_data::migrations.cend() ) {
            break;
        }
        bid = migration_it->second;
    }

    if( bid != original ) {
        DebugLog( D_WARNING, D_MAIN ) << "Migrating bionic with id " << original.str() << " to " <<
                                      bid.str();
    }

    return bid;
}

void bionic::deserialize( const JsonObject &jo )
{
    id = migrate_bionic_id( bionic_id( jo.get_string( "id" ) ) );
    if( !id.is_valid() ) {
        debugmsg( "deserialized bionic id '%s' doesn't exist and has no migration", id.str() );
        id = bionic_id::NULL_ID(); // remove it
    }
    if( id.is_null() ) {
        jo.allow_omitted_members();
        return; // obsoleted bionics migrated to bionic_id::NULL_ID ids
    }
    invlet = jo.get_int( "invlet" );
    powered = jo.get_bool( "powered" );

    //Remove After 0.G
    if( jo.has_int( "charge" ) ) {
        charge_timer = time_duration::from_turns( jo.get_int( "charge" ) );
    } else {
        jo.read( "charge_timer", charge_timer );
    }

    if( jo.has_int( "incapacitated_time" ) ) {
        incapacitated_time = 1_turns * jo.get_int( "incapacitated_time" );
    }
    if( jo.has_float( "safe_fuel_threshold" ) ) {
        safe_fuel_threshold = jo.get_float( "safe_fuel_threshold" );
    }
    if( jo.has_bool( "show_sprite" ) ) {
        show_sprite = jo.get_bool( "show_sprite" );
    }
    if( jo.has_bool( "auto_shutdown" ) ) {
        auto_shutdown = jo.get_bool( "auto_shutdown" );
    }
    if( jo.has_array( "bionic_tags" ) ) {
        for( const std::string line : jo.get_array( "bionic_tags" ) ) {
            bionic_tags.insert( line );
        }
    }

    if( jo.has_int( "bionic_uid" ) ) {
        uid = jo.get_int( "bionic_uid" );
    }

    if( jo.has_int( "parent_uid" ) ) {
        parent_uid = jo.get_int( "parent_uid" );
    }

    if( jo.has_member( "weapon" ) ) {
        jo.read( "weapon", weapon, true );
    }
    if( jo.has_member( "source_item" ) ) {
        source_item = item();
        jo.read( "source_item", *source_item );
    }

    // Suppress errors when loading old games
    // TODO: add old ammo to new weapon?
    if( jo.has_string( "ammo_loaded" ) ) {
        jo.get_string( "ammo_loaded" );
    }
    if( jo.has_int( "ammo_count" ) ) {
        jo.get_int( "ammo_count" );
    }

    initialize_pseudo_items();
}


namespace ccb::internal::bionics_split
{
const std::vector<bionic_id> &faulty_bionics_list()
{
    return faulty_bionics;
}
} // namespace ccb::internal::bionics_split
