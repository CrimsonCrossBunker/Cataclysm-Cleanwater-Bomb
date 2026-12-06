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

static const json_character_flag json_flag_MUTATION_THRESHOLD( "MUTATION_THRESHOLD" );

namespace diag_func_detail
{
double field_strength_eval( const_dialogue const & d, char scope,
                            std::vector<diag_value> const & params, diag_kwargs const & kwargs )
{
    std::optional<var_info> loc_var;
    diag_value loc_val = kwargs.kwarg_or( "location" );

    tripoint_abs_ms loc;

    if( !loc_val.is_empty() ) {
        loc = loc_val.tripoint( d );
    } else if( scope == 'g' ) {
        throw math::syntax_error(
            R"("field_strength" needs either an actor scope (u/n) or a 'location' kwarg)" );
    } else {
        loc = d.const_actor( is_beta( scope ) )->pos_abs();
    }

    const ccb::sim::WorldRuntime *const wr = d.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();

    field_type_id ft = field_type_id( params[0].str( d ) );
    field_entry *fp = here.field_at( here.get_bub( loc ) ).find_field( ft );
    return fp ? fp->get_field_intensity() : 0;
}

double gun_damage_eval( const_dialogue const & d, char scope,
                        std::vector<diag_value> const & params,
                        diag_kwargs const & /* kwargs */ )
{

    item_location const *it = d.const_actor( is_beta( scope ) )->get_const_item();
    if( it == nullptr ) {
        throw math::runtime_error( "subject of gun_damage() must be an item" );
    }
    std::string const &dt_str = params[0].str( d );
    if( dt_str == "ALL" ) {
        return ccb::domains::items::gun_damage( *(( *it )),  true ).total_damage();
    }
    return ccb::domains::items::gun_damage( *(( *it )),  true ).type_damage( damage_type_id( dt_str ) );
}

double has_trait_eval( const_dialogue const & d, char scope, std::vector<diag_value> const & params,
                       diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->has_trait( trait_id( params[0].str( d ) ) );
}

double sum_traits_of_category_eval( const_dialogue const & d, char scope,
                                    std::vector<diag_value> const & params,
                                    diag_kwargs const & kwargs )
{

    diag_value type = kwargs.kwarg_or( "type", "ALL" );

    mutation_category_id cat = mutation_category_id( params[0].str( d ) );
    std::string const &thing = type.str( d );
    mut_count_type count_type;

    if( thing == "POSITIVE" ) {
        count_type = mut_count_type::POSITIVE;
    } else if( thing == "NEGATIVE" ) {
        count_type = mut_count_type::NEGATIVE;
    } else if( thing == "ALL" ) {
        count_type = mut_count_type::ALL;
    } else {
        throw math::runtime_error( "Incorrect type '%s' in sum_traits_of_category", type.str( d ) );
    }

    return d.const_actor( is_beta( scope ) )->get_total_in_category( cat, count_type );
}

double sum_traits_of_category_char_has_eval( const_dialogue const & d, char scope,
        std::vector<diag_value> const & params,
        diag_kwargs const & kwargs )
{

    diag_value type = kwargs.kwarg_or( "type", "ALL" );

    mutation_category_id cat = mutation_category_id( params[0].str( d ) );
    std::string const &thing = type.str( d );
    mut_count_type count_type;

    if( thing == "POSITIVE" ) {
        count_type = mut_count_type::POSITIVE;
    } else if( thing == "NEGATIVE" ) {
        count_type = mut_count_type::NEGATIVE;
    } else if( thing == "ALL" ) {
        count_type = mut_count_type::ALL;
    } else {
        throw math::runtime_error( "Incorrect type '%s' in sum_traits_of_category", type.str( d ) );
    }

    return d.const_actor( is_beta( scope ) )->get_total_in_category_char_has( cat, count_type );
}

double has_flag_eval( const_dialogue const & d, char scope, std::vector<diag_value> const & params,
                      diag_kwargs const & /* kwargs */ )
{
    const_talker const *actor = d.const_actor( is_beta( scope ) );
    json_character_flag jcf( params[0].str( d ) );
    if( jcf == json_flag_MUTATION_THRESHOLD ) {
        return actor->crossed_threshold();
    }
    return actor->has_flag( jcf );
}

double has_var_eval( const_dialogue const &/* d */, char /* scope */,
                     std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    return static_cast<double>( !params[0].is_empty() );
}

double knows_proficiency_eval( const_dialogue const & d, char scope,
                               std::vector<diag_value> const & params,
                               diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )
           ->knows_proficiency( proficiency_id( params[0].str( d ) ) );
}

