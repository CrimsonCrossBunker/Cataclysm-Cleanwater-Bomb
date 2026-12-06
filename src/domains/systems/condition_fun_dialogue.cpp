#include "domains/dialogue/condition.h"
#include "domains/systems/systems_internal.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enum_traits.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/items/flag.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/world_ops.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_category.h"
#include "domains/items/item_location.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_parser.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/math_parser_type.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/systems/widget.h"
#include "domains/game/worldfactory.h"
#include "domains/items/item_firearm_ops.h"


static const efftype_id effect_currently_busy( "currently_busy" );

class recipe;
struct mapgen_arguments;

namespace conditional_fun
{

conditional_t::func f_expects_vars( const JsonObject &jo, std::string_view member )
{
    std::vector<str_or_var> to_check;
    if( jo.has_array( member ) ) {
        for( const JsonValue &jv : jo.get_array( member ) ) {
            to_check.push_back( get_str_or_var( jv, member, true ) );
        }
    }

    return [to_check]( const_dialogue const & d ) {
        std::string missing_variables;
        for( const str_or_var &val : to_check ) {
            if( d.get_context().find( val.evaluate( d ) ) == d.get_context().end() ) {
                missing_variables += val.evaluate( d ) + ", ";
            }
        }
        if( !missing_variables.empty() ) {
            debugmsg( string_format( "Missing required variables: %s", missing_variables ) );
            return false;
        }
        return true;
    };
}

conditional_t::func f_npc_role_nearby( const JsonObject &jo, std::string_view member )
{
    str_or_var role = get_str_or_var( jo.get_member( member ), member, true );
    return [role]( const_dialogue const & d ) {
        if( d.world() == nullptr || d.world()->creatures() == nullptr ) {
            return false;
        }
        const std::vector<npc *> available = d.world()->creatures()->get_npcs_if( [&]( const npc & guy ) {
            return d.const_actor( false )->posz() == guy.posz() &&
                   guy.companion_mission_role_id == role.evaluate( d ) &&
                   ( rl_dist( d.const_actor( false )->pos_abs(), guy.pos_abs() ) <= 48 );
        } );
        return !available.empty();
    };
}

conditional_t::func f_npc_is_travelling( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        const Character *traveller = d.const_actor( is_npc )->get_const_character();
        if( !traveller ) {
            return false;
        }
        return !traveller->mind().omt_path.empty();
    };
}

conditional_t::func f_npc_allies( const JsonObject &jo, std::string_view member )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [dov]( const_dialogue const & d ) {
        const size_t count = d.world() != nullptr ? ccb::domains::game::allies( *d.world() ).size() : 0;
        return count >= static_cast<std::vector<npc *>::size_type>( dov.evaluate( d ) );
    };
}

conditional_t::func f_npc_allies_global( const JsonObject &jo, std::string_view member )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [dov]( const_dialogue const & d ) {
        overmapbuffer *omb = d.world() != nullptr ? d.world()->overmaps() : nullptr;
        if( omb == nullptr ) {
            return 0 >= static_cast<std::vector<npc *>::size_type>( dov.evaluate( d ) );
        }
        const auto all_npcs = omb->get_overmap_npcs();
        const size_t count = std::count_if( all_npcs.begin(),
        all_npcs.end(), []( const shared_ptr_fast<npc> &ptr ) {
            return ptr.get()->is_player_ally() && !ptr.get()->hallucination && !ptr.get()->is_dead();
        } );

        return count >= static_cast<size_t>( dov.evaluate( d ) );
    };
}

conditional_t::func f_u_has_cash( const JsonObject &jo, std::string_view member )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [dov]( const_dialogue const & d ) {
        return d.const_actor( false )->cash() >= dov.evaluate( d );
    };
}

conditional_t::func f_u_are_owed( const JsonObject &jo, std::string_view member )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [dov]( const_dialogue const & d ) {
        return d.const_actor( true )->debt() >= dov.evaluate( d );
    };
}

conditional_t::func f_npc_aim_rule( const JsonObject &jo, std::string_view member,
                                    bool is_npc )
{
    str_or_var setting = get_str_or_var( jo.get_member( member ), member, true );
    return [setting, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->has_ai_rule( "aim_rule", setting.evaluate( d ) );
    };
}

conditional_t::func f_npc_engagement_rule( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    str_or_var setting = get_str_or_var( jo.get_member( member ), member, true );
    return [setting, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->has_ai_rule( "engagement_rule", setting.evaluate( d ) );
    };
}

