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

static const spell_id spell_pseudo_dormant_trap_setup( "pseudo_dormant_trap_setup" );

namespace
{
int finalize_mtype_armor_and_difficulty( mtype &mon )
{
    finalize_damage_map( mon.armor.resist_vals, true );
    if( mon.armor_proportional.has_value() ) {
        finalize_damage_map( mon.armor_proportional->resist_vals, false, 1.f );
        for( std::pair<const damage_type_id, float> &dt : mon.armor.resist_vals ) {
            const auto iter = mon.armor_proportional->resist_vals.find( dt.first );
            if( iter != mon.armor_proportional->resist_vals.end() ) {
                dt.second *= iter->second;
            }
        }
    }
    if( mon.armor_relative.has_value() ) {
        finalize_damage_map( mon.armor_relative->resist_vals, false, 0.f );
        for( std::pair<const damage_type_id, float> &dt : mon.armor.resist_vals ) {
            const auto iter = mon.armor_relative->resist_vals.find( dt.first );
            if( iter != mon.armor_relative->resist_vals.end() ) {
                dt.second += iter->second;
            }
        }
    }

    float melee_dmg_total = mon.melee_damage.total_damage();
    float armor_diff = 3.0f;
    for( const auto &dt : mon.armor.resist_vals ) {
        if( dt.first->mon_difficulty ) {
            armor_diff += dt.second;
        }
    }
    std::unordered_set<std::string> blacklisted_specials{
        "PARROT", "PARROT_AT_DANGER", "GRAZE", "EAT_CROP", "EAT_FOOD", "EAT_CARRION"
    };
    int special_attacks_diff = 0;
    for( const auto &special : mon.special_attacks ) {
        if( !blacklisted_specials.count( special.first ) ) {
            special_attacks_diff++;
        }
    }
    int difficulty = ( mon.melee_skill + 1 ) * mon.melee_dice * ( melee_dmg_total + mon.melee_sides ) *
                     0.04 + ( mon.sk_dodge + 1 ) * armor_diff * 0.04 +
                     ( mon.get_difficulty_adjustment() + special_attacks_diff + 8 * mon.emit_fields.size() );
    difficulty *= ( mon.hp + mon.speed - mon.attack_cost + ( mon.morale + mon.agro ) * 0.1 ) * 0.01
                  + ( mon.vision_day + 2 * mon.vision_night ) * 0.01;
    return std::max( 1, difficulty );
}
} // namespace

