#include "domains/combat/weakpoint.h"

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "item.h"
#include "domains/character/character_action_guard.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/pimpl.h"
#include "domains/character/proficiency.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translations.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/creatures/monster_ops.h"


static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );

static const limb_score_id limb_score_reaction( "reaction" );
static const limb_score_id limb_score_vision( "vision" );

static const skill_id skill_gun( "gun" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_throw( "throw" );
static const skill_id skill_unarmed( "unarmed" );


float ccb::domains::creatures::weakpoint_skill( const monster &mon )
{
    return mon.type->melee_skill;
}

float ccb::domains::character::generic_weakpoint_skill( const Character &char_self,
        skill_id skill_1, skill_id skill_2,
        limb_score_id limb_score_1, limb_score_id limb_score_2 )
{
    float skill = ( char_self.get_skill_level( skill_1 ) + char_self.get_skill_level( skill_2 ) ) / 2.0;
    float stat = ( char_self.get_dex() - 8 ) / 8.0 + ( char_self.get_per() - 8 ) / 8.0;
    float mul = ( char_self.get_limb_score( limb_score_1 ) + char_self.get_limb_score(
                      limb_score_2 ) ) / 2.0;
    return ( skill + stat ) * mul;
}

float ccb::domains::character::melee_weakpoint_skill( const Character &char_self,
        const item &weapon )
{
    return ccb::domains::character::generic_weakpoint_skill( char_self,
            weapon.is_null() ? skill_unarmed : ccb::domains::items::melee_skill( weapon ),
            skill_melee, limb_score_vision, limb_score_reaction );
}

float ccb::domains::character::ranged_weakpoint_skill( const Character &char_self,
        const item &weapon )
{
    return ccb::domains::character::generic_weakpoint_skill( char_self,
            ccb::domains::items::gun_skill( weapon ), skill_gun, limb_score_vision,
            limb_score_vision );
}

float ccb::domains::character::throw_weakpoint_skill( const Character &char_self )
{
    return ccb::domains::character::generic_weakpoint_skill( char_self,  skill_throw, skill_throw,
            limb_score_vision, limb_score_vision );
}

float weakpoint_family::modifier( const Character &attacker ) const
{
    return attacker.has_proficiency( proficiency )
           ? bonus.value_or( proficiency.obj().default_weakpoint_bonus() )
           : penalty.value_or( proficiency.obj().default_weakpoint_penalty() );
}

void weakpoint_family::load( const JsonValue &jsin )
{
    if( jsin.test_string() ) {
        id = jsin.get_string();
        proficiency = proficiency_id( id );
    } else {
        JsonObject jo = jsin.get_object();
        mandatory( jo, false, "proficiency", proficiency );
        optional( jo, false, "id", id, proficiency.str() );
        optional( jo, false, "bonus", bonus );
        optional( jo, false, "penalty", penalty );
    }
}

bool weakpoint_families::practice( Character &learner, const time_duration &amount ) const
{
    const character_action_guard lifetime( learner );
    bool learned = false;
    for( const weakpoint_family &family : families ) {
        float before = learner.get_proficiency_practice( family.proficiency );
        learner.practice_proficiency( family.proficiency, amount );
        if( !lifetime ) {
            return learned;
        }
        float after = learner.get_proficiency_practice( family.proficiency );
        if( before < after ) {
            learned = true;
        }
    }
    return learned;
}

bool weakpoint_families::practice_hit( Character &learner ) const
{
    return practice( learner, time_duration::from_seconds( 2 ) );
}

bool weakpoint_families::practice_kill( Character &learner ) const
{
    return practice( learner, time_duration::from_minutes( 1 ) );
}

bool weakpoint_families::practice_dissect( Character &learner ) const
{
    // Proficiency experience is capped at 1000 seconds (~16 minutes), so we split it into two
    // instances. This should be refactored when butchering becomes an `activity_actor`.
    const character_action_guard lifetime( learner );
    bool p1 = practice( learner, time_duration::from_minutes( 15 ) );
    if( !lifetime ) {
        return p1;
    }
    bool p2 = practice( learner, time_duration::from_minutes( 15 ) );
    bool learned = p1 || p2;
    if( lifetime && learned ) {
        learner.add_msg_if_player(
            m_good, _( "You carefully record the creature's vulnerabilities." ) );
    }
    return learned;
}

float weakpoint_families::modifier( const Character &attacker ) const
{
    float total = 0.0f;
    for( const weakpoint_family &family : families ) {
        total += family.modifier( attacker );
    }
    return total;
}

void weakpoint_families::clear()
{
    families.clear();
}

void weakpoint_families::load( const JsonArray &ja )
{
    for( const JsonValue jsin : ja ) {
        weakpoint_family tmp;
        tmp.load( jsin );

        auto it = std::find_if( families.begin(), families.end(),
        [&]( const weakpoint_family & wf ) {
            return wf.id == tmp.id;
        } );
        if( it != families.end() ) {
            families.erase( it );
        }

        families.push_back( std::move( tmp ) );
    }
}

void weakpoint_families::deserialize( const JsonValue &jv )
{
    // the load function extends, which is kinda gross, but fine
    clear();
    load( jv.get_array() );
}

bool weakpoint_families::handle_extend( const JsonValue &jv )
{
    // the load function extends, which is fine I guess
    load( jv.get_array() );
    return true;
}

bool weakpoint_families::handle_delete( const JsonValue &jv )
{
    remove( jv.get_array() );
    return true;
}

void weakpoint_families::remove( const JsonArray &ja )
{
    for( const JsonValue jsin : ja ) {
        weakpoint_family tmp;
        tmp.load( jsin );

        auto it = std::find_if( families.begin(), families.end(),
        [&]( const weakpoint_family & wf ) {
            return wf.id == tmp.id;
        } );
        if( it != families.end() ) {
            families.erase( it );
        }
    }
}

weakpoint_difficulty::weakpoint_difficulty( float default_value )
{
    difficulty.fill( default_value );
}

float weakpoint_difficulty::of( const weakpoint_attack &attack ) const
{
    return difficulty[static_cast<int>( attack.type )];
}

void weakpoint_difficulty::load( const JsonObject &jo )
{
    using attack_type = weakpoint_attack::attack_type;
    float default_value = difficulty[static_cast<int>( attack_type::NONE )];
    float all = jo.get_float( "all", default_value );
    // Determine default values
    float bash;
    float cut;
    float stab;
    float ranged = all;
    // Support either "melee" shorthand or "broad"/"point" shorthand.
    if( jo.has_float( "melee" ) ) {
        float melee = jo.get_float( "melee", all );
        bash = melee;
        cut = melee;
        stab = melee;
    } else {
        float broad = jo.get_float( "broad", all );
        float point = jo.get_float( "point", all );
        bash = broad;
        cut = broad;
        stab = point;
        ranged = point;
    }
    // Load the values
    difficulty[static_cast<int>( attack_type::NONE )] = all;
    difficulty[static_cast<int>( attack_type::MELEE_BASH )] = jo.get_float( "bash", bash );
    difficulty[static_cast<int>( attack_type::MELEE_CUT )] = jo.get_float( "cut", cut );
    difficulty[static_cast<int>( attack_type::MELEE_STAB )] = jo.get_float( "stab", stab );
    difficulty[static_cast<int>( attack_type::PROJECTILE )] = jo.get_float( "ranged", ranged );
}

weakpoint_effect::weakpoint_effect()  :
    chance( 100.0f ),
    permanent( false ),
    duration( 1_seconds, 1_seconds ),
    intensity( 0, 0 ),
    damage_required( 0.0f, 100.0f ) {}

std::string weakpoint_effect::get_message() const
{
    return message.translated();
}

void weakpoint_effect::apply_to( Creature &target, int total_damage,
                                 const weakpoint_attack &attack ) const
{
    // Check if damage is within required bounds
    float percent_hp = 100.0f * static_cast<float>( total_damage ) / target.get_hp_max();
    percent_hp = std::min( 100.0f, percent_hp );
    if( percent_hp < damage_required.first || damage_required.second < percent_hp ) {
        return;
    }
    // Roll for chance.
    if( !( rng_float( target.world(),  0.0f, 100.f ) < chance ) ) {
        return;
    }
    if( effect && !effect.is_empty() ) {
        target.add_effect( effect_source( attack.source ), effect,
                           time_duration::from_turns( ccb::sim::random::range( target.world(),  duration.first,
                                   duration.second ) ),
                           permanent, ccb::sim::random::range( target.world(),  intensity.first, intensity.second ) );
    }
    const safe_reference<Creature> target_ref = target.get_safe_reference();
    safe_reference<Creature> source_ref;
    if( attack.source != nullptr ) {
        source_ref = attack.source->get_safe_reference();
    }
    ccb::sim::scripting::active_domain_script_port( target.world() ).invoke_weakpoint_effect_handler(
        lua_platform_set_id, lua_platform_weakpoint_id,
        lua_platform_mod, lua_platform_handler,
        target, total_damage, attack );
    if( !target_ref || target.is_dead_state() ) {
        return;
    }
    Creature *const safe_source = ( attack.source != nullptr && source_ref ) ? attack.source : nullptr;

    if( ccb::sim::random::ratio( target.world(),  ccb::sim::random::range( target.world(),
                                 instant_death_chance.first, instant_death_chance.second ), 100 ) ) {
        ccb::sim::WorldRuntime *const wr = target.world();
        cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
        map &here = wr->current_map();
        target.die( &here, safe_source );
    }

    ccb::sim::WorldRuntime *const wr = safe_source != nullptr ? safe_source->world() : nullptr;
    if( !get_message().empty() && safe_source != nullptr && wr != nullptr &&
        wr->primary_avatar() != nullptr && safe_source == &wr->u() ) {
        add_msg_if_player_sees( target, m_good, get_message(), target.get_name() );
    }
    add_msg_debug( debugmode::DF_WEAKPOINTS, "applying effect: %s", effect.str() );
}

void weakpoint_effect::load( const JsonObject &jo )
{
    optional( jo, false, "effect", effect );
    optional( jo, false, "chance", chance, numeric_bound_reader{0.f, 100.f}, 100.f );
    optional( jo, false, "permanent", permanent );
    optional( jo, false, "message", message );
    optional( jo, false, "instant_death_chance", instant_death_chance, pair_reader<int> {} );
    optional( jo, false, "duration", duration, pair_reader<time_duration> {} );
    optional( jo, false, "intensity", intensity, pair_reader<int> {} );
    optional( jo, false, "damage_required", damage_required, pair_reader<float> {} );
}

weakpoint_attack::weakpoint_attack()  :
    source( nullptr ),
    target( nullptr ),
    weapon( &null_item_reference() ),
    type( attack_type::NONE ),
    is_thrown( false ),
    is_crit( false ),
    wp_skill( 0.0f ) {}

weakpoint_attack::attack_type
weakpoint_attack::type_of_melee_attack( const damage_instance &damage )
{
    damage_type_id primary = damage_type_id::NULL_ID();
    int primary_amount = 0;
    for( const damage_unit &du : damage.damage_units ) {
        if( du.amount > primary_amount ) {
            primary = du.type;
            primary_amount = du.amount;
        }
    }
    // FIXME: Hardcoded damage types
    if( primary == damage_bash ) {
        return attack_type::MELEE_BASH;
    } else if( primary == damage_cut ) {
        return attack_type::MELEE_CUT;
    } else if( primary == damage_stab ) {
        return attack_type::MELEE_STAB;
    }
    return attack_type::NONE;
}

float Character::weakpoint_attack_skill( const weakpoint_attack &atk ) const
{
    switch( atk.type ) {
        case weakpoint_attack::attack_type::MELEE_BASH:
        case weakpoint_attack::attack_type::MELEE_STAB:
            return ccb::domains::character::melee_weakpoint_skill( *this, *atk.weapon );
        case weakpoint_attack::attack_type::MELEE_CUT:
            // Skill with cutting weapons improves the chance to hit weak points.
            return ccb::domains::character::melee_weakpoint_skill( *this, *atk.weapon ) +
                   0.1f * get_skill_level( damage_cut->skill );
        case weakpoint_attack::attack_type::PROJECTILE:
            return atk.is_thrown
                   ? ccb::domains::character::throw_weakpoint_skill( *this )
                   : ccb::domains::character::ranged_weakpoint_skill( *this, *atk.weapon );
        default:
            return 0.0f;
    }
}

float monster::weakpoint_attack_skill( const weakpoint_attack & ) const
{
    return ccb::domains::creatures::weakpoint_skill( *this );
}

float Character::character_family_modifier( const weakpoint_families &fams ) const
{
    return fams.modifier( *this );
}

float monster::weakpoint_family_proficiency( const Creature &attacker ) const
{
    return attacker.character_family_modifier( type->families );
}

double Character::modify_weakpoint_coverage( const double base ) const
{
    return enchantment_cache->modify_value( enchant_vals::mod::WEAKPOINT_ACCURACY, base );
}

void weakpoint_attack::compute_wp_skill()
{
    // Check if there's no source.
    if( source == nullptr ) {
        wp_skill = 0.0f;
        return;
    }
    // Compute the base attacker skill.
    const float attacker_skill = source->weakpoint_attack_skill( *this );
    // Compute the proficiency skill.
    const float proficiency_skill = target != nullptr
                                    ? target->weakpoint_family_proficiency( *source )
                                    : 0.0f;
    // Combine attacker skill and proficiency boni.
    wp_skill = attacker_skill + proficiency_skill;
}

weakpoint::weakpoint() : coverage_mult( 1.0f ), difficulty( -100.0f )
{

}

void weakpoint::load( const JsonObject &jo )
{
    if( jo.has_member( "id" ) ) {
        mandatory( jo, false, "id", id );
    } else {
        mandatory( jo, false, "name", id );
    }
    optional( jo, false, "name", name );
    optional( jo, false, "coverage", coverage, numeric_bound_reader{0.0f, 100.0f}, 100.f );
    optional( jo, false, "is_good", is_good, true );
    // ???
    if( is_good ) {
        optional( jo, false, "is_head", is_head, false );
    }
    optional( jo, false, "armor_mult", armor_mult, generic_map_reader<damage_type_id, float> {} );
    optional( jo, false, "armor_penalty", armor_penalty, generic_map_reader<damage_type_id, float> {} );
    optional( jo, false, "damage_mult", damage_mult, generic_map_reader<damage_type_id, float> {} );
    optional( jo, false, "crit_mult", crit_mult, generic_map_reader<damage_type_id, float> {},
              damage_mult );

    if( jo.has_member( "condition" ) ) {
        jo.throw_error_at( "condition",
                           "Weakpoint JSON conditions are retired; use Lua weakpoint predicates" );
    }
    if( const auto field = jo.get_member_opt( "//ccb_lua_weakpoint_target_effect" ) ) {
        if( field->has_source_file() || has_condition ) {
            field->throw_error( "Weakpoint target effect metadata requires an ordered Lua weakpoint" );
        }
        condition = dialogue_data::has_effect( str_or_var( field->get_string() ), dbl_or_var( -1 ),
                                               str_or_var( std::string() ), true );
        has_condition = true;
    }
    optional( jo, false, "effects", effects );
    optional( jo, false, "coverage_mult", coverage_mult, weakpoint_difficulty( 1.f ) );
    optional( jo, false, "difficulty", difficulty, weakpoint_difficulty( -100.f ) );
}

void weakpoint::check() const
{
    for( const std::pair<const damage_type_id, float> &dt : armor_mult ) {
        if( !dt.first.is_valid() ) {
            debugmsg( "Invalid armor_mult type \"%s\" for weakpoint %s", dt.first.c_str(), id );
        }
    }
    for( const std::pair<const damage_type_id, float> &dt : armor_penalty ) {
        if( !dt.first.is_valid() ) {
            debugmsg( "Invalid armor_penalty type \"%s\" for weakpoint %s", dt.first.c_str(), id );
        }
    }
    for( const std::pair<const damage_type_id, float> &dt : damage_mult ) {
        if( !dt.first.is_valid() ) {
            debugmsg( "Invalid damage_mult type \"%s\" for weakpoint %s", dt.first.c_str(), id );
        }
    }
    for( const std::pair<const damage_type_id, float> &dt : crit_mult ) {
        if( !dt.first.is_valid() ) {
            debugmsg( "Invalid crit_mult type \"%s\" for weakpoint %s", dt.first.c_str(), id );
        }
    }
}

std::string weakpoint::get_name() const
{
    return name.translated();
}

void weakpoint::apply_to( resistances &resistances ) const
{
    for( const damage_type &dt : damage_type::get_all() ) {
        if( resistances.resist_vals.count( dt.id ) <= 0 ) {
            resistances.resist_vals[dt.id] = 0.0f;
        }
        if( armor_mult.count( dt.id ) > 0 ) {
            resistances.resist_vals[dt.id] *= armor_mult.at( dt.id );
        }
        if( armor_penalty.count( dt.id ) > 0 ) {
            resistances.resist_vals[dt.id] -= armor_penalty.at( dt.id );
        }
    }
}

void weakpoint::apply_to( damage_instance &damage, bool is_crit ) const
{
    for( damage_unit &elem : damage.damage_units ) {
        if( is_crit ) {
            if( crit_mult.count( elem.type ) > 0 ) {
                elem.damage_multiplier *= crit_mult.at( elem.type );
                add_msg_debug( debugmode::DF_MONSTER, "%s crit_mult %f",
                               elem.type.str(), crit_mult.at( elem.type ) );
            }
        } else if( damage_mult.count( elem.type ) > 0 ) {
            elem.damage_multiplier *= damage_mult.at( elem.type );
            add_msg_debug( debugmode::DF_MONSTER, "%s damage_mult %f",
                           elem.type.str(), damage_mult.at( elem.type ) );
        }
    }
}

void weakpoint::apply_effects( Creature &target, int total_damage,
                               const weakpoint_attack &attack ) const
{
    const safe_reference<Creature> target_ref = target.get_safe_reference();
    safe_reference<Creature> source_ref;
    if( attack.source != nullptr ) {
        source_ref = attack.source->get_safe_reference();
    }
    weakpoint_attack safe_attack = attack;
    for( const weakpoint_effect &effect : effects ) {
        if( !target_ref || target.is_dead_state() ) {
            break;
        }
        if( safe_attack.source != nullptr &&
            ( !source_ref || safe_attack.source->is_dead_state() ) ) {
            safe_attack.source = nullptr;
        }
        effect.apply_to( target, total_damage, safe_attack );
    }
}

float weakpoint::hit_chance( const weakpoint_attack &attack ) const
{
    // Evaluate condition
    if( has_condition ) {
        dialogue d( attack.source == nullptr ? nullptr : talker::create( *attack.source ),
                    talker::create( *attack.target ) );
        if( !condition( d ) ) {
            add_msg_debug( debugmode::DF_MONSTER, "Attack conditionals failed" );
            return 0.0f;
        }
    }

    // Retrieve multipliers.
    float constant_mult = coverage_mult.of( attack );
    float diff;
    float difficulty_mult;
    float final_coverage;
    if( is_good ) {
        // Probability of a sample from a normal distribution centered on `skill` with `SD = 2`
        // exceeding the difficulty.
        diff = attack.wp_skill - difficulty.of( attack );
        difficulty_mult = 0.5f * ( 1.0f + erf( diff / ( 2.0f * sqrt( 2.0f ) ) ) );
        final_coverage = attack.source != nullptr
                         ? attack.source->modify_weakpoint_coverage( coverage )
                         : coverage;
    } else {
        // Use erfc if the wp does not benefit the attacker.
        diff = attack.wp_skill - std::max( difficulty.of( attack ) + 10.0f, 10.0f );
        difficulty_mult = std::max( 0.5f * erfc( diff / ( 2.0f * sqrt( 2.0f ) ) ), 0.1f );
        final_coverage = coverage;
    }

    return constant_mult * difficulty_mult * final_coverage;
}

// Reweighs the probability distribution of hitting a weakpoint.
//
// The value returned is the probability of sampling at least one value less than `base`
// from `rolls` uniform distributions over [0, 1].
//
// For hard to hit weak points, this multiplies their hit chance by `rolls`. A 1% base
// combined with 5 rolls has a 4.9% weight. However, even at high `rolls`, the attacker
// still has a chance of hitting armor. A 75% chance of not hitting a weak point becomes
// a 23.7% chance with 5 rolls.
static float reweigh( float base, float rolls )
{
    return 1.0f - pow( 1.0f - base, rolls );
}

const weakpoint *weakpoints::select_weakpoint( const weakpoint_attack &attack,
        const ccb::sim::WorldRuntime *world ) const
{
    const ccb::sim::WorldRuntime *effective_world = world != nullptr ? world :
            ( attack.source != nullptr ? attack.source->world() :
              ( attack.target != nullptr ? attack.target->world() : nullptr ) );
    add_msg_debug( debugmode::DF_MONSTER,
                   "Weakpoint Selection: Source: %s, Weapon %s, Skill %.3f, Accuracy %.3f",
                   attack.source == nullptr ? "nullptr" : attack.source->get_name(),
                   attack.weapon == nullptr ? "nullptr" : attack.weapon->type_name(),
                   attack.wp_skill, attack.accuracy );
    float rolls = std::max( 1.0f, 1.0f + attack.wp_skill / 2.5f );
    // The base probability of hitting a more preferable weak point.
    float base = 0.0f;
    // The reweighed probability of hitting a more preferable weak point.
    float reweighed = 0.0f;
    float idx = rng_float( effective_world, 0.0f, 100.0f );
    for( const weakpoint &weakpoint : weakpoint_list ) {
        float raw_chance = weakpoint.hit_chance( attack );
        if( raw_chance == 0.0f ) {
            add_msg_debug( debugmode::DF_MONSTER,
                           "Weakpoint Selection: weakpoint %s, conditions not match",
                           weakpoint.id );
            continue;
        }
        float new_base = base + raw_chance;
        float new_reweighed = 100.0f * reweigh( new_base / 100.0f, rolls );
        float hit_chance = new_reweighed - reweighed;
        add_msg_debug( debugmode::DF_MONSTER,
                       "Weakpoint Selection: weakpoint %s, raw_chance %.4f, hit_chance %.4f",
                       weakpoint.id, raw_chance, hit_chance );
        if( idx < hit_chance ) {
            return &weakpoint;
        }
        base = new_base;
        reweighed = new_reweighed;
        idx -= hit_chance;
    }
    return &default_weakpoint;
}