conditional_t::func f_npc_cbm_reserve_rule( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    str_or_var setting = get_str_or_var( jo.get_member( member ), member, true );
    return [setting, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->has_ai_rule( "cbm_reserve_rule", setting.evaluate( d ) );
    };
}

conditional_t::func f_npc_cbm_recharge_rule( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    str_or_var setting = get_str_or_var( jo.get_member( member ), member, true );
    return [setting, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->has_ai_rule( "cbm_recharge_rule", setting.evaluate( d ) );
    };
}

conditional_t::func f_npc_rule( const JsonObject &jo, std::string_view member, bool is_npc )
{
    str_or_var rule = get_str_or_var( jo.get_member( member ), member, true );
    return [rule, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->has_ai_rule( "ally_rule", rule.evaluate( d ) );
    };
}

conditional_t::func f_npc_override( const JsonObject &jo, std::string_view member,
                                    bool is_npc )
{
    str_or_var rule = get_str_or_var( jo.get_member( member ), member, true );
    return [rule, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->has_ai_rule( "ally_override", rule.evaluate( d ) );
    };
}


conditional_t::func f_is_gender( bool is_male, bool is_npc )
{
    return [is_male, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_male() == is_male;
    };
}

conditional_t::func f_is_male( bool is_npc )
{
    return f_is_gender( true, is_npc );
}
conditional_t::func f_is_female( bool is_npc )
{
    return f_is_gender( false, is_npc );
}


conditional_t::func f_no_assigned_mission()
{
    return []( const_dialogue const & d ) {
        return d.missions_assigned.empty();
    };
}

conditional_t::func f_has_assigned_mission()
{
    return []( const_dialogue const & d ) {
        return d.missions_assigned.size() == 1;
    };
}

conditional_t::func f_has_many_assigned_missions()
{
    return []( const_dialogue const & d ) {
        return d.missions_assigned.size() >= 2;
    };
}

conditional_t::func f_no_available_mission( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->available_missions().empty();
    };
}

conditional_t::func f_has_available_mission( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->available_missions().size() == 1;
    };
}

conditional_t::func f_has_many_available_missions( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->available_missions().size() >= 2;
    };
}

conditional_t::func f_mission_complete( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        mission *miss = d.const_actor( is_npc )->selected_mission();
        if( miss == nullptr ) {
            return false;
        }
        Character *const player_character = d.world() != nullptr ? d.world()->primary_character() : nullptr;
        Character *owner = d.has_actor( !is_npc )
                           ? mission_dialogue::resolve_dialogue_character( d, !is_npc )
                           : ( ( player_character != nullptr && !player_character->is_dead_state() )
                               ? player_character : nullptr );
        return owner != nullptr &&
               miss->is_complete( d.const_actor( is_npc )->getID(), *owner );
    };
}

conditional_t::func f_mission_incomplete( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        mission *miss = d.const_actor( is_npc )->selected_mission();
        if( miss == nullptr ) {
            return false;
        }
        Character *const player_character = d.world() != nullptr ? d.world()->primary_character() : nullptr;
        Character *owner = d.has_actor( !is_npc )
                           ? mission_dialogue::resolve_dialogue_character( d, !is_npc )
                           : ( ( player_character != nullptr && !player_character->is_dead_state() )
                               ? player_character : nullptr );
        return owner != nullptr &&
               !miss->is_complete( d.const_actor( is_npc )->getID(), *owner );
    };
}

conditional_t::func f_mission_failed( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        mission *miss = d.const_actor( is_npc )->selected_mission();
        return miss && miss->has_failed();
    };
}

conditional_t::func f_npc_service( const JsonObject &jo, std::string_view member, bool is_npc )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [is_npc, dov]( const_dialogue const & d ) {
        return !d.const_actor( is_npc )->has_effect( effect_currently_busy, bodypart_str_id::NULL_ID() ) &&
               d.const_actor( false )->cash() >= dov.evaluate( d );
    };
}

conditional_t::func f_npc_available( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return !d.const_actor( is_npc )->has_effect( effect_currently_busy, bodypart_str_id::NULL_ID() );
    };
}

conditional_t::func f_npc_following( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_following();
    };
}

conditional_t::func f_npc_friend( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.world() != nullptr && d.world()->primary_character() != nullptr &&
               d.const_actor( is_npc )->is_friendly( *d.world()->primary_character() );
    };
}