void MonsterGenerator::finalize_mtypes()
{
    mon_templates->finalize();
    std::vector<mtype> extra_mtypes;
    for( const mtype &elem : mon_templates->get_all() ) {
        mtype &mon = const_cast<mtype &>( elem );

        for( auto &entry : mon.special_attacks ) {
            entry.second->resolve_deferred_attack(
            [&]( const mattack_id &lookup_id ) -> const mtype_special_attack * {
                const auto prototype = attack_map.find( lookup_id );
                return prototype == attack_map.end() ? nullptr : &prototype->second;
            },
            [&]( const JsonObject &obj, const std::string &src_name ) {
                return create_actor( obj, src_name );
            },
            entry.second );
        }

        if( !mon.default_faction.is_valid() ) {
            debugmsg( "Monster type '%s' has invalid default_faction: '%s'. "
                      "Add this faction to json as MONSTER_FACTION type.",
                      mon.id.str(), mon.default_faction.str() );
        }

        mon.flags.clear();
        for( const mon_flag_str_id &mf : mon.pre_flags_ ) {
            mon.flags.emplace( mf );
        }

        apply_species_attributes( mon );
        validate_species_ids( mon );
        mon.size = ccb::internal::monstergenerator_split::volume_to_size( mon.volume );

        // adjust for worldgen difficulty parameters
        const options_manager *const opts = DynamicDataLoader::get_instance().options();
        mon.speed *= options_manager::get_option<int>( opts, "MONSTER_SPEED" )      / 100.0;
        mon.hp    *= options_manager::get_option<int>( opts, "MONSTER_RESILIENCE" ) / 100.0;

        ccb::internal::monstergenerator_split::apply_monster_adjustments( mon );

        if( mon.bash_skill.empty() ) {
            mon.bash_skill = ccb::internal::monstergenerator_split::calc_bash_skill( mon );
        }

        mon.difficulty = finalize_mtype_armor_and_difficulty( mon );

        if( mon.status_chance_multiplier < 0 ) {
            mon.status_chance_multiplier = 0;
        }

        // Check if trap_ids are valid
        for( trap_str_id trap_avoid_id : mon.trap_avoids ) {
            if( !trap_avoid_id.is_valid() ) {
                debugmsg( "Invalid trap '%s'", trap_avoid_id.str() );
            }
        }

        // Lower bound for hp scaling
        mon.hp = std::max( mon.hp, 1 );

        //If the result monster is blacklisted no need to have the original monster look like it can revive
        if( !mon.zombify_into.is_empty() &&
            MonsterGroupManager::monster_is_blacklisted( mon.zombify_into ) ) {
            mon.zombify_into = mtype_id();
        }

        ccb::internal::monstergenerator_split::build_behavior_tree( mon );
        finalize_pathfinding_settings( mon );

        mon.mdeath_effect.has_effect = mon.mdeath_effect.sp.is_valid();

        mon.weakpoints.clear();
        for( const weakpoints_id &wpset : mon.weakpoints_deferred ) {
            mon.weakpoints.add_from_set( wpset, true );
        }
        if( !mon.weakpoints_deferred_inline.weakpoint_list.empty() ) {
            mon.weakpoints_deferred_inline.finalize();
            mon.weakpoints.add_from_set( mon.weakpoints_deferred_inline, true );
        }
        for( const std::string &wp_del : mon.weakpoints_deferred_deleted ) {
            for( auto iter = mon.weakpoints.weakpoint_list.begin();
                 iter != mon.weakpoints.weakpoint_list.end(); ) {
                if( iter->id == wp_del ) {
                    iter = mon.weakpoints.weakpoint_list.erase( iter );
                } else {
                    iter++;
                }
            }
        }
        mon.weakpoints.finalize();

        // check lastly to make extra fake monsters.
        if( mon.has_flag( mon_flag_GEN_DORMANT ) ) {
            extra_mtypes.push_back( generate_fake_pseudo_dormant_monster( mon ) );
        }
    }

    refresh_hallucination_monsters();

    // now add the fake monsters to the mon_templates
    for( mtype &mon : extra_mtypes ) {
        mon_templates->insert( mon );
    }
}

