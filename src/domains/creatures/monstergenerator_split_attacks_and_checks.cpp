#include "domains/creatures/mattack_common.h" // IWYU pragma: associated
#include "domains/systems/mod_id_compat.h"
#include "domains/creatures/monstergenerator.h" // IWYU pragma: associated

#include "domains/systems/clone_ptr.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_bitset.h"
#include "domains/character/pimpl.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <cstddef>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <variant>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enums.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/creatures/monstergenerator_split_internal.h"
#include "domains/items/item_group.h"
#include "domains/systems/magic.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/creatures/mattack_actors.h"
#include "domains/creatures/monattack.h"
#include "domains/creatures/mondefense.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/dialogue/talker.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/rng.h"
#include "domains/crafting/shearing.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/combat/weakpoint.h"
#include "sim/world/world_runtime.h"

struct itype;

namespace
{
class mattack_hardcoded_wrapper : public mattack_actor
{
    private:
        mon_action_attack cpp_function;
    public:
        mattack_hardcoded_wrapper( const mattack_id &id, const mon_action_attack f )
            : mattack_actor( id )
            , cpp_function( f ) { }

        ~mattack_hardcoded_wrapper() override = default;
        bool call( monster &m ) const override {
            return cpp_function( &m );
        }
        std::unique_ptr<mattack_actor> clone() const override {
            return std::make_unique<mattack_hardcoded_wrapper>( *this );
        }

        void load_internal( const JsonObject &, const std::string & ) override {}
};
} // namespace

mtype_special_attack::mtype_special_attack( const mattack_id &id, const mon_action_attack f )
    : mtype_special_attack( std::make_unique<mattack_hardcoded_wrapper>( id, f ) ) {}

void MonsterGenerator::add_hardcoded_attack( const std::string &type, const mon_action_attack f )
{
    add_attack( mtype_special_attack( type, f ) );
}

void MonsterGenerator::add_attack( std::unique_ptr<mattack_actor> ptr )
{
    add_attack( mtype_special_attack( std::move( ptr ) ) );
}

void MonsterGenerator::add_attack( const mtype_special_attack &wrapper )
{
    if( attack_map.count( wrapper->id ) > 0 ) {
        if( test_mode ) {
            debugmsg( "Overwriting monster attack with id %s", wrapper->id.c_str() );
        }

        attack_map.erase( wrapper->id );
    }

    attack_map.emplace( wrapper->id, wrapper );
}

mtype_special_attack MonsterGenerator::create_actor( const JsonObject &obj,
        const std::string &src ) const
{
    // Legacy support: tolerate attack types being specified as the type
    const std::string type = obj.get_string( "type", "monster_attack" );
    const std::string attack_type = obj.get_string( "attack_type", type );

    if( type != "monster_attack" && attack_type != type ) {
        obj.throw_error_at(
            "type",
            R"(Specifying "attack_type" is only allowed when "type" is "monster_attack" or not specified)" );
    }

    std::unique_ptr<mattack_actor> new_attack;
    if( attack_type == "monster_attack" ) {
        const std::string id = obj.get_string( "id" );
        const auto &iter = attack_map.find( id );
        if( iter == attack_map.end() ) {
            obj.throw_error_at( "type", "Monster attacks must specify type and/or id" );
        }

        new_attack = iter->second->clone();
    } else if( attack_type == "leap" ) {
        new_attack = std::make_unique<leap_actor>();
    } else if( attack_type == "melee" ) {
        new_attack = std::make_unique<melee_actor>();
    } else if( attack_type == "bite" ) {
        new_attack = std::make_unique<bite_actor>();
    } else if( attack_type == "gun" ) {
        new_attack = std::make_unique<gun_actor>();
    } else if( attack_type == "spell" ) {
        new_attack = std::make_unique<mon_spellcasting_actor>();
    } else if( attack_type == "polymorph_special" ) {
        new_attack = std::make_unique<polymorph_special>();
    } else if( attack_type == "eoc" ||
               ( attack_type == "scripted" && obj.has_member( "//ccb_lua_attack_action" ) ) ) {
        new_attack = std::make_unique<mon_action_actor>();
    } else if( attack_type == "invalid" ) {
        new_attack = std::make_unique<invalid_mattack_actor>();
    } else {
        obj.throw_error_at( "attack_type", "unknown monster attack" );
    }

    new_attack->load( obj, src );
    return mtype_special_attack( std::move( new_attack ) );
}

