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

#include "domains/creatures/monstergenerator_split_internal.h"

struct itype;

static const harvest_id harvest_list_human( "human" );

static const material_id material_flesh( "flesh" );

static const speed_description_id speed_description_DEFAULT( "DEFAULT" );

namespace
{
// JSON monsters can name attacks that their Mod registers in the Lua content phase.
// Own the JSON path because the monster's input object is gone by finalization.
class deferred_monster_attack final : public mattack_actor
{
    public:
        using definition = std::variant<JsonObject, JsonArray>;

        deferred_monster_attack( const std::string &id, definition reference,
                                 std::string_view source ) :
            mattack_actor( id ), reference( std::move( reference ) ), source( source ) {
            allow_deferred_members();
        }

        [[noreturn]] bool call( monster & ) const override {
            throw std::logic_error( "Unresolved monster attack: " + id );
        }

        std::unique_ptr<mattack_actor> clone() const override {
            auto copy = std::make_unique<deferred_monster_attack>( *this );
            copy->allow_deferred_members();
            return copy;
        }

        void load_internal( const JsonObject &, const std::string & ) override {}

        bool resolve_deferred_attack(
            const std::function<const mtype_special_attack *( const mattack_id & )> &find_prototype,
            const std::function<mtype_special_attack( const JsonObject &, const std::string & )> &create_fn,
            mtype_special_attack &out ) const override {
            const mtype_special_attack *prototype = find_prototype( id );
            if( prototype == nullptr ) {
                const std::string message = "Unknown monster attack '" + id + "'";
                std::visit( [&message]( const auto & ref ) {
                    ref.throw_error( message );
                }, reference );
            }
            if( const auto *object = std::get_if<JsonObject>( &reference ) ) {
                out = create_fn( JsonObject( *object ), source );
            } else {
                auto actor = ( *prototype )->clone();
                actor->cooldown.deserialize( std::get<JsonArray>( reference )[1] );
                out = mtype_special_attack( std::move( actor ) );
            }
            return true;
        }

        const definition reference;
        const std::string source;

    private:
        void allow_deferred_members() const {
            if( const auto *object = std::get_if<JsonObject>( &reference ) ) {
                object->allow_omitted_members();
            }
        }
};
} // namespace

void MonsterGenerator::load_monster( const JsonObject &jo, const std::string &src )
{
    mon_templates->load( jo, src );
}

mon_effect_data::mon_effect_data() :
    chance( 100.0f ),
    permanent( false ),
    affect_hit_bp( false ),
    bp( bodypart_str_id::NULL_ID() ),
    duration( 1, 1 ),
    intensity( 0, 0 ) {}

void mon_effect_data::load( const JsonObject &jo )
{
    mandatory( jo, false, "id", id );
    optional( jo, false, "chance", chance, 100.f );
    optional( jo, false, "permanent", permanent, false );
    optional( jo, false, "affect_hit_bp", affect_hit_bp, false );
    optional( jo, false, "bp", bp, bodypart_str_id::NULL_ID() );
    optional( jo, false, "message", message );
    // Support shorthand for a single value.
    if( jo.has_int( "duration" ) ) {
        int i = 1;
        mandatory( jo, false, "duration", i );
        duration = { i, i };
    } else {
        optional( jo, false, "duration", duration, std::pair<int, int> { 1, 1 } );
    }
    if( jo.has_int( "intensity" ) ) {
        int i = 1;
        mandatory( jo, false, "intensity", i );
        intensity = { i, i };
    } else {
        optional( jo, false, "intensity", intensity, std::pair<int, int> { 1, 1 } );
    }

    if( chance > 100.f || chance < 0.f ) {
        float chance_wrong = chance;
        chance = clamp<float>( chance, 0.f, 100.f );
        jo.throw_error_at( "chance",
                           string_format( "\"chance\" is defined as %f, "
                                          "but must be a decimal number between 0.0 and 100.0", chance_wrong ) );
    }
}

void mount_item_data::deserialize( const JsonObject &jo )
{
    optional( jo, false, "tied", tied, itype_id() );
    optional( jo, false, "tack", tack, itype_id() );
    optional( jo, false, "armor", armor, itype_id() );
    optional( jo, false, "storage", storage, itype_id() );
}