double has_wielded_with_flag_eval( const_dialogue const & d, char scope,
                                   std::vector<diag_value> const & params,
                                   diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )
           ->wielded_with_flag( flag_id( params[0].str( d ) ) );
}

double morale_eval( const_dialogue const & d, char scope,
                    std::vector<diag_value> const & /* params */, diag_kwargs const & kwargs )
{
    // CCB keeps unmodified morale; both views use the same level.  Consume
    // the upstream keyword while retaining existing talker and Lua contracts.
    static_cast<void>( kwargs.kwarg_or( "raw" ).dbl( d ) );
    return d.const_actor( is_beta( scope ) )->morale_cur();
}

void morale_ass( double val, dialogue & d, char scope,
                 std::vector<diag_value> const & /* params */, diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_morale( val );
}

double hp_eval( const_dialogue const & d, char scope, std::vector<diag_value> const & params,
                diag_kwargs const & /* kwargs */ )
{
    std::string const &bp_str = params[0].str( d );
    bool const major = bp_str == "ALL_MAJOR";
    bool const minor = bp_str == "ALL_MINOR";
    if( major || minor ) {
        get_body_part_flags const parts =
            major ? get_body_part_flags::only_main : get_body_part_flags::only_minor;
        int ret{};
        for( bodypart_id const &part :
             d.const_actor( is_beta( scope ) )->get_all_body_parts( parts ) ) {
            ret += d.const_actor( is_beta( scope ) )->get_cur_hp( part );
        }
        return ret;
    }
    bodypart_id const bp = bp_str == "ALL" ? bodypart_str_id::NULL_ID() : bodypart_id( bp_str );
    return d.const_actor( is_beta( scope ) )->get_cur_hp( bp );
}

void hp_ass( double val, dialogue & d, char scope, std::vector<diag_value> const & params,
             diag_kwargs const & /* kwargs */ )
{
    std::string const &bp_str = params[0].str( d );
    bool const major = bp_str == "ALL_MAJOR";
    bool const minor = bp_str == "ALL_MINOR";
    if( bp_str == "ALL" ) {
        d.actor( is_beta( scope ) )->set_all_parts_hp_cur( val );
    } else if( major || minor ) {
        get_body_part_flags const parts =
            major ? get_body_part_flags::only_main : get_body_part_flags::only_minor;
        for( bodypart_id const &part : d.actor( is_beta( scope ) )->get_all_body_parts( parts ) ) {
            d.actor( is_beta( scope ) )->set_part_hp_cur( part, val );
        }
    } else {
        d.actor( is_beta( scope ) )->set_part_hp_cur( bodypart_id( bp_str ), val );
    }
}

double degradation_eval( const_dialogue const & d, char scope,
                         std::vector<diag_value> const & /* params */, diag_kwargs const & )
{
    return d.const_actor( is_beta( scope ) )->get_degradation();
}
void degradation_ass( double val, dialogue & d, char scope,
                      std::vector<diag_value> const & /* params */,
                      diag_kwargs const & /* kwargs */ )
{
    d.actor( is_beta( scope ) )->set_degradation( val );
}

