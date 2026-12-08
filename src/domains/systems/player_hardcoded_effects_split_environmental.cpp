#include <algorithm>
#include "sim/session/viewport_presentation_port.h"
#include <array>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_helpers.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/items/item_location.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/stats/modifier_stack.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"

#include "domains/systems/player_hardcoded_effects_split_internal.h"

static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_fungus( "fungus" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_visuals( "visuals" );
static const flag_id json_flag_TOURNIQUET( "TOURNIQUET" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const json_character_flag json_flag_CANNOT_TAKE_DAMAGE( "CANNOT_TAKE_DAMAGE" );
static const mutation_category_id mutation_category_RAT( "RAT" );
static const mutation_category_id mutation_category_TROGLOBITE( "TROGLOBITE" );
static const proficiency_id proficiency_prof_wound_care( "prof_wound_care" );
static const proficiency_id proficiency_prof_wound_care_expert( "prof_wound_care_expert" );
static const trait_id trait_ACIDBLOOD( "ACIDBLOOD" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );
static const vitamin_id vitamin_blood( "blood" );
static const vitamin_id vitamin_redcells( "redcells" );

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

namespace ccb::internal::hardcoded_effects_split
{

void eff_fun_onfire( Character &u, effect &it )
{
    const int intense = it.get_intensity();
    u.deal_damage( it.get_source().resolve_creature( u.world() ), it.get_bp(),
                   damage_instance( damage_heat,
                   ccb::sim::random::range( u.world(),  intense, intense * 2 ) ) );
    if( u.is_limb_broken( it.get_bp() ) ) {
        // Set effect to be cleaned up during effect processing instead of endlessly burning broken limb.
        // TODO: Transfer damage towards core instead? (e.g. broken feet --> try legs, if broken --> try torso etc)
        it.set_duration( 0_turns );
    }
}
void eff_fun_spores( Character &u, effect &it )
{
    // Equivalent to X in 150000 + health * 100
    const int intense = it.get_intensity();
    if( ( !u.has_trait( trait_M_IMMUNE ) ) && ( ccb::sim::random::chance( u.world(),  100 ) &&
            ccb::sim::random::ratio( u.world(),  intense, 900 + u.get_lifestyle() * 0.6 ) ) ) {
        u.add_effect( effect_fungus, 1_turns, true );
    }
}
void eff_fun_antifungal( Character &u, effect & )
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
void eff_fun_fake_common_cold( Character &u, effect & )
{
    if( calendar::once_every( u.world(),
                              time_duration::from_seconds( ccb::sim::random::range( u.world(),  30, 300 ) ) ) &&
        ccb::sim::random::chance( u.world(),  2 ) ) {
        ccb::domains::character::cough( u,  true );
    }

    if( u.world() != nullptr && u.world()->primary_avatar() != nullptr &&
        u.world()->active_map_context() != nullptr ) {
        map &here = u.active_map();
        Character &you = u.world()->u(); // No NPCs for now.
        if( rl_dist( u.pos_bub( here ), you.pos_bub( here ) ) <= 1 ) {
            ccb::domains::character::get_sick( you, false );
        }
    }
}
void eff_fun_fake_flu( Character &u, effect & )
{
    if( calendar::once_every( u.world(),
                              time_duration::from_seconds( ccb::sim::random::range( u.world(),  30, 300 ) ) ) &&
        ccb::sim::random::chance( u.world(),  2 ) ) {
        ccb::domains::character::cough( u,  true );
    }

    if( u.world() != nullptr && u.world()->primary_avatar() != nullptr &&
        u.world()->active_map_context() != nullptr ) {
        map &here = u.active_map();
        Character &you = u.world()->u(); // No NPCs for now.
        if( rl_dist( u.pos_bub( here ), you.pos_bub( here ) ) <= 1 ) {
            ccb::domains::character::get_sick( you, true );
        }
    }
}
void eff_fun_fungus( Character &u, effect &it )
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
                if( u.world() != nullptr && u.world()->active_map_context() != nullptr ) {
                    map &here = u.active_map();
                    fungal_effects fe;
                    const tripoint_bub_ms u_pos = u.pos_bub( here );
                    for( const tripoint_bub_ms &sporep : here.points_in_radius( u_pos, 1 ) ) {
                        if( sporep == u_pos ) {
                            continue;
                        }
                        fe.fungalize( here, sporep, &u, 0.25 );
                    }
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
void eff_fun_rat( Character &u, effect &it )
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
void eff_fun_bleed( Character &u, effect &it )
{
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
            const translation blood_str = !u.has_trait( trait_ACIDBLOOD ) ?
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
            if( u.world() != nullptr && u.world()->active_map_context() != nullptr ) {
                u.bleed( u.active_map() );
            }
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
            const bool is_controlled = u.world() != nullptr &&
                                       ( ( u.world()->controls() != nullptr ) ?
                                         u.world()->controls()->controlled( u ) :
                                         ( u.world()->primary_avatar() != nullptr && &u == &u.world()->u() ) );
            if( is_controlled &&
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
void eff_fun_hallu( Character &u, effect &it )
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
            if( u.world() != nullptr && u.world()->active_map_context() != nullptr ) {
                sounds::sound( u.world(), u.pos_bub(), loudness, sounds::sound_t::speech,
                               _( random_entry_ref( u.world(), npc_hallu ) ),
                               false, "speech",
                               loudness < 15 ? ( u.identity().male ? "NPC_m" : "NPC_f" ) : ( u.identity().male ? "NPC_m_loud" : "NPC_f_loud" ) );
            }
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
        if( u.world() != nullptr && u.world()->primary_avatar() != nullptr &&
            u.world()->active_map_context() != nullptr && &u == &u.world()->u() &&
            ccb::sim::random::chance( u.world(),  50 ) ) {
            ccb::domains::game::spawn_hallucination( *u.world(),
                    u.pos_bub() + tripoint( ccb::sim::random::range( u.world(), -10, 10 ),
                                            ccb::sim::random::range( u.world(), -10, 10 ), 0 ) );
        }
    } else if( dur == comedownTime ) {
        if( ccb::sim::random::chance( u.world(),  42 ) ) {
            u.add_msg_if_player( _( "Everything looks SO boring now." ) );
        } else {
            u.add_msg_if_player( _( "Things are returning to normal." ) );
        }
    }
}


void eff_fun_cold( Character &u, effect &it )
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

void eff_fun_hot( Character &u, effect &it )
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

void eff_fun_frostbite( Character &u, effect &it )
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

} // namespace ccb::internal::hardcoded_effects_split
