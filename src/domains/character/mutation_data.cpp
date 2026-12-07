#include "domains/systems/mod_id_compat.h"
#include "domains/character/mutation.h" // IWYU pragma: associated

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/combat/damage.h"
#include "domains/map/point.h"
#include "domains/character/sleep.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include <algorithm>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/json.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translations.h"
#include "domains/systems/weighted_list.h"
#include "domains/systems/rng.h"

#include "domains/character/mutation_data_split_internal.h"

using trait_reader = string_id_reader<::mutation_branch>;
using flag_reader = string_id_reader<::json_flag>;

namespace
{
generic_factory<mutation_branch> trait_factory( "trait" );
bool finalizing_all_mutations = false;
std::unordered_map<trait_id, std::vector<std::pair<std::string, resistances>>>
deferred_part_type_armor;
} // namespace

generic_factory<mutation_branch> &ccb::domains::registries::mutation_registry()
{
    return trait_factory;
}

template<>
const mutation_branch &string_id<mutation_branch>::obj() const
{
    return trait_factory.obj( *this );
}

template<>
bool string_id<mutation_branch>::is_valid() const
{
    return trait_factory.is_valid( *this );
}


static mut_attack load_mutation_attack( const JsonObject &jo )
{
    mut_attack ret;
    jo.read( "attack_text_u", ret.attack_text_u );
    jo.read( "attack_text_npc", ret.attack_text_npc );
    jo.read( "required_mutations", ret.required_mutations );
    jo.read( "blocker_mutations", ret.blocker_mutations );
    jo.read( "hardcoded_effect", ret.hardcoded_effect );

    if( jo.has_string( "body_part" ) ) {
        ret.bp = bodypart_str_id( jo.get_string( "body_part" ) );
    }

    jo.read( "chance", ret.chance );

    optional( jo, false, "base_damage", ret.base_damage );
    optional( jo, false, "strength_damage", ret.strength_damage );

    if( ret.attack_text_u.empty() || ret.attack_text_npc.empty() ) {
        jo.throw_error( "Attack message unset" );
    }

    if( !ret.hardcoded_effect && ret.base_damage.empty() && ret.strength_damage.empty() ) {
        jo.throw_error( "Damage unset" );
    } else if( ret.hardcoded_effect && ( !ret.base_damage.empty() || !ret.strength_damage.empty() ) ) {
        jo.throw_error( "Damage and hardcoded effect are both set (must be one, not both)" );
    }

    if( ret.chance <= 0 ) {
        jo.throw_error( "Chance of procing must be set and positive" );
    }

    return ret;
}

static social_modifiers load_mutation_social_mods( const JsonObject &jo )
{
    social_modifiers ret;
    jo.read( "lie", ret.lie );
    jo.read( "persuade", ret.persuade );
    jo.read( "intimidate", ret.intimidate );
    return ret;
}

void mutation_branch::load_trait( const JsonObject &jo, const std::string &src )
{
    trait_factory.load( jo, src );
}

mut_transform::mut_transform() = default;

bool mut_transform::load( const JsonObject &jsobj, std::string_view member )
{
    JsonObject j = jsobj.get_object( member );

    optional( j, false, "target", target );
    optional( j, false, "msg_transform", msg_transform );
    optional( j, false, "active", active, false );
    optional( j, false, "safe", safe, false );
    optional( j, false, "moves", moves, 0 );

    return true;
}

mut_personality_score::mut_personality_score() = default;

bool mut_personality_score::load( const JsonObject &jsobj, std::string_view member )
{
    JsonObject j = jsobj.get_object( member );

    optional( j, false, "min_aggression", min_aggression, NPC_PERSONALITY_MIN );
    optional( j, false, "max_aggression", max_aggression, NPC_PERSONALITY_MAX );
    optional( j, false, "min_bravery", min_bravery, NPC_PERSONALITY_MIN );
    optional( j, false, "max_bravery", max_bravery, NPC_PERSONALITY_MAX );
    optional( j, false, "min_collector", min_collector, NPC_PERSONALITY_MIN );
    optional( j, false, "max_collector", max_collector, NPC_PERSONALITY_MAX );
    optional( j, false, "min_altruism", min_altruism, NPC_PERSONALITY_MIN );
    optional( j, false, "max_altruism", max_altruism, NPC_PERSONALITY_MAX );

    return true;
}