void spellcasting_adjustment_ass( double val, dialogue & d, char scope,
                                  std::vector<diag_value> const & params, diag_kwargs const & kwargs )
{
    enum spell_scope { scope_all, scope_mod, scope_school, scope_spell };
    diag_value filter;
    spell_scope spellsearch_scope;
    if( filter = kwargs.kwarg_or( "mod" ); !filter.is_empty() ) {
        spellsearch_scope = scope_mod;
    } else if( filter = kwargs.kwarg_or( "school" ); !filter.is_empty() ) {
        spellsearch_scope = scope_school;
    } else if( filter = kwargs.kwarg_or( "spell" ); !filter.is_empty() ) {
        spellsearch_scope = scope_spell;
    } else {
        spellsearch_scope = scope_all;
    }

    diag_value whitelist = kwargs.kwarg_or( "flag_whitelist" );
    diag_value blacklist = kwargs.kwarg_or( "flag_blacklist" );

    diag_value const &spellcasting_property = params[0];
    std::string const &filter_str = filter.str( d );
    switch( spellsearch_scope ) {
        case scope_spell:
            d.actor( is_beta( scope ) )
             ->get_character()
             ->progression().magic->get_spell( spell_id( filter_str ) )
             .set_temp_adjustment( spellcasting_property.str( d ), val );
            break;
        case scope_school: {
            const trait_id school_id( filter_str );
            for( spell *spellIt :
                 d.actor( is_beta( scope ) )->get_character()->progression().magic->get_spells() ) {
                if( spellIt->spell_class() == school_id &&
                    ( whitelist.str( d ).empty() || spellIt->has_flag( whitelist.str( d ) ) ) &&
                    ( blacklist.str( d ).empty() || !spellIt->has_flag( blacklist.str( d ) ) ) ) {
                    spellIt->set_temp_adjustment( spellcasting_property.str( d ), val );
                }
            }
            break;
        }
        case scope_mod: {
            const mod_id target_mod_id( filter_str );
            for( spell *spellIt :
                 d.actor( is_beta( scope ) )->get_character()->progression().magic->get_spells() ) {
                if( get_mod_base_id_from_src( spellIt->get_src() ) == target_mod_id &&
                    ( whitelist.str( d ).empty() || spellIt->has_flag( whitelist.str( d ) ) ) &&
                    ( blacklist.str( d ).empty() || !spellIt->has_flag( blacklist.str( d ) ) ) ) {
                    spellIt->set_temp_adjustment( spellcasting_property.str( d ), val );
                }
            }
            break;
        }
        case scope_all:
            for( spell *spellIt :
                 d.actor( is_beta( scope ) )->get_character()->progression().magic->get_spells() ) {
                if( ( whitelist.str( d ).empty() || spellIt->has_flag( whitelist.str( d ) ) ) &&
                    ( blacklist.str( d ).empty() || !spellIt->has_flag( blacklist.str( d ) ) ) ) {
                    spellIt->set_temp_adjustment( spellcasting_property.str( d ), val );
                }
            }
            break;
    }
}

double hp_max_eval( const_dialogue const & d, char scope, std::vector<diag_value> const & params,
                    diag_kwargs const & /* kwargs */ )
{
    bodypart_id bp( params[0].str( d ) );
    return d.const_actor( is_beta( scope ) )->get_hp_max( bp );
}

double item_count_eval( const_dialogue const & d, char scope,
                        std::vector<diag_value> const & params,
                        diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_amount( itype_id( params[0].str( d ) ) );
}

double food_fun_eval( const_dialogue const & d, char /* scope */,
                      std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    const itype_id id( params[0].str( d ) );
    if( !id->comestible ) {
        return 0;
    }
    return id->comestible->get_fun();
}

double item_rad_eval( const_dialogue const & d, char scope, std::vector<diag_value> const & params,
                      diag_kwargs const & kwargs )
{
    diag_value agg_val = kwargs.kwarg_or( "aggregate", "min" );

    std::optional<aggregate_type> const agg =
        io::string_to_enum_optional<aggregate_type>( agg_val.str( d ) );
    return d.const_actor( is_beta( scope ) )
           ->item_rads( flag_id( params[0].str( d ) ), agg.value_or( aggregate_type::MIN ) );
}