void MonsterGenerator::finalize_lua_first_mtype_if_ready( mtype &mon,
        const bool data_is_finalized )
{
    if( !data_is_finalized ) {
        return;
    }

    mon.flags.clear();
    for( const mon_flag_str_id &flag : mon.pre_flags_ ) {
        mon.flags.emplace( flag );
    }
    apply_species_attributes( mon );
    validate_species_ids( mon );
    mon.size = ccb::internal::monstergenerator_split::volume_to_size( mon.volume );

    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    mon.speed *= options_manager::get_option<int>( opts, "MONSTER_SPEED" ) / 100.0;
    mon.hp *= options_manager::get_option<int>( opts, "MONSTER_RESILIENCE" ) / 100.0;
    ccb::internal::monstergenerator_split::apply_monster_adjustments( mon );

    if( mon.bash_skill.empty() ) {
        mon.bash_skill = ccb::internal::monstergenerator_split::calc_bash_skill( mon );
    }
    finalize_damage_map( mon.armor.resist_vals, true );

    const float melee_damage_total = mon.melee_damage.total_damage();
    float armor_difficulty = 3.0f;
    for( const auto &[damage_id, value] : mon.armor.resist_vals ) {
        if( damage_id->mon_difficulty ) {
            armor_difficulty += value;
        }
    }
    static const std::unordered_set<std::string> difficulty_exempt_attacks = {
        "PARROT", "PARROT_AT_DANGER", "GRAZE", "EAT_CROP", "EAT_FOOD", "EAT_CARRION"
    };
    int special_attack_difficulty = 0;
    for( const auto &[id, attack] : mon.special_attacks ) {
        static_cast<void>( attack );
        if( difficulty_exempt_attacks.count( id ) == 0 ) {
            ++special_attack_difficulty;
        }
    }
    mon.difficulty = ( mon.melee_skill + 1 ) * mon.melee_dice *
                     ( melee_damage_total + mon.melee_sides ) * 0.04 +
                     ( mon.sk_dodge + 1 ) * armor_difficulty * 0.04 +
                     ( mon.get_difficulty_adjustment() + special_attack_difficulty +
                       8 * mon.emit_fields.size() );
    mon.difficulty *=
        ( mon.hp + mon.speed - mon.attack_cost + ( mon.morale + mon.agro ) * 0.1 ) * 0.01 +
        ( mon.vision_day + 2 * mon.vision_night ) * 0.01;
    mon.difficulty = std::max( 1, mon.difficulty );
    mon.status_chance_multiplier = std::max( 0.0f, mon.status_chance_multiplier );
    mon.hp = std::max( mon.hp, 1 );

    ccb::internal::monstergenerator_split::build_behavior_tree( mon );
    finalize_pathfinding_settings( mon );
    mon.mdeath_effect.has_effect = mon.mdeath_effect.sp.is_valid();

    mon.weakpoints.clear();
    for( const weakpoints_id &set : mon.weakpoints_deferred ) {
        mon.weakpoints.add_from_set( set, true );
    }
    mon.weakpoints.finalize();
}

void MonsterGenerator::refresh_hallucination_monsters()
{
    hallucination_monsters.clear();
    for( const mtype &mon : mon_templates->get_all() ) {
        if( !mon.has_flag( mon_flag_NOT_HALLUCINATION ) ) {
            hallucination_monsters.push_back( mon.id );
        }
    }
}

void MonsterGenerator::refresh_behavior_goals()
{
    for( mtype &mon : mon_templates->get_all_mod() ) {
        mon.rebuild_goals();
    }
}

