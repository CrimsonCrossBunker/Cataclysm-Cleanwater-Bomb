#include <activity_tracker.h>
#include <body_part_set.h>
#include <bodypart.h>
#include <character_id.h>
#include <compatibility.h>
#include <craft_command.h>
#include <creature.h>
#include <damage.h>
#include <flat_set.h>
#include <global_vars.h>
#include <grab.h>
#include <item_source.h>
#include <kill_statistics.h>
#include <lua_platform_state.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <player_activity.h>
#include <pocket_type.h>
#include <point.h>
#include <ranged.h>
#include <safe_reference.h>
#include <sleep.h>
#include <subbodypart.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <visitable.h>
#include <weighted_list.h>

#include "character_action_guard.h"
#include "item_activation.h"
#include "item_consumption.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "addiction.h"
#include "anatomy.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bonuses.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "city.h"
#include "clone_ptr.h"
#include "color.h"
#include "combat_training.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug.h"
#include "dialogue.h"
#include "display.h"
#include "effect.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_repair.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse_actor.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "memorial_logger.h"
#include "messages.h"
#include "monster.h"
#include "morale.h"
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overlay_ordering.h"
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "profession.h"
#include "proficiency.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "scent_map.h"
#include "skill.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "submap.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "worldfactory.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"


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
    // Adrenaline can reduce perceived pain (or increase it when you enter comedown).
    // See @ref get_perceived_pain()
    if( eid == effect_adrenaline ) {
        // Note that calling this does no harm if it wasn't changed.
        on_stat_change( "perceived_pain", get_perceived_pain() );
    }

    mind_.morale->on_effect_int_change( eid, intensity, bp );
}