double item_burnt_eval( const_dialogue const & d, char scope,
                        std::vector<diag_value> const &/*params*/,
                        diag_kwargs const & kwargs )
{
    item_location const *it = d.const_actor( is_beta( scope ) )->get_const_item();
    if( it == nullptr ) {
        throw math::runtime_error( "subject of item_burnt() must be an item" );
    }
    diag_value format_value = kwargs.kwarg_or( "format", "raw" );
    std::string const &format = format_value.str( d );
    if( format != "raw" && format != "percent" ) {
        throw math::runtime_error( R"(Unknown format type "%s" for item_burnt)", format );
    }
    const item &obj = **it;
    if( ccb::domains::items::base_volume( obj ) <= 0_ml ) {
        return -1;
    }
    if( format == "raw" ) {
        return static_cast<double>( obj.burnt );
    }
    // format is guaranteed to be "raw" or "percent" (validated above)
    const int vol_units = ccb::domains::items::base_volume( obj ) / 250_ml;
    const int threshold = std::max( vol_units * 3, 1 );
    return static_cast<double>( obj.burnt ) * 100.0 / static_cast<double>( threshold );
}

void item_burnt_ass( double val, dialogue & d, char scope,
                     std::vector<diag_value> const &/*params*/,
                     diag_kwargs const & kwargs )
{
    item_location *it = d.actor( is_beta( scope ) )->get_item();
    if( it == nullptr ) {
        throw math::runtime_error( "subject of item_burnt() assignment must be an item" );
    }
    diag_value format_value = kwargs.kwarg_or( "format", "raw" );
    std::string const &format = format_value.str( d );
    if( format != "raw" && format != "percent" ) {
        throw math::runtime_error( R"(Unknown format type "%s" for item_burnt)", format );
    }
    item &obj = **it;
    if( ccb::domains::items::base_volume( obj ) <= 0_ml ) {
        throw math::runtime_error( "Zero volume items cannot use item_burnt() assignment" );
    } else {
        if( format == "raw" ) {
            obj.burnt = static_cast<int>( val );
        } else if( format == "percent" ) {
            const int vol_units = ccb::domains::items::base_volume( obj ) / 250_ml;
            const int threshold = std::max( vol_units * 3, 1 );
            obj.burnt = static_cast<int>( std::round( val * threshold / 100.0 ) );
        }
    }
}

double num_input_eval( const_dialogue const & d, char /*scope*/,
                       std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    double dv = params[1].dbl( d );
    const std::optional<int> chosen = ccb::sim::prompts::prompt_gameplay_int_labeled(
                                          "math_parser_diag::num_input", 55, static_cast<int>( dv ),
                                          _( "Input a value:" ), params[0].str( d ) );
    if( !chosen ) {
        return dv;
    }
    return static_cast<double>( *chosen );
}

double attack_speed_eval( const_dialogue const & d, char scope,
                          std::vector<diag_value> const & /* params */,
                          diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->attack_speed();
}

double move_speed_eval( const_dialogue const & d, char scope,
                        std::vector<diag_value> const & /* params */,
                        diag_kwargs const & /* kwargs */ )
{
    return d.const_actor( is_beta( scope ) )->get_speed();
}

