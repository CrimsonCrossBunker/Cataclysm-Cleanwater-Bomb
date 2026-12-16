#include "domains/dialogue/dialogue_predicates.h"

#include <map>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>

#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/talker.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/worldgen/weather.h"
#include "item.h"
#include "sim/world/world_runtime.h"

namespace
{

const efftype_id effect_currently_busy( "currently_busy" );
const json_character_flag json_flag_MUTATION_THRESHOLD( "MUTATION_THRESHOLD" );

bodypart_id get_bp_from_str( const std::string &ctxt )
{
    if( ctxt.empty() ) {
        return bodypart_str_id::NULL_ID();
    }
    const bodypart_id bid( ctxt );
    return bid.is_valid() ? bid : bodypart_str_id::NULL_ID();
}

ccb::sim::WorldRuntime *dialogue_world_runtime( const const_dialogue &d )
{
    if( d.world() != nullptr ) {
        return d.world();
    }
    for( const bool is_npc : { false, true } ) {
        if( !d.has_actor( is_npc ) ) {
            continue;
        }
        const const_talker *const actor = d.const_actor( is_npc );
        if( const Creature *const c = actor->get_const_creature(); c != nullptr && c->world() != nullptr ) {
            return c->world();
        }
        if( const vehicle *const v = actor->get_const_vehicle(); v != nullptr && v->world() != nullptr ) {
            return v->world();
        }
    }
    return nullptr;
}

Character *mission_owner_for_dialogue( const const_dialogue &d, const bool is_npc )
{
    if( d.has_actor( !is_npc ) ) {
        return mission_dialogue::resolve_dialogue_character( d, !is_npc );
    }
    ccb::sim::WorldRuntime *const wr = dialogue_world_runtime( d );
    Character *const player_character = wr != nullptr ? wr->primary_character() : nullptr;
    if( player_character != nullptr && !player_character->is_dead_state() ) {
        return player_character;
    }
    return nullptr;
}

talk_predicate pred_is_male( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return d.const_actor( is_npc )->is_male();
    };
}

talk_predicate pred_is_female( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return !d.const_actor( is_npc )->is_male();
    };
}

talk_predicate pred_npc_available( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return !d.const_actor( is_npc )->has_effect( effect_currently_busy, bodypart_str_id::NULL_ID() );
    };
}

talk_predicate pred_npc_following( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return d.const_actor( is_npc )->is_following();
    };
}

talk_predicate pred_npc_friend( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        const ccb::sim::WorldRuntime *const wr = dialogue_world_runtime( d );
        return wr != nullptr && wr->primary_character() != nullptr &&
               d.const_actor( is_npc )->is_friendly( *wr->primary_character() );
    };
}

talk_predicate pred_npc_hostile( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return d.const_actor( is_npc )->is_enemy();
    };
}

talk_predicate pred_offers_skill_training( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return !d.const_actor( is_npc )->skills_offered_to( *d.const_actor( !is_npc ) ).empty();
    };
}

talk_predicate pred_offers_style_training( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return !d.const_actor( is_npc )->styles_offered_to( *d.const_actor( !is_npc ) ).empty();
    };
}

talk_predicate pred_offers_spell_training( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return !d.const_actor( is_npc )->spells_offered_to( *d.const_actor( !is_npc ) ).empty();
    };
}

talk_predicate pred_mission_complete( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        mission *const miss = d.const_actor( is_npc )->selected_mission();
        if( miss == nullptr ) {
            return false;
        }
        Character *const owner = mission_owner_for_dialogue( d, is_npc );
        return owner != nullptr && miss->is_complete( d.const_actor( is_npc )->getID(), *owner );
    };
}

talk_predicate pred_mission_incomplete( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        mission *const miss = d.const_actor( is_npc )->selected_mission();
        if( miss == nullptr ) {
            return false;
        }
        Character *const owner = mission_owner_for_dialogue( d, is_npc );
        return owner != nullptr && !miss->is_complete( d.const_actor( is_npc )->getID(), *owner );
    };
}

talk_predicate pred_mission_failed( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        mission *const miss = d.const_actor( is_npc )->selected_mission();
        return miss != nullptr && miss->has_failed();
    };
}

talk_predicate pred_has_activity( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return d.const_actor( is_npc )->has_activity();
    };
}

talk_predicate pred_has_weapon( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return !d.const_actor( is_npc )->unarmed_attack();
    };
}

talk_predicate pred_is_outside( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        const Creature *const c = d.const_actor( is_npc )->get_const_creature();
        return c != nullptr && is_creature_outside( *c );
    };
}

talk_predicate pred_is_avatar( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        const Character *const ch = d.const_actor( is_npc )->get_const_character();
        return ch != nullptr && ch->script_actor_kind() == "avatar";
    };
}