void Character::process_one_effect( effect &it, bool is_new )
{
    if( has_flag( json_flag_FREEZE_EFFECTS ) ) {
        return;
    }

    bool reduced = resists_effect( it );
    double mod = 1;
    const bodypart_id &bp = it.get_bp();
    int val = 0;

    // Still hardcoded stuff, do this first since some modify their other traits
    ccb::domains::character::hardcoded_effects( *this,  it );

    const auto get_effect = [&it, is_new]( const std::string & arg, bool reduced ) {
        if( is_new ) {
            return it.get_amount( arg, reduced );
        }
        return it.get_mod( arg, reduced );
    };

    // Handle miss messages
    const std::vector < std::pair < translation, int>> &msgs = it.get_miss_msgs();
    for( const auto &i : msgs ) {
        ccb::domains::character::add_miss_reason( *this,  i.first.translated(), static_cast < unsigned >( i.second ) );
    }

    // Handle vitamins
    for( const vitamin_applied_effect &vit : it.vit_effects( reduced ) ) {
        if( vit.tick && vit.rate && calendar::once_every( *vit.tick ) ) {
            const int mod = rng( vit.rate->first, vit.rate->second );
            vitamin_mod( vit.vitamin, mod );
        }
    }

    // Handle health mod
    val = get_effect( "H_MOD", reduced );
    if( val != 0 ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "H_MOD", val, reduced, mod ) ) {
            int bounded = bound_mod_to_vals(
                              get_daily_health(), val, it.get_max_val( "H_MOD", reduced ),
                              it.get_min_val( "H_MOD", reduced ) );
            // This already applies bounds, so we pass them through.
            mod_daily_health( bounded, get_daily_health() + bounded );
        }
    }

    // Handle health
    val = get_effect( "HEALTH", reduced );
    if( val != 0 ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "HEALTH", val, reduced, mod ) ) {
            mod_livestyle( bound_mod_to_vals( get_lifestyle(), val,
                                              it.get_max_val( "HEALTH", reduced ), it.get_min_val( "HEALTH", reduced ) ) );
        }
    }

    // Handle stim
    val = get_effect( "STIM", reduced );
    if( val != 0 ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "STIM", val, reduced, mod ) ) {
            mod_stim( bound_mod_to_vals( get_stim(), val, it.get_max_val( "STIM", reduced ),
                                         it.get_min_val( "STIM", reduced ) ) );
        }
    }

    // Handle sensitivity current value
    val = get_effect( "SENSITIVE", reduced );
    if( val != 0 ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "SENSITIVE", val, reduced, mod ) ) {
            ccb::domains::character::mod_sensitive( *this,  bound_mod_to_vals( ccb::domains::character::get_sensitive( *this ), val,
                                              it.get_max_val( "SENSITIVE", reduced ),
                                              it.get_min_val( "SENSITIVE", reduced ) ) );
        }
    }

    // Handle sensitivity equilibrium mod
    val = get_effect( "SEN_MOD", reduced );
    if( val != 0 ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "SEN_MOD", val, reduced, mod ) ) {
            ccb::domains::character::mod_sensitive_mod( *this,  bound_mod_to_vals( ccb::domains::character::get_sensitive_mod( *this ), val,
                                                  it.get_max_val( "SEN_MOD", reduced ),
                                                  it.get_min_val( "SEN_MOD", reduced ) ) );
        }
    }

    // Handle hunger
    val = get_effect( "HUNGER", reduced );
    if( val != 0 ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "HUNGER", val, reduced, mod ) ) {
            mod_hunger( bound_mod_to_vals( get_hunger(), val, it.get_max_val( "HUNGER", reduced ),
                                           it.get_min_val( "HUNGER", reduced ) ) );
        }
    }

    // Handle thirst
    val = get_effect( "THIRST", reduced );
    if( val != 0 ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "THIRST", val, reduced, mod ) ) {
            mod_thirst( bound_mod_to_vals( get_thirst(), val, it.get_max_val( "THIRST", reduced ),
                                           it.get_min_val( "THIRST", reduced ) ) );
        }
    }

    // Handle perspiration
    val = get_effect( "PERSPIRATION", reduced );
    if( val != 0 ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "PERSPIRATION", val, reduced, mod ) ) {
            // multiplier to balance values around drench capacity of different body parts
            int mult = enchantment_cache->modify_value( enchant_vals::mod::SWEAT_MULTIPLIER,
                1 ) * get_part_drench_capacity( bp ) / 100;
            mod_part_wetness( bp, bound_mod_to_vals( get_part_wetness( bp ), val * mult,
                    it.get_max_val( "PERSPIRATION", reduced ) * mult,
                    it.get_min_val( "PERSPIRATION", reduced ) * mult ) );
        }
    }

    // Handle sleepiness
    val = get_effect( "SLEEPINESS", reduced );
    // Prevent ongoing sleepiness effects while asleep.
    // These are meant to change how fast you get tired, not how long you sleep.
    if( val != 0 && !in_sleep_state() ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "SLEEPINESS", val, reduced, mod ) ) {
            mod_sleepiness( bound_mod_to_vals( get_sleepiness(), val, it.get_max_val( "SLEEPINESS", reduced ),
                                               it.get_min_val( "SLEEPINESS", reduced ) ) );
        }
    }

    // Handle focus
    val = get_effect( "FOCUS", reduced );
    if( val != 0 ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "FOCUS", val, reduced, mod ) ) {
            mod_focus( bound_mod_to_vals( get_focus(), val, it.get_max_val( "FOCUS", reduced ),
                                          it.get_min_val( "FOCUS", reduced ) ) );
        }
    }

    // Handle Radiation
    val = get_effect( "RAD", reduced );
    if( val != 0 ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "RAD", val, reduced, mod ) ) {
            mod_rad( bound_mod_to_vals( get_rad(), val, it.get_max_val( "RAD", reduced ), 0 ) );
            // Radiation can't go negative
            if( get_rad() < 0 ) {
                set_rad( 0 );
            }
        }
    }

    // Handle Pain
    val = get_effect( "PAIN", reduced );
    if( val != 0 ) {
        mod = 1;
        if( it.get_sizing( "PAIN" ) ) {
            if( has_trait( trait_FAT ) ) {
                mod *= 1.5;
            }
            if( get_size() == creature_size::large ) {
                mod *= 2;
            }
            if( get_size() == creature_size::huge ) {
                mod *= 3;
            }
        }
        if( is_new || it.activated( calendar::turn, "PAIN", val, reduced, mod ) ) {
            int pain_inc = bound_mod_to_vals( get_pain(), val, it.get_max_val( "PAIN", reduced ), 0 );
            mod_pain( pain_inc, it.get_bp() );
            if( pain_inc > 0 ) {
                ccb::domains::character::add_pain_msg( *this,  val, bp );
            }
        }
    }

    // Handle Damage
    val = get_effect( "HURT", reduced );
    if( val != 0 ) {
        mod = 1;
        if( it.get_sizing( "HURT" ) ) {
            if( has_trait( trait_FAT ) ) {
                mod *= 1.5;
            }
            if( get_size() == creature_size::large ) {
                mod *= 2;
            }
            if( get_size() == creature_size::huge ) {
                mod *= 3;
            }
        }
        if( is_new || it.activated( calendar::turn, "HURT", val, reduced, mod ) ) {
            if( bp == bodypart_str_id::NULL_ID() ) {
                if( val > 5 ) {
                    add_msg_if_player( m_bad, _( "Your %s HURTS!" ), body_part_name( body_part_torso ) );
                } else if( val > 0 ) {
                    add_msg_if_player( m_bad, _( "Your %s hurts!" ), body_part_name( body_part_torso ) );
                }
                apply_damage( nullptr, body_part_torso, val, true );
            } else {
                if( val > 5 ) {
                    add_msg_if_player( m_bad, _( "Your %s HURTS!" ), body_part_name( bp ) );
                } else if( val > 0 )  {
                    add_msg_if_player( m_bad, _( "Your %s hurts!" ), body_part_name( bp ) );
                }
                apply_damage( nullptr, bp, val, true );
            }
        }
    }

    // Handle Sleep
    val = get_effect( "SLEEP", reduced );
    if( val != 0 ) {
        mod = 1;
        if( ( is_new || it.activated( calendar::turn, "SLEEP", val, reduced, mod ) ) &&
            !has_effect( effect_sleep ) ) {
            add_msg_if_player( _( "You pass out!" ) );
            fall_asleep( time_duration::from_turns( val ) );
        }
    }

    // Handle painkillers
    val = get_effect( "PKILL", reduced );
    if( val != 0 ) {
        mod = it.get_addict_mod( "PKILL", ccb::domains::character::addiction_level( *this,  addiction_opiate ) );
        if( is_new || it.activated( calendar::turn, "PKILL", val, reduced, mod ) ) {
            mod_painkiller( bound_mod_to_vals( get_painkiller(), val, it.get_max_val( "PKILL", reduced ), 0 ) );
        }
    }

    // Handle Blood Pressure
    val = get_effect( "BLOOD_PRESSURE", reduced );
    if( val != 0 ) {
        if( is_new || it.activated( calendar::turn, "BLOOD_PRESSURE", val, reduced, mod ) ) {
            ccb::domains::character::modify_bp_effect_mod( *this,  bound_mod_to_vals( ccb::domains::character::get_bp_effect_mod( *this ), val, it.get_max_val( "BLOOD_PRESSURE",
                    reduced ), 0 ) );
        }
    }

    // handle heart rate
    val = get_effect( "HEART_RATE", reduced );
    if( val != 0 ) {
        if( is_new || it.activated( calendar::turn, "HEART_RATE", val, reduced, mod ) ) {
            ccb::domains::character::modify_heartrate_effect_mod( *this,  bound_mod_to_vals( ccb::domains::character::get_heartrate_effect_mod( *this ), val,
                    it.get_max_val( "HEART_RATE", reduced ), 0 ) );
        }
    }
    // handle perspiration rate
    val = get_effect( "RESPIRATION_RATE", reduced );
    if( val != 0 ) {
        if( is_new || it.activated( calendar::turn, "RESPIRATION_RATE", val, reduced, mod ) ) {
            ccb::domains::character::modify_respiration_effect_mod( *this,  bound_mod_to_vals( ccb::domains::character::get_respiration_effect_mod( *this ), val,
                    it.get_max_val( "RESPIRATION_RATE", reduced ), 0 ) );
        }
    }


    // Handle coughing
    mod = 1;
    val = 0;
    if( it.activated( calendar::turn, "COUGH", val, reduced, mod ) ) {
        ccb::domains::character::cough( *this,  it.get_harmful_cough() );
    }

    // Handle vomiting
    mod = ccb::domains::character::vomit_mod( *this );
    val = 0;
    if( it.activated( calendar::turn, "VOMIT", val, reduced, mod ) ) {
        vomit();
    }

    // Handle stamina
    val = get_effect( "STAMINA", reduced );
    if( val != 0 ) {
        mod = 1;
        if( is_new || it.activated( calendar::turn, "STAMINA", val, reduced, mod ) ) {
            mod_stamina( bound_mod_to_vals( get_stamina(), val,
                                            it.get_max_val( "STAMINA", reduced ),
                                            it.get_min_val( "STAMINA", reduced ) ) );
        }
    }

    // Speed and stats are handled in recalc_speed_bonus and reset_stats respectively
    if( !is_new ) {
        return;
    }

    const std::string body_part =
        it.get_bp() == bodypart_str_id::NULL_ID() ?
        std::string() : it.get_bp().id().str();
    const cata::lua_platform::native_callback_arguments payload = {
        { "character", static_cast < const Character * >( this ) },
        {
            "effect", cata::lua_platform::native_callback_id {
                "effect", it.get_id().str()
            }
        },
        {
            "body_part", cata::lua_platform::native_callback_id {
                "body_part", body_part
            }
        },
        { "intensity", std::int64_t { it.get_intensity() } }
    };
    const bool dispatch_added =
        it.has_flag( flag_EFFECT_LUA_ON_ADDED ) &&
        cata::lua_platform::has_native_hook(
            "on_character_effect_added" );
    const bool dispatch_tick =
        it.has_flag( flag_EFFECT_LUA_ON_TICK ) &&
        cata::lua_platform::has_native_hook( "on_character_effect" );
    if( dispatch_added ) {
        cata::lua_platform::dispatch_native_hook(
            "on_character_effect_added", payload );
    }
    if( dispatch_tick ) {
        cata::lua_platform::dispatch_native_hook(
            "on_character_effect", payload );
    }
}