void mattack_actor::load( const JsonObject &jo, const std::string &src )
{
    if( jo.has_string( "id" ) ) {
        mandatory( jo, false, "id", id );
    } else {
        mandatory( jo, false, "type", id );
    }

    mandatory( jo, was_loaded, "cooldown", cooldown );

    load_internal( jo, src );
    if( const auto field = jo.get_member_opt( "//ccb_lua_attack_when" ) ) {
        if( field->has_source_file() || jo.has_member( "condition" ) ) {
            field->throw_error( "Monster attack predicate metadata is reserved for ordered Lua definitions" );
        }
        const std::string handler = field->get_string();
        if( handler.empty() || handler.find( '\0' ) != std::string::npos ) {
            field->throw_error( "A monster attack predicate requires a handler name" );
        }
        condition = [owner = src, attack_id = id, handler]( const const_dialogue & d ) {
            const Creature *attacker = d.const_actor( false )->get_const_creature();
            const Creature *target = d.has_actor( true ) ? d.const_actor( true )->get_const_creature() : nullptr;
            return attacker && ccb::sim::scripting::active_domain_script_port(
                       attacker->world() ).invoke_monster_attack_handler(
                       owner, attack_id, handler, *attacker, target ).value_or( false );
        };
        has_condition = true;
    }
    // Set was_loaded manually because we don't have generic_factory to do it for us
    was_loaded = true;
}

void MonsterGenerator::load_monster_attack( const JsonObject &jo, const std::string &src )
{
    add_attack( create_actor( jo, src ) );
}