conditional_t::func f_npc_hostile( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_enemy();
    };
}

conditional_t::func f_npc_train_skills( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return !d.const_actor( is_npc )->skills_offered_to( *d.const_actor( !is_npc ) ).empty();
    };
}

conditional_t::func f_npc_train_styles( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return !d.const_actor( is_npc )->styles_offered_to( *d.const_actor( !is_npc ) ).empty();
    };
}

conditional_t::func f_npc_train_spells( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return !d.const_actor( is_npc )->spells_offered_to( *d.const_actor( !is_npc ) ).empty();
    };
}

conditional_t::func f_follower_present( const JsonObject &jo, std::string_view member )
{
    const std::string &var_name = jo.get_string( std::string( member ) );
    return [var_name]( const_dialogue const & d ) {
        npc const *d_npc = d.const_actor( true )->get_const_npc();
        ccb::sim::WorldRuntime *const wr = d.world() != nullptr ? d.world() :
                                           ( d_npc != nullptr ? d_npc->world() : nullptr );
        if( d_npc == nullptr || wr == nullptr || wr->creatures() == nullptr ||
            wr->active_map_context() == nullptr ) {
            return false;
        }
        npc *npc_to_check = nullptr;
        for( npc &guy : wr->creatures()->all_npcs() ) {
            if( guy.myclass.str() == var_name ) {
                npc_to_check = &guy;
                break;
            }
        }
        if( npc_to_check == nullptr ) {
            return false;
        }
        const std::set<character_id> followers = ccb::domains::game::get_follower_list( *wr );
        if( !std::any_of( followers.begin(), followers.end(), [&npc_to_check]( const character_id & id ) {
        return id == npc_to_check->getID();
        } ) ||
        !npc_to_check->is_following() ) {
            return false;
        }
        if( rl_dist( npc_to_check->pos_abs(), d_npc->pos_abs() ) >= 5 ) {
            return false;
        }
        const map &here = wr->current_map();
        return here.clear_path( npc_to_check->pos_bub(), d_npc->pos_bub(), 5, 0, 100 );
    };
}

conditional_t::func f_at_safe_space( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        overmapbuffer *omb = d.world() != nullptr ? d.world()->overmaps() : nullptr;
        return omb != nullptr && omb->is_safe( d.const_actor( is_npc )->pos_abs_omt() ) &&
               d.const_actor( is_npc )->is_safe();
    };
}

conditional_t::func f_can_stow_weapon( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        return !actor->unarmed_attack() && actor->can_stash_weapon();
    };
}

conditional_t::func f_can_drop_weapon( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        return !actor->unarmed_attack() && !actor->wielded_with_flag( flag_NO_UNWIELD );
    };
}

conditional_t::func f_has_weapon( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return !d.const_actor( is_npc )->unarmed_attack();
    };
}


conditional_t::func f_mod_is_loaded( const JsonObject &jo, std::string_view member )
{
    str_or_var compared_mod = get_str_or_var( jo.get_member( member ), member, true );
    return [compared_mod]( const_dialogue const & d ) {
        const mod_id comp_mod( compared_mod.evaluate( d ) );
        WORLD *cur = d.world() != nullptr ? d.world()->current_world() : nullptr;
        return cur != nullptr &&
               mod_id_is_in_active_order( comp_mod, cur->active_mod_order );
    };
}

conditional_t::func f_has_faction_trust( const JsonObject &jo, std::string_view member )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [dov]( const_dialogue const & d ) {
        return d.const_actor( true )->get_faction()->trusts_u >= dov.evaluate( d );
    };
}

conditional_t::func f_compare_string( const JsonObject &jo, std::string_view member )
{
    // return true if at least two strings match, OR

    std::vector<str_or_var> values;
    for( JsonValue jv : jo.get_array( member ) ) {
        values.emplace_back( get_str_or_var( jv, member ) );
    }

    return dialogue_data::any_equal( std::move( values ) );
}

conditional_t::func f_compare_string_match_all( const JsonObject &jo, std::string_view member )
{
    // return true if all strings match, AND
    std::vector<str_or_var> values;
    for( JsonValue jv : jo.get_array( member ) ) {
        values.emplace_back( get_str_or_var( jv, member ) );
    }

    return [values]( const_dialogue const & d ) {
        std::string first_value = values[0].evaluate( d );
        for( size_t i = 1; i < values.size(); ++i ) {
            if( values[i].evaluate( d ) != first_value ) {
                return false;
            }
        }
        return true;
    };
}