void Character::process_effects()
{
    map &here = get_map();

    //Special Removals
    if( has_effect( effect_darkness ) && g->is_in_sunlight( pos_bub() ) ) {
        remove_effect( effect_darkness );
    }
    if( has_trait( trait_M_IMMUNE ) && has_effect( effect_fungus ) ) {
        vomit();
        remove_effect( effect_fungus );
        add_msg_if_player( m_bad, _( "We have mistakenly colonized a local guide!  Purging now." ) );
    }
    if( has_trait( trait_PARAIMMUNE ) && ( has_effect( effect_dermatik ) ||
                                           has_effect( effect_tapeworm ) ||
                                           has_effect( effect_blood_spiders ) ||
                                           has_effect( effect_bloodworms ) || has_effect( effect_brainworms ) ||
                                           has_effect( effect_paincysts ) ) ) {
        remove_effect( effect_dermatik );
        remove_effect( effect_tapeworm );
        remove_effect( effect_bloodworms );
        remove_effect( effect_blood_spiders );
        remove_effect( effect_brainworms );
        remove_effect( effect_paincysts );
        add_msg_if_player( m_good, _( "Something writhes inside of you as it dies." ) );
    }
    if( has_flag( json_flag_ACIDBLOOD ) && ( has_effect( effect_dermatik ) ||
            has_effect( effect_bloodworms ) ||
            has_effect( effect_blood_spiders ) ||
            has_effect( effect_brainworms ) ) ) {
        remove_effect( effect_dermatik );
        remove_effect( effect_bloodworms );
        remove_effect( effect_blood_spiders );
        remove_effect( effect_brainworms );
    }
    if( has_trait( trait_EATHEALTH ) && has_effect( effect_tapeworm ) ) {
        remove_effect( effect_tapeworm );
        add_msg_if_player( m_good, _( "Your bowels gurgle as something inside them dies." ) );
    }
    if( has_flag( json_flag_INFECTION_IMMUNE ) && ( has_effect( effect_bite ) ||
            has_effect( effect_infected ) ||
            has_effect( effect_recover ) ) ) {
        remove_effect( effect_bite );
        remove_effect( effect_infected );
        remove_effect( effect_recover );
    }

    // Clear hardcoded bonuses from last turn; recalculated in process_one_effect
    ccb::domains::character::clear_hardcoded_effect_stat_modifiers( *this );
    struct lua_effect_tick {
        std::string effect;
        std::string body_part;
        int intensity;
    };
    const bool has_lua_effect_hook =
        cata::lua_platform::has_native_hook( "on_character_effect" );
    std::vector < lua_effect_tick > lua_effect_ticks;
    //Human only effects
    for( std::pair < const efftype_id, std::map < bodypart_id, effect>> &elem : *effects ) {
        for( std::pair < const bodypart_id, effect > &_effect_it : elem.second ) {
            process_one_effect( _effect_it.second, false );
            if( has_lua_effect_hook &&
                _effect_it.second.has_flag(
                    flag_EFFECT_LUA_ON_TICK ) ) {
                const bodypart_id body_part =
                    _effect_it.second.get_bp();
                lua_effect_ticks.push_back( {
                    _effect_it.second.get_id().str(),
                    body_part == bodypart_str_id::NULL_ID() ?
                    std::string() : body_part.id().str(),
                                             _effect_it.second.get_intensity()
                } );
            }
        }
    }
    for( const lua_effect_tick &tick : lua_effect_ticks ) {
        cata::lua_platform::dispatch_native_hook(
        "on_character_effect", {
            {
                "character",
                static_cast < const Character * >( this )
            },
            {
                "effect", cata::lua_platform::native_callback_id {
                    "effect", tick.effect
                }
            },
            {
                "body_part", cata::lua_platform::native_callback_id {
                    "body_part", tick.body_part
                }
            },
            { "intensity", std::int64_t { tick.intensity } }
        } );
    }

    // Apply new effects from effect->effect chains
    while( !scheduled_effects.empty() ) {
        const scheduled_effect_t &effect = scheduled_effects.front();

        add_effect( effect_source::empty(),
                    effect.eff_id,
                    effect.dur,
                    effect.bp,
                    effect.permanent,
                    effect.intensity,
                    effect.force,
                    effect.deferred );

        scheduled_effects.pop();
    }

    // Perform immediate effect removals
    while( !terminating_effects.empty() ) {

        const terminating_effect_t &effect = terminating_effects.front();

        remove_effect( effect.eff_id, effect.bp );

        terminating_effects.pop();
    }

    // Being stuck in tight spaces sucks. TODO: could be expanded to apply to non-vehicle conditions.
    if( will_be_cramped_in_vehicle_tile( here, pos_abs() ) ) {
        if( is_npc() && !has_effect( effect_narcosis ) ) {
            npc &as_npc = dynamic_cast < npc & >( *this );
            as_npc.complain_about( "cramped_vehicle", 30_minutes, "<cramped_vehicle>", false );
        }
    } else {
        remove_effect( effect_cramped_space );
    }

    Creature::process_effects();
}

time_duration ccb::domains::character::estimate_effect_dur( const Character &char_self,  const skill_id &relevant_skill,
        const efftype_id &effect, const time_duration &error_magnitude,
        const time_duration &minimum_error, int threshold, const Creature &target )
{
    const time_duration zero_duration = 0_turns;

    int skill_lvl = char_self.get_skill_level( relevant_skill );

    time_duration estimate = std::max( zero_duration, target.get_effect_dur( effect ) +
                                       rng_float( -1, 1 ) * ( minimum_error + ( error_magnitude - minimum_error ) *
                                           std::max( 0.0, static_cast < double >( threshold - skill_lvl ) / threshold ) ) );
    return estimate;
}