void revive_type::deserialize( const JsonObject &jo )
{
    if( const auto field = jo.get_member_opt( "//ccb_lua_revive_handler" ) ) {
        if( field->has_source_file() || jo.has_member( "condition" ) ) {
            field->throw_error( "Monster revive predicate metadata is reserved for ordered Lua definitions" );
        }
        const std::string handler = field->get_string();
        const auto mod_field = jo.get_member_opt( "//ccb_lua_revive_mod" );
        if( handler.empty() || handler.find( '\0' ) != std::string::npos ||
            !mod_field || mod_field->has_source_file() ) {
            field->throw_error( "Monster revive predicate metadata requires a registered Lua mod and handler" );
        }
        const std::string mod_id = mod_field->get_string();
        if( mod_id.empty() || mod_id.find( '\0' ) != std::string::npos ) {
            field->throw_error( "Monster revive predicate metadata requires a non-empty Lua mod id" );
        }
        condition = [mod_id, handler]( const const_dialogue &d ) {
            return ccb::sim::scripting::active_domain_script_port(
                       d.world() ).invoke_monster_revive_handler(
                       mod_id, handler, d ).value_or( false );
        };
    } else {
        // FIXME: reader for read_condition
        read_condition( jo, "condition", condition, true );
    }
    if( jo.has_string( "monster" ) ) {
        mandatory( jo, false, "monster", revive_mon );
    } else {
        mandatory( jo, false, "monster_group", revive_monster_group );
    }
}

// this is a really gross reader - special_attacks and special_attacks_names really need to be one struct
// Then this gets a lot less gross and a lot more safe!
struct special_attacks_reader : generic_typed_reader<special_attacks_reader> {
    friend class MonsterGenerator;
    // For ordering purposes, we want to also grab the names when we load a special attack
    std::vector<std::string> &names;

    // special attacks load with src
    std::string_view src;
    mtype_id id;

    special_attacks_reader( std::vector<std::string> &name_vec, std::string_view _src,
                            mtype_id mtype ) : names( name_vec ), src( _src ), id( mtype ) {}

    void report_double_def( const std::string &name, const JsonValue &jv ) const {
        if( std::find( names.begin(), names.end(), name ) != names.end() ) {
            jv.throw_error(
                string_format( "%s specifies more than one attack of (sub)type %s, ignoring all but the last.  Add different `id`s to each attack of this type to prevent this.",
                               id.c_str(), name ) );
        }
    }

    std::pair<std::string, mtype_special_attack> get_next( const JsonValue &jv ) const {
        MonsterGenerator &gen = MonsterGenerator::generator();
        // only for delete
        if( jv.test_string() ) {
            std::string name = jv.get_string();
            auto it = std::find( names.begin(), names.end(), name );
            if( it == names.end() ) {
                jv.throw_error(
                    string_format( "Invalid special attack format or does not exist to delete for %s on %s",
                                   name, id.str() ) );
            }
            names.erase( it );
            return std::make_pair( name, mtype_special_attack( std::make_unique<invalid_mattack_actor>() ) );
        }
        if( jv.test_object() ) {
            JsonObject object = jv.get_object();
            const std::string type = object.get_string( "type", "monster_attack" );
            if( type == "monster_attack" && object.get_string( "attack_type", type ) == type &&
                object.has_string( "id" ) ) {
                const std::string name = object.get_string( "id" );
                if( gen.attack_map.count( name ) == 0 ) {
                    report_double_def( name, jv );
                    names.push_back( name );
                    return { name, mtype_special_attack(
                            std::make_unique<deferred_monster_attack>( name, std::move( object ), src ) ) };
                }
            }
            mtype_special_attack new_attack = gen.create_actor( object, std::string( src ) );
            report_double_def( new_attack->id, jv );
            names.push_back( new_attack->id );
            return std::make_pair( new_attack->id, new_attack );
        }
        JsonArray inner = jv.get_array();
        std::string name = inner.get_string( 0 );
        report_double_def( name, jv );
        names.push_back( name );
        const auto iter = gen.attack_map.find( name );
        if( iter == gen.attack_map.end() ) {
            return { name, mtype_special_attack(
                    std::make_unique<deferred_monster_attack>( name, std::move( inner ), src ) ) };
        }

        mtype_special_attack new_attack = mtype_special_attack( iter->second );
        new_attack.actor->cooldown.deserialize( inner[1] );
        return std::make_pair( name, new_attack );
    }
};

