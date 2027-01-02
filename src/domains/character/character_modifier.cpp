#include "domains/character/character_modifier.h"
#include "sim/scripting/domain_content_registries.h"

#include "domains/systems/enums.h"
#include "domains/character/pimpl.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/output_text.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/char_progression_social_ops.h"

static const character_modifier_id
character_modifier_limb_footing_movecost_mod( "limb_footing_movecost_mod" );
static const character_modifier_id
character_modifier_limb_speed_movecost_mod( "limb_speed_movecost_mod" );

static const limb_score_id limb_score_manip( "manip" );
static const limb_score_id limb_score_swim( "swim" );

static const skill_id skill_archery( "archery" );
static const skill_id skill_swimming( "swimming" );

namespace
{

generic_factory<character_modifier> character_modifier_factory( "character modifier" );

} // namespace

generic_factory<character_modifier> &ccb::domains::registries::character_modifier_registry()
{
    return character_modifier_factory;
}

/** @relates string_id */
template<>
const character_modifier &string_id<character_modifier>::obj() const
{
    return character_modifier_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<character_modifier>::is_valid() const
{
    return character_modifier_factory.is_valid( *this );
}

void character_modifier::load_character_modifiers( const JsonObject &jo, const std::string &src )
{
    character_modifier_factory.load( jo, src );
}

void character_modifier::finalize_all()
{
    character_modifier_factory.finalize();
}

void character_modifier::reset()
{
    character_modifier_factory.reset();
}

const std::vector<character_modifier> &character_modifier::get_all()
{
    return character_modifier_factory.get_all();
}

static character_modifier::mod_type string_to_modtype( const std::string &s )
{
    static const std::map<std::string, character_modifier::mod_type> modtype_map = {
        { "+", character_modifier::ADD },
        { "ADD", character_modifier::ADD },
        { "X", character_modifier::MULT },
        { "*", character_modifier::MULT },
        { "MULT", character_modifier::MULT },
        { "", character_modifier::NONE }
    };
    const auto &iter = modtype_map.find( to_upper_case( s ) );
    if( iter == modtype_map.end() ) {
        debugmsg( "Invalid mod_type %s", s );
        return character_modifier::NONE;
    }
    return iter->second;
}

static float load_float_or_maxmovecost( const JsonObject &jo, const std::string &field )
{
    float val = 0.0f;
    if( jo.has_string( field ) ) {
        std::string val_str = jo.get_string( field );
        if( val_str == "max_move_cost" ) {
            val = MAX_MOVECOST_MODIFIER;
        } else {
            jo.throw_error( string_format( "invalid %s %s: use a float value or \"max_move_cost\"", field,
                                           val_str ) );
        }
    } else if( jo.has_float( field ) ) {
        mandatory( jo, false, field, val );
    }
    return val;
}

void character_modifier::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "id", id );
    mandatory( jo, was_loaded, "description", desc );

    std::string modtypestr;
    optional( jo, was_loaded, "mod_type", modtypestr, "" );
    modtype = string_to_modtype( modtypestr );

    const JsonObject &jobj = jo.get_object( "value" );
    optional( jobj, was_loaded, "builtin", builtin, "" );
    has_lua_evaluator = false;
    if( builtin.empty() ) {
        builtin_kind = builtin_fn::none;
        limbscores.clear();
        if( jobj.has_array( "limb_score" ) ) {
            for( JsonValue jval : jobj.get_array( "limb_score" ) ) {
                if( jval.test_array() ) {
                    JsonArray jsc = jval.get_array();
                    limbscores.emplace( limb_score_id( jsc.get_string( 0 ) ),
                                        static_cast<float>( jsc.get_float( 1 ) ) );
                } else {
                    limbscores.emplace( limb_score_id( jval.get_string() ), 1.0f );
                }
            }
        } else {
            limb_score_id ls;
            mandatory( jobj, was_loaded, "limb_score", ls );
            limbscores.emplace( ls, 1.0f );
        }

        std::string lsop;
        optional( jobj, was_loaded, "limb_score_op", lsop, "*" );
        limbscore_modop = string_to_modtype( lsop );

        optional( jobj, was_loaded, "limb_type", limbtype, bp_type::num_types );
        if( jobj.has_member( "override_encumb" ) ) {
            bool over;
            mandatory( jobj, was_loaded, "override_encumb", over );
            override_encumb = over ? 1 : 0;
        }
        if( jobj.has_member( "override_wounds" ) ) {
            bool over;
            mandatory( jobj, was_loaded, "override_wounds", over );
            override_wounds = over ? 1 : 0;
        }
        min_val = load_float_or_maxmovecost( jobj, "min" );
        max_val = load_float_or_maxmovecost( jobj, "max" );
        optional( jobj, was_loaded, "nominator", nominator, 0.0f );
        optional( jobj, was_loaded, "denominator", denominator, 1.0f );
        if( std::abs( denominator ) < std::numeric_limits<float>::epsilon() ) {
            denominator = 1.0f;
            jobj.throw_error( "denominator cannot be set to 0" );
        }
        optional( jobj, was_loaded, "subtract", subtractor, 0.0f );
    } else if( builtin == "limb_run_cost_modifier" ) {
        builtin_kind = builtin_fn::limb_run_cost_modifier;
    } else if( builtin == "move_mode_move_cost_modifier" ) {
        builtin_kind = builtin_fn::move_mode_move_cost_modifier;
    } else if( builtin == "stamina_move_cost_modifier" ) {
        builtin_kind = builtin_fn::stamina_move_cost_modifier;
    } else if( builtin == "aim_speed_dex_modifier" ) {
        builtin_kind = builtin_fn::aim_speed_dex_modifier;
    } else if( builtin == "aim_speed_skill_modifier" ) {
        builtin_kind = builtin_fn::aim_speed_skill_modifier;
    } else {
        builtin_kind = builtin_fn::unknown;
    }
}

