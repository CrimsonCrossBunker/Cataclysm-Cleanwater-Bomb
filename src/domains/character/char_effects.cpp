#include "activities/activity_tracker.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/movement/grab.h"
#include "domains/items/item_source.h"
#include "sim/scripting/domain_script_port.h"
#include "activities/player_activity.h"
#include "domains/combat/ranged.h"
#include "domains/character/sleep.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"

#include "domains/character/character_action_guard.h"
#include "domains/npc/npc_perception_cache.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"
#include "sim/effects/periodic_effect_engine.h"
#include "sim/world/world_runtime.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor.h"
#include "domains/character/addiction.h"
#include "domains/character/anatomy.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_small_literal_vector.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/map/submap.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character.h"


static const addiction_id addiction_opiate( "opiate" );
static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_blood_spiders( "blood_spiders" );
static const efftype_id effect_bloodworms( "bloodworms" );
static const efftype_id effect_brainworms( "brainworms" );
static const efftype_id effect_cramped_space( "cramped_space" );
static const efftype_id effect_darkness( "darkness" );
static const efftype_id effect_dermatik( "dermatik" );
static const efftype_id effect_fungus( "fungus" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_paincysts( "paincysts" );
static const efftype_id effect_recover( "recover" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_tapeworm( "tapeworm" );
static const json_character_flag json_flag_ACIDBLOOD( "ACIDBLOOD" );
static const json_character_flag json_flag_FREEZE_EFFECTS( "FREEZE_EFFECTS" );
static const json_character_flag json_flag_INFECTION_IMMUNE( "INFECTION_IMMUNE" );
static const trait_id trait_EATHEALTH( "EATHEALTH" );
static const trait_id trait_FAT( "FAT" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );
static const trait_id trait_PARAIMMUNE( "PARAIMMUNE" );

void Character::on_effect_int_change( const efftype_id &eid, int intensity,
                                      const bodypart_id &bp )
{
    mind_.morale->on_effect_int_change( eid, intensity, bp );
    if( ( eid == effect_adrenaline || ccb::domains::character::is_pain_relief_effect( eid, bp ) ) &&
        !ccb::domains::character::pain_reaction_scope::is_active( *this ) ) {
        on_stat_change( "perceived_pain", get_perceived_pain() );
    }
    ccb::domains::character::notify_conditions_changed( *this );
    if( ccb::domains::npcs::NpcTurnPerceptionCache *const pc =
            ccb::domains::npcs::get_active_npc_perception_cache( world() ) ) {
        pc->invalidate_character( this );
    }
}


static void apply_character_bounded_effect_mods( Character &ch, effect &it,
        const enchant_cache &ench_cache, const bool is_new, const bool reduced,
        const bodypart_id &bp )
{
    const time_point now = calendar::now( ch.world() );
    const auto get_effect = [&it, is_new]( const std::string & arg, const bool red ) {
        return is_new ? it.get_amount( arg, red ) : it.get_mod( arg, red );
    };
    const auto apply_stat = [&]( const std::string & key, const int current,
    const auto & applier, const bool skip = false ) {
        const int val = get_effect( key, reduced );
        if( val == 0 || skip ) {
            return;
        }
        if( is_new || it.activated( now, key, val, reduced, 1 ) ) {
            applier( bound_mod_to_vals( current, val, it.get_max_val( key, reduced ),
                                        it.get_min_val( key, reduced ) ) );
        }
    };

    apply_stat( "H_MOD", ccb::domains::character::get_daily_health( ch ), [&]( const int bounded ) {
        ch.mod_daily_health( bounded, ccb::domains::character::get_daily_health( ch ) + bounded );
    } );
    apply_stat( "HEALTH", ch.get_lifestyle(), [&]( const int b ) {
        ccb::domains::character::mod_livestyle( ch,  b );
    } );
    apply_stat( "STIM", ch.get_stim(), [&]( const int b ) {
        ch.mod_stim( b );
    } );
    apply_stat( "SENSITIVE", ccb::domains::character::get_sensitive( ch ), [&]( const int b ) {
        ccb::domains::character::mod_sensitive( ch, b );
    } );
    apply_stat( "SEN_MOD", ccb::domains::character::get_sensitive_mod( ch ), [&]( const int b ) {
        ccb::domains::character::mod_sensitive_mod( ch, b );
    } );
    apply_stat( "HUNGER", ch.get_hunger(), [&]( const int b ) {
        ch.mod_hunger( b );
    } );
    apply_stat( "THIRST", ch.get_thirst(), [&]( const int b ) {
        ch.mod_thirst( b );
    } );

    const int persp_val = get_effect( "PERSPIRATION", reduced );
    if( persp_val != 0 && ( is_new || it.activated( now, "PERSPIRATION", persp_val, reduced, 1 ) ) ) {
        const int mult = ench_cache.modify_value( enchant_vals::mod::SWEAT_MULTIPLIER, 1 ) *
                         ch.get_part_drench_capacity( bp ) / 100;
        ch.mod_part_wetness( bp, bound_mod_to_vals( ch.get_part_wetness( bp ), persp_val * mult,
                             it.get_max_val( "PERSPIRATION", reduced ) * mult,
                             it.get_min_val( "PERSPIRATION", reduced ) * mult ) );
    }

    apply_stat( "SLEEPINESS", ch.get_sleepiness(), [&]( const int b ) {
        ch.mod_sleepiness( b );
    }, ch.in_sleep_state() );
    apply_stat( "FOCUS", ch.get_focus(), [&]( const int b ) {
        ch.mod_focus( b );
    } );

    const int rad_val = get_effect( "RAD", reduced );
    if( rad_val != 0 && ( is_new || it.activated( now, "RAD", rad_val, reduced, 1 ) ) ) {
        ch.mod_rad( bound_mod_to_vals( ch.get_rad(), rad_val, it.get_max_val( "RAD", reduced ), 0 ) );
        if( ch.get_rad() < 0 ) {
            ch.set_rad( 0 );
        }
    }
}

static int size_to_effect_class( const creature_size sz )
{
    if( sz == creature_size::large ) {
        return 3;
    }
    if( sz == creature_size::huge ) {
        return 4;
    }
    return 0;
}

static void apply_character_pain_hurt_and_vitals( Character &ch, effect &it, const bool is_new,
        const bool reduced, const bodypart_id &bp )
{
    const time_point now = calendar::now( ch.world() );
    const auto get_effect = [&it, is_new]( const std::string & arg, const bool red ) {
        return is_new ? it.get_amount( arg, red ) : it.get_mod( arg, red );
    };
    const auto sizing_mod = [&]( const std::string & key ) {
        return it.get_sizing( key ) ?
               ccb::sim::effects::PeriodicEffectMath::compute_sizing_modifier(
                   ch.has_trait( trait_FAT ), size_to_effect_class( ch.get_size() ) ) : 1.0;
    };

    double mod = 1.0;
    int val = get_effect( "PAIN", reduced );
    if( val != 0 ) {
        mod = sizing_mod( "PAIN" );
        if( is_new || it.activated( now, "PAIN", val, reduced, mod ) ) {
            const int pain_inc = bound_mod_to_vals( ch.get_pain(), val, it.get_max_val( "PAIN", reduced ), 0 );
            ch.mod_pain( pain_inc, bp );
            if( pain_inc > 0 ) {
                ccb::domains::character::add_pain_msg( ch, val, bp );
            }
        }
    }

    val = get_effect( "HURT", reduced );
    if( val != 0 ) {
        mod = sizing_mod( "HURT" );
        if( is_new || it.activated( now, "HURT", val, reduced, mod ) ) {
            const bodypart_id target_bp = bp == bodypart_str_id::NULL_ID() ? body_part_torso : bp;
            if( val > 5 ) {
                ch.add_msg_if_player( m_bad, _( "Your %s HURTS!" ), body_part_name( target_bp ) );
            } else if( val > 0 ) {
                ch.add_msg_if_player( m_bad, _( "Your %s hurts!" ), body_part_name( target_bp ) );
            }
            ch.apply_damage( nullptr, target_bp, val, true );
        }
    }

    val = get_effect( "SLEEP", reduced );
    if( val != 0 ) {
        mod = 1.0;
        if( ( is_new || it.activated( now, "SLEEP", val, reduced, mod ) ) &&
            !ch.has_effect( effect_sleep ) ) {
            ch.add_msg_if_player( _( "You pass out!" ) );
            ch.fall_asleep( time_duration::from_turns( val ) );
        }
    }

    val = get_effect( "PKILL", reduced );
    if( val != 0 ) {
        mod = it.get_addict_mod( "PKILL", ccb::domains::character::addiction_level( ch,
                                 addiction_opiate ) );
        if( is_new || it.activated( now, "PKILL", val, reduced, mod ) ) {
            ch.mod_painkiller( bound_mod_to_vals( ch.get_painkiller(), val, it.get_max_val( "PKILL", reduced ),
                                                  0 ) );
        }
    }

    val = get_effect( "BLOOD_PRESSURE", reduced );
    if( val != 0 && ( is_new || it.activated( now, "BLOOD_PRESSURE", val, reduced, mod ) ) ) {
        ccb::domains::character::modify_bp_effect_mod(
            ch, bound_mod_to_vals( ccb::domains::character::get_bp_effect_mod( ch ), val,
                                   it.get_max_val( "BLOOD_PRESSURE", reduced ), 0 ) );
    }
    val = get_effect( "HEART_RATE", reduced );
    if( val != 0 && ( is_new || it.activated( now, "HEART_RATE", val, reduced, mod ) ) ) {
        ccb::domains::character::modify_heartrate_effect_mod(
            ch, bound_mod_to_vals( ccb::domains::character::get_heartrate_effect_mod( ch ), val,
                                   it.get_max_val( "HEART_RATE", reduced ), 0 ) );
    }
    val = get_effect( "RESPIRATION_RATE", reduced );
    if( val != 0 && ( is_new || it.activated( now, "RESPIRATION_RATE", val, reduced, mod ) ) ) {
        ccb::domains::character::modify_respiration_effect_mod(
            ch, bound_mod_to_vals( ccb::domains::character::get_respiration_effect_mod( ch ), val,
                                   it.get_max_val( "RESPIRATION_RATE", reduced ), 0 ) );
    }

    if( it.activated( now, "COUGH", 0, reduced, 1.0 ) ) {
        ccb::domains::character::cough( ch, it.get_harmful_cough() );
    }
    if( it.activated( now, "VOMIT", 0, reduced, ccb::domains::character::vomit_mod( ch ) ) ) {
        ch.vomit();
    }

    val = get_effect( "STAMINA", reduced );
    if( val != 0 && ( is_new || it.activated( now, "STAMINA", val, reduced, 1.0 ) ) ) {
        ch.mod_stamina( bound_mod_to_vals( ch.get_stamina(), val,
                                           it.get_max_val( "STAMINA", reduced ),
                                           it.get_min_val( "STAMINA", reduced ) ) );
    }
}

static void dispatch_new_character_effect_lua_hooks(
    const Character &ch, const effect &it, bodypart_id bp )
{
    const std::string body_part =
        bp == bodypart_str_id::NULL_ID() ? std::string() : bp.id().str();
    const ccb::sim::scripting::DomainCallbackArgs payload = {
        { "character", static_cast<const Character *>( &ch ) },
        { "effect", ccb::sim::scripting::DomainCallbackId{ "effect", it.get_id().str() } },
        { "body_part", ccb::sim::scripting::DomainCallbackId{ "body_part", body_part } },
        { "intensity", std::int64_t{ it.get_intensity() } }
    };
    ccb::sim::WorldRuntime *const rt = ch.world();
    if( it.has_flag( flag_EFFECT_LUA_ON_ADDED ) &&
        ccb::sim::scripting::domain_script_port( rt ).has_native_hook( "on_character_effect_added" ) ) {
        ccb::sim::scripting::domain_script_port( rt ).dispatch_native_hook( "on_character_effect_added",
                payload );
    }
    if( it.has_flag( flag_EFFECT_LUA_ON_TICK ) &&
        ccb::sim::scripting::domain_script_port( rt ).has_native_hook( "on_character_effect" ) ) {
        ccb::sim::scripting::domain_script_port( rt ).dispatch_native_hook( "on_character_effect",
                payload );
    }
}

void Character::process_one_effect( effect &it, bool is_new )
{
    bodypart_id bp = it.get_bp();
    if( is_new && bp != bodypart_str_id::NULL_ID() && it.get_id() == effect_onfire ) {
        bp = resolve_onfire_part( bp );
        if( bp == bodypart_str_id::NULL_ID() ) {
            return;
        }
    }
    process_one_effect( it, is_new, bp );
}

void Character::process_one_effect( effect &it, bool is_new, bodypart_id bp )
{
    if( has_flag( json_flag_FREEZE_EFFECTS ) ) {
        return;
    }

    const bool reduced = resists_effect( it );
    const bool is_fire = it.get_id() == effect_onfire;
    const safe_reference<Creature> self = is_fire ? get_safe_reference() : safe_reference<Creature>();
    ccb::domains::character::hardcoded_effects( *this, it, bp );
    if( is_fire && !self ) {
        return;
    }

    for( const auto &i : it.get_miss_msgs() ) {
        ccb::domains::character::add_miss_reason( *this, i.first.translated(),
                static_cast<unsigned>( i.second ) );
    }
    for( const vitamin_applied_effect &vit : it.vit_effects( reduced ) ) {
        if( vit.tick && vit.rate && calendar::once_every( world(), *vit.tick ) ) {
            vitamin_mod( vit.vitamin, ccb::sim::random::range( world(),  vit.rate->first, vit.rate->second ) );
        }
    }

    apply_character_bounded_effect_mods( *this, it, *enchantment_cache, is_new, reduced, bp );
    apply_character_pain_hurt_and_vitals( *this, it, is_new, reduced, bp );

    if( is_new ) {
        dispatch_new_character_effect_lua_hooks( *this, it, bp );
    }
}

namespace
{
void clear_immune_character_effects( Character &who, map *here )
{
    if( who.has_effect( effect_darkness ) && here != nullptr && who.world() != nullptr &&
        ccb::domains::game::is_in_sunlight( *who.world(), who.pos_bub( *here ) ) ) {
        who.remove_effect( effect_darkness );
    }
    if( who.has_trait( trait_M_IMMUNE ) && who.has_effect( effect_fungus ) ) {
        who.vomit();
        who.remove_effect( effect_fungus );
        who.add_msg_if_player( m_bad, _( "We have mistakenly colonized a local guide!  Purging now." ) );
    }
    if( who.has_trait( trait_PARAIMMUNE ) &&
        ( who.has_effect( effect_dermatik ) || who.has_effect( effect_tapeworm ) ||
          who.has_effect( effect_blood_spiders ) || who.has_effect( effect_bloodworms ) ||
          who.has_effect( effect_brainworms ) || who.has_effect( effect_paincysts ) ) ) {
        who.remove_effect( effect_dermatik );
        who.remove_effect( effect_tapeworm );
        who.remove_effect( effect_bloodworms );
        who.remove_effect( effect_blood_spiders );
        who.remove_effect( effect_brainworms );
        who.remove_effect( effect_paincysts );
        who.add_msg_if_player( m_good, _( "Something writhes inside of you as it dies." ) );
    }
    if( ( who.has_effect( effect_dermatik ) || who.has_effect( effect_bloodworms ) ||
          who.has_effect( effect_blood_spiders ) || who.has_effect( effect_brainworms ) ) &&
        who.has_flag( json_flag_ACIDBLOOD ) ) {
        who.remove_effect( effect_dermatik );
        who.remove_effect( effect_bloodworms );
        who.remove_effect( effect_blood_spiders );
        who.remove_effect( effect_brainworms );
    }
    if( who.has_trait( trait_EATHEALTH ) && who.has_effect( effect_tapeworm ) ) {
        who.remove_effect( effect_tapeworm );
        who.add_msg_if_player( m_good, _( "Your bowels gurgle as something inside them dies." ) );
    }
    if( ( who.has_effect( effect_bite ) || who.has_effect( effect_infected ) ||
          who.has_effect( effect_recover ) ) &&
        who.has_flag( json_flag_INFECTION_IMMUNE ) ) {
        who.remove_effect( effect_bite );
        who.remove_effect( effect_infected );
        who.remove_effect( effect_recover );
    }
}
} // namespace

bool Character::process_onfire_effect_group(
    const std::map<bodypart_id, effect> &parts,
    const safe_reference<Creature> &lifetime,
    const std::function<void( const effect &, bodypart_id, bool )> &queue_lua_tick )
{
    small_literal_vector<effect_record_key, 4, size_t> fires;
    for( const auto &[key, fire] : parts ) {
        fires.push_back( effect_record_key{ key.to_i(), fire.identity_generation() } );
    }
    small_literal_vector<int, 4, size_t> ticked_fire_parts;
    for( effect_record_key &record : fires ) {
        if( record.generation == 0 ) {
            continue;
        }
        const effect *winner = find_effect_record( effect_onfire, record );
        if( winner == nullptr ) {
            continue;
        }
        const bodypart_id key( record.part );
        const bool fire_active = !has_flag( json_flag_FREEZE_EFFECTS );
        if( key == bodypart_str_id::NULL_ID() ) {
            effect tick = *winner;
            process_one_effect( tick, false, key );
            if( !lifetime ) {
                return false;
            }
            if( effect *live = find_effect_record( effect_onfire, record ) ) {
                if( fire_active && is_limb_broken( key ) ) {
                    live->set_duration( 0_turns );
                }
                queue_lua_tick( *live, key, false );
            }
            continue;
        }

        bodypart_id contact = key;
        effect_record_key winner_record = record;
        small_literal_vector<effect_record_key *, 4, size_t> aliases;
        if( onfire_normalization_pending ) {
            contact = resolve_onfire_part( key );
            const auto resolves_to_contact = [this, contact]( int part ) {
                return resolve_onfire_part( bodypart_id( part ) ) == contact;
            };
            if( contact == bodypart_str_id::NULL_ID() ||
                std::any_of( ticked_fire_parts.begin(), ticked_fire_parts.end(),
                             resolves_to_contact ) ) {
                continue;
            }
            winner = nullptr;
            for( effect_record_key &candidate : fires ) {
                if( candidate.generation == 0 ||
                    bodypart_id( candidate.part ) == bodypart_str_id::NULL_ID() ||
                    !resolves_to_contact( candidate.part ) ) {
                    continue;
                }
                const effect *fire = find_effect_record( effect_onfire, candidate );
                if( fire == nullptr ) {
                    continue;
                }
                aliases.push_back( &candidate );
                if( winner == nullptr || stronger_fire( *fire, *winner ) ||
                    ( candidate.part == contact.to_i() && !stronger_fire( *winner, *fire ) ) ) {
                    winner = fire;
                    winner_record = candidate;
                }
            }
        } else {
            aliases.push_back( &record );
        }
        ticked_fire_parts.push_back( contact.to_i() );
        const onfire_limb_watch limb_watch( *this, contact );
        effect tick = *winner;
        process_one_effect( tick, false, contact );
        if( !lifetime ) {
            return false;
        }
        if( const effect *live = find_effect_record( effect_onfire, winner_record ) ) {
            queue_lua_tick( *live, contact, false );
        }
        if( fire_active && limb_watch.extinguished() ) {
            for( effect_record_key *alias : aliases ) {
                if( effect *live = find_effect_record( effect_onfire, *alias ) ) {
                    live->set_duration( 0_turns );
                }
                alias->generation = 0;
            }
        } else if( winner_record.part != contact.to_i() ) {
            ticked_fire_parts.push_back( winner_record.part );
        }
    }
    return true;
}

bool Character::process_effects()
{
    map *const here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                      &active_map() : nullptr;

    if( !effects->empty() ) {
        clear_immune_character_effects( *this, here );
    }

    // Clear hardcoded bonuses from last turn; recalculated in process_one_effect
    ccb::domains::character::clear_hardcoded_effect_stat_modifiers( *this );

    struct lua_effect_tick {
        std::string effect;
        std::string body_part;
        int intensity;
    };
    const bool has_lua_effect_hook =
        world() != nullptr &&
        ccb::sim::scripting::domain_script_port( world() ).has_native_hook( "on_character_effect" );
    std::vector<lua_effect_tick> lua_effect_ticks;
    const auto queue_lua_tick = [has_lua_effect_hook, &lua_effect_ticks]( const effect & e,
    bodypart_id body_part, bool use_record_part ) {
        if( has_lua_effect_hook && e.has_flag( flag_EFFECT_LUA_ON_TICK ) ) {
            if( use_record_part ) {
                body_part = e.get_bp();
            }
            lua_effect_ticks.push_back( {
                e.get_id().str(),
                body_part == bodypart_str_id::NULL_ID() ? std::string() : body_part.id().str(),
                e.get_intensity()
            } );
        }
    };

    const safe_reference<Creature> lifetime = get_safe_reference();
    {
        const bool was_deferred = std::exchange( defer_onfire_normalization, true );
        const on_out_of_scope restore_defer( [&lifetime, was_deferred]() {
            Creature *const actor = lifetime.get();
            if( Character *live = actor != nullptr ? actor->as_character() : nullptr ) {
                live->defer_onfire_normalization = was_deferred;
            }
        } );
        for( auto group = effects->begin(); group != effects->end(); ) {
            if( group->first != effect_onfire ) {
                for( auto &[bp, e] : group->second ) {
                    process_one_effect( e, false );
                    queue_lua_tick( e, bp, true );
                }
                ++group;
                continue;
            }
            if( !process_onfire_effect_group( group->second, lifetime, queue_lua_tick ) ) {
                return false;
            }
            group = effects->upper_bound( effect_onfire );
        }
    }
    if( onfire_normalization_pending ) {
        normalize_onfire_effects();
    }
    for( const lua_effect_tick &tick : lua_effect_ticks ) {
        ccb::sim::scripting::domain_script_port( world() ).dispatch_native_hook(
        "on_character_effect", {
            { "character", static_cast<const Character *>( this ) },
            { "effect", ccb::sim::scripting::DomainCallbackId{ "effect", tick.effect } },
            { "body_part", ccb::sim::scripting::DomainCallbackId{ "body_part", tick.body_part } },
            { "intensity", std::int64_t{ tick.intensity } }
        } );
        if( !lifetime ) {
            return false;
        }
    }

    while( !scheduled_effects.empty() ) {
        const scheduled_effect_t &effect = scheduled_effects.front();
        add_effect( effect_source::empty(), effect.eff_id, effect.dur, effect.bp,
                    effect.permanent, effect.intensity, effect.force, effect.deferred );
        scheduled_effects.pop();
    }

    while( !terminating_effects.empty() ) {
        const terminating_effect_t &effect = terminating_effects.front();
        const character_action_guard self( *this, true );
        remove_effect( effect.eff_id, effect.bp );
        if( !self ) {
            return false;
        }
        terminating_effects.pop();
    }

    if( here != nullptr && will_be_cramped_in_vehicle_tile( *here, pos_abs() ) ) {
        if( !has_effect( effect_narcosis ) ) {
            complain_if_autonomous( "cramped_vehicle", 30_minutes, "<cramped_vehicle>", false );
        }
    } else if( !effects->empty() ) {
        remove_effect( effect_cramped_space );
    }

    return lifetime && Creature::process_effects();
}

time_duration ccb::domains::character::estimate_effect_dur( const Character &char_self,
        const skill_id &relevant_skill,
        const efftype_id &effect, const time_duration &error_magnitude,
        const time_duration &minimum_error, int threshold, const Creature &target )
{
    const time_duration zero_duration = 0_turns;

    int skill_lvl = char_self.get_skill_level( relevant_skill );

    time_duration estimate = std::max( zero_duration, target.get_effect_dur( effect ) +
                                       rng_float( char_self.world(),  -1, 1 ) * ( minimum_error + ( error_magnitude - minimum_error ) *
                                               std::max( 0.0, static_cast < double >( threshold - skill_lvl ) / threshold ) ) );
    return estimate;
}
