#include "domains/systems/math_parser_diag.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_compiler_support.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/character/character_id.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/game/sim_world.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/magic.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/math_parser_type.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/mongroup.h"
#include "domains/character/player_control.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/systems/stats_tracker.h"
#include "domains/character/stomach.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_price.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/worldfactory.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"

class event_statistic;
class vehicle;
#include "domains/systems/math_parser_diag_split_internal.h"

namespace diag_func_detail
{
double u_val( const_dialogue const &d, char scope, std::vector<diag_value> const &params,
              diag_kwargs const & /* kwargs */ )
{
    return conditional_t::get_legacy_dbl( d, params[0].str( d ), scope );
}

void u_val_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params,
                diag_kwargs const & /* kwargs */ )
{
    conditional_t::set_legacy_dbl( d, val, params[0].str( d ), scope );
}

double option_eval( const_dialogue const &d, char /* scope */,
                    std::vector<diag_value> const &params, diag_kwargs const & /* kwargs */ )
{
    const ccb::sim::WorldRuntime *const wr = d.world();
    return options_manager::get_option<float>( wr != nullptr ? wr->options() : nullptr,
            params[0].str( d ), true );
}

double event_statistic_eval( const_dialogue const &d, char /* scope */,
                             std::vector<diag_value> const &params,
                             diag_kwargs const & /* kwargs */ )
{
    string_id<event_statistic> stat_id( params[0].str( d ) );
    if( !stat_id.is_valid() ) {
        throw math::runtime_error( R"(Unknown event_statistic "%s")", stat_id.str() );
    }
    const ccb::sim::WorldRuntime *const wr = d.world();
    if( wr == nullptr || wr->stats() == nullptr ) {
        throw math::runtime_error( "event_statistic() requires a bound world stats tracker" );
    }
    cata_variant val = wr->stats()->value_of( stat_id );
    return diag_value( val ).dbl( d );
}

double addiction_intensity_eval( const_dialogue const &d, char scope,
                                 std::vector<diag_value> const &params,
                                 diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )
           ->get_addiction_intensity( addiction_id( params[0].str( d ) ) );
}

double addiction_turns_eval( const_dialogue const &d, char scope,
                             std::vector<diag_value> const &params,
                             diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )
           ->get_addiction_turns( addiction_id( params[0].str( d ) ) );
}

void addiction_turns_ass( double val, dialogue &d, char scope,
                          std::vector<diag_value> const &params, diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_addiction_turns( addiction_id( params[0].str( d ) ), val );
}

double health_eval( const_dialogue const &d, char scope,
                    std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_health();
}

void health_ass( double val, dialogue &d, char scope, std::vector<diag_value> const & /* params */,
                 diag_kwargs const & /* kwargs */ )
{
    const int current_health = d.actor( is_beta( scope ) )->get_health();
    d.actor( is_beta( scope ) )->mod_livestyle( val - current_health );
}

double sensitive_eval( const_dialogue const &d, char scope,
                       std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_sensitive();
}

void sensitive_ass( double val, dialogue &d, char scope,
                    std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_sensitive( val );
}

double sensitive_mod_eval( const_dialogue const &d, char scope,
                           std::vector<diag_value> const & /* params */,
                           diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_sensitive_mod();
}

void sensitive_mod_ass( double val, dialogue &d, char scope,
                        std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_sensitive_mod( val );
}

double daily_health_eval( const_dialogue const & d, char scope,
                          std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_daily_health();
}

void daily_health_ass( double val, dialogue & d, char scope,
                       std::vector<diag_value> const & /* params */, diag_kwargs const & kwargs )
{
    talker *actor = d.actor( is_beta( scope ) );
    const int delta = val - actor->get_daily_health();
    // Match normal daily-health modifiers, with a directional cap that works
    // even when the optional keyword is omitted.
    const int cap = kwargs.kwarg_or( "cap", delta < 0 ? -200 : 200 ).dbl( d );
    actor->mod_daily_health( delta, cap );
}

double hunger_eval( const_dialogue const & d, char scope,
                    std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_hunger();
}

void hunger_ass( double val, dialogue & d, char scope,
                 std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    Character *const person = d.actor( is_beta( scope ) )->get_character();
    if( person == nullptr ) {
        throw math::runtime_error( "hunger() assignment requires a character" );
    }
    person->set_hunger( static_cast<int>( val ) );
}