void reflex_activation_data::load( const JsonObject &jsobj )
{
    read_condition( jsobj, "condition", trigger, false );
    if( jsobj.has_object( "msg_on" ) ) {
        JsonObject jo = jsobj.get_object( "msg_on" );
        optional( jo, was_loaded, "text", msg_on.first );
        std::string tmp_rating;
        optional( jo, was_loaded, "rating", tmp_rating, "neutral" );
        msg_on.second = io::string_to_enum<game_message_type>( tmp_rating );
    }
    if( jsobj.has_object( "msg_off" ) ) {
        JsonObject jo = jsobj.get_object( "msg_off" );
        optional( jo, was_loaded, "text", msg_off.first );
        std::string tmp_rating;
        optional( jo, was_loaded, "rating", tmp_rating, "neutral" );
        msg_off.second = io::string_to_enum<game_message_type>( tmp_rating );
    }
}

void reflex_activation_data::deserialize( const JsonObject &jo )
{
    load( jo );
}

void trait_and_var::deserialize( const JsonValue &jv )
{
    if( jv.test_string() ) {
        jv.read( trait );
    } else {
        JsonObject jo = jv.get_object();
        jo.read( "trait", trait );
        jo.read( "variant", variant );
    }
}

void trait_and_var::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "trait", trait );
    jsout.member( "variant", variant );

    jsout.end_object();
}

std::string trait_and_var::name() const
{
    return trait->name( variant );
}

std::string trait_and_var::desc() const
{
    return trait->desc( variant );
}

void mutation_variant::load( const JsonObject &jo )
{
    mandatory( jo, false, "id", id );
    mandatory( jo, false, "name", alt_name );
    mandatory( jo, false, "description", alt_description );

    optional( jo, false, "append_desc", append_desc );
    optional( jo, false, "weight", weight );
}

void mutation_variant::deserialize( const JsonObject &jo )
{
    load( jo );
}