namespace
{
void check_monster_items_and_harvest( const mtype &mon )
{
    if( !mon.src.empty() && is_core_data_source( mon.src.back().second.str() ) ) {
        std::string mon_id = mon.id.str();
        std::string suffix_id = mon_id.substr( 0, mon_id.find( '_' ) );
        if( suffix_id != "mon" && suffix_id != "pseudo" ) {
            debugmsg( "monster %s is missing mon_ (or pseudo_) prefix from id", mon.id.c_str() );
        }
    }
    if( mon.harvest.is_null() && !mon.has_flag( mon_flag_ELECTRONIC ) && !mon.id.is_null() ) {
        debugmsg( "monster %s has no harvest entry", mon.id.c_str(), mon.harvest.c_str() );
    }
    if( mon.has_flag( mon_flag_MILKABLE ) && mon.starting_ammo.empty() ) {
        debugmsg( "monster %s is flagged milkable, but has no starting ammo", mon.id.c_str() );
    }
    if( mon.has_flag( mon_flag_MILKABLE ) && !mon.starting_ammo.empty() &&
        !item( mon.starting_ammo.begin()->first ).made_of( phase_id::LIQUID ) ) {
        debugmsg( "monster %s is flagged milkable, but starting ammo %s is not a liquid type",
                  mon.id.c_str(), mon.starting_ammo.begin()->first.str() );
    }
    if( mon.has_flag( mon_flag_MILKABLE ) && mon.starting_ammo.size() > 1 ) {
        debugmsg( "monster %s is flagged milkable, but has multiple starting_ammo defined",
                  mon.id.c_str() );
    }
    for( const species_id &spec : mon.species ) {
        if( !spec.is_valid() ) {
            debugmsg( "monster %s has invalid species %s", mon.id.c_str(), spec.c_str() );
        }
    }
    if( !mon.death_drops.is_empty() && !item_group::group_is_defined( mon.death_drops ) ) {
        debugmsg( "monster %s has unknown death drop item group: %s", mon.id.c_str(),
                  mon.death_drops.c_str() );
    }
    for( const auto &m : mon.mat ) {
        if( m.first.str() == "null" || !m.first.is_valid() ) {
            debugmsg( "monster %s has unknown material: %s", mon.id.c_str(), m.first.c_str() );
        }
    }
    if( !mon.revert_to_itype.is_empty() && !item::type_is_defined( mon.revert_to_itype ) ) {
        debugmsg( "monster %s has unknown revert_to_itype: %s", mon.id.c_str(),
                  mon.revert_to_itype.c_str() );
    }
    if( !mon.broken_itype.is_empty() && !item::type_is_defined( mon.broken_itype ) ) {
        debugmsg( "monster %s has unknown broken_itype: %s", mon.id.c_str(),
                  mon.broken_itype.c_str() );
    }
    if( !mon.zombify_into.is_empty() && !mon.zombify_into.is_valid() ) {
        debugmsg( "monster %s has unknown zombify_into: %s", mon.id.c_str(),
                  mon.zombify_into.c_str() );
    }
    if( !mon.fungalize_into.is_empty() && !mon.fungalize_into.is_valid() ) {
        debugmsg( "monster %s has unknown fungalize_into: %s", mon.id.c_str(),
                  mon.fungalize_into.c_str() );
    }
}

void check_monster_equipment_and_effects( const mtype &mon )
{
    if( !mon.mech_weapon.is_empty() && !item::type_is_defined( mon.mech_weapon ) ) {
        debugmsg( "monster %s has unknown mech_weapon: %s", mon.id.c_str(),
                  mon.mech_weapon.c_str() );
    }
    if( !mon.mech_battery.is_empty() && !item::type_is_defined( mon.mech_battery ) ) {
        debugmsg( "monster %s has unknown mech_battery: %s", mon.id.c_str(),
                  mon.mech_battery.c_str() );
    }
    if( !mon.mount_items.tied.is_empty() && !item::type_is_defined( mon.mount_items.tied ) ) {
        debugmsg( "monster %s has unknown mount_items.tied: %s", mon.id.c_str(),
                  mon.mount_items.tied.c_str() );
    }
    if( !mon.mount_items.tack.is_empty() && !item::type_is_defined( mon.mount_items.tack ) ) {
        debugmsg( "monster %s has unknown mount_items.tack: %s", mon.id.c_str(),
                  mon.mount_items.tack.c_str() );
    }
    if( !mon.mount_items.armor.is_empty() && !item::type_is_defined( mon.mount_items.armor ) ) {
        debugmsg( "monster %s has unknown mount_items.armor: %s", mon.id.c_str(),
                  mon.mount_items.armor.c_str() );
    }
    if( !mon.mount_items.storage.is_empty() && !item::type_is_defined( mon.mount_items.storage ) ) {
        debugmsg( "monster %s has unknown mount_items.storage: %s", mon.id.c_str(),
                  mon.mount_items.storage.c_str() );
    }
    if( !mon.harvest.is_valid() ) {
        debugmsg( "monster %s has invalid harvest_entry: %s", mon.id.c_str(), mon.harvest.c_str() );
    }
    if( !mon.dissect.is_empty() && !mon.dissect.is_valid() ) {
        debugmsg( "monster %s has invalid dissection harvest_entry: %s", mon.id.c_str(),
                  mon.dissect.c_str() );
    }
    if( mon.has_flag( mon_flag_WATER_CAMOUFLAGE ) && !monster( mon.id ).can_submerge() ) {
        debugmsg( "monster %s has WATER_CAMOUFLAGE but cannot submerge", mon.id.c_str() );
    }
    for( const scenttype_id &s_id : mon.scents_tracked ) {
        if( !s_id.is_empty() && !s_id.is_valid() ) {
            debugmsg( "monster %s has unknown scents_tracked %s", mon.id.c_str(), s_id.c_str() );
        }
    }
    for( const scenttype_id &s_id : mon.scents_ignored ) {
        if( !s_id.is_empty() && !s_id.is_valid() ) {
            debugmsg( "monster %s has unknown scents_ignored %s", mon.id.c_str(), s_id.c_str() );
        }
    }
    for( const std::pair<const itype_id, int> &s : mon.starting_ammo ) {
        if( !item::type_is_defined( s.first ) ) {
            debugmsg( "starting ammo %s of monster %s is unknown", s.first.c_str(), mon.id.c_str() );
        }
    }
    for( const mon_effect_data &e : mon.atk_effs ) {
        if( !e.id.is_valid() ) {
            debugmsg( "attack effect %s of monster %s is unknown", e.id.c_str(), mon.id.c_str() );
        }
    }

    for( const std::pair<const emit_id, time_duration> &e : mon.emit_fields ) {
        const emit_id emid = e.first;
        if( !emid.is_valid() ) {
            debugmsg( "monster %s has invalid emit source %s", mon.id.c_str(), emid.c_str() );
        }
    }
}

void check_monster_lifecycle_and_combat( const mtype &mon )
{
    if( mon.upgrades ) {
        if( mon.half_life < 0 && mon.age_grow < 0 ) {
            debugmsg( "half_life %d and age_grow %d (<0) of monster %s is invalid",
                      mon.half_life, mon.age_grow, mon.id.c_str() );
        }
        if( !mon.upgrade_into && !mon.upgrade_group ) {
            debugmsg( "no into nor into_group defined for monster %s", mon.id.c_str() );
        }
        if( mon.upgrade_into && mon.upgrade_group ) {
            debugmsg( "both into and into_group defined for monster %s", mon.id.c_str() );
        }
        if( !mon.upgrade_into.is_valid() ) {
            debugmsg( "upgrade_into %s of monster %s is not a valid monster id",
                      mon.upgrade_into.c_str(), mon.id.c_str() );
        }
        if( !mon.upgrade_group.is_valid() ) {
            debugmsg( "upgrade_group %s of monster %s is not a valid monster group id",
                      mon.upgrade_group.c_str(), mon.id.c_str() );
        }
    }

    if( mon.reproduces ) {
        if( !mon.baby_timer || *mon.baby_timer <= 0_seconds ) {
            debugmsg( "Time between reproductions (%d) is invalid for %s",
                      mon.baby_timer ? to_turns<int>( *mon.baby_timer ) : -1, mon.id.c_str() );
        }
        if( mon.baby_count < 1 ) {
            debugmsg( "Number of children (%d) is invalid for %s",
                      mon.baby_count, mon.id.c_str() );
        }

        bool baby_monster = mon.baby_type.baby_monster != mtype_id::NULL_ID(); // if null then false
        bool baby_monster_group = mon.baby_type.baby_monster_group != mongroup_id::NULL_ID();
        bool baby_egg = mon.baby_type.baby_egg != itype_id::NULL_ID();
        bool baby_egg_group = mon.baby_type.baby_egg_group != item_group_id::NULL_ID();
        if( !baby_monster && !baby_monster_group && !baby_egg && !baby_egg_group ) {
            debugmsg( "No baby_monster, baby_monster_group, baby_egg or baby_egg_group defined for monster %s",
                      mon.id.c_str() );
        }
        if( !mon.baby_type.baby_monster.is_valid() ) {
            debugmsg( "baby_monster %s of monster %s is not a valid monster id",
                      mon.baby_type.baby_monster.c_str(), mon.id.c_str() );
        }
        if( !mon.baby_type.baby_monster_group.is_valid() ) {
            debugmsg( "baby_monster_group %s of monster %s is not a valid monster group id",
                      mon.baby_type.baby_monster.c_str(), mon.id.c_str() );
        }
        if( !item::type_is_defined( mon.baby_type.baby_egg ) ) {
            debugmsg( "item_id %s of monster %s is not a valid item id",
                      mon.baby_type.baby_egg.c_str(), mon.id.c_str() );
        }
        if( !item_group::group_is_defined( mon.baby_type.baby_egg_group ) && baby_egg_group ) {
            debugmsg( "item_group_id %s of monster %s is not a valid itemgroup id",
                      mon.baby_type.baby_egg_group.c_str(), mon.id.c_str() );
        }
    }

    if( mon.biosignatures ) {
        if( !mon.biosig_timer || *mon.biosig_timer <= 0_seconds ) {
            debugmsg( "Time between biosignature drops (%d) is invalid for %s",
                      mon.biosig_timer ? to_turns<int>( *mon.biosig_timer ) : -1, mon.id.c_str() );
        }
        if( mon.biosig_item.is_null() ) {
            debugmsg( "No biosignature drop defined for monster %s", mon.id.c_str() );
        }
        if( !item::type_is_defined( mon.biosig_item ) ) {
            debugmsg( "item_id %s of monster %s is not a valid item id",
                      mon.biosig_item.c_str(), mon.id.c_str() );
        }
    }

    for( const std::pair<const damage_type_id, float> &dt : mon.armor.resist_vals ) {
        if( !dt.first.is_valid() ) {
            debugmsg( "Invalid armor type \"%s\" for monster %s", dt.first.c_str(), mon.id.c_str() );
        }
    }

    for( const std::pair<const std::string, mtype_special_attack> &spatk : mon.special_attacks ) {
        spatk.second->validate_damage_types( mon.id );
    }

    mon.weakpoints.check();
}
} // namespace