conditional_t::func f_get_condition( const JsonObject &jo, std::string_view member )
{
    str_or_var conditionalToGet = get_str_or_var( jo.get_member( member ), member, true );
    return [conditionalToGet]( const_dialogue const & d ) {
        return d.evaluate_conditional( conditionalToGet.evaluate( d ), d );
    };
}

conditional_t::func f_test_eoc( const JsonObject &jo, std::string_view member )
{
    str_or_var eocToTest = get_str_or_var( jo.get_member( member ), member, true );
    return [eocToTest]( const_dialogue const & d ) -> bool {
        debugmsg( "C++ EOC runtime retired; ignoring test_eoc '%s'", eocToTest.evaluate( d ) );
        return false;
    };
}

conditional_t::func f_has_ammo()
{
    return []( const_dialogue const & d ) {
        item_location const *it = d.const_actor( true )->get_const_item();
        if( it ) {
            return ccb::domains::items::ammo_sufficient( *(( *it )),  d.const_actor( false )->get_const_character() );
        } else {
            debugmsg( "beta talker must be Item" );
            return false;
        }
    };
}

conditional_t::func f_math( const JsonObject &jo, std::string_view member )
{
    eoc_math math;
    math.from_json( jo, member, math_type_t::compare );
    return [math = std::move( math )]( const_dialogue const & d ) ->bool {
        return math.act( d );
    };
}

conditional_t::func f_u_has_camp()
{
    return []( const_dialogue const & d ) {
        const Character *const pc = d.world() != nullptr ? d.world()->primary_character() : nullptr;
        overmapbuffer *omb = ( pc != nullptr && pc->world() && pc->world()->overmaps() ) ?
                             pc->world()->overmaps() :
                             ( d.world() ? d.world()->overmaps() : nullptr );
        if( pc == nullptr || omb == nullptr ) {
            return false;
        }
        for( const tripoint_abs_omt &camp_tripoint : pc->identity().camps ) {
            std::optional<basecamp *> camp = omb->find_camp( camp_tripoint.xy() );
            if( !camp ) {
                continue;
            }
            basecamp *bcp = *camp;
            if( bcp->get_owner() == pc->get_faction()->id ) {
                return true;
            }
        }
        return false;
    };
}

conditional_t::func f_npc_has_assigned_camp()
{
    return []( const_dialogue const & d ) {
        const npc *n = d.const_actor( true )->get_const_npc();
        return n && n->assigned_camp.has_value();
    };
}

conditional_t::func f_has_pickup_list( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->has_ai_rule( "pickup_rule", "any" );
    };
}

conditional_t::func f_is_by_radio()
{
    return []( const_dialogue const & d ) {
        return d.by_radio;
    };
}

conditional_t::func f_has_reason()
{
    return []( const_dialogue const & d ) {
        return !d.reason.empty();
    };
}

conditional_t::func f_roll_contested( const JsonObject &jo, std::string_view member )
{
    dbl_or_var get_check = get_dbl_or_var( jo, member );
    dbl_or_var difficulty = get_dbl_or_var( jo, "difficulty", true );
    dbl_or_var die_size = get_dbl_or_var( jo, "die_size", false, 10 );
    return [get_check, difficulty, die_size]( const_dialogue const & d ) {
        return ccb::sim::random::range( d.world(),  1, die_size.evaluate( d ) ) + get_check.evaluate( d ) >
               difficulty.evaluate( d );
    };
}

conditional_t::func f_u_know_recipe( const JsonObject &jo, std::string_view member )
{
    str_or_var known_recipe_id = get_str_or_var( jo.get_member( member ), member, true );
    return [known_recipe_id]( const_dialogue const & d ) {
        const recipe &rep = recipe_id( known_recipe_id.evaluate( d ) ).obj();
        // should be a talker function but recipes aren't in Character:: yet
        const Character *const pc = d.world() != nullptr ? d.world()->primary_character() : nullptr;
        return pc != nullptr && pc->knows_recipe( &rep );
    };
}

conditional_t::func f_mission_has_generic_rewards()
{
    return []( const_dialogue const & d ) {
        mission *miss = d.const_actor( true )->selected_mission();
        if( miss == nullptr ) {
            debugmsg( "mission_has_generic_rewards: mission_selected == nullptr" );
            return true;
        }
        return miss->has_generic_rewards();
    };
}


} // namespace conditional_fun