namespace
{

void load_mutation_relations_and_effects( mutation_branch &mut, const JsonObject &jo,
        std::string_view src )
{
    optional( jo, mut.was_loaded, "threshold", mut.threshold, false );
    optional( jo, mut.was_loaded, "threshold_substitutes", mut.threshold_substitutes );
    optional( jo, mut.was_loaded, "strict_threshreq", mut.strict_threshreq );
    optional( jo, mut.was_loaded, "profession", mut.profession, false );
    optional( jo, mut.was_loaded, "debug", mut.debug, false );
    optional( jo, mut.was_loaded, "player_display", mut.player_display, true );
    optional( jo, mut.was_loaded, "vanity", mut.vanity, false );
    optional( jo, mut.was_loaded, "dummy", mut.dummy, false );

    for( JsonArray pair : jo.get_array( "vitamin_rates" ) ) {
        mut.vitamin_rates.emplace( vitamin_id( pair.get_string( 0 ) ),
                                   time_duration::from_turns( pair.get_int( 1 ) ) );
    }

    for( JsonArray pair : jo.get_array( "vitamins_absorb_multi" ) ) {
        std::map<vitamin_id, double> vit;
        // fill the inner map with vitamins
        for( JsonArray vitamins : pair.get_array( 1 ) ) {
            vit.emplace( vitamin_id( vitamins.get_string( 0 ) ), vitamins.get_float( 1 ) );
        }
        // assign the inner vitamin map to the material_id key
        mut.vitamin_absorb_multi.emplace( material_id( pair.get_string( 0 ) ), vit );
    }

    optional( jo, mut.was_loaded, "scent_intensity", mut.scent_intensity, std::nullopt );
    optional( jo, mut.was_loaded, "scent_type", mut.scent_typeid, std::nullopt );
    optional( jo, mut.was_loaded, "ignored_by", mut.ignored_by );
    optional( jo, mut.was_loaded, "empathize_with", mut.empathize_with );
    optional( jo, mut.was_loaded, "no_empathize_with", mut.no_empathize_with );
    optional( jo, mut.was_loaded, "can_only_eat", mut.can_only_eat );
    optional( jo, mut.was_loaded, "can_only_heal_with", mut.can_only_heal_with );
    optional( jo, mut.was_loaded, "can_heal_with", mut.can_heal_with );
    optional( jo, mut.was_loaded, "activation_msg", mut.activation_msg,
              to_translation( "You activate your %s." ) );

    optional( jo, mut.was_loaded, "provided_qualities", mut.provided_qualities );

    optional( jo, mut.was_loaded, "allowed_category", mut.allowed_category );

    if( jo.has_object( "social_modifiers" ) ) {
        JsonObject sm = jo.get_object( "social_modifiers" );
        mut.social_mods = load_mutation_social_mods( sm );
    }

    optional( jo, mut.was_loaded, "prereqs", mut.prereqs, trait_reader{} );
    optional( jo, mut.was_loaded, "prereqs2", mut.prereqs2, trait_reader{} );
    optional( jo, mut.was_loaded, "threshreq", mut.threshreq, trait_reader{} );
    optional( jo, mut.was_loaded, "cancels", mut.cancels, trait_reader{} );
    optional( jo, mut.was_loaded, "changes_to", mut.replacements, trait_reader{} );
    optional( jo, mut.was_loaded, "leads_to", mut.additions, trait_reader{} );
    optional( jo, mut.was_loaded, "flags", mut.flags, flag_reader{} );
    optional( jo, mut.was_loaded, "active_flags", mut.active_flags, flag_reader{} );
    optional( jo, mut.was_loaded, "inactive_flags", mut.inactive_flags, flag_reader{} );
    optional( jo, mut.was_loaded, "types", mut.types, string_reader{} );

    for( JsonArray pair : jo.get_array( "moncams" ) ) {
        mut.moncams.insert( std::pair<mtype_id, int>( mtype_id( pair.get_string( 0 ) ), pair.get_int( 1 ) ) );
    }

    for( const char *key : {
             "activated_eocs", "processed_eocs", "deactivated_eocs"
         } ) {
        if( jo.has_member( key ) ) {
            static_cast<void>( jo.get_member( key ) );
        }
    }

    optional( jo, mut.was_loaded, "activated_is_setup", mut.activated_is_setup, false );
    if( jo.has_member( "//ccb_lua_mutation_lifecycle" ) ) {
        ccb::sim::scripting::active_domain_script_port().bind_ordered_mutation_lifecycle( mut, jo, src );
    }

    int enchant_num = 0;
    for( JsonValue jv : jo.get_array( "enchantments" ) ) {
        std::string enchant_name = "INLINE_ENCH_" + mut.id.str() + "_" + std::to_string( enchant_num++ );
        mut.enchantments.push_back( enchantment::load_inline_enchantment( jv, src, enchant_name ) );
    }

    optional( jo, mut.was_loaded, "comfort", mut.comfort );

    for( const std::string s : jo.get_array( "no_cbm_on_bp" ) ) {
        mut.no_cbm_on_bp.emplace( s );
    }

    optional( jo, mut.was_loaded, "category", mut.category,
              string_id_reader<mutation_category_trait> {} );

    for( JsonArray ja : jo.get_array( "spells_learned" ) ) {
        const spell_id sp( ja.next_string() );
        mut.spells_learned.emplace( sp, ja.next_int() );
    }
}

void load_mutation_body_and_combat_modifiers(
    mutation_branch &mut, const JsonObject &jo,
    std::map<bodypart_str_id, int> &bionic_slot_bonuses )
{
    for( JsonArray ja : jo.get_array( "craft_skill_bonus" ) ) {
        const skill_id skid( ja.next_string() );
        mut.craft_skill_bonus.emplace( skid, ja.next_int() );
    }

    for( JsonArray ja : jo.get_array( "lumination" ) ) {
        const bodypart_str_id bp = bodypart_str_id( ja.next_string() );
        mut.lumination.emplace( bp, static_cast<float>( ja.next_float() ) );
    }

    for( JsonArray ja : jo.get_array( "anger_relations" ) ) {
        const species_id spe = species_id( ja.next_string() );
        mut.anger_relations.emplace( spe, ja.next_int() );
    }

    for( JsonObject wp : jo.get_array( "wet_protection" ) ) {
        int ignored = wp.get_int( "ignored", 0 );
        int neutral = wp.get_int( "neutral", 0 );
        int good = wp.get_int( "good", 0 );
        tripoint protect = tripoint( ignored, neutral, good );
        mut.protection[bodypart_str_id( wp.get_string( "part" ) )] = protect;
    }

    for( JsonArray ea : jo.get_array( "encumbrance_always" ) ) {
        const bodypart_str_id bp = bodypart_str_id( ea.next_string() );
        const int enc = ea.next_int();
        mut.encumbrance_always[bp] = enc;
    }

    for( JsonArray ec : jo.get_array( "encumbrance_covered" ) ) {
        const bodypart_str_id bp = bodypart_str_id( ec.next_string() );
        int enc = ec.next_int();
        mut.encumbrance_covered[bp] = enc;
    }

    for( JsonMember ema : jo.get_object( "encumbrance_multiplier_always" ) ) {
        const bodypart_str_id &bp = bodypart_str_id( ema.name() );
        mut.encumbrance_multiplier_always[bp] = ema.get_float();
    }

    for( const std::string line : jo.get_array( "restricts_gear" ) ) {
        bodypart_str_id bp( line );
        if( bp.is_valid() ) {
            mut.restricts_gear.insert( bp );
        } else {
            mut.restricts_gear_subparts.insert( sub_bodypart_str_id( line ) );
        }
    }

    for( const std::string line : jo.get_array( "remove_rigid" ) ) {
        bodypart_str_id bp( line );
        if( bp.is_valid() ) {
            mut.remove_rigid.insert( bp );
        } else {
            mut.remove_rigid_subparts.insert( sub_bodypart_str_id( line ) );
        }
    }

    for( const std::string line : jo.get_array( "allowed_items" ) ) {
        mut.allowed_items.insert( flag_id( line ) );
    }

    if( !mut.was_loaded ) {
        deferred_part_type_armor.erase( mut.id );
    } else if( jo.has_string( "copy-from" ) ) {
        const trait_id parent_id( jo.get_string( "copy-from" ) );
        if( parent_id != mut.id ) {
            deferred_part_type_armor.erase( mut.id );
            const auto parent_it = deferred_part_type_armor.find( parent_id );
            if( parent_it != deferred_part_type_armor.end() ) {
                deferred_part_type_armor[mut.id] = parent_it->second;
            }
        }
    }

    for( JsonObject ao : jo.get_array( "armor" ) ) {
        std::set<std::string> ignored_by_resist = { "part_types", "parts" };
        const resistances res = load_resistances_instance( ao, ignored_by_resist );
        // Defer part_types expansion until finalize_all() so body parts loaded
        // later (e.g., via Lua Platform content) are present.
        for( const std::string &type_string : ao.get_tags( "part_types" ) ) {
            deferred_part_type_armor[mut.id].emplace_back( type_string, res );
        }
        // Set damage resistances for specific body parts
        for( const std::string &part_string : ao.get_tags( "parts" ) ) {
            mut.armor[bodypart_str_id( part_string )] += res;
        }
    }

    for( const JsonValue jv : jo.get_array( "integrated_armor" ) ) {
        mut.integrated_armor.emplace_back( jv );
    }

    for( JsonMember member : jo.get_object( "bionic_slot_bonuses" ) ) {
        bionic_slot_bonuses[bodypart_str_id( member.name() )] = member.get_int();
    }

    if( jo.has_array( "attacks" ) ) {
        for( JsonObject ao : jo.get_array( "attacks" ) ) {
            mut.attacks_granted.emplace_back( load_mutation_attack( ao ) );
        }
    } else if( jo.has_object( "attacks" ) ) {
        JsonObject attack = jo.get_object( "attacks" );
        mut.attacks_granted.emplace_back( load_mutation_attack( attack ) );
    }
}

} // namespace