namespace
{
void load_mtype_combat_and_armor( mtype &mon, const JsonObject &jo )
{
    optional( jo, mon.was_loaded, "hp", mon.hp, numeric_bound_reader<int> {1} );
    optional( jo, mon.was_loaded, "speed", mon.speed, numeric_bound_reader<int> {0}, 0 );
    optional( jo, mon.was_loaded, "aggression", mon.agro, numeric_bound_reader<int> {-100, 100}, 0 );
    optional( jo, mon.was_loaded, "morale", mon.morale, 0 );

    optional( jo, mon.was_loaded, "tracking_distance", mon.tracking_distance,
              numeric_bound_reader<int> {3}, 8 );

    //In its 1920 Manual of Horse Management, The U.S. Cavalry suggested a horse should not be asked to carry more than 20% of its body weight. This assumed a combined weight of rider, saddle, bridle, and other equipment.
    optional( jo, mon.was_loaded, "mountable_weight_ratio", mon.mountable_weight_ratio, 0.2f );

    optional( jo, mon.was_loaded, "attack_cost", mon.attack_cost, numeric_bound_reader<int> {0}, 100 );
    optional( jo, mon.was_loaded, "melee_skill", mon.melee_skill, numeric_bound_reader<int> {0}, 0 );
    optional( jo, mon.was_loaded, "melee_dice", mon.melee_dice, numeric_bound_reader<int> {0}, 0 );
    optional( jo, mon.was_loaded, "melee_dice_sides", mon.melee_sides,
              numeric_bound_reader<int> {0}, 0 );
    optional( jo, mon.was_loaded, "melee_dice_ap", mon.melee_dice_ap, 0 );

    optional( jo, mon.was_loaded, "grab_strength", mon.grab_strength,
              numeric_bound_reader<int> {0}, 1 );

    optional( jo, mon.was_loaded, "dodge", mon.sk_dodge, numeric_bound_reader<int> {0} );

    // FIXME: load resistances by reader class
    if( jo.has_member( "block" ) ) {
        JsonObject block_jo = jo.get_object( "block" );

        mon.block.chance = block_jo.get_int( "chance", 0 );
        mon.block.effectiveness = block_jo.get_int( "effectiveness", 0 );
        mon.block.count = block_jo.get_int( "count", 0 );
        mon.block.ranged = block_jo.get_bool( "ranged", false );
    }
    if( jo.has_object( "armor" ) ) {
        mon.armor = load_resistances_instance( jo.get_object( "armor" ) );
    }
    if( mon.was_loaded && jo.has_object( "extend" ) ) {
        JsonObject ext = jo.get_object( "extend" );
        ext.allow_omitted_members();
        if( ext.has_object( "armor" ) ) {
            mon.armor = extend_resistances_instance( mon.armor, ext.get_object( "armor" ) );
        }
    }
    mon.armor_proportional.reset();
    if( jo.has_object( "proportional" ) ) {
        JsonObject jprop = jo.get_object( "proportional" );
        jprop.allow_omitted_members();
        if( jprop.has_object( "armor" ) ) {
            mon.armor_proportional = load_resistances_instance( jprop.get_object( "armor" ) );
        }
    }
    mon.armor_relative.reset();
    if( jo.has_object( "relative" ) ) {
        JsonObject jrel = jo.get_object( "relative" );
        jrel.allow_omitted_members();
        if( jrel.has_object( "armor" ) ) {
            mon.armor_relative = load_resistances_instance( jrel.get_object( "armor" ) );
        }
    }

    optional( jo, mon.was_loaded, "trap_avoids", mon.trap_avoids );
}

void load_mtype_traits_and_behavior( mtype &mon, const JsonObject &jo, const std::string_view src,
                                     MonsterGenerator &gen )
{
    optional( jo, mon.was_loaded, "status_chance_multiplier", mon.status_chance_multiplier,
              numeric_bound_reader{0.0f, 5.0f}, 1.f );

    optional( jo, mon.was_loaded, "families", mon.families );

    optional( jo, mon.was_loaded, "absorb_ml_per_hp", mon.absorb_ml_per_hp, 250 );
    optional( jo, mon.was_loaded, "split_move_cost", mon.split_move_cost, 200 );
    optional( jo, mon.was_loaded, "absorb_move_cost_per_ml", mon.absorb_move_cost_per_ml, 0.025f );
    optional( jo, mon.was_loaded, "absorb_move_cost_min", mon.absorb_move_cost_min, 1 );
    optional( jo, mon.was_loaded, "absorb_move_cost_max", mon.absorb_move_cost_max, -1 );

    optional( jo, mon.was_loaded, "absorb_material", mon.absorb_material );
    optional( jo, mon.was_loaded, "no_absorb_material", mon.no_absorb_material );

    optional( jo, mon.was_loaded, "bleed_rate", mon.bleed_rate, 100 );

    optional( jo, mon.was_loaded, "petfood", mon.petfood );

    optional( jo, mon.was_loaded, "move_skills", mon.move_skills );

    optional( jo, mon.was_loaded, "vision_day", mon.vision_day, numeric_bound_reader{0}, 40 );
    optional( jo, mon.was_loaded, "vision_night", mon.vision_night, numeric_bound_reader{0}, 1 );

    optional( jo, mon.was_loaded, "regenerates", mon.regenerates, 0 );
    optional( jo, mon.was_loaded, "regenerates_in_dark", mon.regenerates_in_dark, false );
    optional( jo, mon.was_loaded, "regen_morale", mon.regen_morale, false );

    optional( jo, mon.was_loaded, "regeneration_modifiers", mon.regeneration_modifiers,
              weighted_string_id_reader<efftype_id, int> { 1 } );

    optional( jo, mon.was_loaded, "starting_ammo", mon.starting_ammo );
    optional( jo, mon.was_loaded, "luminance", mon.luminance, 0 );
    optional( jo, mon.was_loaded, "revert_to_itype", mon.revert_to_itype, itype_id() );
    optional( jo, mon.was_loaded, "broken_itype", mon.broken_itype, itype_id() );
    optional( jo, mon.was_loaded, "mech_weapon", mon.mech_weapon, itype_id() );
    optional( jo, mon.was_loaded, "mech_str_bonus", mon.mech_str_bonus, 0 );
    optional( jo, mon.was_loaded, "mech_battery", mon.mech_battery, itype_id() );

    optional( jo, mon.was_loaded, "mount_items", mon.mount_items );

    optional( jo, mon.was_loaded, "revive_forms", mon.revive_types );

    optional( jo, mon.was_loaded, "zombify_into", mon.zombify_into, string_id_reader<::mtype> {},
              mtype_id() );

    optional( jo, mon.was_loaded, "fungalize_into", mon.fungalize_into,
              string_id_reader<::mtype> {}, mtype_id() );

    optional( jo, mon.was_loaded, "aggro_character", mon.aggro_character, true );

    optional( jo, mon.was_loaded, "attack_effs", mon.atk_effs );

    optional( jo, mon.was_loaded, "melee_damage", mon.melee_damage );

    optional( jo, mon.was_loaded, "scents_tracked", mon.scents_tracked );
    optional( jo, mon.was_loaded, "scents_ignored", mon.scents_ignored );

    if( jo.has_member( "death_drops" ) ) {
        mon.death_drops =
            item_group::load_item_group( jo.get_member( "death_drops" ), "distribution",
                                         "death_drops for mtype " + mon.id.str() );
    }

    // FIXME: there's code to check if harvest is null, which will never trigger as it defaults to human
    optional( jo, mon.was_loaded, "harvest", mon.harvest, harvest_list_human );

    optional( jo, mon.was_loaded, "dissect", mon.dissect );

    optional( jo, mon.was_loaded, "decay", mon.decay, harvest_id::NULL_ID() );

    optional( jo, mon.was_loaded, "shearing", mon.shearing );

    optional( jo, mon.was_loaded, "speed_description", mon.speed_desc, speed_description_DEFAULT );
    optional( jo, mon.was_loaded, "death_function", mon.mdeath_effect );
    if( const auto handler = jo.get_member_opt( "//ccb_lua_monster_death_handler" ) ) {
        if( handler->has_source_file() ) {
            handler->throw_error( "Monster death handler metadata is reserved for ordered Lua definitions" );
        }
        mon.mdeath_effect.eoc.reset();
        mon.mdeath_effect.lua_platform_mod = std::string( src );
        mon.mdeath_effect.lua_platform_handler = handler->get_string();
    }

    optional( jo, mon.was_loaded, "emit_fields", mon.emit_fields,
              named_pair_reader<emit_id, time_duration> {"emit_id", "delay"} );

    if( jo.has_member( "special_when_hit" ) ) {
        JsonArray jsarr = jo.get_array( "special_when_hit" );
        const auto defense = gen.find_defense( jsarr.get_string( 0 ) );
        if( !defense ) {
            jsarr.throw_error( "Invalid monster defense function" );
        }
        mon.sp_defense = *defense;
        mon.def_chance = jsarr.get_int( 1 );
    } else if( !mon.was_loaded ) {
        mon.sp_defense = &mdefense::none;
        mon.def_chance = 0;
    }

    // this is really gross, and special_attacks + special_attacks_names should be combined into one struct
    if( jo.has_member( "special_attacks" ) ) {
        mon.special_attacks_names.clear();
    }
    optional( jo, mon.was_loaded, "special_attacks", mon.special_attacks,
              special_attacks_reader{mon.special_attacks_names, src, mon.id} );
    // to be extra safe
    for( const std::pair<const std::string, mtype_special_attack> &atk : mon.special_attacks ) {
        if( !atk.second->is_valid_attack() ) {
            jo.throw_error( string_format( "Invalid special attack format for %s", atk.first ) );
        }
    }

    optional( jo, mon.was_loaded, "melee_training_cap", mon.melee_training_cap,
              std::min( mon.melee_skill + 2, MAX_SKILL ) );
    optional( jo, mon.was_loaded, "chat_topics", mon.chat_topics );
}

void load_mtype_upgrades_and_reproduction( mtype &mon, const JsonObject &jo )
{
    // Disable upgrading when JSON contains `"upgrades": false`, but fallback to the
    // normal behavior (including error checking) if "upgrades" is not boolean or not `false`.
    if( jo.has_bool( "upgrades" ) && !jo.get_bool( "upgrades" ) ) {
        mon.upgrade_group = mongroup_id::NULL_ID();
        mon.upgrade_into = mtype_id::NULL_ID();
        mon.upgrades = false;
        mon.upgrade_null_despawn = false;
    } else if( jo.has_member( "upgrades" ) ) {
        JsonObject up = jo.get_object( "upgrades" );
        optional( up, mon.was_loaded, "half_life", mon.half_life, -1 );
        optional( up, mon.was_loaded, "age_grow", mon.age_grow, -1 );
        if( up.has_string( "into_group" ) ) {
            if( up.has_string( "into" ) ) {
                jo.throw_error_at( "upgrades", "Cannot specify both into_group and into." );
            }
            mandatory( up, mon.was_loaded, "into_group", mon.upgrade_group,
                       string_id_reader<::MonsterGroup> {} );
            mon.upgrade_into = mtype_id::NULL_ID();
        } else if( up.has_string( "into" ) ) {
            mandatory( up, mon.was_loaded, "into", mon.upgrade_into, string_id_reader<::mtype> {} );
            mon.upgrade_group = mongroup_id::NULL_ID();
        }
        bool multi = !!mon.upgrade_multi_range;
        optional( up, mon.was_loaded, "multiple_spawns", multi, false );
        if( multi && jo.has_bool( "multiple_spawns" ) ) {
            mandatory( up, mon.was_loaded, "spawn_range", mon.upgrade_multi_range );
        } else if( multi ) {
            optional( up, mon.was_loaded, "spawn_range", mon.upgrade_multi_range );
        } else {
            jo.get_int( "spawn_range", 0 ); // ignore if defined
        }
        optional( up, mon.was_loaded, "despawn_when_null", mon.upgrade_null_despawn, false );
        mon.upgrades = true;
    }

    //Reproduction
    if( jo.has_member( "reproduction" ) ) {
        JsonObject repro = jo.get_object( "reproduction" );
        optional( repro, mon.was_loaded, "baby_count", mon.baby_count, -1 );
        if( repro.has_int( "baby_timer" ) ) {
            mon.baby_timer = time_duration::from_days( repro.get_int( "baby_timer" ) );
        } else if( repro.has_string( "baby_timer" ) ) {
            mon.baby_timer = read_from_json_string<time_duration>( repro.get_member( "baby_timer" ),
                             time_duration::units );
        }

        if( repro.has_object( "baby_type" ) ) {
            JsonObject jo_type = repro.get_object( "baby_type" );
            if( jo_type.has_member( "baby_monster" ) ) {
                mandatory( jo_type, mon.was_loaded, "baby_monster", mon.baby_type.baby_monster );
                mon.baby_type.baby_monster_group = mongroup_id::NULL_ID();
                mon.baby_type.baby_egg = itype_id::NULL_ID();
                mon.baby_type.baby_egg_group = item_group_id::NULL_ID();
            } else if( jo_type.has_member( "baby_monster_group" ) ) {
                mandatory( jo_type, mon.was_loaded, "baby_monster_group", mon.baby_type.baby_monster_group );
                mon.baby_type.baby_monster = mtype_id::NULL_ID();
                mon.baby_type.baby_egg = itype_id::NULL_ID();
                mon.baby_type.baby_egg_group = item_group_id::NULL_ID();
            } else if( jo_type.has_member( "baby_egg" ) ) {
                mandatory( jo_type, mon.was_loaded, "baby_egg", mon.baby_type.baby_egg );
                mon.baby_type.baby_monster = mtype_id::NULL_ID();
                mon.baby_type.baby_monster_group = mongroup_id::NULL_ID();
                mon.baby_type.baby_egg_group = item_group_id::NULL_ID();
            } else if( jo_type.has_member( "baby_egg_group" ) ) {
                mandatory( jo_type, mon.was_loaded, "baby_egg_group", mon.baby_type.baby_egg_group );
                mon.baby_type.baby_monster = mtype_id::NULL_ID();
                mon.baby_type.baby_monster_group = mongroup_id::NULL_ID();
                mon.baby_type.baby_egg = itype_id::NULL_ID();
            }
            if( jo_type.has_member( "baby_monster" ) + jo_type.has_member( "baby_monster_group" ) +
                jo_type.has_member( "baby_egg" ) + jo_type.has_member( "baby_egg_group" ) > 1 ) {
                debugmsg( "Reproduction has more than one baby_type defined, which is prohibited" );
            }
            mon.reproduces = true;
        }
    }

    if( jo.has_member( "baby_flags" ) ) {
        // Because this determines mating season and some monsters have a mating season but not in-game offspring, declare this separately
        mon.baby_flags.clear();
        for( const std::string line : jo.get_array( "baby_flags" ) ) {
            mon.baby_flags.push_back( line );
        }
    }

    if( jo.has_member( "biosignature" ) ) {
        JsonObject biosig = jo.get_object( "biosignature" );
        if( biosig.has_int( "biosig_timer" ) ) {
            mon.biosig_timer = time_duration::from_days( biosig.get_int( "biosig_timer" ) );
        } else if( biosig.has_string( "biosig_timer" ) ) {
            mon.biosig_timer = read_from_json_string<time_duration>( biosig.get_member( "biosig_timer" ),
                               time_duration::units );
        }

        optional( biosig, mon.was_loaded, "biosig_item", mon.biosig_item,
                  string_id_reader<::itype> {}, itype_id::NULL_ID() );
        mon.biosignatures = true;
    }
}
} // namespace

