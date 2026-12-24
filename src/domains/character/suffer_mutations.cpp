#include "domains/character/suffer_internal.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "activities/activity_helpers.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/systems/magic.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/stats/modifier_stack.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/systems/output_text.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const bionic_id bio_dis_acid( "bio_dis_acid" );
static const bionic_id bio_dis_shock( "bio_dis_shock" );
static const bionic_id bio_geiger( "bio_geiger" );
static const bionic_id bio_power_weakness( "bio_power_weakness" );
static const bionic_id bio_radleak( "bio_radleak" );
static const bionic_id bio_synlungs( "bio_synlungs" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_deaf( "deaf" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_iodine( "iodine" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_visuals( "visuals" );
static const itype_id itype_bone( "bone" );
static const itype_id itype_e_handcuffs( "e_handcuffs" );
static const json_character_flag json_flag_ETHEREAL( "ETHEREAL" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const json_character_flag json_flag_RAD_DETECT( "RAD_DETECT" );
static const morale_type morale_pyromania_nearfire( "morale_pyromania_nearfire" );
static const morale_type morale_pyromania_nofire( "morale_pyromania_nofire" );
static const morale_type morale_pyromania_startfire( "morale_pyromania_startfire" );
static const trait_id trait_CHAOTIC( "CHAOTIC" );
static const trait_id trait_CHAOTIC_BAD( "CHAOTIC_BAD" );
static const trait_id trait_MUCUS_SECRETION( "MUCUS_SECRETION" );
static const trait_id trait_PER_SLIME( "PER_SLIME" );
static const trait_id trait_PYROMANIA( "PYROMANIA" );
static const trait_id trait_RADIOACTIVE1( "RADIOACTIVE1" );
static const trait_id trait_RADIOACTIVE2( "RADIOACTIVE2" );
static const trait_id trait_RADIOACTIVE3( "RADIOACTIVE3" );
static const trait_id trait_RADIOGENIC( "RADIOGENIC" );
static const trait_id trait_RADIOPHILE( "RADIOPHILE" );
static const trait_id trait_SHARKTEETH( "SHARKTEETH" );
static const trait_id trait_SNAIL_TRAIL( "SNAIL_TRAIL" );
static const trait_id trait_SORES( "SORES" );
static const trait_id trait_UNSTABLE( "UNSTABLE" );
static const trait_id trait_WEB_SPINNER( "WEB_SPINNER" );
static const trait_id trait_WEB_WEAVER( "WEB_WEAVER" );
static const trait_id trait_WINGS_INSECT_active( "WINGS_INSECT_active" );

void suffer::mutation_power( Character &you, const trait_id &mut_id )
{
    if( ccb::domains::character::get_cost_timer( you,  mut_id ) > 0_turns ) {
        // Not ready to consume cost yet, the timer ticks on
        ccb::domains::character::mod_cost_timer( you,  mut_id, -1_turns );
    } else {
        // Ready to consume cost: pay the power cost and reset timer
        if( mut_id->cooldown > 0_turns ) {
            ccb::domains::character::set_cost_timer( you,  mut_id, mut_id->cooldown - 1_turns );
        }
        if( mut_id->hunger ) {
            if( you.get_bmi_fat() < character_weight_category::underweight ) {
                you.add_msg_if_player( m_warning,
                                       _( "You're too malnourished to keep your %s going." ),
                                       you.mutation_name( mut_id ) );
                you.deactivate_mutation( mut_id );
            } else {
                // does not directly modify hunger, but burns kcal
                you.mod_stored_kcal( -mut_id->cost );
            }
        }
        if( mut_id->thirst ) {
            // Well into Dehydrated
            if( you.get_thirst() >= 260 ) {
                you.add_msg_if_player( m_warning,
                                       _( "You're too dehydrated to keep your %s going." ),
                                       you.mutation_name( mut_id ) );
                you.deactivate_mutation( mut_id );
            } else {
                you.mod_thirst( mut_id->cost );
            }
        }
        if( mut_id->sleepiness ) {
            // Exhausted
            if( you.get_sleepiness() >= sleepiness_levels::EXHAUSTED ) {
                you.add_msg_if_player( m_warning,
                                       _( "You're too exhausted to keep your %s going." ),
                                       you.mutation_name( mut_id ) );
                you.deactivate_mutation( mut_id );
            } else {
                you.mod_sleepiness( mut_id->cost );
            }
        }
        if( mut_id->mana ) {
            // no enough mana
            if( you.progression().magic->available_mana() < mut_id->cost ) {
                you.add_msg_if_player( m_warning,
                                       _( "You don't have enough mana to keep your %s going." ),
                                       you.mutation_name( mut_id ) );
                you.deactivate_mutation( mut_id );
            } else {
                you.progression().magic->mod_mana( you, -mut_id->cost );
            }
        }

        if( mut_id->stamina ) {
            // no enough stamina
            if( you.get_stamina() < mut_id->cost ) {
                you.add_msg_if_player( m_warning,
                                       _( "You don't have enough stamina to keep your %s going." ),
                                       you.mutation_name( mut_id ) );
                you.deactivate_mutation( mut_id );
            } else {
                you.mod_stamina( -mut_id->cost );
            }
        }

        if( mut_id->platform_on_process ) {
            mut_id->platform_on_process( you, mut_id );
        }
        ccb::sim::scripting::active_domain_script_port(
        you.world() ).dispatch_native_hook( "on_mutation_processed", {
            { "character", static_cast<const Character *>( &you ) },
            { "mutation", ccb::sim::scripting::DomainCallbackId{ "mutation", mut_id.str() } },
            { "activation_cost", static_cast<std::int64_t>( mut_id->cost ) },
            { "cooldown_turns", static_cast<std::int64_t>( to_turns<int>( mut_id->cooldown ) ) }
        } );
    }
}

void suffer::from_item_dropping( Character &you )
{
    if( you.has_effect( effect_incorporeal ) && !you.has_flag( json_flag_ETHEREAL ) ) {
        std::vector<item *> dump = you.inv_dump();
        std::list<item> tumble_items;
        for( item *dump_item : dump ) {
            if( !dump_item->has_flag( flag_NO_UNWIELD ) && !dump_item->has_flag( flag_NO_TAKEOFF ) &&
                !dump_item->has_flag( flag_INTEGRATED ) ) {
                tumble_items.push_back( *dump_item );
            }
        }
        put_into_vehicle_or_drop( you, item_drop_reason::tumbling, tumble_items );
        for( item *i : dump ) {
            you.i_rem( i );
        }
    }
}

void suffer::from_other_mutations( Character &you )
{
    map &here = you.active_map();
    const tripoint_bub_ms position = you.pos_bub();
    if( you.has_trait( trait_SHARKTEETH ) && one_turn_in( you.world(),  24_hours ) ) {
        you.add_msg_if_player( m_neutral, _( "You shed a tooth!" ) );
        here.spawn_item( position, itype_bone, 1 );
    }

    if( you.has_trait( trait_WINGS_INSECT_active ) ) {
        //~Sound of buzzing Insect Wings
        sounds::sound( you.world(), position, 10, sounds::sound_t::movement, _( "BZZZZZ" ), false,
                       "misc", "insect_wings" );
    }

    if( you.has_trait( trait_SORES ) ) {
        for( const bodypart_id &bp : you.get_all_body_parts() ) {
            if( bp == bodypart_id( "head" ) ) {
                continue;
            }
            int sores_pain = 5 + 0.4 * std::abs( ccb::domains::character::encumb( you,  bp ) );
            if( you.get_pain() < sores_pain ) {
                you.set_pain( sores_pain );
            }
        }
    }
    //Web Weavers...weave web
    if( you.has_active_mutation( trait_WEB_WEAVER ) && !you.body_state().in_vehicle ) {
        // this adds intensity to if its not already there.
        here.add_field( position, fd_web, 1 );

    }

    if( you.has_active_mutation( trait_SNAIL_TRAIL ) && !you.body_state().in_vehicle ) {
        here.add_field( position, fd_sludge, 1 );

    }

    // Blind/Deaf for brief periods about once an hour,
    // and visuals about once every 30 min.
    if( you.has_trait( trait_PER_SLIME ) ) {
        if( one_turn_in( you.world(),  1_hours ) && !you.has_effect( effect_deaf ) ) {
            you.add_msg_if_player( m_bad, _( "Suddenly, you can't hear anything!" ) );
            you.add_effect( effect_deaf, ccb::sim::random::range( you.world(),  20_minutes, 60_minutes ) );
        }
        if( one_turn_in( you.world(),  1_hours ) && !you.has_effect( effect_blind ) ) {
            you.add_msg_if_player( m_bad, _( "Suddenly, your eyes stop working!" ) );
            you.add_effect( effect_blind, ccb::sim::random::range( you.world(),  2_minutes, 6_minutes ) );
        }
        // Yes, you can be blind and hallucinate at the same time.
        // Your post-human biology is truly remarkable.
        if( one_turn_in( you.world(),  30_minutes ) && !you.has_effect( effect_visuals ) ) {
            you.add_msg_if_player( m_bad, _( "Your visual centers must be acting up…" ) );
            you.add_effect( effect_visuals, ccb::sim::random::range( you.world(),  36_minutes, 72_minutes ) );
        }
    }

    if( you.has_trait( trait_WEB_SPINNER ) && !you.body_state().in_vehicle &&
        ccb::sim::random::chance( you.world(),  3 ) ) {
        // this adds intensity to if its not already there.
        here.add_field( position, fd_web, 1 );
    }

    if( you.has_trait( trait_MUCUS_SECRETION ) && !you.body_state().in_vehicle &&
        ccb::sim::random::chance( you.world(),  2033 ) ) {
        here.add_field( position, fd_sludge, 1 );
    }

    bool should_mutate = you.has_trait( trait_UNSTABLE ) && !you.has_trait( trait_CHAOTIC_BAD ) &&
                         one_turn_in( you.world(),  48_hours );
    should_mutate |= ( you.has_trait( trait_CHAOTIC ) || you.has_trait( trait_CHAOTIC_BAD ) ) &&
                     one_turn_in( you.world(),  12_hours );
    if( should_mutate ) {
        you.mutate();
    }

    const bool needs_fire = !you.has_morale( morale_pyromania_nearfire ) &&
                            !you.has_morale( morale_pyromania_startfire );
    if( you.has_trait( trait_PYROMANIA ) && needs_fire && !you.in_sleep_state() &&
        calendar::once_every( you.world(), 2_hours ) ) {
        you.add_morale( morale_pyromania_nofire, -1, -30, 24_hours, 24_hours, true );
        if( calendar::once_every( you.world(), 4_hours ) ) {
            const translation smokin_hot_fiyah =
                SNIPPET.random_from_category( "pyromania_withdrawal", you.world() ).value_or( translation() );
            you.add_msg_if_player( m_bad, "%s", smokin_hot_fiyah );
        }
    }
}

void suffer::from_radiation( Character &you )
{
    map &here = you.active_map();
    // get radioactive leak level of your inventory
    float item_radiation = ccb::domains::character::get_leak_level( you );
    const int map_radiation = ccb::domains::maps::get_radiation( here,  you.pos_bub() );
    float rads = map_radiation / 100.0f + item_radiation / 10.0f;

    int rad_mut = 0;
    if( you.has_trait( trait_RADIOACTIVE3 ) ) {
        rad_mut = 3;
    } else if( you.has_trait( trait_RADIOACTIVE2 ) ) {
        rad_mut = 2;
    } else if( you.has_trait( trait_RADIOACTIVE1 ) ) {
        rad_mut = 1;
    }

    // Spread less radiation when sleeping (slower metabolism etc.)
    // Otherwise it can quickly get to the point where you simply can't sleep at all
    const bool rad_mut_proc = rad_mut > 0 &&
                              ccb::sim::random::ratio( you.world(),  rad_mut, to_turns<int>( you.in_sleep_state() ?
                                      3_hours : 30_minutes ) );

    bool has_helmet = false;
    const bool power_armored = ccb::domains::character::is_wearing_power_armor( you,  &has_helmet );
    const bool rad_resist = power_armored || you.worn_with_flag( flag_RAD_RESIST );

    if( rad_mut > 0 ) {
        const bool kept_in = ccb::domains::character::is_rad_immune( you ) || ( rad_resist &&
                             !ccb::sim::random::chance( you.world(),  4 ) );
        if( kept_in ) {
            // As if standing on a map tile with radiation level equal to rad_mut
            rads += rad_mut / 100.0f;
        }

        if( rad_mut_proc && !kept_in ) {
            // Irradiate a random nearby point
            // If you can't, irradiate the player instead
            tripoint_bub_ms rad_point = you.pos_bub() + point( ccb::sim::random::range( you.world(),  -3, 3 ),
                                        ccb::sim::random::range( you.world(),  -3, 3 ) );
            // TODO: Radioactive vehicles?
            if( ccb::domains::maps::get_radiation( here,  rad_point ) < rad_mut ) {
                ccb::domains::maps::adjust_radiation( here,  rad_point, 1 );
            } else {
                rads += rad_mut;
            }
        }
    }

    // Used to control vomiting from radiation to make it not-annoying
    bool radiation_increasing = ccb::domains::character::irradiate( you,  rads );

    if( radiation_increasing && calendar::once_every( you.world(), 3_minutes ) ) {
        if( you.has_bionic( bio_geiger ) ) {
            you.add_msg_if_player( m_warning,
                                   _( "You feel an anomalous sensation coming from "
                                      "your radiation sensors." ) );
        } else if( you.has_active_mutation( trait_RADIOPHILE ) ) {
            you.add_msg_if_player( m_warning,
                                   _( "Your flesh tingles with an air of danger, "
                                      "yet it is strangely pleasurable." ) );
        }
    }

    if( calendar::once_every( you.world(), 15_minutes ) ) {
        if( you.get_rad() < 0 ) {
            you.set_rad( 0 );
        } else if( you.get_rad() > 2000 ) {
            you.set_rad( 2000 );
        }
        // Linear increase in chance to mutate with irriadation level.
        // 100 rads = 1 / 10000
        // 110 rads = 10 / 10000 = 1 / 1000
        // 200 rads = 100 / 10000 = 1 / 100
        // 1000 rads = 900 / 10000 = 9 / 100 = 10% !!!
        // 2000 rads = 2000 / 10000 = 1 / 5 = 20% !!!
        if( options_manager::get_option<bool>( you.world() != nullptr ? you.world()->options() :
                                               nullptr, "RAD_MUTATION" ) &&
            ccb::sim::random::range( you.world(),  100, 10000 ) < you.get_rad() ) {
            if( you.world() != nullptr && you.world()->events() != nullptr ) {
                you.world()->events()->send<event_type::character_radioactively_mutates>( you.getID() );
            }
        }
        if( you.get_rad() > 50 && ccb::sim::random::range( you.world(),  1, 3000 ) < you.get_rad() &&
            ( you.metabolism().stomach.contains() > 0_ml || radiation_increasing || !you.in_sleep_state() ) ) {
            you.vomit();
            you.mod_rad( -1 );
        }
    }

    const bool radiogenic = you.has_trait( trait_RADIOGENIC );
    if( radiogenic && calendar::once_every( you.world(), 30_minutes ) && you.get_rad() > 0 ) {
        // At 200 irradiation, twice as fast as REGEN
        if( ccb::sim::random::ratio( you.world(),  you.get_rad(), 200 ) ) {
            you.healall( 1 );
            if( rad_mut == 0 ) {
                // Don't heal radiation if we're generating it naturally
                // That would counter the main downside of radioactivity
                you.mod_rad( -5 );
            }
        }
    }

    if( calendar::once_every( you.world(), 1_days ) ) {
        if( !radiogenic && you.get_rad() > 0 ) {
            you.mod_daily_health( -you.get_rad(), -200 );
        }
    }

    if( you.get_rad() > 200 && calendar::once_every( you.world(), 10_minutes ) &&
        ccb::sim::random::ratio( you.world(),  you.get_rad(), 1000 ) ) {
        you.hurtall( 1, nullptr );
        you.mod_rad( -5 );
    }

    while( you.metabolism().slow_rad >= 1000 ) {
        you.mod_rad( 1 );
        you.metabolism().slow_rad -= 1000;
    }
}

void suffer::from_bad_bionics( Character &you )
{
    // Negative bionics effects
    if( you.has_bionic( bio_synlungs ) &&
        !ccb::domains::character::has_active_bionic( you,  bio_synlungs ) &&
        !you.has_effect( effect_narcosis ) ) {
        if( you.get_power_level() >= bio_synlungs->power_trigger ) {
            std::optional<bionic *> bio_opt = you.find_bionic_by_type( bio_synlungs );
            you.activate_bionic( **bio_opt );
        } else {
            you.mod_stamina( -2000 );
            you.add_msg_if_player( m_bad, _( "Emergency!  User's lungs are not powered!" ) );
        }
    }
    if( you.has_bionic( bio_dis_shock ) && you.get_power_level() > bio_dis_shock->power_trigger &&
        one_turn_in( you.world(),  2_hours ) &&
        !you.has_effect( effect_narcosis ) ) {
        if( !you.has_flag( json_flag_PAIN_IMMUNE ) ) {
            you.add_msg_if_player( m_bad, _( "You suffer a painful electrical discharge!" ) );
            you.mod_pain( 1 );
        } else {
            you.add_msg_if_player( m_bad, _( "You experience an electrical discharge!" ) );
        }
        you.mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );
        ccb::domains::character::mod_power_level( you,  -bio_dis_shock->power_trigger );

        item_location weapon = you.get_wielded_item();
        if( weapon && weapon->typeId() == itype_e_handcuffs && weapon->charges > 0 ) {
            weapon->charges -= ccb::sim::random::range( you.world(),  1, 3 ) * 50;
            if( weapon->charges < 1 ) {
                weapon->charges = 1;
            }

            you.add_msg_if_player( m_good, _( "The %s seems to be affected by the discharge." ),
                                   weapon->tname() );
        }
        sfx::play_variant_sound( you.world(), "bionics", "elec_discharge", 100 );
    }
    if( you.has_bionic( bio_dis_acid ) && one_turn_in( you.world(),  150_minutes ) ) {
        if( !you.has_flag( json_flag_PAIN_IMMUNE ) ) {
            you.add_msg_if_player( m_bad, _( "You suffer a burning acidic discharge!" ) );
        } else {
            you.add_msg_if_player( m_bad, _( "You experience an acidic discharge!" ) );
        }
        you.hurtall( 1, nullptr );
        sfx::play_variant_sound( you.world(), "bionics", "acid_discharge", 100 );
        if( you.world() != nullptr ) {
            sfx::do_player_death_hurt( you.world()->player(), false );
        }
    }
    if( you.has_bionic( bio_power_weakness ) && ccb::domains::character::has_max_power( you ) &&
        you.get_power_level() >= you.get_max_power_level() * .75 ) {
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::str,
                "suffer:bio_power_weakness",
                "Power Weakness", -3 );
    }
    if( you.has_bionic( bio_radleak ) && one_turn_in( you.world(),  300_minutes ) ) {
        you.add_msg_if_player( m_bad, _( "You CBM leaks radiation." ) );
        if( you.has_effect( effect_iodine ) ) {
            you.mod_rad( 2 );
        } else {
            you.mod_rad( 5 );
        }
    }
}

bool ccb::domains::character::irradiate( Character &char_self,  float rads, bool bypass )
{
    int rad_mut = 0;
    if( char_self.has_trait( trait_RADIOACTIVE3 ) ) {
        rad_mut = 3;
    } else if( char_self.has_trait( trait_RADIOACTIVE2 ) ) {
        rad_mut = 2;
    } else if( char_self.has_trait( trait_RADIOACTIVE1 ) ) {
        rad_mut = 1;
    }

    if( rads > 0 ) {
        bool has_helmet = false;
        const bool power_armored = ccb::domains::character::is_wearing_power_armor( char_self,
                                   &has_helmet );
        const bool rad_resist = power_armored || char_self.worn_with_flag( flag_RAD_RESIST );

        if( ccb::domains::character::is_rad_immune( char_self ) && !bypass ) {
            // Power armor and some high-tech gear protects completely from radiation
            rads = 0.0f;
        } else if( rad_resist && !bypass ) {
            rads /= 4.0f;
        }

        if( char_self.has_effect( effect_iodine ) ) {
            // Radioactive mutation makes iodine less efficient (but more useful)
            rads *= 0.3f + 0.1f * rad_mut;
        }

        int rads_max = roll_remainder( char_self.world(),  rads );
        char_self.mod_rad( ccb::sim::random::range( char_self.world(),  0, rads_max ) );

        // Apply rads to any radiation badges that are exposed (worn or wielded)
        for( item *const it : char_self.inv_dump() ) {
            if( !it->has_flag( json_flag_RAD_DETECT ) ) {
                continue;
            }

            // Actual irradiation levels of badges and the player aren't precisely matched.
            // This is intentional.
            const int before = it->irradiation;

            const int delta = ccb::sim::random::range( char_self.world(),  0, rads_max );
            if( delta == 0 ) {
                continue;
            }

            it->irradiation += delta;

            // If in inventory (not worn), don't print anything.
            if( char_self.inventory_state().inv->has_item( *it ) ) {
                continue;
            }

            // If the color hasn't changed, don't print anything.
            const std::string &col_before = rad_badge_color( before ).first;
            const std::string &col_after = rad_badge_color( it->irradiation ).first;
            if( col_before == col_after ) {
                continue;
            }

            //~ %1$s = previous badge color, %2%s = current badge color
            char_self.add_msg_if_player( m_bad, _( "Your radiation badge changes from %1$s to %2$s!" ),
                                         col_before, col_after );
        }

        if( rads > 0.0f ) {
            return true;
        }
    }
    return false;
}