void mutation_branch::load( const JsonObject &jo, std::string_view src )
{
    mandatory( jo, was_loaded, "name", raw_name );
    mandatory( jo, was_loaded, "description", raw_desc );
    mandatory( jo, was_loaded, "points", points );

    optional( jo, was_loaded, "vitamin_cost", vitamin_cost, 100 );
    optional( jo, was_loaded, "visibility", visibility, 0 );
    optional( jo, was_loaded, "ugliness", ugliness, 0 );
    optional( jo, was_loaded, "starting_trait", startingtrait, false );
    optional( jo, was_loaded, "chargen_allow_npc", chargen_allow_npc, true );
    optional( jo, was_loaded, "random_start_allowed", random_start_allowed, true );
    optional( jo, was_loaded, "mixed_effect", mixed_effect, false );
    optional( jo, was_loaded, "active", activated, false );
    optional( jo, was_loaded, "starts_active", starts_active, false );
    optional( jo, was_loaded, "destroys_gear", destroys_gear, false );
    optional( jo, was_loaded, "allow_soft_gear", allow_soft_gear, false );
    optional( jo, was_loaded, "cost", cost, 0 );
    optional( jo, was_loaded, "time", cooldown, 0_turns );
    optional( jo, was_loaded, "kcal", hunger, false );
    optional( jo, was_loaded, "thirst", thirst, false );
    optional( jo, was_loaded, "sleepiness", sleepiness, false );
    optional( jo, was_loaded, "mana", mana, false );
    optional( jo, was_loaded, "stamina", stamina, false );
    optional( jo, was_loaded, "valid", valid, true );
    optional( jo, was_loaded, "purifiable", purifiable, true );

    std::vector<mutation_variant> _variants;
    optional( jo, was_loaded, "variants", _variants );
    for( mutation_variant &var : _variants ) {
        var.parent = id;
        variants.emplace( var.id, var );
    }

    if( jo.has_object( "override_look" ) ) {
        JsonObject jv = jo.get_object( "override_look" );
        std::string override_look_id;
        std::string override_look_tile_category;
        mandatory( jv, was_loaded, "id", override_look_id );
        mandatory( jv, was_loaded, "tile_category", override_look_tile_category );
        override_look.emplace( override_look_id, override_look_tile_category );
    }
    if( jo.has_object( "spawn_item" ) ) {
        JsonObject si = jo.get_object( "spawn_item" );
        optional( si, was_loaded, "type", spawn_item );
        optional( si, was_loaded, "message", raw_spawn_item_message );
    }
    if( jo.has_object( "ranged_mutation" ) ) {
        JsonObject si = jo.get_object( "ranged_mutation" );
        optional( si, was_loaded, "type", ranged_mutation );
        optional( si, was_loaded, "message", raw_ranged_mutation_message );
    }
    if( jo.has_object( "transform" ) ) {
        transform = cata::make_value<mut_transform>();
        transform->load( jo, "transform" );
    }
    if( jo.has_object( "personality_score" ) ) {
        personality_score = cata::make_value<mut_personality_score>();
        personality_score->load( jo, "personality_score" );
    }

    optional( jo, was_loaded, "triggers", trigger_list );
    optional( jo, was_loaded, "initial_ma_styles", initial_ma_styles );

    if( jo.has_array( "bodytemp_modifiers" ) ) {
        JsonArray bodytemp_array = jo.get_array( "bodytemp_modifiers" );
        bodytemp_min = units::from_legacy_bodypart_temp_delta( bodytemp_array.get_int( 0 ) );
        bodytemp_max = units::from_legacy_bodypart_temp_delta( bodytemp_array.get_int( 1 ) );
    }

    load_mutation_relations_and_effects( *this, jo, src );
    load_mutation_body_and_combat_modifiers( *this, jo, bionic_slot_bonuses );
}