// Scores

namespace
{

using bp_effect_map = std::map<bodypart_id, effect>;

struct LimbScoreEffectsScan {
    static constexpr std::size_t kInlineCap = 8;
    float global_mul = 1.0f;
    std::array<const bp_effect_map *, kInlineCap> inline_local = {};
    std::size_t inline_local_count = 0;
    std::vector<const bp_effect_map *> overflow_local;

    bool has_local() const noexcept {
        return inline_local_count > 0 || !overflow_local.empty();
    }

    void add_local_map( const bp_effect_map &m ) {
        if( m.empty() ) {
            return;
        }
        if( overflow_local.empty() ) {
            if( inline_local_count < kInlineCap ) {
                inline_local[inline_local_count++] = &m;
                return;
            }
            overflow_local.reserve( kInlineCap * 2 );
            overflow_local.assign( inline_local.begin(), inline_local.end() );
        }
        overflow_local.push_back( &m );
    }

    const bp_effect_map *const *local_data() const noexcept {
        return overflow_local.empty() ? inline_local.data() : overflow_local.data();
    }

    std::size_t local_size() const noexcept {
        return overflow_local.empty() ? inline_local_count : overflow_local.size();
    }
};

LimbScoreEffectsScan scan_limb_score_effects( const Character &who, const limb_score_id &score,
        const bool include_global )
{
    LimbScoreEffectsScan scan;
    const effects_map &effs = who.get_effects_map();
    if( effs.empty() ) {
        return scan;
    }
    for( const auto &elem : effs ) {
        if( include_global && elem.first->has_flag( flag_EFFECT_LIMB_SCORE_MOD ) ) {
            for( const auto &bp_eff : elem.second ) {
                scan.global_mul *= bp_eff.second.get_limb_score_mod(
                                       score, who.resists_effect( bp_eff.second ) );
            }
        }
        if( elem.first->has_flag( flag_EFFECT_LIMB_SCORE_MOD_LOCAL ) ) {
            scan.add_local_map( elem.second );
        }
    }
    return scan;
}

struct ManipCandidate {
    bp_type group = bp_type::num_types;
    const bodypart *part = nullptr;
    float weight = 0.0f;
    float max_weighted = 0.0f;
    std::size_t order_idx = 0;
};

float eval_manip_group( const Character &char_self, const ManipCandidate *begin,
                        const ManipCandidate *end, const LimbScoreEffectsScan &eff_scan,
                        const int override_encumb, const int override_wounds )
{
    float total = 0.0f;
    float enchant_delta = 0.0f;
    const bool has_local = eff_scan.has_local();
    const bp_effect_map *const *local_maps = eff_scan.local_data();
    const std::size_t local_count = eff_scan.local_size();

    for( const ManipCandidate *it = begin; it != end; ++it ) {
        const bodypart &bp_obj = *it->part;
        const bodypart_id bp_id = bp_obj.get_id();
        float local_mul = 1.0f;
        if( has_local ) {
            for( std::size_t i = 0; i < local_count; ++i ) {
                const auto found = local_maps[i]->find( bp_id );
                if( found == local_maps[i]->end() ) {
                    continue;
                }
                const effect &local = found->second;
                const float temp = local.get_limb_score_mod(
                                       limb_score_manip, char_self.resists_effect( local ) );
                local_mul *= temp;
                if( temp != 1.0f ) {
                    add_msg_debug( debugmode::DF_CHARACTER,
                                   "Local limb score modifier %s for manipulation score on BP %s found, effect multiplier %.1f",
                                   local.disp_name(), bp_id->name, local_mul );
                }
            }
        }
        const float part_score = bp_obj.get_limb_score( char_self, limb_score_manip, -1,
                                 override_encumb, override_wounds );
        total = std::min( total + part_score * it->weight * local_mul,
                          it->max_weighted * local_mul );
        if( part_score != 0.0f ) {
            const bodypart_str_id &bp_str = bp_id.id();
            const float modified =
                part_score * ( 1.0f + char_self.enchantment_cache->get_limb_score_bp_multiply(
                                   bp_str, limb_score_manip ) ) +
                char_self.enchantment_cache->get_limb_score_bp_add( bp_str, limb_score_manip );
            enchant_delta += ( modified - part_score ) * it->weight * local_mul;
        }
    }
    total += enchant_delta;
    add_msg_debug( debugmode::DF_CHARACTER,
                   "Manipulation score of bodypart group %s %.1f",
                   io::enum_to_string<bp_type>( begin->group ), total );
    return total;
}

float manipulator_score_impl( const Character &char_self,
                              const std::map<bodypart_str_id, bodypart> &body,
                              const bp_type type, const int override_encumb,
                              const int override_wounds,
                              const LimbScoreEffectsScan &eff_scan )
{
    static constexpr std::size_t kInlineCap = 16;
    std::array<ManipCandidate, kInlineCap> inline_cands;
    std::size_t inline_count = 0;
    std::vector<ManipCandidate> overflow_cands;

    auto push_cand = [&]( const bp_type grp, const bodypart & part, const float weight ) {
        const ManipCandidate cand{
            grp,
            &part,
            weight,
            part.get_limb_score_max( limb_score_manip ) *weight,
            overflow_cands.empty() ? inline_count : overflow_cands.size()
        };
        if( overflow_cands.empty() ) {
            if( inline_count < kInlineCap ) {
                inline_cands[inline_count++] = cand;
                return;
            }
            overflow_cands.reserve( kInlineCap * 2 );
            overflow_cands.assign( inline_cands.begin(), inline_cands.end() );
        }
        overflow_cands.push_back( cand );
    };

    const bool required_type = type != bp_type::num_types;
    for( const std::pair<const bodypart_str_id, bodypart> &id : body ) {
        if( required_type ) {
            const auto found = id.first->limbtypes.find( type );
            if( found != id.first->limbtypes.end() ) {
                push_cand( type, id.second, found->second );
            }
        } else {
            const bp_type primary_type = id.first->primary_limb_type();
            if( primary_type != bp_type::num_types ) {
                const auto primary_limb = id.first->limbtypes.find( primary_type );
                if( primary_limb != id.first->limbtypes.end() ) {
                    push_cand( primary_type, id.second, primary_limb->second );
                }
            }
        }
    }

    ManipCandidate *const first = overflow_cands.empty()
                                  ? inline_cands.data()
                                  : overflow_cands.data();
    const std::size_t count = overflow_cands.empty() ? inline_count : overflow_cands.size();
    if( count == 0 ) {
        return 0.0f;
    }

    std::sort( first, first + count, []( const ManipCandidate & a, const ManipCandidate & b ) {
        if( a.group != b.group ) {
            return a.group < b.group;
        }
        if( a.max_weighted != b.max_weighted ) {
            return a.max_weighted < b.max_weighted;
        }
        return a.order_idx < b.order_idx;
    } );

    float best_group = -std::numeric_limits<float>::infinity();
    std::size_t grp_start = 0;
    while( grp_start < count ) {
        std::size_t grp_end = grp_start + 1;
        while( grp_end < count && first[grp_end].group == first[grp_start].group ) {
            ++grp_end;
        }
        best_group = std::max( best_group,
                               eval_manip_group( char_self, first + grp_start, first + grp_end,
                                       eff_scan, override_encumb, override_wounds ) );
        grp_start = grp_end;
    }

    const float modified = best_group * ( 1.0f +
                                          char_self.enchantment_cache->get_limb_score_multiply(
                                                  limb_score_manip ) ) +
                           char_self.enchantment_cache->get_limb_score_add( limb_score_manip );
    return std::max( 0.0f, modified );
}

} // namespace