double melee_damage_eval( const_dialogue const & d, char scope,
                          std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{

    item_location const *it = d.const_actor( is_beta( scope ) )->get_const_item();
    if( it == nullptr ) {
        throw math::runtime_error( "subject of melee_damage() must be an item" );
    }
    std::string const &dt_str = params[0].str( d );
    if( dt_str == "ALL" ) {
        std::vector<damage_type> const &dts = damage_type::get_all();
        return std::accumulate( dts.cbegin(), dts.cend(), 0, [&it]( int a, damage_type const & dt ) {
            return a + ccb::domains::items::damage_melee( *(( *it )),  dt.id );
        } );
    }
    return ccb::domains::items::damage_melee( *(( *it )),  damage_type_id( dt_str ) );
}

double mod_order_eval( const_dialogue const & d, char /* scope */,
                       std::vector<diag_value> const & params, diag_kwargs const & /* kwargs */ )
{
    int count = 0;
    mod_id our_mod_id( params[0].str( d ) );
    const ccb::sim::WorldRuntime *const wr = d.world();
    WORLD *cur = wr != nullptr ? wr->current_world() : nullptr;
    if( cur == nullptr ) {
        return -1;
    }
    for( const mod_id &mod : cur->active_mod_order ) {
        if( our_mod_id == mod ) {
            return count;
        }
        count++;
    }
    return -1;
}

namespace {
enum class character_filter : int {
    allies = 0,
    not_allies,
    hostile,
    any,
};

bool _friend_match_filter_character( Character const & beta, Character const & guy,
                                     character_filter filter )
{
    switch( filter ) {
        case character_filter::allies:
            return guy.is_ally( beta );
        case character_filter::not_allies:
            return !guy.is_ally( beta );
        case character_filter::hostile: {
            if( guy.attitude_to( beta ) == Creature::Attitude::HOSTILE ) {
                return true;
            }
            const ccb::sim::WorldRuntime *const wr = beta.world();
            if( ( ( wr != nullptr && wr->controls() != nullptr ) ?
                  wr->controls()->controlled( beta ) :
                  ( wr != nullptr && wr->primary_avatar() != nullptr && &beta == &wr->u() ) ) ) {
                return guy.is_guaranteed_hostile_npc();
            }
            return false;
        }
        case character_filter::any:
            return true;
    }
    return false;
}

bool _filter_character( Character const * beta, Character const & guy, int radius,
                        tripoint_abs_ms const & loc, character_filter filter,
                        bool allow_hallucinations )
{
    if( ( !guy.is_hallucination() || allow_hallucinations ) &&
        ( beta == nullptr || beta->getID() != guy.getID() ) ) {
        return beta == nullptr ||
               ( _friend_match_filter_character( *beta, guy, filter ) &&
                 radius >= rl_dist( guy.pos_abs(), loc ) );
    }
    return false;
}

// TODO: some form of notation or sentinel value for referencing
// the reality bubble size (since it might change from 60, and
// hardcoding that is unfortunate)
double _characters_nearby_eval( const_dialogue const & d, char scope,
                                std::vector<diag_value> const & /* params */,
                                diag_kwargs const & kwargs )
{
    diag_value radius_val = kwargs.kwarg_or( "radius", 1000 );
    diag_value filter_val = kwargs.kwarg_or( "attitude", "any" );
    diag_value allow_hallucinations_val = kwargs.kwarg_or( "allow_hallucinations" );
    diag_value loc_val = kwargs.kwarg_or( "location" );
    bool const beta = is_beta( scope );
    tripoint_abs_ms loc;

    if( !loc_val.is_empty() ) {
        loc = loc_val.tripoint( d );
    } else if( scope == 'g' ) {
        throw math::syntax_error(
            R"("characters_nearby" needs either an actor scope (u/n) or a 'location' kwarg)" );
    } else {
        loc = d.const_actor( beta )->pos_abs();
    }

    int const radius = static_cast<int>( radius_val.dbl( d ) );
    std::string const &filter_str = filter_val.str( d );
    character_filter filter = character_filter::any;
    if( filter_str == "allies" ) {
        filter = character_filter::allies;
    } else if( filter_str == "not_allies" ) {
        filter = character_filter::not_allies;
    } else if( filter_str == "hostile" ) {
        filter = character_filter::hostile;
    } else if( filter_str != "any" ) {
        throw math::runtime_error( R"(Unknown attitude filter "%s" for characters_nearby())",
                                   filter_str );
    }
    bool allow_hallucinations = false;
    int const hallucinations_int = static_cast<int>( allow_hallucinations_val.dbl( d ) );
    if( hallucinations_int != 0 ) {
        allow_hallucinations = true;
    }

    const ccb::sim::WorldRuntime *const wr = d.world();
    std::vector<Character *> const targets =
        ( wr != nullptr && wr->creatures() != nullptr ) ?
        wr->creatures()->get_characters_if(
    [beta, &d, radius, &loc, filter, allow_hallucinations]( const Character & guy ) {
        const_talker const *const tk = d.const_actor( beta );
        return _filter_character( tk->get_const_character(), guy, radius, loc, filter,
                                  allow_hallucinations );
    } ) : std::vector<Character *> {};
    return static_cast<double>( targets.size() );
}

} // namespace

double characters_nearby_eval( const_dialogue const & d, char scope,
                               std::vector<diag_value> const & params, diag_kwargs const & kwargs )
{
    return _characters_nearby_eval( d, scope, params, kwargs );
}

namespace
{
template <class ID>
using f_monster_match = bool ( * )( monster const & mon, ID const & id );

bool mon_check_id( monster const & mon, mtype_id const & id )
{
    return id == mon.type->id;
}

bool mon_check_species( monster const & mon, species_id const & id )
{
    return mon.in_species( id );
}

bool mon_check_group( monster const & mon, mongroup_id const & id )
{
    return MonsterGroupManager::IsMonsterInGroup( id, mon.type->id );
}

enum class mon_filter : int {
    enemies = 0,
    friends,
    both,
};

bool _matches_attitude_filter( monster const & mon, mon_filter filter )
{
    switch( filter ) {
        case mon_filter::enemies:
            return mon.friendly == 0;
        case mon_filter::friends:
            return mon.friendly != 0;
        case mon_filter::both:
            return true;
    }
    return false;
}

template <class ID>
bool _filter_monster( Creature const & critter, std::vector<ID> const & ids, int radius,
                      tripoint_abs_ms const & loc, f_monster_match<ID> f, mon_filter filter )
{
    if( monster const *mon = critter.as_monster() ) {
        bool const id_filter =
        ids.empty() || std::any_of( ids.begin(), ids.end(), [mon, f]( ID const & id ) {
            return ( *f )( *mon, id );
        } );

        return id_filter && _matches_attitude_filter( *mon, filter ) &&
               radius >= rl_dist( mon->pos_abs(), loc );
    }
    return false;
}

// TODO: some form of notation or sentinel value for referencing
// the reality bubble size (since it might change from 60, and
// hardcoding that is unfortunate)
template <class ID>
double _monsters_nearby_eval( const_dialogue const & d, char scope,
                              std::vector<diag_value> const & params, diag_kwargs const & kwargs,
                              f_monster_match<ID> f )
{
    diag_value radius_val = kwargs.kwarg_or( "radius", 1000 );
    diag_value filter_val = kwargs.kwarg_or( "attitude", "hostile" );
    diag_value loc_val = kwargs.kwarg_or( "location" );
    tripoint_abs_ms loc;

    if( !loc_val.is_empty() ) {
        loc = loc_val.tripoint( d );
    } else if( scope == 'g' ) {
        throw math::syntax_error(
            R"("monsters_nearby" needs either an actor scope (u/n) or a 'location' kwarg)" );
    } else {
        loc = d.const_actor( is_beta( scope ) )->pos_abs();
    }

    int const radius = static_cast<int>( radius_val.dbl( d ) );
    std::vector<ID> mids( params.size() );
    std::transform( params.begin(), params.end(), mids.begin(), [&d]( diag_value const & val ) {
        return ID( val.str( d ) );
    } );

    std::string const &filter_str = filter_val.str( d );
    mon_filter filter = mon_filter::enemies;
    if( filter_str == "both" ) {
        filter = mon_filter::both;
    } else if( filter_str == "friendly" ) {
        filter = mon_filter::friends;
    } else if( filter_str != "hostile" ) {
        throw math::runtime_error( R"(Unknown attitude filter "%s" for monsters_nearby())",
                                   filter_str );
    }

    const ccb::sim::WorldRuntime *const wr = d.world();
    std::vector<Creature *> const targets =
        ( wr != nullptr && wr->creatures() != nullptr ) ?
    wr->creatures()->get_creatures_if( [&mids, &radius, &loc, f, filter]( const Creature & critter ) {
        return _filter_monster( critter, mids, radius, loc, f, filter );
    } ) : std::vector<Creature *> {};
    return static_cast<double>( targets.size() );
}

} // namespace

double monsters_nearby_eval( const_dialogue const &d, char scope,
                             std::vector<diag_value> const &params, diag_kwargs const &kwargs )
{
    return _monsters_nearby_eval( d, scope, params, kwargs, mon_check_id );
}

double monster_species_nearby_eval( const_dialogue const &d, char scope,
                                    std::vector<diag_value> const &params,
                                    diag_kwargs const &kwargs )
{
    return _monsters_nearby_eval( d, scope, params, kwargs, mon_check_species );
}

double monster_groups_nearby_eval( const_dialogue const &d, char scope,
                                   std::vector<diag_value> const &params,
                                   diag_kwargs const &kwargs )
{
    return _monsters_nearby_eval( d, scope, params, kwargs, mon_check_group );
}
} // namespace diag_func_detail