mtype MonsterGenerator::generate_fake_pseudo_dormant_monster( const mtype &mon )
{

    // this is what we are trying to build. Example for mon_zombie
    //{
    //    "id": "pseudo_dormant_mon_zombie",
    //        "type" : "MONSTER",
    //        "name" : { "str": "zombie" },
    //        "description" : "Fake zombie used for spawning dormant zombies.  If you see this, open an issue on github.",
    //        "copy-from" : "mon_zombie",
    //        "looks_like" : "corpse_mon_zombie",
    //        "hp" : 5,
    //        "speed" : 1,
    //        "flags" : ["FILTHY", "REVIVES", "DORMANT", "QUIETDEATH"] ,
    //        "zombify_into" : "mon_zombie",
    //        "special_attacks" : [
    //    {
    //        "id": "pseudo_dormant_trap_setup_attk",
    //            "type" : "spell",
    //            "spell_data" : { "id": "pseudo_dormant_trap_setup", "hit_self" : true },
    //            "cooldown" : 1,
    //            "allow_no_target" : true,
    //            "monster_message" : ""
    //    }
    //        ]
    //},
    mtype fake_mon = mtype( mon );
    fake_mon.id = mtype_id( "pseudo_dormant_" + mon.id.str() );
    // allowed (optional) flags: [ "FILTHY" ],
    // delete all others.
    // then add [ "DORMANT", "QUIETDEATH", "REVIVES", "REVIVES_HEALTHY" ]
    bool has_filthy = fake_mon.has_flag( mon_flag_FILTHY );
    fake_mon.flags.clear();
    fake_mon.flags.emplace( mon_flag_DORMANT );
    fake_mon.flags.emplace( mon_flag_QUIETDEATH );
    fake_mon.flags.emplace( mon_flag_REVIVES );
    fake_mon.flags.emplace( mon_flag_REVIVES_HEALTHY );
    if( has_filthy ) {
        fake_mon.flags.emplace( mon_flag_FILTHY );
    }

    // zombify into the original mon
    fake_mon.zombify_into = mon.id;
    // looks like "corpse" + original mon
    fake_mon.looks_like = "corpse_" + mon.id.str();
    // disable upgrades - pseudo-dormant monsters exist briefly and must not
    // change type before they fire their dormant trap setup attack
    fake_mon.upgrades = false;
    // just in case, clear the upgrade targets too
    fake_mon.upgrade_into = mtype_id::NULL_ID();
    fake_mon.upgrade_group = mongroup_id::NULL_ID();
    // set the hp to 5
    fake_mon.hp = 5;
    // set the speed to 1
    fake_mon.speed = 1;
    // now ensure that monster will always die instantly. Nuke all resistances and dodges.
    // before this monsters like zombie predators could periodically resist the killing effect for a while.
    // clear dodge
    fake_mon.sk_dodge = 0;
    // clear regenerate
    fake_mon.regenerates = 0;
    fake_mon.regenerates_in_dark = false;
    // clear armor
    for( const auto &dam : fake_mon.armor.resist_vals ) {
        fake_mon.armor.resist_vals[dam.first] = 0;
    }
    // add the special attack.
    // first make a new mon_spellcasting_actor actor
    std::unique_ptr<mon_spellcasting_actor> new_actor = std::make_unique<mon_spellcasting_actor>();
    new_actor->allow_no_target = true;
    new_actor->cooldown = 1;
    new_actor->spell_data.id = spell_pseudo_dormant_trap_setup;
    new_actor->spell_data.self = true;

    // create the special attack now using the actor
    // use this constructor
    // explicit mtype_special_attack( std::unique_ptr<mattack_actor> f ) : actor( std::move( f ) ) { }

    std::unique_ptr<mattack_actor> base_actor = std::move( new_actor );
    mtype_special_attack new_attack( std::move( base_actor ) );

    std::pair<const std::string, mtype_special_attack> new_pair{
        std::string( "pseudo_dormant_trap_setup_attk" ),
        std::move( new_attack )
    };
    fake_mon.special_attacks.emplace( std::move( new_pair ) );
    fake_mon.special_attacks_names.emplace_back( "pseudo_dormant_trap_setup_attk" );

    return fake_mon;
}

void MonsterGenerator::apply_species_attributes( mtype &mon )
{
    for( const auto &spec : mon.species ) {
        if( !spec.is_valid() ) {
            continue;
        }
        const species_type &mspec = spec.obj();

        for( const mon_flag_str_id &f : mspec.flags ) {
            mon.flags.emplace( f );
            mon.pre_flags_.emplace( f );
        }
        mon.anger |= mspec.anger;
        mon.fear |= mspec.fear;
        mon.placate |= mspec.placate;
    }
}

void MonsterGenerator::finalize_pathfinding_settings( mtype &mon )
{
    if( mon.path_settings.max_length < 0 ) {
        mon.path_settings.max_length = mon.path_settings.max_dist * 5;
    }

    if( mon.path_settings.bash_strength.empty() ) {
        mon.path_settings.bash_strength = mon.bash_skill;
    }

    if( mon.move_skills.climb.has_value() ) {
        mon.path_settings.climb_cost = move_skills_data::max_movemod_penalty -
                                       ( mon.move_skills.climb.value() * ( move_skills_data::max_movemod_penalty / 10 ) );
    } else if( mon.has_flag( mon_flag_CLIMBS ) ) {
        mon.path_settings.climb_cost = 3;
    }
}