// the total of the manipulator score in the best limb group
float ccb::domains::character::manipulator_score( const Character &char_self,
        const std::map<bodypart_str_id, bodypart> &body,
        bp_type type, int override_encumb, int override_wounds )
{
    const LimbScoreEffectsScan eff_scan =
        scan_limb_score_effects( char_self, limb_score_manip, false );
    return manipulator_score_impl( char_self, body, type, override_encumb, override_wounds,
                                   eff_scan );
}

float Character::get_limb_score( const limb_score_id &score, const bp_type &bp,
                                 int override_encumb, int override_wounds ) const
{
    const LimbScoreEffectsScan eff_scan = scan_limb_score_effects( *this, score, true );
    if( score == limb_score_manip ) {
        return manipulator_score_impl( *this, body, bp, override_encumb, override_wounds,
                                       eff_scan ) * eff_scan.global_mul;
    }
    const int skill = score == limb_score_swim
                      ? static_cast<int>( std::round( get_skill_level( skill_swimming ) ) )
                      : -1;
    const bool has_local = eff_scan.has_local();
    const bp_effect_map *const *local_maps = eff_scan.local_data();
    const std::size_t local_count = eff_scan.local_size();

    float total = 0.0f;
    for( const std::pair<const bodypart_str_id, bodypart> &id : body ) {
        float mod = 0.0f;
        if( bp == bp_type::num_types ) {
            mod = id.second.get_limb_score( *this, score, skill, override_encumb, override_wounds );
        } else {
            const auto lt = id.first->limbtypes.find( bp );
            if( lt != id.first->limbtypes.end() ) {
                mod = id.second.get_limb_score( *this, score, skill, override_encumb,
                                                override_wounds ) * lt->second;
            }
        }
        if( mod != 0.0f ) {
            mod = mod * ( 1.0f + enchantment_cache->get_limb_score_bp_multiply( id.first, score ) ) +
                  enchantment_cache->get_limb_score_bp_add( id.first, score );
            if( has_local ) {
                const bodypart_id bp_id = id.first.id();
                for( std::size_t i = 0; i < local_count; ++i ) {
                    const auto found = local_maps[i]->find( bp_id );
                    if( found == local_maps[i]->end() ) {
                        continue;
                    }
                    const effect &local = found->second;
                    const float local_mul = local.get_limb_score_mod( score, resists_effect( local ) );
                    mod *= local_mul;
                    if( local_mul != 1.0f ) {
                        add_msg_debug( debugmode::DF_CHARACTER,
                                       "Local limb score modifier %s for limb score %s on BP %s found, effect multiplier %.1f, score contribution after modifier %.1f",
                                       local.disp_name(),
                                       score.c_str(), id.first.c_str(), local_mul, mod );
                    }
                }
            }
        }
        total += mod;
    }
    total = total * ( 1.0f + enchantment_cache->get_limb_score_multiply( score ) ) +
            enchantment_cache->get_limb_score_add( score );
    return std::max( 0.0f, total * eff_scan.global_mul );
}