double armor_eval( const_dialogue const & d, char scope, std::vector<diag_value> const & params,
                   diag_kwargs const & /* kwargs */ )
{
    damage_type_id dt( params[0].str( d ) );
    bodypart_id bp( params[1].str( d ) );
    return d.const_actor( is_beta( scope ) )->armor_at( dt, bp );
}

double charge_count_eval( const_dialogue const &d, char scope,
                          std::vector<diag_value> const &params, diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->charges_of( itype_id( params[0].str( d ) ) );
}

double coverage_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params,
                      diag_kwargs const & /* kwargs */ )
{
    bodypart_id bp( params[0].str( d ) );
    return d.const_actor( is_beta( scope ) )->coverage_at( bp );
}

static itype_id resolve_eats_like( const itype_id &id )
{
    if( id->comestible && !id->comestible->eats_like.is_empty() ) {
        return id->comestible->eats_like;
    }
    return id;
}

double consumption_count_eval( const_dialogue const & d, char scope,
                               std::vector<diag_value> const & params,
                               diag_kwargs const & kwargs )
{
    const Character *ch = d.const_actor( is_beta( scope ) )->get_const_character();
    if( !ch ) {
        throw math::runtime_error( "consumption_count() requires a character" );
    }
    const itype_id target_id( params[0].str( d ) );
    const itype_id canonical = resolve_eats_like( target_id );
    diag_value hours_val = kwargs.kwarg_or( "hours" );
    const time_duration window = hours_val.is_empty()
                                 ? 48_hours
                                 : time_duration::from_hours( hours_val.dbl( d ) );
    const time_point now = calendar::now( d.world() );
    int count = 0;
    for( const consumption_event &event : ch->metabolism().consumption_history ) {
        if( event.time > now - window &&
            resolve_eats_like( event.type_id ) == canonical ) {
            ++count;
        }
    }
    return count;
}

double consumption_count_total_eval( const_dialogue const & d, char scope,
                                     std::vector<diag_value> const & /* params */,
                                     diag_kwargs const & kwargs )
{
    const Character *ch = d.const_actor( is_beta( scope ) )->get_const_character();
    if( !ch ) {
        throw math::runtime_error( "consumption_count_total() requires a character" );
    }
    diag_value hours_val = kwargs.kwarg_or( "hours" );
    const time_duration window = hours_val.is_empty()
                                 ? 48_hours
                                 : time_duration::from_hours( hours_val.dbl( d ) );
    const time_point now = calendar::now( d.world() );
    int count = 0;
    for( const consumption_event &event : ch->metabolism().consumption_history ) {
        if( event.time > now - window ) {
            ++count;
        }
    }
    return count;
}

double light_level_eval( const_dialogue const & d, char /* scope */,
                         std::vector<diag_value> const & params, diag_kwargs const &/* kwargs */ )
{
    const ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    tripoint_abs_ms loc_val = params[0].tripoint( d );

    return static_cast<double>( here.light_at( here.get_bub( loc_val ) ) );
}

double distance_eval( const_dialogue const & d, char /* scope */,
                      std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    const auto get_pos = [&d]( diag_value const & dv ) {
        if( dv.is_str() ) {
            std::string const &str = dv.str( d );
            if( str == "u" ) {
                return d.const_actor( false )->pos_abs();
            } else if( str == "npc" ) {
                return d.const_actor( true )->pos_abs();
            }
            throw math::runtime_error( R"(Invalid distance actor "%s")", str );
        }
        return dv.tripoint( d );
    };
    return rl_dist( get_pos( params[0] ), get_pos( params[1] ) );
}

double artifact_resonance_eval( const_dialogue const & d, char scope,
                                std::vector<diag_value> const & /* params */,
                                diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_artifact_resonance();
}

double enchant_val_eval( const_dialogue const & d, char scope,
                         std::vector<diag_value> const & params,
                         diag_kwargs const & /* kwargs */ )
{
    // params[0]: the string key. params[1] (optional): base value the enchantment
    // add/multiply is applied to (defaults to 0). num_params is -1 (variadic) so the
    // parser does not enforce arity for us; validate it here.
    if( params.empty() || params.size() > 2 ) {
        throw math::runtime_error(
            R"("enchant_val" takes a key and an optional base value: enchant_val('key'[, base]))" );
    }
    double const base = params.size() > 1 ? params[1].dbl( d ) : 0.0;
    return d.const_actor( is_beta( scope ) )->get_enchant_custom_value( params[0].str( d ), base );
}