talk_predicate pred_is_character( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return d.const_actor( is_npc )->get_const_character() != nullptr;
    };
}

talk_predicate pred_is_npc( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return d.const_actor( is_npc )->get_const_npc() != nullptr;
    };
}

talk_predicate pred_can_see( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return d.const_actor( is_npc )->can_see();
    };
}

talk_predicate pred_is_deaf( const bool is_npc )
{
    return [is_npc]( const const_dialogue & d ) {
        return d.const_actor( is_npc )->is_deaf();
    };
}

talk_predicate pred_is_daylight()
{
    return []( const const_dialogue & d ) {
        const ccb::sim::WorldRuntime *const wr = dialogue_world_runtime( d );
        return !is_night( wr, calendar::now( wr ) );
    };
}

talk_predicate pred_has_speaker()
{
    return []( const const_dialogue & d ) {
        return d.has_alpha;
    };
}

talk_predicate pred_is_radio()
{
    return []( const const_dialogue & d ) {
        return d.by_radio;
    };
}

talk_predicate pred_has_reason()
{
    return []( const const_dialogue & d ) {
        return !d.reason.empty();
    };
}

talk_predicate pred_mission_offers_generic_rewards()
{
    return []( const const_dialogue & d ) {
        mission *const miss = d.const_actor( true )->selected_mission();
        if( miss == nullptr ) {
            debugmsg( "mission_has_generic_rewards: mission_selected == nullptr" );
            return true;
        }
        return miss->has_generic_rewards();
    };
}

} // namespace

talk_predicate dialogue_data::has_any_trait( std::vector<str_or_var> traits_to_check, bool is_npc )
{
    return [traits_to_check = std::move( traits_to_check ), is_npc]( const const_dialogue & d ) {
        const const_talker *const actor = d.const_actor( is_npc );
        for( const str_or_var &trait : traits_to_check ) {
            if( actor->has_trait( trait_id( trait.evaluate( d ) ) ) ) {
                return true;
            }
        }
        return false;
    };
}

talk_predicate dialogue_data::has_trait( str_or_var trait_to_check, bool is_npc )
{
    return [trait_to_check = std::move( trait_to_check ), is_npc]( const const_dialogue & d ) {
        return d.const_actor( is_npc )->has_trait( trait_id( trait_to_check.evaluate( d ) ) );
    };
}

talk_predicate dialogue_data::has_flag( str_or_var trait_flag_to_check, bool is_npc )
{
    return [trait_flag_to_check = std::move( trait_flag_to_check ),
    is_npc]( const const_dialogue & d ) {
        const const_talker *const actor = d.const_actor( is_npc );
        const json_character_flag flag( trait_flag_to_check.evaluate( d ) );
        if( flag == json_flag_MUTATION_THRESHOLD ) {
            return actor->crossed_threshold();
        }
        return actor->has_flag( flag );
    };
}

talk_predicate dialogue_data::has_mission( str_or_var u_mission )
{
    return [u_mission = std::move( u_mission )]( const const_dialogue & d ) {
        Character *const owner = mission_dialogue::resolve_dialogue_character( d, false );
        if( owner == nullptr ) {
            return false;
        }
        const mission_type_id target_mission( u_mission.evaluate( d ) );
        for( mission *miss_it : owner->get_active_missions() ) {
            if( mission_dialogue::is_live_mission( miss_it ) &&
                miss_it->get_assigned_player_id() == owner->getID() &&
                miss_it->mission_id() == target_mission ) {
                return true;
            }
        }
        return false;
    };
}

talk_predicate dialogue_data::wears( str_or_var item_id, bool is_npc )
{
    return [item_id = std::move( item_id ), is_npc]( const const_dialogue & d ) {
        return d.const_actor( is_npc )->is_wearing( itype_id( item_id.evaluate( d ) ) );
    };
}

talk_predicate dialogue_data::has_item( str_or_var item_id, bool is_npc )
{
    return [item_id = std::move( item_id ), is_npc]( const const_dialogue & d ) {
        const const_talker *const actor = d.const_actor( is_npc );
        const itype_id id( item_id.evaluate( d ) );
        return actor->charges_of( id ) > 0 || actor->has_amount( id, 1 );
    };
}

talk_predicate dialogue_data::has_effect( str_or_var effect_id, dbl_or_var intensity, str_or_var bp,
        bool is_npc )
{
    return [effect_id = std::move( effect_id ), intensity = std::move( intensity ),
            bp = std::move( bp ), is_npc]( const const_dialogue & d ) {
        const std::string evaluated_bp = bp.evaluate( d );
        const bodypart_id bid = evaluated_bp.empty() ? get_bp_from_str( d.reason ) :
                                bodypart_id( evaluated_bp );
        const effect target = d.const_actor( is_npc )->get_effect(
                                  efftype_id( effect_id.evaluate( d ) ), bid );
        return !target.is_null() && intensity.evaluate( d ) <= target.get_intensity();
    };
}