void MonsterGenerator::check_monster_definitions() const
{
    for( const mtype &mon : mon_templates->get_all() ) {
        check_monster_items_and_harvest( mon );
        if( !mon.picture_id.is_empty() && !mon.picture_id.is_valid() ) {
            debugmsg( "monster %s has unknown ascii_picture: %s", mon.id.c_str(),
                      mon.picture_id.c_str() );
        }
        check_monster_equipment_and_effects( mon );
        check_monster_lifecycle_and_combat( mon );
    }
}

void monster_death_effect::load( const JsonObject &jo )
{
    optional( jo, was_loaded, "message", death_message, to_translation( "The %s dies!" ) );
    optional( jo, was_loaded, "effect", sp );
    optional( jo, was_loaded, "corpse_type", corpse_type, mdeath_type::NORMAL );
    optional( jo, was_loaded, "eoc", eoc );
    if( !was_loaded || jo.has_member( "eoc" ) ) {
        lua_platform_mod.clear();
        lua_platform_handler.clear();
    }
}

void monster_death_effect::deserialize( const JsonObject &data )
{
    load( data );
}

void pet_food_data::load( const JsonObject &jo )
{
    optional( jo, was_loaded, "food", food );
    optional( jo, was_loaded, "feed", feed );
    optional( jo, was_loaded, "pet", pet );
}