void MonsterGenerator::init_phases()
{
    phase_map["NULL"] = phase_id::PNULL;
    phase_map["SOLID"] = phase_id::SOLID;
    phase_map["LIQUID"] = phase_id::LIQUID;
    phase_map["GAS"] = phase_id::GAS;
    phase_map["PLASMA"] = phase_id::PLASMA;
}

void MonsterGenerator::init_attack()
{
    add_hardcoded_attack( "NONE", mattack::none );
    add_hardcoded_attack( "ABSORB_ITEMS", mattack::absorb_items );
    add_hardcoded_attack( "SPLIT", mattack::split );
    add_hardcoded_attack( "BROWSE", mattack::browse );
    add_hardcoded_attack( "EAT_CARRION", mattack::eat_carrion );
    add_hardcoded_attack( "EAT_CROP", mattack::eat_crop );
    add_hardcoded_attack( "EAT_FOOD", mattack::eat_food );
    add_hardcoded_attack( "GRAZE", mattack::graze );
    add_hardcoded_attack( "CHECK_UP", mattack::nurse_check_up );
    add_hardcoded_attack( "ASSIST", mattack::nurse_assist );
    add_hardcoded_attack( "OPERATE", mattack::nurse_operate );
    add_hardcoded_attack( "PAID_BOT", mattack::check_money_left );
    add_hardcoded_attack( "SHRIEK", mattack::shriek );
    add_hardcoded_attack( "SHRIEK_ALERT", mattack::shriek_alert );
    add_hardcoded_attack( "SHRIEK_STUN", mattack::shriek_stun );
    add_hardcoded_attack( "RATTLE", mattack::rattle );
    add_hardcoded_attack( "ACID", mattack::acid );
    add_hardcoded_attack( "ACID_BARF", mattack::acid_barf );
    add_hardcoded_attack( "SHOCKSTORM", mattack::shockstorm );
    add_hardcoded_attack( "SHOCKING_REVEAL", mattack::shocking_reveal );
    add_hardcoded_attack( "PULL_METAL_WEAPON", mattack::pull_metal_weapon );
    add_hardcoded_attack( "RESURRECT", mattack::resurrect );
    add_hardcoded_attack( "SMASH", mattack::smash );
    add_hardcoded_attack( "GROWPLANTS", mattack::growplants );
    add_hardcoded_attack( "GROW_VINE", mattack::grow_vine );
    add_hardcoded_attack( "VINE", mattack::vine );
    add_hardcoded_attack( "SPIT_SAP", mattack::spit_sap );
    add_hardcoded_attack( "TRIFFID_HEARTBEAT", mattack::triffid_heartbeat );
    add_hardcoded_attack( "FUNGUS", mattack::fungus );
    add_hardcoded_attack( "FUNGUS_CORPORATE", mattack::fungus_corporate );
    add_hardcoded_attack( "FUNGUS_HAZE", mattack::fungus_haze );
    add_hardcoded_attack( "FUNGUS_BIG_BLOSSOM", mattack::fungus_big_blossom );
    add_hardcoded_attack( "FUNGUS_INJECT", mattack::fungus_inject );
    add_hardcoded_attack( "FUNGUS_BRISTLE", mattack::fungus_bristle );
    add_hardcoded_attack( "FUNGUS_GROWTH", mattack::fungus_growth );
    add_hardcoded_attack( "FUNGUS_SPROUT", mattack::fungus_sprout );
    add_hardcoded_attack( "FUNGUS_FORTIFY", mattack::fungus_fortify );
    add_hardcoded_attack( "FUNGAL_TRAIL", mattack::fungal_trail );
    add_hardcoded_attack( "PLANT", mattack::plant );
    add_hardcoded_attack( "DISAPPEAR", mattack::disappear );
    add_hardcoded_attack( "DEPART", mattack::depart );
    add_hardcoded_attack( "FORMBLOB", mattack::formblob );
    add_hardcoded_attack( "CALLBLOBS", mattack::callblobs );
    add_hardcoded_attack( "JACKSON", mattack::jackson );
    add_hardcoded_attack( "DANCE", mattack::dance );
    add_hardcoded_attack( "DOGTHING", mattack::dogthing );
    add_hardcoded_attack( "PARA_STING", mattack::para_sting );
    add_hardcoded_attack( "TRIFFID_GROWTH", mattack::triffid_growth );
    add_hardcoded_attack( "PHOTOGRAPH", mattack::photograph );
    add_hardcoded_attack( "TAZER", mattack::tazer );
    add_hardcoded_attack( "SEARCHLIGHT", mattack::searchlight );
    add_hardcoded_attack( "SPEAKER", mattack::speaker );
    add_hardcoded_attack( "COPBOT", mattack::copbot );
    add_hardcoded_attack( "RATKING", mattack::ratking );
    add_hardcoded_attack( "GENERATOR", mattack::generator );
    add_hardcoded_attack( "UPGRADE", mattack::upgrade );
    add_hardcoded_attack( "BREATHE", mattack::breathe );
    add_hardcoded_attack( "BRANDISH", mattack::brandish );
    add_hardcoded_attack( "FLESH_GOLEM", mattack::flesh_golem );
    add_hardcoded_attack( "ABSORB_MEAT", mattack::absorb_meat );
    add_hardcoded_attack( "LUNGE", mattack::lunge );
    add_hardcoded_attack( "PARROT", mattack::parrot );
    add_hardcoded_attack( "PARROT_AT_DANGER", mattack::parrot_at_danger );
    add_hardcoded_attack( "BLOW_WHISTLE", mattack::blow_whistle );
    add_hardcoded_attack( "SLIMESPRING", mattack::slimespring );
    add_hardcoded_attack( "EVOLVE_KILL_STRIKE", mattack::evolve_kill_strike );
    add_hardcoded_attack( "LEECH_SPAWNER", mattack::leech_spawner );
    add_hardcoded_attack( "MON_LEECH_EVOLUTION", mattack::mon_leech_evolution );
    add_hardcoded_attack( "TINDALOS_TELEPORT", mattack::tindalos_teleport );
    add_hardcoded_attack( "FLESH_TENDRIL", mattack::flesh_tendril );
    add_hardcoded_attack( "BIO_OP_BIOJUTSU", mattack::bio_op_random_biojutsu );
    add_hardcoded_attack( "BIO_OP_TAKEDOWN", mattack::bio_op_takedown );
    add_hardcoded_attack( "BIO_OP_IMPALE", mattack::bio_op_impale );
    add_hardcoded_attack( "BIO_OP_DISARM", mattack::bio_op_disarm );
    add_hardcoded_attack( "SUICIDE", mattack::suicide );
    add_hardcoded_attack( "KAMIKAZE", mattack::kamikaze );
    add_hardcoded_attack( "GRENADIER", mattack::grenadier );
    add_hardcoded_attack( "GRENADIER_ELITE", mattack::grenadier_elite );
    add_hardcoded_attack( "RIOTBOT", mattack::riotbot );
    add_hardcoded_attack( "DOOT", mattack::doot );
    add_hardcoded_attack( "ZOMBIE_FUSE", mattack::zombie_fuse );
    add_hardcoded_attack( "EAT_CLONE", mattack::eat_clone );
}

void MonsterGenerator::init_defense()
{
    // No special attack-back
    defense_map["NONE"] = &mdefense::none;
    // Shock attacker on hit
    defense_map["ZAPBACK"] = &mdefense::zapback;
    // Splash acid on the attacker
    defense_map["ACIDSPLASH"] = &mdefense::acidsplash;
    // Blind fire on unseen attacker
    defense_map["RETURN_FIRE"] = &mdefense::return_fire;
}

void MonsterGenerator::validate_species_ids( mtype &mon )
{
    for( const auto &s : mon.species ) {
        if( !s.is_valid() ) {
            debugmsg( "Tried to assign species %s to monster %s, but no entry for the species exists",
                      s.c_str(), mon.id.c_str() );
        }
    }
}