double damage_level_eval( const_dialogue const & d, char scope,
                          std::vector<diag_value> const & /* params */,
                          diag_kwargs const & /* kwargs */ )
{
    item_location const *it = d.const_actor( is_beta( scope ) )->get_const_item();
    if( !it ) {
        throw math::runtime_error( "subject of damage_level() must be an item" );
    }
    return ( *it )->damage_level();
}

double effect_intensity_eval( const_dialogue const & d, char scope,
                              std::vector<diag_value> const & params, diag_kwargs const & kwargs )
{
    std::string const bp_str = kwargs.kwarg_or( "bodypart" ).str( d );
    bodypart_id const bp = bp_str.empty() ? bodypart_str_id::NULL_ID() : bodypart_id( bp_str );
    effect target =
        d.const_actor( is_beta( scope ) )->get_effect( efftype_id( params[0].str( d ) ), bp );
    return target.is_null() ? -1 : target.get_intensity();
}

double limb_score_eval( const_dialogue const & d, char scope,
                        std::vector<diag_value> const & params, diag_kwargs const & kwargs )
{
    const limb_score_id ls( params[0].str( d ) );
    const std::string bp_type_str = kwargs.kwarg_or( "type" ).str( d );
    const bp_type bp_t = bp_type_str.empty() ? bp_type::num_types :
                         io::string_to_enum<bp_type>( bp_type_str );

    return d.const_actor( is_beta( scope ) )->get_limb_score( ls, bp_t );
}

double encumbrance_eval( const_dialogue const & d, char scope,
                         std::vector<diag_value> const & params,
                         diag_kwargs const & /* kwargs */ )
{
    bodypart_id bp( params[0].str( d ) );
    return d.const_actor( is_beta( scope ) )->encumbrance_at( bp );
}

double faction_like_eval( const_dialogue const & d, char /* scope */,
                          std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    const ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    return fac->likes_u;
}

void faction_like_ass( double val, dialogue & d, char /* scope */,
                       std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    fac->likes_u = val;
}

double faction_respect_eval( const_dialogue const & d, char /* scope */,
                             std::vector<diag_value> const & params,
                             diag_kwargs const & /* kwargs */ )
{
    const ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    return fac->respects_u;
}

void faction_respect_ass( double val, dialogue & d, char /* scope */,
                          std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    fac->respects_u = val;
}

double faction_trust_eval( const_dialogue const & d, char /* scope */,
                           std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    const ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    return fac->trusts_u;
}

void faction_trust_ass( double val, dialogue & d, char /* scope */,
                        std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    fac->trusts_u = val;
}

double faction_food_supply_eval( const_dialogue const & d, char /* scope */,
                                 std::vector<diag_value> const & params, diag_kwargs const & kwargs )
{
    diag_value vit_val = kwargs.kwarg_or( "vitamin" );
    const ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    if( !vit_val.is_empty() ) {
        return static_cast<double>(
                   fac->food_supply().get_vitamin( vitamin_id( vit_val.str( d ) ) ) );
    }
    return static_cast<double>( fac->food_supply().calories );
}

double faction_wealth_eval( const_dialogue const & d, char /* scope */,
                            std::vector<diag_value> const & params,
                            diag_kwargs const & /* kwargs */ )
{
    const ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    return fac->wealth;
}

void faction_wealth_ass( double val, dialogue & d, char /* scope */,
                         std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    fac->wealth = val;
}

double faction_power_eval( const_dialogue const & d, char /* scope */,
                           std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    const ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    return fac->power;
}

void faction_power_ass( double val, dialogue & d, char /* scope */,
                        std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    fac->power = val;
}

double faction_size_eval( const_dialogue const & d, char /* scope */,
                          std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    const ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    return fac->size;
}

void faction_size_ass( double val, dialogue & d, char /* scope */,
                       std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->factions() != nullptr );
    faction *fac = wr->factions()->get( faction_id( params[0].str( d ) ) );
    fac->size = val;
}
} // namespace diag_func_detail