talk_predicate dialogue_data::any_equal( std::vector<str_or_var> values )
{
    return [values = std::move( values )]( const const_dialogue & d ) {
        std::unordered_set<std::string> seen_values;
        for( const str_or_var &val : values ) {
            if( !seen_values.insert( val.evaluate( d ) ).second ) {
                return true;
            }
        }
        return false;
    };
}

talk_predicate dialogue_data::has_items( str_or_var item_id, dbl_or_var count, dbl_or_var charges,
        bool is_npc )
{
    return [item_id = std::move( item_id ), count = std::move( count ),
            charges = std::move( charges ), is_npc]( const const_dialogue & d ) {
        const const_talker *const actor = d.const_actor( is_npc );
        const itype_id id( item_id.evaluate( d ) );
        const double need_charges = charges.evaluate( d );
        const double need_count = count.evaluate( d );
        if( need_charges == 0 && item::count_by_charges( id ) ) {
            return actor->has_charges( id, need_count, true );
        }
        if( need_charges > 0 && need_count == 0 ) {
            return actor->has_charges( id, need_charges, true );
        }
        const bool has_enough_charges = need_charges <= 0 || actor->has_charges( id, need_charges, true );
        return has_enough_charges && actor->has_amount( id, need_count );
    };
}

talk_predicate dialogue_data::actor_state( std::string_view state, bool is_npc )
{
    using factory = talk_predicate( * )( bool );
    static const std::map<std::string_view, factory> states = {
        { "male", pred_is_male },
        { "female", pred_is_female },
        { "available", pred_npc_available },
        { "following", pred_npc_following },
        { "friendly", pred_npc_friend },
        { "hostile", pred_npc_hostile },
        { "offers_skill_training", pred_offers_skill_training },
        { "offers_style_training", pred_offers_style_training },
        { "offers_spell_training", pred_offers_spell_training },
        { "mission_complete", pred_mission_complete },
        { "mission_incomplete", pred_mission_incomplete },
        { "mission_failed", pred_mission_failed },
        { "has_activity", pred_has_activity },
        { "has_weapon", pred_has_weapon },
        { "outside", pred_is_outside },
        { "is_avatar", pred_is_avatar },
        { "is_character", pred_is_character },
        { "is_npc", pred_is_npc },
        { "can_see", pred_can_see },
        { "deaf", pred_is_deaf },
    };
    const auto operation = states.find( state );
    if( operation == states.end() ) {
        throw std::invalid_argument( "unsupported dialogue participant state: " + std::string( state ) );
    }
    return operation->second( is_npc );
}

talk_predicate dialogue_data::conversation_state( std::string_view state )
{
    using factory = talk_predicate( * )();
    static const std::map<std::string_view, factory> states = {
        { "daylight", pred_is_daylight },
        { "has_speaker", pred_has_speaker },
        { "radio", pred_is_radio },
        { "has_reason", pred_has_reason },
        { "mission_offers_generic_rewards", pred_mission_offers_generic_rewards },
    };
    const auto operation = states.find( state );
    if( operation == states.end() ) {
        throw std::invalid_argument( "unsupported conversation state: " + std::string( state ) );
    }
    return operation->second();
}

talk_predicate dialogue_data::minimum_attribute( std::string_view attribute, double minimum,
        bool is_npc )
{
    using reader = int ( const_talker::* )() const;
    static const std::map<std::string_view, reader> readers = {
        { "strength", &const_talker::str_cur },
        { "dexterity", &const_talker::dex_cur },
        { "intelligence", &const_talker::int_cur },
        { "perception", &const_talker::per_cur },
    };
    const auto operation = readers.find( attribute );
    if( operation == readers.end() ) {
        throw std::invalid_argument( "unsupported dialogue attribute: " + std::string( attribute ) );
    }
    return [read = operation->second, minimum, is_npc]( const const_dialogue & d ) {
        return ( d.const_actor( is_npc )->*read )() >= minimum;
    };
}

talk_predicate dialogue_data::assigned_missions( std::size_t minimum,
        std::optional<std::size_t> maximum )
{
    return [minimum, maximum]( const const_dialogue & d ) {
        const std::size_t count = d.missions_assigned.size();
        return count >= minimum && ( !maximum || count <= *maximum );
    };
}

talk_predicate dialogue_data::available_missions( bool is_npc, std::size_t minimum,
        std::optional<std::size_t> maximum )
{
    return [is_npc, minimum, maximum]( const const_dialogue & d ) {
        const std::size_t count = d.const_actor( is_npc )->available_missions().size();
        return count >= minimum && ( !maximum || count <= *maximum );
    };
}