int mutation_branch::bionic_slot_bonus( const bodypart_str_id &part ) const
{
    const auto iter = bionic_slot_bonuses.find( part );
    if( iter == bionic_slot_bonuses.end() ) {
        return 0;
    } else {
        return iter->second;
    }
}

void mutation_branch::set_platform_text( const std::string &name,
        const std::string &description )
{
    set_platform_text( no_translation( name ), no_translation( description ) );
}

void mutation_branch::set_platform_text( translation name, translation description )
{
    raw_name = std::move( name );
    raw_desc = std::move( description );
}

void mutation_branch::set_platform_spawn_item( const std::string &item,
        const std::string &message )
{
    set_platform_spawn_item( item, no_translation( message ) );
}

void mutation_branch::set_platform_spawn_item( const std::string &item, translation message )
{
    spawn_item = itype_id( item );
    raw_spawn_item_message = std::move( message );
}

void mutation_branch::set_platform_ranged_mutation( const std::string &item,
        const std::string &message )
{
    set_platform_ranged_mutation( item, no_translation( message ) );
}

void mutation_branch::set_platform_ranged_mutation( const std::string &item,
        translation message )
{
    ranged_mutation = itype_id( item );
    raw_ranged_mutation_message = std::move( message );
}

void mutation_branch::set_platform_bionic_slot_bonus( const bodypart_str_id &part,
        const int amount )
{
    bionic_slot_bonuses[part] = amount;
}

std::string mutation_branch::spawn_item_message() const
{
    return raw_spawn_item_message.translated();
}

std::string mutation_branch::ranged_mutation_message() const
{
    return raw_ranged_mutation_message.translated();
}