namespace
{
using namespace diag_func_detail;

// { "name", { "scopes", num_args, eval function, assign function, { allowed kwargs, ... } } }
// kwargs are not included in num_args
std::map<std::string_view, dialogue_func> const dialogue_funcs{
    { "_test_diag_", { "g", -1, test_diag, {}, { "1", "2", "3", "blorg" } } },
    { "_test_str_len_", { "g", -1, test_str_len, {}, { "1", "2", "3" } } },
    { "addiction_intensity", { "un", 1, addiction_intensity_eval } },
    { "addiction_turns", { "un", 1, addiction_turns_eval, addiction_turns_ass } },
    { "armor", { "un", 2, armor_eval } },
    { "artifact_resonance", { "un", 0, artifact_resonance_eval } },
    { "attack_speed", { "un", 0, attack_speed_eval } },
    { "speed", { "un", 0, move_speed_eval } },
    { "characters_nearby", { "ung", 0, characters_nearby_eval, {}, { "radius", "attitude", "location" } } },
    { "charge_count", { "un", 1, charge_count_eval } },
    { "consumption_count", { "un", 1, consumption_count_eval, {}, { "hours" } } },
    { "consumption_count_total", { "un", 0, consumption_count_total_eval, {}, { "hours" } } },
    { "coverage", { "un", 1, coverage_eval } },
    { "daily_health", { "un", 0, daily_health_eval, daily_health_ass, { "cap" } } },
    { "damage_level", { "un", 0, damage_level_eval } },
    { "degradation", { "un", 0, degradation_eval, degradation_ass } },
    { "distance", { "g", 2, distance_eval } },
    { "light_level", { "g", 1, light_level_eval } },
    { "effect_intensity", { "un", 1, effect_intensity_eval, {}, { "bodypart" } } },
    { "effect_duration", { "un", 1, effect_duration_eval, {}, { "bodypart", "unit" } } },
    { "limb_score", { "un", 1, limb_score_eval, {}, { "type" } } },
    { "health", { "un", 0, health_eval, health_ass } },
    { "sensitive", { "un", 0, sensitive_eval, sensitive_ass } },
    { "sensitive_mod", { "un", 0, sensitive_mod_eval, sensitive_mod_ass } },
    { "enchant_val", { "un", -1, enchant_val_eval } },
    { "encumbrance", { "un", 1, encumbrance_eval } },
    { "energy", { "g", 1, energy_eval } },
    { "event_statistic", { "g", 1, event_statistic_eval } },
    { "faction_like", { "g", 1, faction_like_eval, faction_like_ass } },
    { "faction_respect", { "g", 1, faction_respect_eval, faction_respect_ass } },
    { "faction_trust", { "g", 1, faction_trust_eval, faction_trust_ass } },
    { "faction_food_supply", { "g", 1, faction_food_supply_eval, {}, { "vitamin" } } },
    { "faction_wealth", { "g", 1, faction_wealth_eval, faction_wealth_ass } },
    { "faction_power", { "g", 1, faction_power_eval, faction_power_ass } },
    { "faction_size", { "g", 1, faction_size_eval, faction_size_ass } },
    { "field_strength", { "ung", 1, field_strength_eval, {}, { "location" } } },
    { "gender", { "un", 0, gender_eval, gender_ass } },
    { "gun_damage", { "un", 1, gun_damage_eval } },
    { "game_option", { "g", 1, option_eval } },
    { "has_flag", { "un", 1, has_flag_eval } },
    { "has_trait", { "un", 1, has_trait_eval } },
    { "sum_traits_of_category", { "un", 1, sum_traits_of_category_eval, {}, { "type" } } },
    { "sum_traits_of_category_char_has", { "un", 1, sum_traits_of_category_char_has_eval, {}, { "type" } } },
    { "has_proficiency", { "un", 1, knows_proficiency_eval } },
    { "has_wielded_with_flag", { "un", 1, has_wielded_with_flag_eval } },
    { "has_var", { "g", 1, has_var_eval } },
    { "hunger", { "un", 0, hunger_eval, hunger_ass } },
    { "hp", { "un", 1, hp_eval, hp_ass } },
    { "hp_max", { "un", 1, hp_max_eval } },
    { "item_count", { "un", 1, item_count_eval } },
    { "food_fun", { "g", 1, food_fun_eval } },
    { "item_rad", { "un", 1, item_rad_eval, {}, { "aggregate" } } },
    { "item_burnt", { "un", 0, item_burnt_eval, item_burnt_ass, { "format" } } },
    { "melee_damage", { "un", 1, melee_damage_eval } },
    { "mod_load_order", { "g", 1, mod_order_eval } },
    { "monsters_nearby", { "ung", -1, monsters_nearby_eval, {}, { "radius", "attitude", "location" } } },
    { "mon_species_nearby", { "ung", -1, monster_species_nearby_eval, {}, { "radius", "attitude", "location" } } },
    { "mon_groups_nearby", { "ung", -1, monster_groups_nearby_eval, {}, { "radius", "attitude", "location" } } },
    { "morale", { "un", 0, morale_eval, morale_ass, { "raw" } } },
    { "moon_phase", { "g", 0, moon_phase_eval } },
    { "num_input", { "g", 2, num_input_eval } },
    { "oxygen", { "un", 0, oxygen_eval, oxygen_ass } },
    { "oxygen_max", { "un", 0, oxygen_max_eval } },
    { "pain", { "un", 0, pain_eval, pain_ass, { "type" } } },
    { "price", { "un", 0, price_eval } },
    { "price_postapoc", { "un", 0, price_postapoc_eval } },
    { "vehicle_prototype_price", { "g", 1, vehicle_prototype_price_eval } },
    { "vehicle_prototype_price_postapoc", { "g", 1, vehicle_prototype_price_postapoc_eval } },
    { "vehicle_tank_fuel_price_postapoc", { "un", 0, vehicle_tank_fuel_price_postapoc_eval } },
    { "school_level", { "un", 1, school_level_eval } },
    { "school_level_adjustment", { "un", 1, school_level_adjustment_eval, school_level_adjustment_ass } },
    { "spellcasting_adjustment", { "u", 1, {}, spellcasting_adjustment_ass, { "mod", "school", "spell", "flag_whitelist", "flag_blacklist" } } },
    { "get_calories_daily", { "g", 0, get_daily_calories, {}, { "type", "day" } } },
    { "quality", { "un", 1, quality_eval, {}, { "strict" } } },
    { "skill", { "un", 1, skill_eval, skill_ass } },
    { "skill_exp", { "un", 1, skill_exp_eval, skill_exp_ass, { "format" } } },
    { "spell_count", { "un", 0, spell_count_eval, {}, { "school" } } },
    { "spell_difficulty", { "un", 1, spell_difficulty_eval, {}, { "baseline" } } },
    { "spell_exp", { "un", 1, spell_exp_eval, spell_exp_ass } },
    { "spell_exp_for_level", { "g", 2, spell_exp_for_level_eval } },
    { "spell_level", { "un", 1, spell_level_eval, spell_level_ass } },
    { "spell_level_adjustment", { "un", 1, spell_level_adjustment_eval, spell_level_adjustment_ass } },
    { "spell_level_sum", { "un", 0, spell_sum_eval, {}, { "school", "level" } } },
    { "time", { "g", 1, time_eval, time_ass, { "unit" } } },
    { "time_since", { "g", 1, time_since_eval, {}, { "unit" } } },
    { "time_until", { "g", 1, time_until_eval, {}, { "unit" } } },
    { "time_until_eoc", { "g", 1, time_until_eoc_eval, {}, { "unit" } } },
    { "proficiency", { "un", 1, proficiency_eval, proficiency_ass, { "format", "direct" } } },
    { "item_rot", { "un", 0, item_rot_eval, item_rot_ass, { "format", "unit" } } },
    { "val", { "un", 1, u_val, u_val_ass } },
    { "npc_anger", { "un", 0, npc_anger_eval, npc_anger_ass } },
    { "npc_fear", { "un", 0, npc_fear_eval, npc_fear_ass } },
    { "npc_value", { "un", 0, npc_value_eval, npc_value_ass } },
    { "npc_trust", { "un", 0, npc_trust_eval, npc_trust_ass } },
    { "ugliness", { "un", 0, ugliness_eval } },
    { "value_or", { "g", 2, value_or_eval } },
    { "vision_range", { "un", 0, vision_range_eval } },
    { "vitamin", { "un", 1, vitamin_eval, vitamin_ass } },
    { "calories", { "un", 0, calories_eval, calories_ass, { "format", "dont_affect_weariness" } } },
    { "gut_calories", { "un", 0, gut_calories_eval, gut_calories_ass } },
    { "gut_vitamin", { "un", 1, gut_vitamin_eval, gut_vitamin_ass } },
    { "weight", { "un", 0, weight_eval } },
    { "volume", { "un", 0, volume_eval } },
    { "warmth", { "un", 1, warmth_eval } },
    { "weather", { "g", 1, weather_eval, weather_ass } },
    { "climate_control_str_heat", { "un", 0, climate_control_str_heat_eval } },
    { "climate_control_str_chill", { "un", 0, climate_control_str_chill_eval } },
};

} // namespace

std::map<std::string_view, dialogue_func> const &get_all_diag_funcs()
{
    return dialogue_funcs;
}
