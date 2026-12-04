#include <algorithm>
#include "sim/session/viewport_presentation_port.h"
#include <array>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_helpers.h"
#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "effect.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "field_type.h"
#include "fungal_effects.h"
#include "game.h"
#include "game_constants.h"
#include "item.h"
#include "item_location.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "martialarts.h"
#include "messages.h"
#include "mongroup.h"
#include "player_activity.h"
#include "player_control.h"
#include "point.h"
#include "ret_val.h"
#include "rng.h"
#include "sim/effects/periodic_effect_engine.h"
#include "sim/stats/modifier_stack.h"
#include "sim/world/world_runtime.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "teleport.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "uistate.h"
#include "units.h"
#include "vitamin.h"
#include "weather.h"
#include "weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/map/map_destruction_ops.h"

static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );

static const bionic_id bio_sleep_shutdown( "bio_sleep_shutdown" );

static const damage_type_id damage_heat( "heat" );

static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_alarm_clock( "alarm_clock" );
static const efftype_id effect_anemia( "anemia" );
static const efftype_id effect_antibiotic( "antibiotic" );
static const efftype_id effect_antifungal( "antifungal" );
static const efftype_id effect_asthma( "asthma" );
static const efftype_id effect_attention( "attention" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_bloodworms( "bloodworms" );
static const efftype_id effect_boomered( "boomered" );
static const efftype_id effect_brainworms( "brainworms" );
static const efftype_id effect_cold( "cold" );
static const efftype_id effect_datura( "datura" );
static const efftype_id effect_disabled( "disabled" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_evil( "evil" );
static const efftype_id effect_fake_common_cold( "fake_common_cold" );
static const efftype_id effect_fake_flu( "fake_flu" );
static const efftype_id effect_formication( "formication" );
static const efftype_id effect_frostbite( "frostbite" );
static const efftype_id effect_fungus( "fungus" );
static const efftype_id effect_hallu( "hallu" );
static const efftype_id effect_hot( "hot" );
static const efftype_id effect_hypovolemia( "hypovolemia" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_lying_down( "lying_down" );
static const efftype_id effect_melatonin_sleep( "melatonin_sleep" );
static const efftype_id effect_mending( "mending" );
static const efftype_id effect_meth( "meth" );
static const efftype_id effect_motor_seizure( "motor_seizure" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_paincysts( "paincysts" );
static const efftype_id effect_panacea( "panacea" );
static const efftype_id effect_rat( "rat" );
static const efftype_id effect_recover( "recover" );
static const efftype_id effect_redcells_anemia( "redcells_anemia" );
static const efftype_id effect_shakes( "shakes" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_slept_through_alarm( "slept_through_alarm" );
static const efftype_id effect_spores( "spores" );
static const efftype_id effect_strong_antibiotic( "strong_antibiotic" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_tapeworm( "tapeworm" );
static const efftype_id effect_teleglow( "teleglow" );
static const efftype_id effect_tetanus( "tetanus" );
static const efftype_id effect_tindrift( "tindrift" );
static const efftype_id effect_toxin_buildup( "toxin_buildup" );
static const efftype_id effect_valium( "valium" );
static const efftype_id effect_visuals( "visuals" );
static const efftype_id effect_weak_antibiotic( "weak_antibiotic" );
static const efftype_id effect_winded( "winded" );

static const flag_id json_flag_TOURNIQUET( "TOURNIQUET" );

static const furn_str_id furn_f_rubble_rock( "f_rubble_rock" );

static const json_character_flag json_flag_ALARMCLOCK( "ALARMCLOCK" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const json_character_flag json_flag_CANNOT_TAKE_DAMAGE( "CANNOT_TAKE_DAMAGE" );
static const json_character_flag json_flag_INFECTION_RECOVERY( "INFECTION_RECOVERY" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const json_character_flag json_flag_PAUSE_BODYPART_INFECTION( "PAUSE_BODYPART_INFECTION" );
static const json_character_flag json_flag_PAUSE_INFECTIONS( "PAUSE_INFECTIONS" );
static const json_character_flag json_flag_SEESLEEP( "SEESLEEP" );

static const mongroup_id GROUP_NETHER( "GROUP_NETHER" );

static const mutation_category_id mutation_category_MYCUS( "MYCUS" );
static const mutation_category_id mutation_category_RAT( "RAT" );
static const mutation_category_id mutation_category_TROGLOBITE( "TROGLOBITE" );

static const proficiency_id proficiency_prof_wound_care( "prof_wound_care" );
static const proficiency_id proficiency_prof_wound_care_expert( "prof_wound_care_expert" );

static const trait_id trait_ACIDBLOOD( "ACIDBLOOD" );
static const trait_id trait_CHLOROMORPH( "CHLOROMORPH" );
static const trait_id trait_HEAVYSLEEPER( "HEAVYSLEEPER" );
static const trait_id trait_HEAVYSLEEPER2( "HEAVYSLEEPER2" );
static const trait_id trait_HIBERNATE( "HIBERNATE" );
static const trait_id trait_INFRESIST( "INFRESIST" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );
static const trait_id trait_M_SKIN3( "M_SKIN3" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );
static const trait_id trait_UNDINE_SLEEP_WATER( "UNDINE_SLEEP_WATER" );
static const trait_id trait_WATERSLEEP( "WATERSLEEP" );

static const vitamin_id vitamin_blood( "blood" );
static const vitamin_id vitamin_calcium( "calcium" );
static const vitamin_id vitamin_iron( "iron" );
static const vitamin_id vitamin_redcells( "redcells" );

static void eff_fun_onfire( Character &u, effect &it )
{
    const int intense = it.get_intensity();
    u.deal_damage( it.get_source().resolve_creature(), it.get_bp(), damage_instance( damage_heat,
                   ccb::sim::random::range( u.world(),  intense, intense * 2 ) ) );
    if( u.is_limb_broken( it.get_bp() ) ) {
        // Set effect to be cleaned up during effect processing instead of endlessly burning broken limb.
        // TODO: Transfer damage towards core instead? (e.g. broken feet --> try legs, if broken --> try torso etc)
        it.set_duration( 0_turns );
    }
}
static void eff_fun_spores( Character &u, effect &it )
{
    // Equivalent to X in 150000 + health * 100
    const int intense = it.get_intensity();
    if( ( !u.has_trait( trait_M_IMMUNE ) ) && ( ccb::sim::random::chance( u.world(),  100 ) &&
            ccb::sim::random::ratio( u.world(),  intense, 900 + u.get_lifestyle() * 0.6 ) ) ) {
        u.add_effect( effect_fungus, 1_turns, true );
    }
}
static void eff_fun_antifungal( Character &u, effect & )
{
    // antifungal drugs are deadly poison for Marloss people
    if( u.has_trait( trait_THRESH_MYCUS ) && ccb::sim::random::chance( u.world(),  30 ) ) {
        if( ccb::sim::random::chance( u.world(),  10 ) ) {
            u.add_msg_player_or_npc( m_bad, _( "Something burns you from the inside." ),
                                     _( "<npcname> shivers from pain." ) );
        }
        u.mod_pain( 1 );
        // not using u.get_random_body_part() as it is weighted & not fully random
        std::vector<bodypart_id> bparts = u.get_all_body_parts( get_body_part_flags::only_main );
        bodypart_id random_bpart = bparts[ ccb::sim::random::range( u.world(),  0, bparts.size() - 1 ) ];
        u.apply_damage( nullptr, random_bpart, 1 );
    }
}
static void eff_fun_fake_common_cold( Character &u, effect & )
{
    if( calendar::once_every( u.world(),
                              time_duration::from_seconds( ccb::sim::random::range( u.world(),  30, 300 ) ) ) &&
        ccb::sim::random::chance( u.world(),  2 ) ) {
        ccb::domains::character::cough( u,  true );
    }

    avatar &you = u.world() != nullptr ? u.world()->u() : g->runtime().u(); // No NPCs for now.
    if( rl_dist( u.pos_bub(), you.pos_bub() ) <= 1 ) {
        ccb::domains::character::get_sick( you,  false );
    }
}
static void eff_fun_fake_flu( Character &u, effect & )
{
    if( calendar::once_every( u.world(),
                              time_duration::from_seconds( ccb::sim::random::range( u.world(),  30, 300 ) ) ) &&
        ccb::sim::random::chance( u.world(),  2 ) ) {
        ccb::domains::character::cough( u,  true );
    }

    avatar &you = u.world() != nullptr ? u.world()->u() : g->runtime().u(); // No NPCs for now.
    if( rl_dist( u.pos_bub(), you.pos_bub() ) <= 1 ) {
        ccb::domains::character::get_sick( you,  true );
    }
}
static void eff_fun_fungus( Character &u, effect &it )
{
    const int intense = it.get_intensity();
    const bool resists = u.resists_effect( it );
    const int bonus = u.get_lifestyle() / 10 + ( resists ? 100 : 0 );

    // clock the progress
    // hard reverse the clock if you resist fungus
    if( resists ) {
        it.mod_duration( -5_turns );
    } else {
        it.mod_duration( 1_turns );
    }

    switch( intense ) {
        case 1:
            // 0-6 hours symptoms
            if( ccb::sim::random::chance( u.world(),  960 + bonus * 6 ) ) {
                ccb::domains::character::cough( u,  true );
            }
            if( ccb::sim::random::chance( u.world(),  600 + bonus * 6 ) ) {
                u.add_msg_if_player( m_warning, _( "You feel nauseous." ) );
            }
            if( ccb::sim::random::chance( u.world(),  600 + bonus * 6 ) ) {
                u.add_msg_if_player( m_warning, _( "You smell and taste mushrooms." ) );
            }
            break;
        case 2:
            // 6-12 hours of worse symptoms
            if( ccb::sim::random::chance( u.world(),  3600 + bonus * 18 ) ) {
                u.add_msg_if_player( m_bad,  _( "You spasm suddenly!" ) );
                u.mod_moves( -to_moves<int>( 1_seconds ) );
                u.apply_damage( nullptr, bodypart_id( "torso" ), resists ? ccb::sim::random::range( u.world(),  1,
                                5 ) : 5 );
            }
            if( ccb::sim::random::ratio( u.world(),  ccb::domains::character::vomit_mod( u ),
                                         ( 4800 + bonus * 24 ) ) || ccb::sim::random::chance( u.world(),  12000 + bonus * 60 ) ) {
                u.add_msg_player_or_npc( m_bad, _( "You vomit a thick, gray goop." ),
                                         _( "<npcname> vomits a thick, gray goop." ) );

                const int awfulness = ccb::sim::random::range( u.world(),  0,
                                      resists ? ccb::sim::random::range( u.world(),  1, 70 ) : 70 );
                u.set_moves( -to_moves<int>( 2_seconds ) );
                u.mod_hunger( awfulness );
                u.mod_thirst( awfulness );
                ///\EFFECT_STR decreases damage taken by fungus effect
                u.apply_damage( nullptr, bodypart_id( "torso" ), awfulness / std::max( u.get_str(),
                                1 ) ); // can't be healthy
            }
            break;
        case 3:
            // Permanent symptoms, 12+ hours
            if( ccb::sim::random::chance( u.world(),  6000 + bonus * 48 ) ) {
                u.add_msg_player_or_npc( m_bad,  _( "You vomit thousands of live spores!" ),
                                         _( "<npcname> vomits thousands of live spores!" ) );

                u.set_moves( -to_moves<int>( 5_seconds ) );
                map &here = ( u.world() != nullptr &&
                              u.world()->active_map_context() != nullptr ) ? u.world()->current_map() :
                            g->runtime().current_map();
                fungal_effects fe;
                for( const tripoint_bub_ms &sporep : here.points_in_radius( u.pos_bub(), 1 ) ) {
                    if( sporep == u.pos_bub() ) {
                        continue;
                    }
                    fe.fungalize( sporep, &u, 0.25 );
                }
                // We're fucked
            } else if( ccb::sim::random::chance( u.world(),  36000 + bonus * 240 ) ) {
                // determine if we have arms to channel the fungal stalks out of
                bool has_arms_outlet = true;
                for( const bodypart_id &part : u.get_all_body_parts_of_type( bp_type::arm ) ) {
                    if( part->has_flag( json_flag_BIONIC_LIMB ) ) {
                        has_arms_outlet = false;
                    }
                }
                if( has_arms_outlet ) {
                    if( u.is_limb_broken( bodypart_id( "arm_l" ) ) || u.is_limb_broken( bodypart_id( "arm_r" ) ) ) {
                        if( u.is_limb_broken( bodypart_id( "arm_l" ) ) && u.is_limb_broken( bodypart_id( "arm_r" ) ) ) {
                            u.add_msg_player_or_npc( m_bad,
                                                     _( "The flesh on your broken arms bulges.  Fungus stalks burst through!" ),
                                                     _( "<npcname>'s broken arms bulge.  Fungus stalks burst out of the bulges!" ) );
                        } else {
                            u.add_msg_player_or_npc( m_bad,
                                                     _( "The flesh on your broken and unbroken arms bulge.  Fungus stalks burst through!" ),
                                                     _( "<npcname>'s arms bulge.  Fungus stalks burst out of the bulges!" ) );
                        }
                    } else {
                        u.add_msg_player_or_npc( m_bad, _( "Your hands bulge.  Fungus stalks burst through the bulge!" ),
                                                 _( "<npcname>'s hands bulge.  Fungus stalks burst through the bulge!" ) );
                    }
                    u.apply_damage( nullptr, bodypart_id( "arm_l" ), 999 );
                    u.apply_damage( nullptr, bodypart_id( "arm_r" ), 999 );
                } else {
                    // we don't have viable arms, so the fungus does a little chestbursting
                    u.add_msg_player_or_npc( m_bad,
                                             _( "Your chest bulges, and fungal stalks burst out of your skin!" ),
                                             _( "<npcname>'s chest bulges.  Fungus stalks burst out of their skin!" ) );
                    u.apply_damage( nullptr, bodypart_id( "torso" ), 40 );
                    u.add_effect( effect_bleed, 30_minutes, bodypart_id( "torso" ) );
                }
            }
            break;
    }
}
static void eff_fun_rat( Character &u, effect &it )
{
    const int dur = to_turns<int>( it.get_duration() );
    it.set_intensity( dur / 10 );
    if( ccb::sim::random::range( u.world(),  0, 100 ) < dur / 10 ) {
        if( !ccb::sim::random::chance( u.world(),  5 ) ) {
            u.mutate_category( mutation_category_RAT, false, true );
            it.mult_duration( .2 );
        } else {
            u.mutate_category( mutation_category_TROGLOBITE, false, true );
            it.mult_duration( .33 );
        }
    } else if( ccb::sim::random::range( u.world(),  0, 100 ) < dur / 8 ) {
        if( ccb::sim::random::chance( u.world(),  3 ) ) {
            u.vomit();
            it.mod_duration( -1_minutes );
        } else {
            u.add_msg_if_player( m_bad, _( "You feel nauseous!" ) );
            it.mod_duration( 3_turns );
        }
    }
}
static void eff_fun_bleed( Character &u, effect &it )
{
    map &here = ( u.world() != nullptr &&
                  u.world()->active_map_context() != nullptr ) ? u.world()->current_map() :
                g->runtime().current_map();

    if( u.has_flag( json_flag_CANNOT_TAKE_DAMAGE ) ) {
        return;
    }

    // Presuming that during the first-aid process you're putting pressure
    // on the wound or otherwise suppressing the flow. (Kits contain either
    // QuikClot or bandages per the recipe.)
    const int intense = it.get_intensity();
    // tourniquet reduces effective bleeding by 2/3 but doesn't modify the effect's intensity
    // proficiency improves that factor to 3/4 and 4/5 respectively
    bool tourniquet = u.worn_with_flag( json_flag_TOURNIQUET, it.get_bp() );
    int prof_bonus = 3;
    prof_bonus = u.has_proficiency( proficiency_prof_wound_care ) ? prof_bonus + 1 : prof_bonus;
    prof_bonus = u.has_proficiency( proficiency_prof_wound_care_expert ) ? prof_bonus + 1 : prof_bonus;

    if( ( !tourniquet || ccb::sim::random::chance( u.world(),  prof_bonus ) ) &&
        u.mind().activity.id() != ACT_FIRSTAID ) {
        // Prolonged hemorrhage is a significant risk for developing anemia
        // The BLEEDING_RATE enchant only reduces the amount of actual blood you lose, not the pain or severity of the wound
        int bleeding_mod = u.calculate_by_enchantment( intense, enchant_vals::mod::BLEEDING_RATE );
        u.vitamin_mod( vitamin_redcells, -bleeding_mod );
        u.vitamin_mod( vitamin_blood, -bleeding_mod );
        if( ccb::sim::random::chance( u.world(),  400 / intense ) ) {
            u.mod_pain( 1 );
        }
        if( ccb::sim::random::chance( u.world(),  120 / intense ) ) {
            static const translation blood_str = !u.has_trait( trait_ACIDBLOOD ) ?
                                                 to_translation( "bleed_message", "Blood" ) : to_translation( "bleed_message", "Acid" );
            // the numerical values here coincide with the intensity thresholds at which the name of the effect changes
            // i.e. 0-5 intensity is displayed as "Minor Bleeding", 11-20 intensity is displayed as "Bad Bleeding", etc
            static const std::map<int, translation> intensity_strings = {
                { 0, to_translation( "%1s drips from your %2s." ) },
                { 6, to_translation( "%1s leaks from your %2s." ) },
                { 11, to_translation( "%1s flows from your %2s." ) },
                { 21, to_translation( "%1s pours from your %2s!" ) },
                { 31, to_translation( "%1s gushes from your %2s!" ) }
            };
            translation suffer_string = intensity_strings.at( 0 );
            // iterate through intensity levels after the first, stopping before we reach one higher than the actual intensity
            for( auto iter = next( intensity_strings.begin() ); iter != intensity_strings.end(); ++iter ) {
                if( intense < iter->first ) {
                    break;
                }
                suffer_string = iter->second;
            }
            u.bleed( here );
            bodypart_id bp = it.get_bp();
            // piece together the final displayed message here instead of inline, for readability's sake
            // format the chosen string with the relevant variables to make it human-readable, then translate everything we have so far
            // we maintain a generic part-less fallback just in case the effect is added without a target body part, in order to avoid crashes
            const std::string final_message = bp != bodypart_str_id::NULL_ID() ? string_format(
                                                  suffer_string.translated(),
                                                  blood_str, body_part_name( bp ) ) : _( "You lose some blood." );
            // display the final message
            u.add_msg_player_or_npc( m_bad,
                                     final_message,
                                     _( "<npcname> loses some blood." ) );
            if( ( ( u.world() != nullptr && u.world()->controls() != nullptr ) ?
                  u.world()->controls()->controlled( u ) :
                  ( g != nullptr && &u == &g->runtime().u() ) ) &&
                ccb::sim::random::chance( u.world(),  10 ) && it.get_duration() > 1_turns ) {
                bodypart_id bp_id = ccb::domains::character::most_staunchable_bp( u );
                if( bp_id == bp ) {
                    if( u.body_state().controlling_vehicle || u.is_armed() ) {
                        u.add_msg_if_player( m_warning,
                                             _( "You could reduce the bleeding by emptying your hands and pausing to apply pressure." ) );
                    } else {
                        u.add_msg_if_player( m_warning,
                                             _( "You could reduce the bleeding by pausing to apply pressure." ) );
                    }

                }
            }
        }
    }
}
static void eff_fun_hallu( Character &u, effect &it )
{
    // TODO: Redo this to allow for variable durations
    // Time intervals are drawn from the old ones based on 3600 (6-hour) duration.
    constexpr int maxDuration = 21600;
    constexpr int comeupTime = static_cast<int>( maxDuration * 0.9 );
    constexpr int noticeTime = static_cast<int>( comeupTime + ( maxDuration - comeupTime ) / 2 );
    constexpr int peakTime = static_cast<int>( maxDuration * 0.8 );
    constexpr int comedownTime = static_cast<int>( maxDuration * 0.3 );
    const int dur = to_turns<int>( it.get_duration() );
    // Baseline
    if( dur == noticeTime ) {
        u.add_msg_if_player( m_warning, _( "You feel a little strange." ) );
    } else if( dur == comeupTime ) {
        // Coming up
        if( ccb::sim::random::chance( u.world(),  2 ) ) {
            u.add_msg_if_player( m_warning, _( "The world takes on a dreamlike quality." ) );
        } else if( ccb::sim::random::chance( u.world(),  3 ) ) {
            u.add_msg_if_player( m_warning, _( "You have a sudden nostalgic feeling." ) );
        } else if( ccb::sim::random::chance( u.world(),  5 ) ) {
            u.add_msg_if_player( m_warning, _( "Everything around you is starting to breathe." ) );
        } else {
            u.add_msg_if_player( m_warning, _( "Something feels very, very wrong." ) );
        }
    } else if( dur > peakTime && dur < comeupTime ) {
        if( u.metabolism().stomach.contains() > 0_ml && ( ccb::sim::random::chance( u.world(),  1200 ) ||
                ccb::sim::random::ratio( u.world(),  ccb::domains::character::vomit_mod( u ), 300 ) ) ) {
            u.add_msg_if_player( m_bad, _( "You feel sick to your stomach." ) );
            u.mod_hunger( -2 );
            if( ccb::sim::random::chance( u.world(),  6 ) ) {
                u.vomit();
            }
        }
        if( !( ( u.world() != nullptr && u.world()->controls() != nullptr ) ?
               u.world()->controls()->controlled( u ) :
               u.has_native_player_control() ) && ccb::sim::random::chance( u.world(),  1200 ) ) {
            static const std::array<std::string, 4> npc_hallu = {{
                    translate_marker( "\"I think it's starting to kick in.\"" ),
                    translate_marker( "\"Oh God, what's happening?\"" ),
                    translate_marker( "\"Of course… it's all fractals!\"" ),
                    translate_marker( "\"Huh?  What was that?\"" )
                }
            };

            ///\EFFECT_STR_NPC increases volume of hallucination sounds (NEGATIVE)

            ///\EFFECT_INT_NPC decreases volume of hallucination sounds
            int loudness = 20 + u.get_str() - u.get_int();
            loudness = ( loudness > 5 ? loudness : 5 );
            loudness = ( loudness < 30 ? loudness : 30 );
            sounds::sound( u.pos_bub(), loudness, sounds::sound_t::speech, _( random_entry_ref( u.world(),
                           npc_hallu ) ),
                           false, "speech",
                           loudness < 15 ? ( u.identity().male ? "NPC_m" : "NPC_f" ) : ( u.identity().male ? "NPC_m_loud" : "NPC_f_loud" ) );
        }
    } else if( dur == peakTime ) {
        // Visuals start
        u.add_msg_if_player( m_bad, _( "Fractal patterns dance across your vision." ) );
        u.add_effect( effect_visuals, time_duration::from_turns( peakTime - comedownTime ) );
    } else if( dur > comedownTime && dur < peakTime ) {
        // Full symptoms
        ccb::domains::character::set_stat_modifier( u,  ccb::sim::StatId::per, "hardcoded_effect:hallu",
                             "Hallucination", -2 );
        ccb::domains::character::set_stat_modifier( u,  ccb::sim::StatId::intel, "hardcoded_effect:hallu",
                             "Hallucination", -1 );
        ccb::domains::character::set_stat_modifier( u,  ccb::sim::StatId::dex, "hardcoded_effect:hallu",
                             "Hallucination", -2 );
        ccb::domains::character::add_miss_reason( u,  _( "Dancing fractals distract you." ), 2 );
        ccb::domains::character::set_stat_modifier( u,  ccb::sim::StatId::str, "hardcoded_effect:hallu",
                             "Hallucination", -1 );
        if( g != nullptr &&
            &u == &( u.world() != nullptr ? u.world() : &g->runtime() )->u() &&
            ccb::sim::random::chance( u.world(),  50 ) ) {
            g->spawn_hallucination( u.pos_bub() + tripoint( ccb::sim::random::range( u.world(),  -10, 10 ),
                                    ccb::sim::random::range( u.world(),  -10, 10 ), 0 ) );
        }
    } else if( dur == comedownTime ) {
        if( ccb::sim::random::chance( u.world(),  42 ) ) {
            u.add_msg_if_player( _( "Everything looks SO boring now." ) );
        } else {
            u.add_msg_if_player( _( "Things are returning to normal." ) );
        }
    }
}

namespace
{
struct temperature_effect {
    int str_pen;
    int dex_pen;
    int int_pen;
    int per_pen;
    translation msg;
    int msg_chance;
    translation miss_msg;

    temperature_effect( int sp, int dp, int ip, int pp, const translation &ms, int mc,
                        const translation &mm ) :
        str_pen( sp ), dex_pen( dp ), int_pen( ip ), per_pen( pp ), msg( ms ),
        msg_chance( mc ), miss_msg( mm ) {
    }

    void apply( Character &u, const std::string &source_id, const std::string &label ) const {
        if( str_pen > 0 ) {
            ccb::domains::character::set_stat_modifier( u,  ccb::sim::StatId::str, source_id, label,
                                 static_cast<double>( -str_pen ) );
        }
        if( dex_pen > 0 ) {
            ccb::domains::character::set_stat_modifier( u,  ccb::sim::StatId::dex, source_id, label,
                                 static_cast<double>( -dex_pen ) );
            ccb::domains::character::add_miss_reason( u,  miss_msg.translated(), dex_pen );
        }
        if( int_pen > 0 ) {
            ccb::domains::character::set_stat_modifier( u,  ccb::sim::StatId::intel, source_id, label,
                                 static_cast<double>( -int_pen ) );
        }
        if( per_pen > 0 ) {
            ccb::domains::character::set_stat_modifier( u,  ccb::sim::StatId::per, source_id, label,
                                 static_cast<double>( -per_pen ) );
        }
        if( !msg.empty() && !u.has_effect( effect_sleep ) &&
            ccb::sim::random::chance( u.world(),  msg_chance ) ) {
            u.add_msg_if_player( m_warning, "%s", msg.translated() );
        }
    }
};
} // namespace

static void eff_fun_cold( Character &u, effect &it )
{
    // { body_part, intensity }, { str_pen, dex_pen, int_pen, per_pen, msg, msg_chance, miss_msg }
    static const std::map<std::pair<bodypart_str_id, int>, temperature_effect> effs = {{
            { { body_part_head, 3 }, { 0, 0, 3, 0, to_translation( "Your thoughts are unclear." ), 2400, translation() } },
            { { body_part_head, 2 }, { 0, 0, 1, 0, translation(), 0, translation() } },
            { { body_part_mouth, 3 }, { 0, 0, 0, 3, to_translation( "Your face is stiff from the cold." ), 2400, translation() } },
            { { body_part_mouth, 2 }, { 0, 0, 0, 1, translation(), 0, translation() } },
            { { body_part_torso, 3 }, { 0, 4, 0, 0, to_translation( "Your torso is freezing cold.  You should put on a few more layers." ), 400, to_translation( "You quiver from the cold." ) } },
            { { body_part_torso, 2 }, { 0, 2, 0, 0, translation(), 0, to_translation( "Your shivering makes you unsteady." ) } },
            { { body_part_arm_l, 3 }, { 0, 2, 0, 0, to_translation( "Your left arm is shivering." ), 4800, to_translation( "Your left arm trembles from the cold." ) } },
            { { body_part_arm_l, 2 }, { 0, 1, 0, 0, to_translation( "Your left arm is shivering." ), 4800, to_translation( "Your left arm trembles from the cold." ) } },
            { { body_part_arm_r, 3 }, { 0, 2, 0, 0, to_translation( "Your right arm is shivering." ), 4800, to_translation( "Your right arm trembles from the cold." ) } },
            { { body_part_arm_r, 2 }, { 0, 1, 0, 0, to_translation( "Your right arm is shivering." ), 4800, to_translation( "Your right arm trembles from the cold." ) } },
            { { body_part_hand_l, 3 }, { 0, 2, 0, 0, to_translation( "Your left hand feels like ice." ), 4800, to_translation( "Your left hand quivers in the cold." ) } },
            { { body_part_hand_l, 2 }, { 0, 1, 0, 0, to_translation( "Your left hand feels like ice." ), 4800, to_translation( "Your left hand quivers in the cold." ) } },
            { { body_part_hand_r, 3 }, { 0, 2, 0, 0, to_translation( "Your right hand feels like ice." ), 4800, to_translation( "Your right hand quivers in the cold." ) } },
            { { body_part_hand_r, 2 }, { 0, 1, 0, 0, to_translation( "Your right hand feels like ice." ), 4800, to_translation( "Your right hand quivers in the cold." ) } },
            { { body_part_leg_l, 3 }, { 2, 2, 0, 0, to_translation( "Your left leg trembles against the relentless cold." ), 4800, to_translation( "Your legs uncontrollably shake from the cold." ) } },
            { { body_part_leg_l, 2 }, { 1, 1, 0, 0, to_translation( "Your left leg trembles against the relentless cold." ), 4800, to_translation( "Your legs uncontrollably shake from the cold." ) } },
            { { body_part_leg_r, 3 }, { 2, 2, 0, 0, to_translation( "Your right leg trembles against the relentless cold." ), 4800, to_translation( "Your legs uncontrollably shake from the cold." ) } },
            { { body_part_leg_r, 2 }, { 1, 1, 0, 0, to_translation( "Your right leg trembles against the relentless cold." ), 4800, to_translation( "Your legs uncontrollably shake from the cold." ) } },
            { { body_part_foot_l, 3 }, { 2, 2, 0, 0, to_translation( "Your left foot feels frigid." ), 4800, to_translation( "Your left foot is as nimble as a block of ice." ) } },
            { { body_part_foot_l, 2 }, { 1, 1, 0, 0, to_translation( "Your left foot feels frigid." ), 4800, to_translation( "Your freezing left foot messes up your balance." ) } },
            { { body_part_foot_r, 3 }, { 2, 2, 0, 0, to_translation( "Your right foot feels frigid." ), 4800, to_translation( "Your right foot is as nimble as a block of ice." ) } },
            { { body_part_foot_r, 2 }, { 1, 1, 0, 0, to_translation( "Your right foot feels frigid." ), 4800, to_translation( "Your freezing right foot messes up your balance." ) } },
        }
    };
    const auto iter = effs.find( { it.get_bp().id(), it.get_intensity() } );
    if( iter != effs.end() ) {
        iter->second.apply( u, "hardcoded_effect:cold:" + it.get_bp().id().str(), it.disp_name() );
    }
}

static void eff_fun_hot( Character &u, effect &it )
{
    // { body_part, intensity }, { str_pen, dex_pen, int_pen, per_pen, msg, msg_chance, miss_msg }
    static const std::map<std::pair<bodypart_str_id, int>, temperature_effect> effs = {{
            { { body_part_head, 3 }, { 0, 0, 0, 0, to_translation( "Your head is pounding from the heat." ), 2400, translation() } },
            { { body_part_head, 2 }, { 0, 0, 0, 0, translation(), 0, translation() } },
            { { body_part_torso, 3 }, { 2, 0, 0, 0, to_translation( "You are sweating profusely." ), 2400, translation() } },
            { { body_part_torso, 2 }, { 1, 0, 0, 0, translation(), 0, translation() } },
            { { body_part_hand_l, 3 }, { 0, 2, 0, 0, translation(), 0, to_translation( "Your left hand's too sweaty to grip well." ) } },
            { { body_part_hand_l, 2 }, { 0, 1, 0, 0, translation(), 0, to_translation( "Your left hand's too sweaty to grip well." ) } },
            { { body_part_hand_r, 3 }, { 0, 2, 0, 0, translation(), 0, to_translation( "Your right hand's too sweaty to grip well." ) } },
            { { body_part_hand_r, 2 }, { 0, 1, 0, 0, translation(), 0, to_translation( "Your right hand's too sweaty to grip well." ) } },
            { { body_part_leg_l, 3 }, { 0, 0, 0, 0, to_translation( "Your left leg is cramping up." ), 4800, translation() } },
            { { body_part_leg_l, 2 }, { 0, 0, 0, 0, translation(), 0, translation() } },
            { { body_part_leg_r, 3 }, { 0, 0, 0, 0, to_translation( "Your right leg is cramping up." ), 4800, translation() } },
            { { body_part_leg_r, 2 }, { 0, 0, 0, 0, translation(), 0, translation() } },
            { { body_part_foot_l, 3 }, { 0, 0, 0, 0, to_translation( "Your left foot is swelling in the heat." ), 4800, translation() } },
            { { body_part_foot_l, 2 }, { 0, 0, 0, 0, translation(), 0, translation() } },
            { { body_part_foot_r, 3 }, { 0, 0, 0, 0, to_translation( "Your right foot is swelling in the heat." ), 4800, translation() } },
            { { body_part_foot_r, 2 }, { 0, 0, 0, 0, translation(), 0, translation() } },
        }
    };

    const bodypart_id bp = it.get_bp();
    const int intense = it.get_intensity();
    const auto iter = effs.find( { it.get_bp().id(), it.get_intensity() } );
    if( iter != effs.end() ) {
        iter->second.apply( u, "hardcoded_effect:hot:" + it.get_bp().id().str(), it.disp_name() );
    }
    // Hothead effects are a special snowflake

    if( bp == bodypart_id( "head" ) && intense >= 2 ) {
        if( ccb::sim::random::chance( u.world(),  std::max( 25, std::min( 89500,
                                            90000 - units::to_legacy_bodypart_temp( u.get_part_temp_cur( bodypart_id( "head" ) ) ) ) ) ) ) {
            u.vomit();
        }
        if( !u.has_effect( effect_sleep ) && ccb::sim::random::chance( u.world(),  2400 ) ) {
            u.add_msg_if_player( m_bad, _( "The heat is making you see things." ) );
        }
    }
}

static void eff_fun_frostbite( Character &u, effect &it )
{
    // { body_part, intensity }, { str_pen, dex_pen, int_pen, per_pen, msg, msg_chance, miss_msg }
    static const std::map<std::pair<bodypart_str_id, int>, temperature_effect> effs = {{
            { { body_part_hand_l, 2 }, { 0, 2, 0, 0, translation(), 0, to_translation( "You have trouble grasping with your numb fingers." ) } },
            { { body_part_hand_r, 2 }, { 0, 2, 0, 0, translation(), 0, to_translation( "You have trouble grasping with your numb fingers." ) } },
            { { body_part_foot_l, 2 }, { 0, 0, 0, 0, to_translation( "Your foot has gone numb." ), 4800, translation() } },
            { { body_part_foot_l, 1 }, { 0, 0, 0, 0, to_translation( "Your foot has gone numb." ), 4800, translation() } },
            { { body_part_foot_r, 2 }, { 0, 0, 0, 0, to_translation( "Your foot has gone numb." ), 4800, translation() } },
            { { body_part_foot_r, 1 }, { 0, 0, 0, 0, to_translation( "Your foot has gone numb." ), 4800, translation() } },
            { { body_part_mouth, 2 }, { 0, 0, 0, 3, to_translation( "Your face feels numb." ), 4800, translation() } },
            { { body_part_mouth, 1 }, { 0, 0, 0, 1, to_translation( "Your face feels numb." ), 4800, translation() } },
        }
    };
    const auto iter = effs.find( { it.get_bp().id(), it.get_intensity() } );
    if( iter != effs.end() ) {
        iter->second.apply( u, "hardcoded_effect:frostbite:" + it.get_bp().id().str(),
                            it.disp_name() );
    }
}

static void eff_fun_teleglow( Character &u, effect &it )
{
    map &here = ( u.world() != nullptr &&
                  u.world()->active_map_context() != nullptr ) ? u.world()->current_map() :
                g->runtime().current_map();
    const tripoint_bub_ms pos = u.pos_bub( here );

    // Default we get around 300 duration points per teleport (possibly more
    // depending on the source).
    // TODO: Include a chance to teleport to the nether realm.
    // TODO: This with regards to NPCS
    if( g == nullptr || &u != &( u.world() != nullptr ? u.world() : &g->runtime() )->u() ) {
        // NO, no teleporting around the player because an NPC has teleglow!
        return;
    }
    const time_duration dur = it.get_duration();
    Character &player_character = u.world() != nullptr ? u.world()->player() : g->runtime().player();
    if( dur > 10_hours ) {
        // 20 teleports (no decay; in practice at least 21)
        if( ccb::sim::random::chance( u.world(),  6000 - ( ( dur - 600_minutes ) / 1_minutes ) ) ) {
            u.add_msg_if_player( _( "Glowing lights surround you, and you teleport." ) );
            teleport::teleport_creature( u );
            ( u.world() != nullptr ? u.world() :
              &g->runtime() )->events()->send<event_type::teleglow_teleports>( u.getID() );
            if( ccb::sim::random::chance( u.world(),  10 ) ) {
                // Set ourselves up for removal
                it.set_duration( 0_turns );
            }
        }
    }
    if( ccb::sim::random::chance( u.world(),  7200 - ( dur - 360_minutes ) / 4_turns ) ) {
        //Spawn a tindalos rift via effect_tindrift rather than it being hard-coded to teleglow
        u.add_effect( effect_tindrift, 5_turns );

        if( ccb::sim::random::chance( u.world(),  2 ) ) {
            // Set ourselves up for removal
            it.set_duration( 0_turns );
        }
    }
    if( ccb::sim::random::chance( u.world(),  7200 - ( ( dur - 600_minutes ) / 30_seconds ) ) &&
        ccb::sim::random::chance( u.world(),  20 ) ) {
        u.add_msg_if_player( m_bad, _( "You pass out." ) );
        u.fall_asleep( 2_hours );
        if( ccb::sim::random::chance( u.world(),  6 ) ) {
            // Set ourselves up for removal
            it.set_duration( 0_turns );
        }
    }
    if( dur > 6_hours ) {
        // 12 teleports
        if( ccb::sim::random::chance( u.world(),  24000 - ( dur - 360_minutes ) / 4_turns ) ) {
            creature_tracker &creatures = *( u.world() != nullptr ? u.world() : &g->runtime() )->creatures();
            tripoint_bub_ms dest( 0, 0, pos.z() );
            int &x = dest.x();
            int &y = dest.y();
            int tries = 0;
            do {
                x = pos.x() + ccb::sim::random::range( u.world(),  -4, 4 );
                y = pos.y() + ccb::sim::random::range( u.world(),  -4, 4 );
                tries++;
                if( tries >= 10 ) {
                    break;
                }
            } while( creatures.creature_at( dest ) );
            if( tries < 10 ) {
                if( here.impassable( dest ) ) {
                    here.make_rubble( dest, furn_f_rubble_rock, true );
                }
                std::vector<MonsterGroupResult> spawn_details =
                    MonsterGroupManager::GetResultFromGroup( GROUP_NETHER, nullptr, nullptr, false, nullptr, false,
                            u.world() );
                for( const MonsterGroupResult &mgr : spawn_details ) {
                    g->place_critter_at( mgr.id, dest );
                }
                if( uistate.distraction_hostile_spotted && player_character.sees( here, dest ) ) {
                    g->cancel_activity_or_ignore_query( distraction_type::hostile_spotted_far,
                                                        _( "A monster appears nearby!" ) );
                    ccb::sim::messages::push( u.world(),  m_warning,
                                              _( "A portal opens nearby, and a monster crawls through!" ) );
                }
                if( ccb::sim::random::chance( u.world(),  2 ) ) {
                    // Set ourselves up for removal
                    it.set_duration( 0_turns );
                }
            }
        }
        if( ccb::sim::random::chance( u.world(),  21000 - ( dur - 360_minutes ) / 4_turns ) ) {
            u.add_msg_if_player( m_bad, _( "You shudder suddenly." ) );
            u.mutate();
            if( ccb::sim::random::chance( u.world(),  4 ) ) {
                // Set ourselves up for removal
                it.set_duration( 0_turns );
            }
        }
    }
    if( dur > 4_hours ) {
        // 8 teleports
        if( one_turn_in( u.world(),  1000_minutes - dur ) && !u.has_effect( effect_valium ) ) {
            u.add_effect( effect_shakes, ccb::sim::random::range( u.world(),  4_minutes, 8_minutes ) );
        }
        if( one_turn_in( u.world(),  1200_minutes - dur ) ) {
            u.add_msg_if_player( m_bad, _( "Your vision is filled with bright lights…" ) );
            u.add_effect( effect_blind, ccb::sim::random::range( u.world(),  1_minutes, 2_minutes ) );
            if( ccb::sim::random::chance( u.world(),  8 ) ) {
                // Set ourselves up for removal
                it.set_duration( 0_turns );
            }
        }
        if( ccb::sim::random::chance( u.world(),  5000 ) && !u.has_effect( effect_hallu ) ) {
            u.add_effect( effect_hallu, 6_hours );
            if( ccb::sim::random::chance( u.world(),  5 ) ) {
                // Set ourselves up for removal
                it.set_duration( 0_turns );
            }
        }
    }
    if( ccb::sim::random::chance( u.world(),  4000 ) ) {
        u.add_msg_if_player( m_bad, _( "You're suddenly covered in ectoplasm." ) );
        u.add_effect( effect_boomered, 10_minutes );
        if( ccb::sim::random::chance( u.world(),  4 ) ) {
            // Set ourselves up for removal
            it.set_duration( 0_turns );
        }
    }
    if( ccb::sim::random::chance( u.world(),  10000 ) ) {
        if( !u.has_trait( trait_M_IMMUNE ) ) {
            u.add_effect( effect_fungus, 1_turns, true );
        } else {
            u.add_msg_if_player( m_info, _( "We have many colonists awaiting passage." ) );
        }
        // Set ourselves up for removal
        it.set_duration( 0_turns );
    }
}

static void eff_fun_datura( Character &u, effect &it )
{
    const time_duration dur = it.get_duration();
    if( dur > 100_minutes && u.get_focus() >= 1 && ccb::sim::random::chance( u.world(),  24 ) ) {
        u.mod_focus( -1 );
    }
    if( dur > 200_minutes && ccb::sim::random::chance( u.world(),  48 ) && u.get_stim() < 20 ) {
        u.mod_stim( 1 );
    }
    if( dur > 300_minutes && u.get_focus() >= 1 && ccb::sim::random::chance( u.world(),  12 ) ) {
        u.mod_focus( -1 );
    }
    if( dur > 400_minutes && ccb::sim::random::chance( u.world(),  384 ) ) {
        u.mod_pain( ccb::sim::random::range( u.world(),  -1, -8 ) );
    }
    if( ( !u.has_effect( effect_hallu ) ) && ( dur > 500_minutes &&
            ccb::sim::random::chance( u.world(),  24 ) ) ) {
        u.add_effect( effect_hallu, 6_hours );
    }
    if( dur > 600_minutes && ccb::sim::random::chance( u.world(),  768 ) ) {
        u.mod_pain( ccb::sim::random::range( u.world(),  -3, -24 ) );
        if( dur > 800_minutes && ccb::sim::random::chance( u.world(),  16 ) && !u.is_on_ground() ) {
            u.add_msg_if_player( m_bad,
                                 _( "You're experiencing loss of basic motor skills and blurred vision.  Your mind recoils in horror, unable to communicate with your spinal column." ) );
            u.add_msg_if_player( m_bad, _( "You stagger and fall!" ) );
            u.add_effect( effect_downed, ccb::sim::random::range( u.world(),  1_turns, 4_turns ), false, 0,
                          true );
            if( ccb::sim::random::chance( u.world(),  8 ) ||
                ccb::sim::random::ratio( u.world(),  ccb::domains::character::vomit_mod( u ), 10 ) ) {
                u.vomit();
            }
        }
    }
    if( dur > 700_minutes && u.get_focus() >= 1 ) {
        u.mod_focus( -1 );
    }
    if( dur > 800_minutes && ccb::sim::random::chance( u.world(),  1536 ) ) {
        u.add_effect( effect_visuals, ccb::sim::random::range( u.world(),  4_minutes, 20_minutes ) );
        u.mod_pain( ccb::sim::random::range( u.world(),  -8, -40 ) );
    }
    if( dur > 1200_minutes && ccb::sim::random::chance( u.world(),  1536 ) ) {
        u.add_msg_if_player( m_bad, _( "There's some kind of big machine in the sky." ) );
        u.add_effect( effect_visuals, ccb::sim::random::range( u.world(),  8_minutes, 40_minutes ) );
        if( ccb::sim::random::chance( u.world(),  32 ) ) {
            u.add_msg_if_player( m_bad, _( "It's some kind of electric snake, coming right at you!" ) );
            u.mod_pain( ccb::sim::random::range( u.world(),  4, 40 ) );
            u.vomit();
        }
    }
    if( dur > 1400_minutes && ccb::sim::random::chance( u.world(),  768 ) ) {
        u.add_msg_if_player( m_bad,
                             _( "Order us some golf shoes, otherwise we'll never get out of this place alive." ) );
        u.add_effect( effect_visuals, ccb::sim::random::range( u.world(),  40_minutes, 200_minutes ) );
        if( ccb::sim::random::chance( u.world(),  8 ) ) {
            u.add_msg_if_player( m_bad,
                                 _( "The possibility of physical and mental collapse is now very real." ) );
            if( ccb::sim::random::chance( u.world(),  2 ) ||
                ccb::sim::random::ratio( u.world(),  ccb::domains::character::vomit_mod( u ), 10 ) ) {
                u.add_msg_if_player( m_bad, _( "No one should be asked to handle this trip." ) );
                u.vomit();
                u.mod_pain( ccb::sim::random::range( u.world(),  8, 40 ) );
            }
        }
    }

    if( dur > 1800_minutes && ccb::sim::random::chance( u.world(),  300 * 512 ) ) {
        if( !u.has_flag( json_flag_PAIN_IMMUNE ) ) {
            u.add_msg_if_player( m_bad,
                                 _( "Your heart spasms painfully and stops, dragging you back to reality as you die." ) );
        } else {
            u.add_msg_if_player(
                _( "You dissolve into beautiful paroxysms of energy.  Life fades from your nebulae and you are no more." ) );
        }
        ( u.world() != nullptr ? u.world() :
          &g->runtime() )->events()->send<event_type::dies_from_drug_overdose>( u.getID(), it.get_id() );
        u.set_part_hp_cur( bodypart_id( "torso" ), 0 );
    }
}

static void eff_fun_hypovolemia( Character &u, effect &it )
{
    // hypovolemia and dehydration are closely related so it will pull water
    // from your system to replenish blood quantity
    int intense = it.get_intensity();

    if( calendar::once_every( u.world(), -u.vitamin_rate( vitamin_blood ) ) &&
        ccb::sim::random::chance( u.world(),  5 ) &&
        u.get_thirst() <= 240 ) {
        u.mod_thirst( ccb::sim::random::range( u.world(),  0, intense ) );
    }
    // bleed out lambda
    auto bleed_out = [&] {
        if( u.has_effect( effect_bleed ) )
    {
        u.add_msg_player_or_npc( m_bad,
                                 _( "You bleed to death!" ),
                                 _( "<npcname> bleeds to death!" ) );
            ( u.world() != nullptr ? u.world() :
              &g->runtime() )->events()->send<event_type::dies_from_bleeding>( u.getID() );
        } else
        {
            u.add_msg_player_or_npc( m_bad,
                                     _( "Your heart can't keep up the pace and fails!" ),
                                     _( "<npcname> has a sudden heart attack!" ) );
            ( u.world() != nullptr ? u.world() :
              &g->runtime() )->events()->send<event_type::dies_from_hypovolemia>( u.getID() );
        }
        u.set_part_hp_cur( bodypart_id( "torso" ), 0 );
    };
    // this goes first because beyond minimum threshold you just die without delay,
    // while stage 4 is on a timer check with an rng grace period

    if( u.vitamin_get( vitamin_blood ) == vitamin_blood->min() ) {
        bleed_out();
    }

    // Hypovolemic shock
    // stage 1 - early symptoms include headache, sleepiness, weakness, thirst, and dizziness.
    // stage 2 - person may begin sweating and feeling more anxious and restless.
    // stage 3 - heart rate will increase to over 120 bpm; rapid breathing
    // mental distress, including anxiety and agitation; skin is pale and cold + cyanosis, sweating
    // stage 4 is a life threatening condition; extremely rapid heart rate, breathing very fast and difficult
    // drifting in and out of consciousness, sweating heavily, feeling cool to the touch, looking extremely pale

    if( ccb::sim::random::chance( u.world(),  1200 / intense ) && !u.in_sleep_state() ) {
        std::string warning;

        if( ccb::sim::random::chance( u.world(),  5 ) ) {
            // no-effect message block
            if( intense == 1 ) {
                warning = _( "Your skin looks pale and you feel anxious and thirsty.  Blood loss?" );
            } else if( intense == 2 ) {
                warning = _( "Your pale skin is sweating, your heart is beating fast, and you feel restless.  Maybe you lost too much blood?" );
            } else if( intense == 3 ) {
                warning = _( "You're unsettlingly white, but your fingertips are bluish.  You are agitated and your heart is racing.  Your blood loss must be serious." );
            } else { //intense == 4
                warning = _( "You are pale as a ghost, dripping wet from the sweat, and sluggish - despite your heart racing like a train.  You are on the brink of collapse from the effects of blood loss." );
            }
            u.add_msg_if_player( m_bad, warning );
        } else {
            // effect dice, with progression of effects, 3 possible effects per tier
            int dice_roll = ccb::sim::random::range( u.world(),  0, 2 ) + intense;
            switch( dice_roll ) {
                case 1:
                    warning = _( "You feel dizzy and lightheaded." );
                    u.add_effect( effect_stunned, ccb::sim::random::range( u.world(),  5_seconds * intense,
                                  2_minutes * intense ) );
                    break;
                case 2:
                    warning = _( "You feel tired and you breathe heavily." );
                    u.mod_sleepiness( 3 * intense );
                    break;
                case 3:
                    warning = _( "You are anxious and cannot collect your thoughts." );
                    u.mod_focus( -ccb::sim::random::range( u.world(),  1,
                                                           u.get_focus() * intense / it.get_max_intensity() ) );
                    break;
                case 4: {
                    warning = _( "You are sweating profusely, but you feel cold." );
                    const units::temperature_delta delta = -2_C_delta * intense;
                    u.mod_part_temp_conv( bodypart_id( "hand_l" ), delta );
                    u.mod_part_temp_conv( bodypart_id( "hand_r" ), delta );
                    u.mod_part_temp_conv( bodypart_id( "foot_l" ), delta );
                    u.mod_part_temp_conv( bodypart_id( "foot_r" ), delta );
                    break;
                }
                case 5:
                    warning = _( "You huff and puff.  Your breath is rapid and shallow." );
                    u.mod_stamina( -500 * intense );
                    break;
                case 6:
                    if( ccb::sim::random::chance( u.world(),  2 ) && !u.is_on_ground() ) {
                        warning = _( "You drop to the ground, fighting to keep yourself conscious." );
                        u.add_effect( effect_downed, ccb::sim::random::range( u.world(),  1_minutes, 2_minutes ) );
                        break;
                    } else {
                        warning = _( "Your mind slips away." );
                        u.fall_asleep( ccb::sim::random::range( u.world(),  2_minutes, 5_minutes ) );
                        break;
                    }
            }
            u.add_msg_if_player( m_bad, warning );
        }
    }
    // this goes last because we don't want in_sleep_state to prevent you from dying
    if( intense == 4 && ccb::sim::random::chance( u.world(),  900 ) &&
        ccb::sim::random::range( u.world(),  1,
                                 -vitamin_blood->min() * 3 / 5 ) > ( -vitamin_blood->min() + u.vitamin_get(
                                         vitamin_blood ) ) ) {
        bleed_out();
    }
}

static void eff_fun_redcells_anemia( Character &u, effect &it )
{
    // Lack of iron impairs production of hemoglobin and therefore ability to carry
    // oxygen by red blood cells. Alternatively hemorrhage causes physical loss of red blood cells.
    // This triggers variety of symptoms, focusing on weakness,
    // sleepiness, cold limbs, later in dizziness, soreness, breathlessness,
    // and severe malaise and lethargy.
    // Base anemia symptoms: sleepiness, loss of stamina, loss of strength, impact on health
    // are placed in effect JSON

    int intense = it.get_intensity();

    // you can only lose as much red blood cells before your body fails to function
    if( u.vitamin_get( vitamin_redcells ) <= vitamin_redcells->min() + 5 ) {
        u.add_msg_player_or_npc( m_bad,
                                 _( "You cannot breathe and your body gives out!" ),
                                 _( "<npcname> gasps for air and dies!" ) );
        ( u.world() != nullptr ? u.world() :
          &g->runtime() )->events()->send<event_type::dies_from_redcells_loss>( u.getID() );
        u.set_part_hp_cur( bodypart_id( "torso" ), 0 );
    }
    if( ccb::sim::random::chance( u.world(),  900 / intense ) && !u.in_sleep_state() ) {
        // level 1 symptoms are cold limbs, pale skin, and weakness
        switch( dice( u.world(),  1, 9 ) ) {
            case 1:
                u.add_msg_if_player( m_bad, _( "Your hands feel unusually cold." ) );
                u.mod_part_temp_conv( bodypart_id( "hand_l" ), -4_C_delta );
                u.mod_part_temp_conv( bodypart_id( "hand_r" ), -4_C_delta );
                break;
            case 2:
                u.add_msg_if_player( m_bad, _( "Your feet feel unusually cold." ) );
                u.mod_part_temp_conv( bodypart_id( "foot_l" ), -4_C_delta );
                u.mod_part_temp_conv( bodypart_id( "foot_r" ), -4_C_delta );
                break;
            case 3:
                u.add_msg_if_player( m_bad, _( "Your skin looks very pale." ) );
                break;
            case 4:
                u.add_msg_if_player( m_bad, _( "You feel weak.  Where has your strength gone?" ) );
                break;
            case 5:
                u.add_msg_if_player( m_bad, _( "You feel feeble.  A gust of wind could make you stumble." ) );
                break;
            case 6:
                u.add_msg_if_player( m_bad, _( "There is an overwhelming aura of tiredness inside of you." ) );
                u.mod_sleepiness( intense * 3 );
                break;
            case 7: // 7-9 empty for variability, as messages stack on higher intensity
            case 8:
            case 9:
                break;
        }
        // level 2 anemia introduces dizziness, shakes, headaches, cravings for non-comestibles,
        // mouth and tongue soreness
        if( intense > 1 ) {
            switch( dice( u.world(),  1, 9 ) ) {
                case 1:
                    u.add_msg_if_player( m_bad, _( "Rest is what you want.  Rest is what you need." ) );
                    break;
                case 2:
                    u.add_msg_if_player( m_bad, _( "You feel dizzy and can't coordinate the movement of your feet." ) );
                    u.add_effect( effect_stunned, ccb::sim::random::range( u.world(),  1_minutes, 2_minutes ) );
                    break;
                case 3:
                    u.add_msg_if_player( m_bad, _( "Your muscles are quivering." ) );
                    u.add_effect( effect_shakes, ccb::sim::random::range( u.world(),  4_minutes, 8_minutes ) );
                    break;
                case 4:
                    u.add_msg_if_player( m_bad, _( "You crave for ice.  The dirt under your feet looks tasty too." ) );
                    break;
                case 5:
                    u.add_msg_if_player( m_bad, _( "Your whole mouth is sore, and your tongue is swollen." ) );
                    break;
                case 6:
                    u.add_msg_if_player( m_bad, _( "You feel lightheaded.  A migraine follows." ) );
                    u.mod_pain( intense * 9 );
                    break;
                case 7: // 7-9 empty for variability, as messages stack on higher intensity
                case 8:
                case 9:
                    break;
            }
        }
        // level 3 anemia introduces restless legs, severe tiredness, breathlessness
        if( intense > 2 ) {
            switch( dice( u.world(),  1, 9 ) ) {
                case 1:
                    u.add_msg_if_player( m_bad, _( "Your legs are restless.  The urge to move them is so strong." ) );
                    break;
                case 2:
                    u.add_msg_if_player( m_bad, _( "You feel like you could sleep on a rock." ) );
                    u.mod_sleepiness( intense * 3 );
                    break;
                case 3:
                    u.add_msg_if_player( m_bad, _( "You gasp for air!" ) );
                    u.set_stamina( 0 );
                    u.add_effect( effect_winded, ccb::sim::random::range( u.world(),  30_seconds, 3_minutes ) );
                    break;
                case 4:
                    u.add_msg_if_player( m_bad, _( "Can't breathe.  Must rest." ) );
                    u.set_stamina( 0 );
                    break;
                case 5:
                    u.add_msg_if_player( m_bad,
                                         _( "You can't take it any more.  Rest first; everything else later." ) );
                    u.add_effect( effect_lying_down, ccb::sim::random::range( u.world(),  2_minutes, 5_minutes ) );
                    break;
                case 6:
                    if( !u.is_on_ground() ) {
                        u.add_msg_if_player( m_bad, _( "You must sit down for a moment.  Just a moment." ) );
                        u.add_effect( effect_downed, ccb::sim::random::range( u.world(),  1_minutes, 2_minutes ) );
                    }
                    break;
                case 7: // 7-9 empty for variability, as messages stack on higher intensity
                case 8:
                case 9:
                    break;
            }
        }
    }
}

static void sleep_outdoor_trait_effects( Character &u, map &here )
{
    if( !calendar::once_every( u.world(), 10_minutes ) ||
        !( u.has_trait( trait_CHLOROMORPH ) || u.has_trait( trait_M_SKIN3 ) ||
           u.has_trait( trait_WATERSLEEP ) ) ||
        !here.is_outside( u.pos_bub() ) ) {
        return;
    }
    if( u.has_trait( trait_CHLOROMORPH ) ) {
        if( incident_sun_irradiance( ( u.world() != nullptr ? u.world() :
                                       &g->runtime() )->weather()->weather_id, calendar::now( u.world() ) ) > irradiance::low ) {
            if( u.has_active_mutation( trait_CHLOROMORPH ) && u.get_sleepiness() <= 25 ) {
                u.set_sleepiness( 25 );
            }
            if( u.get_hunger() >= -30 ) {
                u.mod_hunger( -5 );
                u.mod_stored_kcal( 43 );
            }
        }
        if( u.get_thirst() >= -40 ) {
            u.mod_thirst( -5 );
        }
        u.vitamin_mod( vitamin_iron, 2 );
        u.vitamin_mod( vitamin_calcium, 2 );
    }
    if( u.has_trait( trait_M_SKIN3 ) &&
        here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, u.pos_bub() ) ) {
        if( u.get_sleepiness() >= 0 ) {
            u.mod_sleepiness( -5 );
        }
        if( calendar::once_every( u.world(), 1_hours ) ) {
            ccb::domains::character::spores( u );
        }
    }
    if( u.has_trait( trait_WATERSLEEP ) || u.has_trait( trait_UNDINE_SLEEP_WATER ) ) {
        u.mod_sleepiness( -3 );
    }
}

static void sleep_try_dream( Character &u, int &current_sleepiness )
{
    mutation_category_id cat = ccb::domains::character::get_threshold_category( u );
    weighted_int_list<mutation_category_id> cat_list =
        ccb::domains::character::get_vitamin_weighted_categories( u );
    if( cat.is_null() && cat_list.get_weight() > 0 ) {
        cat = *cat_list.pick( ccb::sim::random::bits( u.world() ) );
    }
    const int cat_strength = u.body_state().mutation_category_level[cat];
    const int strength = ccb::sim::effects::PeriodicEffectMath::compute_dream_strength(
                             u.crossed_threshold(), cat_strength );

    if( calendar::once_every( u.world(), 1_hours ) && strength != 0 &&
        calendar::once_every( u.world(), 6_hours / strength ) &&
        ccb::sim::random::chance( u.world(),  6 ) ) {
        const std::string dream = ccb::domains::character::get_category_dream( u, cat, strength );
        if( !dream.empty() ) {
            u.add_msg_if_player( dream );
        }
        if( u.has_trait( trait_THRESH_MYCUS ) && ccb::sim::random::chance( u.world(),  8 ) ) {
            u.mutate_category( mutation_category_MYCUS, false, true );
            u.mod_stored_kcal( -87 );
            u.mod_thirst( 10 );
            u.mod_sleepiness( 5 );
            current_sleepiness += 5;
        }
    }
}

static bool sleep_check_light_wake( Character &u, effect &it, map &here,
                                    const int current_sleepiness, const int tiredness_val )
{
    if( !calendar::once_every( u.world(), 465_seconds ) ||
        current_sleepiness >= sleepiness_levels::MASSIVE_SLEEPINESS ||
        u.is_blind() || u.has_active_mutation( trait_CHLOROMORPH ) ||
        u.has_bionic( bio_sleep_shutdown ) ) {
        return false;
    }
    if( !u.has_flag( json_flag_SEESLEEP ) ) {
        double threshold = tiredness_val;
        if( u.has_trait( trait_HEAVYSLEEPER2 ) && !u.has_trait( trait_HIBERNATE ) ) {
            threshold = tiredness_val * 1.25;
        } else if( u.has_trait( trait_HIBERNATE ) ) {
            threshold = tiredness_val * 5.0;
        }
        if( threshold < here.ambient_light_at( u.pos_bub() ) &&
            ( current_sleepiness < 10 || ccb::sim::random::chance( u.world(),  current_sleepiness / 2 ) ) ) {
            u.add_msg_if_player( _( "It's too bright to sleep." ) );
            it.set_duration( 0_turns );
            return true;
        }
    } else if( Creature *hostile_critter = g->is_hostile_very_close() ) {
        u.add_msg_if_player( _( "You see %s approaching!" ), hostile_critter->disp_name() );
        it.set_duration( 0_turns );
        return true;
    }
    return false;
}

static bool sleep_check_temp_and_thirst_wake( Character &u, effect &it,
        const int current_sleepiness )
{
    if( !calendar::once_every( u.world(), 180_seconds ) ||
        ccb::domains::character::has_active_bionic( u, bio_sleep_shutdown ) ) {
        return false;
    }
    const units::temperature_delta sleepiness_modifier =
        units::from_celsius_delta( current_sleepiness / 1000.0 );
    for( const bodypart_id &bp : u.get_all_body_parts() ) {
        const units::temperature curr_temp = u.get_part_temp_cur( bp );
        if( curr_temp < BODYTEMP_VERY_COLD - sleepiness_modifier ) {
            if( ccb::sim::random::chance( u.world(),  30000 ) ) {
                u.add_msg_if_player( _( "You toss and turn trying to keep warm." ) );
            }
            if( curr_temp < BODYTEMP_FREEZING - sleepiness_modifier ||
                ccb::sim::random::chance( u.world(),  units::to_celsius( curr_temp ) * 3000 + 16500 ) ) {
                u.add_msg_if_player( m_bad, _( "It's too cold to sleep." ) );
                it.set_duration( 0_turns );
                return true;
            }
        } else if( curr_temp > BODYTEMP_VERY_HOT + sleepiness_modifier ) {
            if( ccb::sim::random::chance( u.world(),  30000 ) ) {
                u.add_msg_if_player( _( "You toss and turn in the heat." ) );
            }
            if( curr_temp > BODYTEMP_SCORCHING + sleepiness_modifier ||
                ccb::sim::random::chance( u.world(),  76500 - units::to_celsius( curr_temp ) * 500 ) ) {
                u.add_msg_if_player( m_bad, _( "It's too hot to sleep." ) );
                it.set_duration( 0_turns );
                return true;
            }
        }
    }
    if( u.get_thirst() > 240 && current_sleepiness < sleepiness_levels::MASSIVE_SLEEPINESS &&
        u.get_effect_int( effect_hypovolemia ) < 3 ) {
        u.add_msg_if_player( m_bad, _( "You can't sleep, you are in desperate need of water!" ) );
        it.set_duration( 0_turns );
        return true;
    }
    return false;
}

static void eff_fun_sleep( Character &u, effect &it )
{
    const int intense = it.get_intensity();
    map &here = ( u.world() != nullptr &&
                  u.world()->active_map_context() != nullptr ) ? u.world()->current_map() :
                g->runtime().current_map();

    u.set_moves( 0 );
    if( g != nullptr && &u == &( u.world() != nullptr ? u.world() : &g->runtime() )->u() ) {
        ccb::sim::session::pump_input_events();
    }

    if( intense < 1 ) {
        it.set_intensity( 1 );
    } else if( intense < 24 ) {
        it.mod_intensity( 1 );
    }

    int current_sleepiness = u.get_sleepiness();
    const bool anesthetized = u.has_effect( effect_narcosis );
    const bool melatonin_sleep = u.get_effect_dur( effect_melatonin_sleep ) > 0_turns &&
                                 calendar::now( u.world() ) - it.get_start_time() < 30_minutes;

    if( anesthetized && u.get_sleepiness() <= 25 ) {
        u.set_sleepiness( 25 );
    }
    if( u.get_sleepiness() < -25 && it.get_duration() > 3_minutes &&
        !anesthetized && !melatonin_sleep ) {
        it.set_duration( 1_turns * dice( u.world(),  3, 10 ) );
    }
    if( u.get_sleepiness() <= 0 && u.get_sleepiness() > -20 && !anesthetized && !melatonin_sleep ) {
        u.mod_sleepiness( -25 );
        if( u.get_sleep_deprivation() < SLEEP_DEPRIVATION_HARMLESS ) {
            u.add_msg_if_player( m_good, _( "You feel well rested." ) );
        } else {
            u.add_msg_if_player( m_warning,
                                 _( "You feel physically rested, but you haven't been able to catch up on your missed sleep yet." ) );
        }
        it.set_duration( 1_turns * dice( u.world(),  3, 100 ) );
    }

    sleep_outdoor_trait_effects( u, here );

    bool woke_up = false;
    const int tiredness_val = ccb::sim::random::range( u.world(),  5,
                              200 ) + ccb::sim::random::range( u.world(),  0, std::abs( u.get_sleepiness() * 2 * 5 ) );
    if( !anesthetized ) {
        sleep_try_dream( u, current_sleepiness );
        woke_up = sleep_check_light_wake( u, it, here, current_sleepiness, tiredness_val );
        if( !woke_up ) {
            woke_up = sleep_check_temp_and_thirst_wake( u, it, current_sleepiness );
        }
    }
    if( it.get_duration() == 1_turns || woke_up ) {
        u.wake_up();
    }
}

namespace
{

struct hardcoded_effect_ctx {
    Character &ch;
    effect &it;
};

void eff_fun_formication( Character &char_self, effect &it )
{
    const bodypart_id &bp = it.get_bp();
    if( ccb::sim::random::ratio( char_self.world(),  it.get_intensity(),
                                 600 + 300 * char_self.get_int() ) &&
        !char_self.has_effect( effect_narcosis ) ) {
        if( g != nullptr &&
            &char_self == &( char_self.world() != nullptr ? char_self.world() : &g->runtime() )->u() ) {
            ccb::sim::messages::push( char_self.world(),  m_warning, _( "You start scratching your %s!" ),
                                      body_part_name_accusative( bp ) );
        } else {
            add_msg_if_player_sees( char_self.pos_bub(), _( "%1$s starts scratching their %2$s!" ),
                                    char_self.get_name(), body_part_name_accusative( bp ) );
        }
        char_self.mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );
        char_self.mod_pain( 1 );
        char_self.apply_damage( nullptr, bp, 1 );
    }
}

void eff_fun_evil( Character &char_self, effect &it )
{
    const auto pen = ccb::sim::effects::PeriodicEffectMath::compute_evil_penalties(
                         to_minutes<double>( it.get_duration() ) );
    ccb::domains::character::set_stat_modifier( char_self, ccb::sim::StatId::str,
            "hardcoded_effect:evil", "Evil", pen.str_mod );
    ccb::domains::character::set_stat_modifier( char_self, ccb::sim::StatId::dex,
            "hardcoded_effect:evil", "Evil", pen.dex_mod );
    ccb::domains::character::add_miss_reason( char_self,
            _( "Why waste your time on that insignificant speck?" ), -pen.dex_mod );
    ccb::domains::character::set_stat_modifier( char_self, ccb::sim::StatId::intel,
            "hardcoded_effect:evil", "Evil", pen.int_mod );
    ccb::domains::character::set_stat_modifier( char_self, ccb::sim::StatId::per,
            "hardcoded_effect:evil", "Evil", pen.per_mod );
}

void eff_fun_attention( Character &char_self, effect &it )
{
    const time_duration dur = it.get_duration();
    if( to_turns<int>( dur ) == 0 ||
        !ccb::sim::random::chance( char_self.world(),  100000 / to_turns<int>( dur ) ) ||
        !ccb::sim::random::chance( char_self.world(),  100000 / to_turns<int>( dur ) ) ||
        !ccb::sim::random::chance( char_self.world(),  250 ) ) {
        return;
    }
    map &here = ( char_self.world() != nullptr &&
                  char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                g->runtime().current_map();
    const tripoint_bub_ms pos = char_self.pos_bub( here );
    creature_tracker &creatures = *( char_self.world() != nullptr ? char_self.world() :
                                     &g->runtime() )->creatures();
    tripoint_bub_ms dest( 0, 0, pos.z() );
    int tries = 0;
    do {
        dest.x() = pos.x() + ccb::sim::random::range( char_self.world(),  -4, 4 );
        dest.y() = pos.y() + ccb::sim::random::range( char_self.world(),  -4, 4 );
        tries++;
    } while( creatures.creature_at( dest ) && tries < 10 );
    if( tries < 10 ) {
        if( here.impassable( dest ) ) {
            here.make_rubble( dest, furn_f_rubble_rock, true );
        }
        for( const MonsterGroupResult &mgr : MonsterGroupManager::GetResultFromGroup( GROUP_NETHER, nullptr,
                nullptr, false, nullptr, false, char_self.world() ) ) {
            g->place_critter_at( mgr.id, dest );
        }
        if( uistate.distraction_hostile_spotted &&
            ( char_self.world() != nullptr ? char_self.world()->player() :
              ( here.world() != nullptr ? here.world()->player() : g->runtime().player() ) ).sees( here,
                      dest ) ) {
            g->cancel_activity_or_ignore_query( distraction_type::hostile_spotted_far,
                                                _( "A monster appears nearby!" ) );
            char_self.add_msg_if_player( m_warning, _( "A portal opens nearby, and a monster crawls through!" ) );
        }
        it.mult_duration( .25 );
    }
}

void eff_fun_meth( Character &char_self, effect &it )
{
    if( it.get_intensity() != 1 ) {
        return;
    }
    ccb::domains::character::add_miss_reason( char_self,
            _( "The bees have started escaping your teeth." ), 2 );
    if( ccb::sim::random::chance( char_self.world(),  900 ) ) {
        char_self.add_msg_if_player( m_bad, _( "You feel paranoid.  They're watching you." ) );
        char_self.mod_pain( 1 );
        char_self.mod_sleepiness( dice( char_self.world(),  1, 6 ) );
    } else if( ccb::sim::random::chance( char_self.world(),  3000 ) ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "You feel like you need less teeth.  You pull one out, and it is rotten to the core." ) );
        char_self.mod_pain( 1 );
    } else if( ccb::sim::random::chance( char_self.world(),  3000 ) ) {
        char_self.add_msg_if_player( m_bad, _( "You notice a large abscess.  You pick at it." ) );
        char_self.schedule_effect( effect_formication, 60_minutes, char_self.random_body_part( true ) );
        char_self.mod_pain( 1 );
    } else if( ccb::sim::random::chance( char_self.world(),  3000 ) ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "You feel so sick, like you've been poisoned, but you need more.  So much more." ) );
        char_self.vomit();
        char_self.mod_sleepiness( dice( char_self.world(),  1, 6 ) );
    }
}

void eff_fun_tindrift( Character &char_self, effect &it )
{
    map &here = ( char_self.world() != nullptr &&
                  char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                g->runtime().current_map();
    const tripoint_bub_ms pos = char_self.pos_bub( here );
    char_self.add_msg_if_player( m_bad, _( "You are beset with a vision of a prowling beast." ) );
    for( const tripoint_bub_ms &dest : here.points_in_radius( pos, 6 ) ) {
        if( ccb::domains::maps::is_cornerfloor( here, dest ) ) {
            here.add_field( dest, fd_tindalos_rift, 3 );
            char_self.add_msg_if_player( m_info, _( "Your surroundings are permeated with a foul scent." ) );
            it.set_duration( 0_turns );
        }
    }
}

void eff_fun_asthma( Character &char_self, effect &it )
{
    const time_duration dur = it.get_duration();
    if( char_self.has_effect( effect_adrenaline ) || char_self.has_effect( effect_datura ) ) {
        char_self.add_msg_if_player( m_good, _( "Your asthma attack stops." ) );
        it.set_duration( 0_turns );
    } else if( dur > 2_hours ) {
        char_self.add_msg_if_player( m_bad, _( "Your asthma overcomes you.\nYou asphyxiate." ) );
        ( char_self.world() != nullptr ? char_self.world() :
          &g->runtime() )->events()->send<event_type::dies_from_asthma_attack>( char_self.getID() );
        char_self.hurtall( 500, nullptr );
    } else if( dur > 70_minutes && ccb::sim::random::chance( char_self.world(),  120 ) ) {
        char_self.add_msg_if_player( m_bad, _( "You wheeze and gasp for air." ) );
    }
}

void eff_fun_brainworms( Character &char_self, effect & )
{
    if( ccb::sim::random::chance( char_self.world(),  1536 ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your head aches faintly." ) );
    }
    if( ccb::sim::random::chance( char_self.world(),  6144 ) ) {
        char_self.mod_daily_health( -10, -100 );
        char_self.apply_damage( nullptr, bodypart_id( "head" ), ccb::sim::random::range( char_self.world(),
                                0, 1 ) );
        if( !char_self.has_effect( effect_visuals ) ) {
            char_self.add_msg_if_player( m_bad, _( "Your vision is getting fuzzy." ) );
            char_self.schedule_effect( effect_visuals, ccb::sim::random::range( char_self.world(),  1_minutes,
                                       60_minutes ) );
        }
    }
    if( ccb::sim::random::chance( char_self.world(),  24576 ) ) {
        char_self.mod_daily_health( -10, -100 );
        char_self.apply_damage( nullptr, bodypart_id( "head" ), ccb::sim::random::range( char_self.world(),
                                1, 2 ) );
        if( !char_self.is_blind() && !char_self.has_effect( effect_sleep ) ) {
            char_self.add_msg_if_player( m_bad, _( "Your vision goes black!" ) );
            char_self.schedule_effect( effect_blind, ccb::sim::random::range( char_self.world(),  5_turns,
                                       20_turns ) );
        }
    }
}

void eff_fun_tapeworm( Character &char_self, effect & )
{
    if( ccb::sim::random::chance( char_self.world(),  3072 ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your bowels ache." ) );
    }
}

void eff_fun_bloodworms( Character &char_self, effect & )
{
    if( ccb::sim::random::chance( char_self.world(),  3072 ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your veins itch." ) );
    }
}

void eff_fun_paincysts( Character &char_self, effect & )
{
    if( ccb::sim::random::chance( char_self.world(),  3072 ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your muscles feel like they're knotted and tired." ) );
    }
}

void eff_fun_tetanus( Character &char_self, effect & )
{
    if( ccb::sim::random::chance( char_self.world(),  1536 ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your muscles are tight and sore." ) );
    }
    if( !char_self.has_effect( effect_valium ) ) {
        ccb::domains::character::add_miss_reason(
            char_self, _( "Your muscles are locking up and you can't fight effectively." ), 4 );
        if( ccb::sim::random::chance( char_self.world(),  3072 ) ) {
            char_self.add_msg_if_player( m_bad, _( "Your muscles spasm." ) );
            if( !char_self.is_on_ground() ) {
                char_self.schedule_effect( effect_downed, ccb::sim::random::range( char_self.world(),  1_turns,
                                           4_turns ), false, 0, true );
            }
            char_self.schedule_effect( effect_stunned, ccb::sim::random::range( char_self.world(),  1_turns,
                                       4_turns ) );
            if( ccb::sim::random::chance( char_self.world(),  10 ) ) {
                char_self.mod_pain( ccb::sim::random::range( char_self.world(),  1, 10 ) );
            }
        }
    }
}

void eff_fun_anemia( Character &char_self, effect &it )
{
    if( calendar::once_every( char_self.world(), char_self.vitamin_rate( vitamin_redcells ) ) ) {
        char_self.vitamin_mod( vitamin_redcells, -ccb::sim::random::range( char_self.world(),  0,
                               it.get_intensity() ) );
    }
}

ccb::sim::effects::InfectionRecoveryInput build_infection_recovery_input(
    const Character &char_self, const bool check_recovery_flag, const int denominator )
{
    ccb::sim::effects::InfectionRecoveryInput in;
    if( char_self.has_effect( effect_recover ) ) {
        in.recover_effect_hours = char_self.get_effect_dur( effect_recover ) / 1_hours;
    }
    in.has_infresist = char_self.has_trait( trait_INFRESIST );
    in.has_infection_recovery_flag = check_recovery_flag &&
                                     char_self.has_flag( json_flag_INFECTION_RECOVERY );
    in.has_panacea = char_self.has_effect( effect_panacea );
    in.has_strong_antibiotic = char_self.has_effect( effect_strong_antibiotic );
    in.has_antibiotic = char_self.has_effect( effect_antibiotic );
    in.has_weak_antibiotic = char_self.has_effect( effect_weak_antibiotic );
    in.lifestyle = char_self.get_lifestyle();
    in.denominator = denominator;
    return in;
}

void advance_antibiotic_duration( const Character &char_self, effect &it )
{
    if( char_self.has_effect( effect_strong_antibiotic ) ) {
        it.mod_duration( -1_turns );
    } else if( char_self.has_effect( effect_antibiotic ) ) {
        if( calendar::once_every( char_self.world(), 8_turns ) ) {
            it.mod_duration( 1_turns );
        }
    } else if( char_self.has_effect( effect_weak_antibiotic ) ) {
        if( calendar::once_every( char_self.world(), 2_turns ) ) {
            it.mod_duration( 1_turns );
        }
    } else {
        it.mod_duration( 1_turns );
    }
}

void eff_fun_bite( Character &char_self, effect &it )
{
    const time_duration dur = it.get_duration();
    const bodypart_id &bp = it.get_bp();
    if( dur % 10_turns == 0_turns ) {
        const int recover_factor = ccb::sim::effects::PeriodicEffectMath::compute_infection_recovery_factor(
                                       build_infection_recovery_input( char_self, false, 648000 ) );
        if( ccb::sim::random::ratio( char_self.world(),  recover_factor, 648000 ) ) {
            char_self.add_msg_if_player( m_good, _( "Your %s wound begins to feel better!" ),
                                         body_part_name( bp ) );
            it.set_duration( 0_turns );
            return;
        }
    }
    if( dur > 6_hours ) {
        char_self.schedule_effect( effect_infected, 1_turns, bp, true );
        it.set_duration( 0_turns );
    } else {
        advance_antibiotic_duration( char_self, it );
    }
}

void eff_fun_infected( Character &char_self, effect &it )
{
    const time_duration dur = it.get_duration();
    const bodypart_id &bp = it.get_bp();
    if( dur % 10_turns == 0_turns ) {
        const int recover_factor = ccb::sim::effects::PeriodicEffectMath::compute_infection_recovery_factor(
                                       build_infection_recovery_input( char_self, true, 5184000 ) );
        if( ccb::sim::random::ratio( char_self.world(),  recover_factor, 5184000 ) ) {
            char_self.add_msg_if_player( m_good, _( "Your %s wound begins to feel better!" ),
                                         body_part_name( bp ) );
            char_self.schedule_effect( effect_recover, 4 * dur );
            it.set_duration( 0_turns );
            return;
        }
    }
    bool paused_infections = char_self.has_flag( json_flag_PAUSE_INFECTIONS );
    if( !paused_infections && bp != bodypart_str_id::NULL_ID() ) {
        for( const effect &eff : char_self.get_effects_from_bp( bp ) ) {
            if( eff.has_flag( json_flag_PAUSE_BODYPART_INFECTION ) ) {
                paused_infections = true;
                break;
            }
        }
    }
    if( paused_infections ) {
        if( dur > 6_hours ) {
            it.mod_duration( -1_turns );
        }
    } else if( dur > 1_days ) {
        char_self.add_msg_if_player( m_bad, _( "You succumb to the infection." ) );
        ( char_self.world() != nullptr ? char_self.world() :
          &g->runtime() )->events()->send<event_type::dies_of_infection>( char_self.getID() );
        char_self.set_all_parts_hp_cur( 0 );
    } else {
        advance_antibiotic_duration( char_self, it );
    }
}

void eff_fun_lying_down( Character &char_self, effect &it )
{
    char_self.set_moves( 0 );
    if( ccb::domains::character::can_sleep( char_self ) ) {
        char_self.fall_asleep();
        it.set_duration( 0_turns );
    }
    if( it.get_duration() == 1_turns && !char_self.has_effect( effect_sleep ) ) {
        char_self.add_msg_if_player( _( "You try to sleep, but can't…" ) );
    }
}

void eff_fun_alarm_clock( Character &char_self, effect &it )
{
    const time_duration dur = it.get_duration();
    const tripoint_bub_ms pos = char_self.pos_bub();
    if( char_self.in_sleep_state() ) {
        const bool asleep = char_self.has_effect( effect_sleep );
        if( char_self.has_flag( json_flag_ALARMCLOCK ) ) {
            if( dur != 1_turns ) {
                return;
            }
            const int volume = 20;
            if( !asleep ) {
                char_self.add_msg_if_player( _( "Your internal chronometer went off and you haven't slept a wink." ) );
                char_self.mind().activity.set_to_null();
            } else if( ( !( char_self.has_trait( trait_HEAVYSLEEPER ) ||
                            char_self.has_trait( trait_HEAVYSLEEPER2 ) ||
                            char_self.has_bionic( bio_sleep_shutdown ) ) &&
                         dice( char_self.world(),  2, 15 ) < volume ) ||
                       ( char_self.has_trait( trait_HEAVYSLEEPER ) && dice( char_self.world(),  3, 15 ) < volume ) ||
                       ( char_self.has_trait( trait_HEAVYSLEEPER2 ) && dice( char_self.world(),  6, 15 ) < volume ) ||
                       char_self.has_bionic( bio_sleep_shutdown ) ) {
                const bool slept_through = char_self.has_effect( effect_slept_through_alarm );
                char_self.wake_up();
                char_self.add_msg_if_player( slept_through ?
                                             _( "Your internal chronometer finally wakes you up." ) :
                                             _( "Your internal chronometer wakes you up." ) );
            } else {
                if( !char_self.has_effect( effect_slept_through_alarm ) ) {
                    char_self.schedule_effect( effect_slept_through_alarm, 1_turns, true );
                }
                it.mod_duration( 10_minutes );
            }
        } else if( asleep && dur == 1_turns ) {
            if( !char_self.has_effect( effect_slept_through_alarm ) ) {
                char_self.schedule_effect( effect_slept_through_alarm, 1_turns, true );
            }
            it.mod_duration( 10_minutes );
        } else if( dur == 2_turns ) {
            sounds::sound( pos, 16, sounds::sound_t::alarm, _( "beep-beep-beep!" ), false, "tool",
                           "alarm_clock" );
        }
    } else if( dur == 2_turns && char_self.has_alarm_clock() ) {
        sounds::sound( pos, 16, sounds::sound_t::alarm, _( "beep-beep-beep!" ), false, "tool",
                       "alarm_clock" );
        if( g != nullptr &&
            &char_self == &( char_self.world() != nullptr ? char_self.world() : &g->runtime() )->u() ) {
            g->cancel_activity_or_ignore_query( distraction_type::noise, _( "Your alarm is going off." ) );
        }
        char_self.add_msg_if_player( _( "Your alarm went off." ) );
    }
}

void eff_fun_mending( Character &char_self, effect &it )
{
    if( !char_self.is_limb_broken( it.get_bp() ) ) {
        it.set_duration( 0_turns );
    }
}

void eff_fun_disabled( Character &char_self, effect &it )
{
    if( !char_self.is_limb_broken( it.get_bp() ) ) {
        it.unpause_effect();
    }
}

void eff_fun_toxin_buildup( Character &char_self, effect &it )
{
    if( char_self.in_sleep_state() ) {
        return;
    }
    int mod = 1;
    switch( it.get_intensity() ) {
        case 3:
            if( one_turn_in( char_self.world(),  3_days ) && !char_self.has_effect( effect_valium ) ) {
                char_self.add_msg_if_player( m_bad, _( "You lose control of your body as it begins to convulse!" ) );
                const time_duration td = ccb::sim::random::range( char_self.world(),  30_seconds, 4_minutes );
                char_self.schedule_effect( effect_motor_seizure, td );
                if( !char_self.is_on_ground() ) {
                    char_self.schedule_effect( effect_downed, td );
                }
                char_self.schedule_effect( effect_stunned, td );
                if( ccb::sim::random::chance( char_self.world(),  3 ) ) {
                    char_self.add_msg_if_player( m_bad, _( "You lose consciousness!" ) );
                    char_self.fall_asleep( td );
                }
            }
            mod *= 2;
            [[fallthrough]];
        case 2:
            if( one_turn_in( char_self.world(),  2_hours / mod ) && !char_self.has_effect( effect_valium ) ) {
                const std::string limb = random_entry<std::vector<std::string>>( char_self.world(), {
                    translate_marker( "arm" ), translate_marker( "hand" ), translate_marker( "leg" )
                } );
                char_self.add_msg_if_player( m_bad, string_format(
                                                 _( "Your %s suddenly jerks in an unexpected direction!" ), _( limb ) ) );
                if( limb == "arm" ) {
                    ccb::domains::character::add_stat_modifier( char_self, ccb::sim::StatId::dex,
                            "hardcoded_effect:teleglow_seizure", "Seizure", -8 );
                    char_self.body_state().recoil = MAX_RECOIL;
                } else if( limb == "hand" ) {
                    if( char_self.is_armed() && char_self.can_drop( *char_self.get_wielded_item() ).success() ) {
                        if( dice( char_self.world(),  4, 4 ) > char_self.get_dex() ) {
                            char_self.cancel_activity();
                            put_into_vehicle_or_drop( char_self, item_drop_reason::tumbling, { char_self.remove_weapon() } );
                        } else {
                            char_self.add_msg_if_player( m_neutral, _( "However, you manage to keep hold of your weapon." ) );
                        }
                    }
                } else if( limb == "leg" ) {
                    if( dice( char_self.world(),  4, 4 ) > char_self.get_dex() && !char_self.is_on_ground() ) {
                        char_self.schedule_effect( effect_downed, ccb::sim::random::range( char_self.world(),  5_seconds,
                                                   10_seconds ) );
                    } else {
                        char_self.add_msg_if_player( m_neutral, _( "However, you manage to keep your footing." ) );
                    }
                }
            }
            if( one_turn_in( char_self.world(),  2_days / mod ) && !char_self.has_effect( effect_valium ) ) {
                char_self.add_msg_if_player( m_bad,
                                             _( "You suddenly lose all muscle tone, and can't support your own weight!" ) );
                char_self.schedule_effect( effect_motor_seizure, ccb::sim::random::range( char_self.world(),
                                           1_seconds, 2_seconds ) );
                if( !char_self.is_on_ground() ) {
                    char_self.schedule_effect( effect_downed, ccb::sim::random::range( char_self.world(),  5_seconds,
                                               10_seconds ) );
                }
            }
            mod *= 2;
            [[fallthrough]];
        case 1:
            if( one_turn_in( char_self.world(),  2_days / mod ) ) {
                char_self.add_msg_if_player( m_bad, _( "You have a splitting headache." ) );
                char_self.mod_pain( 12 );
            }
            break;
    }
}

const ccb::sim::effects::PeriodicEffectEngine &hardcoded_effect_engine()
{
    static const ccb::sim::effects::PeriodicEffectEngine engine = []() {
        using char_eff_fn = void ( * )( Character &, effect & );
        static constexpr std::array<std::pair<const char *, char_eff_fn>, 36> rows = {{
            { "onfire", &eff_fun_onfire },
            { "spores", &eff_fun_spores },
            { "fungus", &eff_fun_fungus },
            { "antifungal", &eff_fun_antifungal },
            { "rat", &eff_fun_rat },
            { "bleed", &eff_fun_bleed },
            { "hallu", &eff_fun_hallu },
            { "cold", &eff_fun_cold },
            { "hot", &eff_fun_hot },
            { "frostbite", &eff_fun_frostbite },
            { "teleglow", &eff_fun_teleglow },
            { "datura", &eff_fun_datura },
            { "hypovolemia", &eff_fun_hypovolemia },
            { "redcells_anemia", &eff_fun_redcells_anemia },
            { "sleep", &eff_fun_sleep },
            { "fake_common_cold", &eff_fun_fake_common_cold },
            { "fake_flu", &eff_fun_fake_flu },
            { "formication", &eff_fun_formication },
            { "evil", &eff_fun_evil },
            { "attention", &eff_fun_attention },
            { "meth", &eff_fun_meth },
            { "tindrift", &eff_fun_tindrift },
            { "asthma", &eff_fun_asthma },
            { "brainworms", &eff_fun_brainworms },
            { "tapeworm", &eff_fun_tapeworm },
            { "bloodworms", &eff_fun_bloodworms },
            { "paincysts", &eff_fun_paincysts },
            { "tetanus", &eff_fun_tetanus },
            { "anemia", &eff_fun_anemia },
            { "bite", &eff_fun_bite },
            { "infected", &eff_fun_infected },
            { "lying_down", &eff_fun_lying_down },
            { "alarm_clock", &eff_fun_alarm_clock },
            { "mending", &eff_fun_mending },
            { "disabled", &eff_fun_disabled },
            { "toxin_buildup", &eff_fun_toxin_buildup },
        }};
        ccb::sim::effects::PeriodicEffectEngine e;
        for( const auto &[id, fn] : rows ) {
            e.register_rule( id, [fn]( void *raw ) {
                auto &ctx = *static_cast<hardcoded_effect_ctx *>( raw );
                fn( ctx.ch, ctx.it );
            } );
        }
        return e;
    }();
    return engine;
}

} // namespace

void ccb::domains::character::hardcoded_effects( Character &char_self, effect &it )
{
    if( const ma_buff *buff = ma_buff::from_effect( it ) ) {
        if( buff->is_valid_character( char_self ) ) {
            buff->apply_character( char_self );
        } else {
            it.set_duration( 0_turns );
        }
        return;
    }
    hardcoded_effect_ctx ctx{ char_self, it };
    hardcoded_effect_engine().dispatch( it.get_id().str(), &ctx );
}
