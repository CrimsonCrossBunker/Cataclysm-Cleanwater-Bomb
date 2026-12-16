#include "domains/character/effect.h"
#include "sim/effects/periodic_effect_engine.h"

#include "domains/systems/calendar.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <optional>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/items/flag.h"
#include "domains/game/init.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/object_identity.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
enum class cata_variant_type : int;


static const efftype_id effect_bandaged( "bandaged" );
static const efftype_id effect_disinfected( "disinfected" );

const effect effect::null_effect;

bool effect::is_null() const
{
    return !eff_type;
}

std::string effect::disp_name() const
{
    if( eff_type->name.empty() ) {
        debugmsg( "No names for effect type, ID: %s", eff_type->id.c_str() );
        return "";
    }

    // End result should look like "name (l. arm)" or "name [intensity] (l. arm)"
    std::string ret;
    if( eff_type->use_name_ints() ) {
        const translation &d_name = eff_type->name[ std::min<size_t>( intensity,
                                                      eff_type->name.size() ) - 1 ];
        if( d_name.empty() ) {
            return std::string();
        }
        ret += d_name.translated();
    } else {
        if( eff_type->name[0].empty() ) {
            return std::string();
        }
        ret += eff_type->name[0].translated();
        if( intensity > 1 && eff_type->show_intensity ) {
            if( eff_type->id == effect_bandaged || eff_type->id == effect_disinfected ) {
                ret += string_format( " [%s]", texitify_healing_power( intensity ) );
            } else {
                ret += string_format( " [%d]", intensity );
            }
        }
    }
    if( bp != bodypart_str_id::NULL_ID() ) {
        ret += string_format( " (%s)", body_part_name( bp.id() ) );
    }

    return ret;
}

static void append_effect_stat_mods( const effect &eff, const bool reduced, std::string &ret )
{
    struct stat_fmt {
        const char *key;
        const char *pos_fmt;
        const char *neg_fmt;
    };
    static constexpr std::array<stat_fmt, 5> stats = {{
            { "STR", translate_marker( "Strength <color_white>+%d</color>; " ), translate_marker( "Strength <color_white>%d</color>; " ) },
            { "DEX", translate_marker( "Dexterity <color_white>+%d</color>; " ), translate_marker( "Dexterity <color_white>%d</color>; " ) },
            { "PER", translate_marker( "Perception <color_white>+%d</color>; " ), translate_marker( "Perception <color_white>%d</color>; " ) },
            { "INT", translate_marker( "Intelligence <color_white>+%d</color>; " ), translate_marker( "Intelligence <color_white>%d</color>; " ) },
            { "SPEED", translate_marker( "Speed <color_white>+%d</color>; " ), translate_marker( "Speed <color_white>%d</color>; " ) },
        }
    };
    for( const stat_fmt &s : stats ) {
        const int tmp = eff.get_avg_mod( s.key, reduced );
        if( tmp > 0 ) {
            ret += string_format( _( s.pos_fmt ), tmp );
        } else if( tmp < 0 ) {
            ret += string_format( _( s.neg_fmt ), tmp );
        }
    }
    if( !ret.empty() && ret.back() != '\n' ) {
        ret += "\n";
    }
}