void pet_food_data::deserialize( const JsonObject &data )
{
    load( data );
}

void move_skills_data::load( const JsonObject &jo )
{
    optional( jo, was_loaded, "climb", climb );
    optional( jo, was_loaded, "dig", dig );
    optional( jo, was_loaded, "swim", swim );

    if( climb && ( climb.value() < 0 || climb.value() > 10 ) ) {
        debugmsg( "climb value out of range.  It has to be between 0 and 10" );
        climb = std::max( std::min( climb.value(), 10 ), 0 );
    }
    if( dig && ( dig.value() < 0 || dig.value() > 10 ) ) {
        debugmsg( "dig value out of range.  It has to be between 0 and 10" );
        dig = std::max( std::min( dig.value(), 10 ), 0 );
    }
    if( dig && ( dig.value() < 0 || dig.value() > 10 ) ) {
        debugmsg( "dig value out of range.  It has to be between 0 and 10" );
        dig = std::max( std::min( dig.value(), 10 ), 0 );
    }
}

bool move_skills_data::handle_extend( const JsonValue &jv )
{
    JsonObject jo = jv.get_object();
    // because this is extend, was_loaded is always true
    optional( jo, true, "climb", climb );
    optional( jo, true, "dig", dig );
    optional( jo, true, "swim", swim );
    return true;
}

static void check_for_delete( const JsonObject &jo, const std::string_view name,
                              std::optional<int> &value )
{
    if( !jo.has_member( name ) ) {
        return;
    }
    std::optional<int> scratch;
    // because this is delete, was_loaded is always true
    optional( jo, true, name, scratch );
    if( value.has_value() && scratch.has_value() && *scratch == *value ) {
        value = std::nullopt;
        return;
    }
    debugmsg( "Delete value for '%s' (%d) does not match existing (%d)", name, scratch.value_or( -1 ),
              value.value_or( -1 ) );
}

bool move_skills_data::handle_delete( const JsonValue &jv )
{
    JsonObject jo = jv.get_object();
    check_for_delete( jo, "climb", climb );
    check_for_delete( jo, "dig", dig );
    check_for_delete( jo, "swim", swim );
    return true;
}

void move_skills_data::deserialize( const JsonObject &data )
{
    load( data );
}