std::string mutation_branch::name( const std::string &variant ) const
{
    auto variter = variants.find( variant );
    if( variant.empty() || variter == variants.end() ) {
        return raw_name.translated();
    }

    return variter->second.alt_name.translated();
}

std::string mutation_branch::desc( const std::string &variant ) const
{
    auto variter = variants.find( variant );
    if( variant.empty() || variter == variants.end() ) {
        return raw_desc.translated();
    }

    if( variter->second.append_desc ) {
        return string_format( "%s  %s", raw_desc.translated(),
                              variter->second.alt_description.translated() );
    }
    return variter->second.alt_description.translated();
}

const mutation_variant *mutation_branch::pick_variant(
    const ccb::sim::WorldRuntime *world ) const
{
    weighted_int_list<const mutation_variant *> options;
    for( const std::pair<const std::string, mutation_variant> &cur : variants ) {
        options.add( &cur.second, cur.second.weight );
    }

    const mutation_variant **picked = options.pick( ccb::sim::random::bits( world ) );

    if( picked == nullptr ) {
        return nullptr;
    }
    return *picked;
}

const mutation_variant *mutation_branch::variant( const std::string &id ) const
{
    auto iter = variants.find( id );
    if( id.empty() || iter == variants.end() ) {
        return nullptr;
    }

    return &iter->second;
}

const mutation_variant *mutation_branch::pick_variant_menu(
    ccb::sim::WorldRuntime *const world ) const
{
    if( variants.empty() ) {
        return nullptr;
    }
    std::vector<const mutation_variant *> options;
    options.reserve( variants.size() );
    for( const std::pair<const std::string, mutation_variant> &var : variants ) {
        options.emplace_back( &var.second );
    }
    std::vector<ccb::protocol::ChoiceOption> menu_opts;
    menu_opts.reserve( options.size() );
    for( const mutation_variant *var : options ) {
        menu_opts.push_back( { var->id, name( var->id ), true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::select_one(
                    "mutation_branch::pick_variant_menu",
                    string_format( _( "Pick variant for: %s" ), name() ),
                    std::move( menu_opts ), false ) );
    if( ans == nullptr ) {
        if( world != nullptr && ccb::sim::active_choice_session( world ) != nullptr ) {
            return nullptr;
        }
        return options.front();
    }
    if( ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<size_t>( *ans->selected_index ) >= options.size() ) {
        return options.front();
    }

    return options[*ans->selected_index];
}

const std::vector<mutation_branch> &mutation_branch::get_all()
{
    return trait_factory.get_all();
}

void mutation_branch::reset_all()
{
    trait_factory.reset();
    deferred_part_type_armor.clear();
    ccb::internal::mutation_data_split::reset_trait_groups_and_blacklist();
}

void mutation_branch::finalize()
{
    const auto reconcile_subparts = []( std::set<bodypart_str_id> &parts,
    std::set<sub_bodypart_str_id> &subparts ) {
        for( auto it = subparts.begin(); it != subparts.end(); ) {
            const bodypart_str_id bp( it->str() );
            if( bp.is_valid() ) {
                parts.insert( bp );
                it = subparts.erase( it );
            } else {
                ++it;
            }
        }
    };
    reconcile_subparts( restricts_gear, restricts_gear_subparts );
    reconcile_subparts( remove_rigid, remove_rigid_subparts );
    if( finalizing_all_mutations ) {
        const auto it = deferred_part_type_armor.find( id );
        if( it != deferred_part_type_armor.end() ) {
            for( const auto &[type_string, res] : it->second ) {
                for( const body_part_type &bp : body_part_type::get_all() ) {
                    if( type_string == "ALL" ) {
                        armor[bp.id] += res;
                    } else if( bp.limbtypes.count( io::string_to_enum<bp_type>( type_string ) ) > 0 ) {
                        armor[bp.id] += res * bp.limbtypes.at( io::string_to_enum<bp_type>( type_string ) );
                    }
                }
            }
            deferred_part_type_armor.erase( it );
        }
    }
    for( auto &armr : armor ) {
        finalize_damage_map( armr.second.resist_vals );
    }
}

void mutation_branch::finalize_all()
{
    restore_on_out_of_scope restore_finalizing( finalizing_all_mutations );
    finalizing_all_mutations = true;
    trait_factory.finalize();
    ccb::domains::registries::refresh_mutation_registry_cache();
    finalize_trait_blacklist();
}