static void append_effect_frequency_summary( const effect &eff, const bool reduced,
        std::string &ret )
{
    struct freq_spec {
        const char *key;
        const char *pos_label;
        const char *neg_label;
    };
    static constexpr std::array<freq_spec, 10> specs = {{
            { "PAIN", translate_marker( "pain" ), translate_marker( "pain" ) },
            { "HURT", translate_marker( "damage" ), translate_marker( "damage" ) },
            { "STAMINA", translate_marker( "stamina recovery" ), translate_marker( "sleepiness" ) },
            { "THIRST", translate_marker( "thirst" ), translate_marker( "quench" ) },
            { "HUNGER", translate_marker( "hunger" ), translate_marker( "sate" ) },
            { "SLEEPINESS", translate_marker( "sleepiness" ), translate_marker( "rest" ) },
            { "FOCUS", translate_marker( "focus" ), translate_marker( "distraction" ) },
            { "COUGH", translate_marker( "coughing" ), translate_marker( "coughing" ) },
            { "VOMIT", translate_marker( "vomiting" ), translate_marker( "vomiting" ) },
            { "SLEEP", translate_marker( "blackouts" ), translate_marker( "blackouts" ) },
        }
    };

    std::vector<std::string> constant;
    std::vector<std::string> frequent;
    std::vector<std::string> uncommon;
    std::vector<std::string> rare;

    for( const freq_spec &spec : specs ) {
        const int val = eff.get_avg_mod( spec.key, reduced );
        if( val == 0 ) {
            continue;
        }
        const double chance = eff.get_percentage( spec.key, val, reduced );
        const std::string label = val > 0 ? _( spec.pos_label ) : _( spec.neg_label );
        switch( ccb::sim::effects::PeriodicEffectMath::classify_frequency_bucket( chance ) ) {
            case ccb::sim::effects::EffectFreqBucket::constant:
                constant.push_back( label );
                break;
            case ccb::sim::effects::EffectFreqBucket::frequent:
                frequent.push_back( label );
                break;
            case ccb::sim::effects::EffectFreqBucket::uncommon:
                uncommon.push_back( label );
                break;
            case ccb::sim::effects::EffectFreqBucket::rare:
                rare.push_back( label );
                break;
            case ccb::sim::effects::EffectFreqBucket::none:
                break;
        }
    }

    if( !constant.empty() ) {
        ret += _( "Const: " ) + enumerate_as_string( constant ) + " ";
    }
    if( !frequent.empty() ) {
        ret += _( "Freq: " ) + enumerate_as_string( frequent ) + " ";
    }
    if( !uncommon.empty() ) {
        ret += _( "Unfreq: " ) + enumerate_as_string( uncommon ) + " ";
    }
    if( !rare.empty() ) {
        ret += _( "Rare: " ) + enumerate_as_string( rare );
    }
    if( !ret.empty() && ret.back() != '\n' ) {
        ret += "\n";
    }
}

std::string effect::disp_desc( bool reduced, const time_point &now,
                               const ccb::sim::WorldRuntime *const world ) const
{
    std::string ret;
    const time_duration effect_dur_elapsed = now - start_time;
    const std::string timestr = to_turns<int>( effect_dur_elapsed ) == 0 ?
                                _( "just now" ) :
                                string_format( _( "%s ago" ),
                                        debug_mode ? to_string( world, effect_dur_elapsed ) :
                                        to_string_clipped( world, effect_dur_elapsed ) );
    ret += string_format( _( "Effect started: <color_white>%s</color>" ), timestr );
    if( debug_mode ) {
        ret += string_format( _( "Effect ends in: <color_white>%s</color>" ),
                              to_string( world, duration ) );
    }
    if( !ret.empty() && ret.back() != '\n' ) {
        ret += "\n";
    }

    append_effect_stat_mods( *this, reduced, ret );

    if( has_flag( flag_EFFECT_LIMB_SCORE_MOD_LOCAL ) || has_flag( flag_EFFECT_LIMB_SCORE_MOD ) ) {
        const std::string global = has_flag( flag_EFFECT_LIMB_SCORE_MOD ) ? _( "Global" ) : _( "Local" );
        for( limb_score_effect &eff : get_limb_score_data() ) {
            if( bp->has_limb_score( eff.score_id ) || has_flag( flag_EFFECT_LIMB_SCORE_MOD ) ) {
                ret += string_format( _( "%s %s modifier: x%.1f\n" ), global, eff.score_id->name().translated(),
                                      get_limb_score_mod( eff.score_id, reduced ) );
            }
        }
    }

    append_effect_frequency_summary( *this, reduced, ret );

    const int desc_idx = eff_type->use_desc_ints( reduced ) ? ( intensity - 1 ) : 0;
    const std::string tmp_str = ( reduced ? eff_type->reduced_desc[desc_idx] :
                                  eff_type->desc[desc_idx] ).translated();
    if( use_part_descs() ) {
        ret += string_format( tmp_str, body_part_name( bp.id() ) );
    } else if( !tmp_str.empty() ) {
        ret += tmp_str;
    }
    if( debug_mode ) {
        ret += string_format(
                   _( "\nDEBUG: ID: <color_white>%s</color> Intensity: <color_white>%d</color>" ),
                   eff_type->id.c_str(), intensity );
    }
    return ret;
}