void mtype::load( const JsonObject &jo, const std::string_view src )
{
    MonsterGenerator &gen = MonsterGenerator::generator();

    name.make_plural();
    mandatory( jo, was_loaded, "name", name );

    optional( jo, was_loaded, "description", description );

    optional( jo, was_loaded, "ascii_picture", picture_id );

    // Assign a default "flesh" material to prevent crash (#48988)
    optional( jo, was_loaded, "material", mat, weighted_string_id_reader<material_id, int> {1}, {{{material_flesh, 1}}} );
    mat_portion_total = 0;
    for( const std::pair<const material_id, int> &pr : mat ) {
        mat_portion_total += pr.second;
    }

    optional( jo, was_loaded, "species", species, string_id_reader<::species_type> {} );
    optional( jo, was_loaded, "categories", categories, auto_flags_reader<> {} );

    // See monfaction.cpp
    mandatory( jo, was_loaded, "default_faction", default_faction );

    mandatory( jo, was_loaded, "symbol", sym, unicode_symbol_reader );

    if( was_loaded && jo.has_member( "copy-from" ) && looks_like.empty() ) {
        looks_like = jo.get_string( "copy-from" );
    }
    optional( jo, was_loaded, "looks_like", looks_like, looks_like );

    optional( jo, was_loaded, "bodytype", bodytype );
    optional( jo, was_loaded, "color", color, nc_color_reader{}, c_white );
    optional( jo, was_loaded, "volume", volume, units_bound_reader<units::volume> { 0_ml }, 62499_ml );
    optional( jo, was_loaded, "weight", weight, units_bound_reader<units::mass> { 0_gram },
              81499_gram );

    optional( jo, was_loaded, "phase", phase, make_flag_reader( gen.phase_map, "phase id" ),
              phase_id::SOLID );

    optional( jo, was_loaded, "diff", difficulty_adjustment, numeric_bound_reader<int> {0}, 0 );
    load_mtype_combat_and_armor( *this, jo );

    if( !was_loaded ) {
        weakpoints_deferred.clear();
        weakpoints_deferred_inline.clear();
    }
    weakpoints_deferred_deleted.clear();

    // Load each set of weakpoints.
    // Each subsequent weakpoint set overwrites
    // matching weakpoints from the previous set.
    optional( jo, was_loaded, "weakpoint_sets", weakpoints_deferred, auto_flags_reader<weakpoints_id> {} );
    // Finally, inline weakpoints overwrite
    // any matching weakpoints from the previous sets.
    optional( jo, was_loaded, "weakpoints", weakpoints_deferred_inline, weakpoints_reader{weakpoints_deferred_deleted} );

    load_mtype_traits_and_behavior( *this, jo, src, gen );
    load_mtype_upgrades_and_reproduction( *this, jo );

    optional( jo, was_loaded, "burn_into", burn_into, string_id_reader<::mtype> {},
              mtype_id::NULL_ID() );

    optional( jo, was_loaded, "flags", pre_flags_, string_id_reader<mon_flag> {} );

    // Can't calculate yet - we want all flags first
    if( jo.has_int( "bash_skill" ) ) {
        int skill;
        optional( jo, false, "bash_skill", skill, -1 );
        if( skill <= 0 ) {
            bash_skill = {{{ccb::internal::monstergenerator_split::damage_bash_id(), skill}}};
        }
    } else {
        optional( jo, was_loaded, "bash_skill", bash_skill );
    }

    const auto trigger_reader = enum_flags_reader<mon_trigger> { "monster trigger" };
    optional( jo, was_loaded, "anger_triggers", anger, trigger_reader );
    optional( jo, was_loaded, "placate_triggers", placate, trigger_reader );
    optional( jo, was_loaded, "fear_triggers", fear, trigger_reader );

    if( jo.has_member( "path_settings" ) ) {
        JsonObject jop = jo.get_object( "path_settings" );
        // Here rather than in pathfinding.cpp because we want monster-specific defaults and was_loaded
        optional( jop, was_loaded, "max_dist", path_settings.max_dist, 0 );
        optional( jop, was_loaded, "max_length", path_settings.max_length, -1 );
        optional( jop, was_loaded, "bash_strength", path_settings.bash_strength );
        optional( jop, was_loaded, "allow_open_doors", path_settings.allow_open_doors, false );
        optional( jop, was_loaded, "avoid_traps", path_settings.avoid_traps, false );
        optional( jop, was_loaded, "allow_climb_stairs", path_settings.allow_climb_stairs, true );
        optional( jop, was_loaded, "avoid_sharp", path_settings.avoid_sharp, false );
        optional( jop, was_loaded, "avoid_dangerous_fields", path_settings.avoid_dangerous_fields, false );
    }
}