// Modifiers

static float aim_speed_skill_modifier( const Character &c, const skill_id &gun_skill )
{
    float skill_mult = 0.25f;
    float base_modifier = 0.0f;
    if( gun_skill == skill_archery ) {
        skill_mult = 0.5f;
        base_modifier = -1.5f;
    }
    return skill_mult * std::min( static_cast<float>( MAX_SKILL ),
                                  c.get_skill_level( gun_skill ) ) + base_modifier;
}

static float aim_speed_dex_modifier( const Character &c, const skill_id & )
{
    return ( c.get_dex() - 8 ) * 0.5f;
}

static float move_mode_move_cost_modifier( const Character &c, const skill_id & )
{
    // Both walk and run speed drop to half their maximums as stamina approaches 0.
    // Convert stamina to a float first to allow for decimal place carrying
    return c.body_state().move_mode->move_speed_mult();
}

static float stamina_move_cost_modifier( const Character &c, const skill_id & )
{
    // Both walk and run speed drop to half their maximums as stamina approaches 0.
    // Convert stamina to a float first to allow for decimal place carrying
    return ( static_cast<float>( c.get_stamina() ) / c.get_stamina_max() + 1 ) / 2;
}

static float limb_run_cost_modifier( const Character &c, const skill_id & )
{
    return ( character_modifier_limb_footing_movecost_mod->modifier( c ) +
             character_modifier_limb_speed_movecost_mod->modifier( c ) * 2 ) / 3.0f;
}