std::string effect::disp_short_desc( bool reduced ) const
{
    if( eff_type->use_desc_ints( reduced ) ) {
        if( reduced ) {
            return eff_type->reduced_desc[intensity - 1].translated();
        } else {
            return eff_type->desc[intensity - 1].translated();
        }
    } else {
        if( reduced ) {
            return eff_type->reduced_desc[0].translated();
        } else {
            return eff_type->desc[0].translated();
        }
    }
}
std::string effect::disp_mod_source_info( const mod_manager *const mman ) const
{
    if( !options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                            "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        return {};
    }

    return get_origin( eff_type->src, mman );
}

std::uint64_t effect::identity_generation() const noexcept
{
    if( identity.value == 0 ) {
        identity.value = ccb::domains::systems::next_object_identity_generation();
    }
    return identity.value;
}

static bool effect_is_blocked( const efftype_id &e, const effects_map &eff_map )
{
    for( const auto &eff_grp : eff_map ) {
        for( const auto &eff : eff_grp.second ) {
            for( const efftype_id &block : eff.second.get_blocks_effects() ) {
                if( block == e ) {
                    return true;
                }
            }
        }
    }
    return false;
}

void effect::decay( std::vector<efftype_id> &rem_ids, std::vector<bodypart_id> &rem_bps,
                    const time_point &time, const bool player, const effects_map &eff_map,
                    const ccb::sim::WorldRuntime *const world )
{
    if( decay( time, player, eff_map, world ) ) {
        rem_ids.push_back( get_id() );
        rem_bps.push_back( get_bp() );
    }
}

bool effect::decay( const time_point &time, const bool player, const effects_map &eff_map,
                    const ccb::sim::WorldRuntime *const world )
{
    bool expired = false;
    // Decay intensity if supposed to do so, removing effects at zero intensity
    if( intensity > 0 && eff_type->int_decay_tick != 0 &&
        to_turn<int>( time ) % eff_type->int_decay_tick == 0 &&
        get_max_duration() > get_duration() ) {
        if( eff_type->int_decay_step <= 0 || !effect_is_blocked( eff_type->id, eff_map ) ) {
            set_intensity( intensity + eff_type->int_decay_step, player, world );
        }
        expired = intensity <= 0;
    }

    if( duration <= 0_turns ) {
        return true;
    }
    if( !is_permanent() ) {
        mod_duration( -1_turns, player );
    }
    return expired;
}

bool effect::use_part_descs() const
{
    return eff_type->part_descs;
}

time_duration effect::get_duration() const
{
    return duration;
}
time_duration effect::get_max_duration() const
{
    return eff_type->max_duration;
}
void effect::set_duration( const time_duration &dur, bool alert )
{
    duration = dur;

    clamp_duration();

    apply_int_dur_factor( alert );

    add_msg_debug( debugmode::DF_EFFECT, "ID: %s, Duration %s", get_id().c_str(),
                   to_string_writable( duration ) );
}
void effect::mod_duration( const time_duration &dur, bool alert )
{
    set_duration( duration + dur, alert );
}
void effect::mult_duration( double dur, bool alert )
{
    set_duration( duration * dur, alert );
}
void effect::clamp_duration()
{
    duration = std::min( duration, eff_type->max_duration );

}

static int cap_to_size( const int max, int attempt )
{
    // Intensities start at 1, indexes at 0
    attempt -= 1;
    if( attempt >= max ) {
        return max - 1;
    } else {
        return attempt;
    }
}

static vitamin_applied_effect applied_from_rate( const bool reduced, const int intensity,
        const vitamin_rate_effect &vreff )
{
    vitamin_applied_effect added;
    added.vitamin = vreff.vitamin;

    if( reduced ) {
        if( !vreff.red_rate.empty() ) {
            const int idx = cap_to_size( vreff.red_rate.size(), intensity );
            added.rate = vreff.red_rate[idx];
        }
        if( !vreff.red_absorb_mult.empty() ) {
            const int idx = cap_to_size( vreff.red_absorb_mult.size(), intensity );
            added.absorb_mult = vreff.red_absorb_mult[idx];
        }
        if( !vreff.red_tick.empty() ) {
            const int idx = cap_to_size( vreff.red_tick.size(), intensity );
            added.tick = vreff.red_tick[idx];
        }
    } else {
        if( !vreff.rate.empty() ) {
            const int idx = cap_to_size( vreff.rate.size(), intensity );
            added.rate = vreff.rate[idx];
        }
        if( !vreff.absorb_mult.empty() ) {
            const int idx = cap_to_size( vreff.absorb_mult.size(), intensity );
            added.absorb_mult = vreff.absorb_mult[idx];
        }
        if( !vreff.tick.empty() ) {
            const int idx = cap_to_size( vreff.tick.size(), intensity );
            added.tick = vreff.tick[idx];
        }
    }

    return added;
}

std::vector<vitamin_applied_effect> effect::vit_effects( const bool reduced ) const
{
    std::vector<vitamin_applied_effect> ret;
    ret.reserve( eff_type->vitamin_data.size() );
    for( const vitamin_rate_effect &vreff : eff_type->vitamin_data ) {
        ret.push_back( applied_from_rate( reduced, intensity, vreff ) );
    }

    return ret;
}

time_point effect::get_start_time() const
{
    return start_time;
}

bodypart_id effect::get_bp() const
{
    return bp.id();
}
void effect::set_bp( const bodypart_str_id &part )
{
    bp = part;
}

bool effect::is_permanent() const
{
    return permanent;
}
void effect::pause_effect()
{
    permanent = true;
}
void effect::unpause_effect()
{
    permanent = false;
}

int effect::get_intensity() const
{
    return intensity;
}
int effect::get_max_intensity() const
{
    return eff_type->max_intensity;
}
int effect::get_max_effective_intensity() const
{
    return eff_type->max_effective_intensity;
}
int effect::get_effective_intensity() const
{
    if( eff_type->max_effective_intensity > 0 ) {
        return std::min( eff_type->max_effective_intensity, intensity );
    } else {
        return intensity;
    }
}

int effect::set_intensity( int val, bool alert, const ccb::sim::WorldRuntime *const world )
{
    clamp_intensity();

    val = std::clamp( val, 0, eff_type->max_intensity );
    if( val == intensity ) {
        // Nothing to change
        return intensity;
    }

    // Filter out intensity falling to zero (the effect will be removed later)
    if( alert && val < intensity &&  val != 0 &&
        val - 1 < static_cast<int>( eff_type->decay_msgs.size() ) ) {
        ccb::sim::messages::push( world, eff_type->decay_msgs[ val - 1 ].second,
                                  eff_type->decay_msgs[ val - 1 ].first.translated() );
    } else if( alert && val != 0 ) {
        eff_type->add_apply_msg( val, world );
    }

    if( val == 0 && !eff_type->int_decay_remove ) {
        val = 1;
    }

    intensity = val;

    return intensity;
}

int effect::clamp_intensity()
{
    if( intensity < 1 ) {
        add_msg_debug( debugmode::DF_CREATURE, "Bad intensity, ID: %s", eff_type->id.c_str() );
        intensity = 1;
    } else if( intensity > eff_type->max_intensity ) {
        intensity = eff_type->max_intensity;
    }
    return intensity;
}

int effect::mod_intensity( int mod, bool alert, const ccb::sim::WorldRuntime *const world )
{
    return set_intensity( intensity + mod, alert, world );
}

int effect::apply_int_dur_factor( bool alert, const ccb::sim::WorldRuntime *const world )
{
    if( eff_type->int_dur_factor != 0_turns ) {
        const int new_intensity = std::ceil( duration / eff_type->int_dur_factor );
        set_intensity( std::max( 1, new_intensity ), alert, world );
    }
    return intensity;
}

bool effect::has_flag( const flag_id &flag ) const
{
    return eff_type->has_flag( flag );
}

std::vector<limb_score_effect> effect::get_limb_score_data() const
{
    return eff_type->limb_score_data;
}

std::vector<effect_dur_mod> effect::get_effect_dur_scaling() const
{
    return eff_type->effect_dur_scaling;
}

bool effect::kill_roll( bool reduced, bool is_monster,
                        const ccb::sim::WorldRuntime *world ) const
{
    if( eff_type->monster_only_death_roll && !is_monster ) {
        return false;
    }
    const std::vector<std::pair<int, int>> &chances = reduced ? eff_type->red_kill_chance :
                                        eff_type->kill_chance;
    if( chances.empty() ) {
        return false;
    }

    const int idx = cap_to_size( chances.size(), intensity );
    const std::pair<int, int> &chance = chances[idx];
    return ccb::sim::random::ratio( world,  chance.first, chance.second );
}

std::string effect::get_death_message() const
{
    return eff_type->death_msg.translated();
}

std::optional<event_type> effect::death_event() const
{
    return eff_type->death_event;
}