static float call_builtin( const character_modifier::builtin_fn kind,
                           const std::string &builtin, const Character &c,
                           const skill_id &skill )
{
    switch( kind ) {
        case character_modifier::builtin_fn::limb_run_cost_modifier:
            return limb_run_cost_modifier( c, skill );
        case character_modifier::builtin_fn::move_mode_move_cost_modifier:
            return move_mode_move_cost_modifier( c, skill );
        case character_modifier::builtin_fn::stamina_move_cost_modifier:
            return stamina_move_cost_modifier( c, skill );
        case character_modifier::builtin_fn::aim_speed_dex_modifier:
            return aim_speed_dex_modifier( c, skill );
        case character_modifier::builtin_fn::aim_speed_skill_modifier:
            return aim_speed_skill_modifier( c, skill );
        case character_modifier::builtin_fn::none:
        case character_modifier::builtin_fn::unknown:
            break;
    }
    debugmsg( "Invalid builtin function %s for character modifier", builtin );
    return 0.0f;
}

// Generally for cost mods: mod = min( max_val, ( nominator / limb_score ) - subtractor )
// for melee attack roll:   mod = max( min_val, limb_score )
// for straight limb_score: nominator == 0, subtractor == 0, max_val == 0, min_val == 0
float character_modifier::modifier( const Character &c, const skill_id &skill ) const
{
    if( has_lua_evaluator ) {
        if( const std::optional<double> lua_result =
                ccb::sim::scripting::domain_script_port( c.world() ).invoke_character_modifier_handler(
                    id.str(), c, skill.str() ) ) {
            return static_cast<float>( *lua_result );
        }
    }
    // use builtin to calculate modifier
    if( builtin_kind != builtin_fn::none ) {
        return call_builtin( builtin_kind, builtin, c, skill );
    }

    float score = 0.0f;
    bool sc_assigned = false;
    for( const auto &sc : limbscores ) {
        float mod_sc = c.get_limb_score( sc.first, limbtype, override_encumb, override_wounds );
        if( sc.second != 1.0f ) {
            mod_sc = limbscore_modop == MULT ? std::pow( mod_sc, sc.second ) : mod_sc * sc.second;
        }
        if( !sc_assigned ) {
            score = mod_sc;
            sc_assigned = true;
            continue;
        }
        switch( limbscore_modop ) {
            case ADD:
                score += mod_sc;
                break;
            case NONE:
                score = mod_sc;
                break;
            case MULT:
            default:
                score *= mod_sc;
        }
    }

    // score == 0
    if( score < std::numeric_limits<float>::epsilon() ) {
        return min_val > std::numeric_limits<float>::epsilon() ? min_val :
               max_val > std::numeric_limits<float>::epsilon() ? max_val : 0.0f;
    }
    if( nominator > std::numeric_limits<float>::epsilon() ) {
        score = ( nominator / denominator ) / score;
    } else {
        score /= denominator;
    }
    if( subtractor > std::numeric_limits<float>::epsilon() ) {
        score -= subtractor;
    }
    if( max_val > std::numeric_limits<float>::epsilon() ) {
        score = std::min( max_val, score );
    }
    if( min_val > std::numeric_limits<float>::epsilon() ) {
        score = std::max( min_val, score );
    }
    return score;
}

std::string character_modifier::mod_type_str() const
{
    switch( modtype ) {
        case ADD:
            return "+";
        case MULT:
            return "x";
        case NONE:
        default:
            break;
    }
    return std::string();
}

float ccb::domains::character::get_modifier( const Character &char_self,
        const character_modifier_id &mod, const skill_id &skill )
{
    return mod->modifier( char_self, skill );
}
