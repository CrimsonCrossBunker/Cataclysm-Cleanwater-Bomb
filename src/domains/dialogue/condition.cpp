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
#include "domains/character/character.h"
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
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/global_vars.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_location.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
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
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/systems/widget.h"
#include "domains/game/worldfactory.h"


static const json_character_flag json_flag_MUTATION_THRESHOLD( "MUTATION_THRESHOLD" );

namespace
{
struct condition_parser {
    using condition_func = conditional_t::func;
    using f_t = condition_func( * )( const JsonObject &, std::string_view );
    using f_t_beta = condition_func( * )( const JsonObject &, std::string_view, bool );
    using f_t_simple = condition_func( * )();
    using f_t_beta_simple = condition_func( * )( bool );

    condition_parser( std::string_view key_alpha_, jarg arg_, f_t f_ ) : key_alpha( key_alpha_ ),
        arg( arg_ ), f( f_ ) {}
    condition_parser( std::string_view key_alpha_, std::string_view key_beta_, jarg arg_,
                      f_t_beta f_ ) : key_alpha( key_alpha_ ), key_beta( key_beta_ ), arg( arg_ ), f_beta( f_ ) {
        has_beta = true;
    }
    condition_parser( std::string_view key_alpha_, f_t_simple f_ ) : key_alpha( key_alpha_ ),
        f_simple( f_ ) {}
    condition_parser( std::string_view key_alpha_, std::string_view key_beta_,
                      f_t_beta_simple f_ ) : key_alpha( key_alpha_ ), key_beta( key_beta_ ), f_beta_simple( f_ ) {
        has_beta = true;
    }

    bool check( const JsonObject &jo, bool beta = false ) const {
        std::string_view key = beta ? key_beta : key_alpha;
        if( ( ( arg & jarg::member ) && jo.has_member( key ) ) ||
            ( ( arg & jarg::object ) && jo.has_object( key ) ) ||
            ( ( arg & jarg::string ) && jo.has_string( key ) ) ||
            ( ( arg & jarg::array ) && jo.has_array( key ) ) ) {
            return true;
        }
        return false;
    }

    bool has_beta = false;
    std::string_view key_alpha;
    std::string_view key_beta;
    jarg arg;
    f_t f;
    f_t_beta f_beta;
    f_t_simple f_simple;
    f_t_beta_simple f_beta_simple;
};
} // namespace

void read_condition( const JsonObject &jo, const std::string &member_name,
                     conditional_t::func &condition, bool default_val )
{
    const auto null_function = [default_val]( const_dialogue const & ) {
        return default_val;
    };

    if( !jo.has_member( member_name ) ) {
        condition = null_function;
    } else if( jo.has_string( member_name ) ) {
        const std::string type = jo.get_string( member_name );
        conditional_t sub_condition( type );
        condition = [sub_condition]( const_dialogue const & d ) {
            return sub_condition( d );
        };
    } else if( jo.has_object( member_name ) ) {
        JsonObject con_obj = jo.get_object( member_name );
        conditional_t sub_condition( con_obj );
        condition = [sub_condition]( const_dialogue const & d ) {
            return sub_condition( d );
        };
    } else {
        jo.throw_error_at( member_name, "invalid condition syntax" );
    }
}

talk_predicate dialogue_data::has_any_trait( std::vector<str_or_var> traits_to_check, bool is_npc )
{
    return [traits_to_check, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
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
    return [trait_to_check, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->has_trait( trait_id( trait_to_check.evaluate( d ) ) );
    };
}

talk_predicate dialogue_data::has_flag( str_or_var trait_flag_to_check, bool is_npc )
{
    return [trait_flag_to_check, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        if( json_character_flag( trait_flag_to_check.evaluate( d ) ) == json_flag_MUTATION_THRESHOLD ) {
            return actor->crossed_threshold();
        }
        return actor->has_flag( json_character_flag( trait_flag_to_check.evaluate( d ) ) );
    };
}

talk_predicate dialogue_data::has_mission( str_or_var u_mission )
{
    return [u_mission]( const_dialogue const & d ) {
        Character *owner = mission_dialogue::resolve_dialogue_character( d, false );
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
    return [item_id, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_wearing( itype_id( item_id.evaluate( d ) ) );
    };
}

talk_predicate dialogue_data::has_item( str_or_var item_id, bool is_npc )
{
    return [item_id, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        return actor->charges_of( itype_id( item_id.evaluate( d ) ) ) > 0 ||
               actor->has_amount( itype_id( item_id.evaluate( d ) ), 1 );
    };
}

talk_predicate dialogue_data::has_effect( str_or_var effect_id, dbl_or_var intensity, str_or_var bp,
        bool is_npc )
{
    return [effect_id, intensity, bp, is_npc]( const_dialogue const & d ) {
        bodypart_id bid = bp.evaluate( d ).empty() ? ccb::internal::condition_split::get_bp_from_str(
                              d.reason ) :
                          bodypart_id( bp.evaluate( d ) );
        effect target = d.const_actor( is_npc )->get_effect( efftype_id( effect_id.evaluate( d ) ), bid );
        return !target.is_null() && intensity.evaluate( d ) <= target.get_intensity();
    };
}

talk_predicate dialogue_data::any_equal( std::vector<str_or_var> values )
{
    return [values]( const_dialogue const & d ) {
        std::unordered_set<std::string> seen_values;
        for( const str_or_var &val : values ) {
            std::string evaluated_value = val.evaluate( d );
            if( seen_values.count( evaluated_value ) > 0 ) {
                return true;
            }
            seen_values.insert( evaluated_value );
        }
        return false;
    };
}

talk_predicate dialogue_data::has_items( str_or_var item_id, dbl_or_var count, dbl_or_var charges,
        bool is_npc )
{
    return [item_id, count, charges, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        itype_id id = itype_id( item_id.evaluate( d ) );
        if( charges.evaluate( d ) == 0 && item::count_by_charges( id ) ) {
            return actor->has_charges( id, count.evaluate( d ), true );
        }
        if( charges.evaluate( d ) > 0 && count.evaluate( d ) == 0 ) {
            return actor->has_charges( id, charges.evaluate( d ), true );
        }
        bool has_enough_charges = true;
        if( charges.evaluate( d ) > 0 ) {
            has_enough_charges = actor->has_charges( id, charges.evaluate( d ), true );
        }
        return has_enough_charges && actor->has_amount( id, count.evaluate( d ) );
    };
}

namespace conditional_fun
{
conditional_t::func f_query( const JsonObject &jo, std::string_view member, bool is_npc )
{
    translation_or_var message = get_translation_or_var( jo.get_member( member ), member, true );
    bool default_val = jo.get_bool( "default" );
    return [message, default_val, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        const Character *ch = actor->get_const_character();
        const ccb::sim::WorldRuntime *const wr = ch != nullptr ? ch->world() : nullptr;
        if( ch != nullptr && wr != nullptr && wr->primary_avatar() != nullptr && ch == &wr->u() ) {
            std::string translated_message = message.evaluate( d ).translated();
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        ch->world(),
                        ccb::protocol::ChoiceSpec::confirm( "condition::query", translated_message ) );
            return ans != nullptr && !ans->cancelled && ans->confirmed;
        } else {
            return default_val;
        }
    };
}

} // namespace conditional_fun

talk_predicate dialogue_data::actor_state( std::string_view state, bool is_npc )
{
    using factory = talk_predicate( * )( bool );
    static const std::map<std::string_view, factory> states = {
        { "male", conditional_fun::f_is_male },
        { "female", conditional_fun::f_is_female },
        { "available", conditional_fun::f_npc_available },
        { "following", conditional_fun::f_npc_following },
        { "friendly", conditional_fun::f_npc_friend },
        { "hostile", conditional_fun::f_npc_hostile },
        { "offers_skill_training", conditional_fun::f_npc_train_skills },
        { "offers_style_training", conditional_fun::f_npc_train_styles },
        { "offers_spell_training", conditional_fun::f_npc_train_spells },
        { "mission_complete", conditional_fun::f_mission_complete },
        { "mission_incomplete", conditional_fun::f_mission_incomplete },
        { "mission_failed", conditional_fun::f_mission_failed },
        { "has_activity", conditional_fun::f_has_activity },
        { "has_weapon", conditional_fun::f_has_weapon },
        { "outside", conditional_fun::f_is_outside },
        { "is_avatar", conditional_fun::f_is_avatar },
        { "is_character", conditional_fun::f_is_character },
        { "is_npc", conditional_fun::f_is_npc },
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
        { "daylight", conditional_fun::f_is_day },
        { "has_speaker", conditional_fun::f_has_alpha },
        { "radio", conditional_fun::f_is_by_radio },
        { "has_reason", conditional_fun::f_has_reason },
        { "mission_offers_generic_rewards", conditional_fun::f_mission_has_generic_rewards },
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
    return [read = operation->second, minimum, is_npc]( const_dialogue const & d ) {
        return ( d.const_actor( is_npc )->*read )() >= minimum;
    };
}

talk_predicate dialogue_data::assigned_missions( std::size_t minimum,
        std::optional<std::size_t> maximum )
{
    return [minimum, maximum]( const_dialogue const & d ) {
        const std::size_t count = d.missions_assigned.size();
        return count >= minimum && ( !maximum || count <= *maximum );
    };
}

talk_predicate dialogue_data::available_missions( bool is_npc, std::size_t minimum,
        std::optional<std::size_t> maximum )
{
    return [is_npc, minimum, maximum]( const_dialogue const & d ) {
        const std::size_t count = d.const_actor( is_npc )->available_missions().size();
        return count >= minimum && ( !maximum || count <= *maximum );
    };
}

static const
std::vector<condition_parser>
parsers = {
    {"u_has_any_trait", "npc_has_any_trait", jarg::array, &conditional_fun::f_has_any_trait },
    {"u_has_trait", "npc_has_trait", jarg::member, &conditional_fun::f_has_trait },
    { "u_is_trait_purifiable", "npc_is_trait_purifiable", jarg::member, &conditional_fun::f_is_trait_purifiable},
    {"u_has_visible_trait", "npc_has_visible_trait", jarg::member, &conditional_fun::f_has_visible_trait },
    {"u_has_profession", "npc_has_profession", jarg::string, &conditional_fun::f_has_profession },
    {"u_has_martial_art", "npc_has_martial_art", jarg::member, &conditional_fun::f_has_martial_art },
    {"u_using_martial_art", "npc_using_martial_art", jarg::member, &conditional_fun::f_using_martial_art },
    {"u_has_proficiency", "npc_has_proficiency", jarg::member, &conditional_fun::f_has_proficiency },
    {"u_has_flag", "npc_has_flag", jarg::member, &conditional_fun::f_has_flag },
    {"u_has_species", "npc_has_species", jarg::member, &conditional_fun::f_has_species },
    {"u_bodytype", "npc_bodytype", jarg::member, &conditional_fun::f_bodytype },
    {"u_has_class", "npc_has_class", jarg::member, &conditional_fun::f_npc_has_class },
    {"u_has_activity", "npc_has_activity", jarg::string, &conditional_fun::f_has_activity },
    {"u_is_riding", "npc_is_riding", jarg::string, &conditional_fun::f_is_riding },
    {"u_has_mission", jarg::string, &conditional_fun::f_u_has_mission },
    {"u_monsters_in_direction", jarg::string, &conditional_fun::f_u_monsters_in_direction },
    {"u_safe_mode_trigger", jarg::member, &conditional_fun::f_u_safe_mode_trigger },
    {"u_has_strength", "npc_has_strength", jarg::member | jarg::array, &conditional_fun::f_has_strength },
    {"u_has_dexterity", "npc_has_dexterity", jarg::member | jarg::array, &conditional_fun::f_has_dexterity },
    {"u_has_intelligence", "npc_has_intelligence", jarg::member | jarg::array, &conditional_fun::f_has_intelligence },
    {"u_has_perception", "npc_has_perception", jarg::member | jarg::array, &conditional_fun::f_has_perception },
    {"u_has_part_temp", "npc_has_part_temp", jarg::member | jarg::array, &conditional_fun::f_has_part_temp },
    {"u_is_wearing", "npc_is_wearing", jarg::member, &conditional_fun::f_is_wearing },
    {"is_outside", jarg::member, &conditional_fun::f_tile_is_outside },
    {"current_dimension", jarg::member, &conditional_fun::current_dimension },
    {"u_has_item", "npc_has_item", jarg::member, &conditional_fun::f_has_item },
    {"u_has_item_with_flag", "npc_has_item_with_flag", jarg::member, &conditional_fun::f_has_item_with_flag },
    {"u_has_items", "npc_has_items", jarg::member, &conditional_fun::f_has_items },
    {"u_has_items_sum", "npc_has_items_sum", jarg::array, &conditional_fun::f_has_items_sum },
    {"u_has_item_category", "npc_has_item_category", jarg::member, &conditional_fun::f_has_item_category },
    {"u_has_software", "npc_has_software", jarg::member, &conditional_fun::f_has_software },
    {"u_has_bionics", "npc_has_bionics", jarg::member, &conditional_fun::f_has_bionics },
    {"u_has_any_effect", "npc_has_any_effect", jarg::array, &conditional_fun::f_has_any_effect },
    {"u_has_effect", "npc_has_effect", jarg::member, &conditional_fun::f_has_effect },
    {"u_need", "npc_need", jarg::member, &conditional_fun::f_need },
    {"u_query", "npc_query", jarg::member, &conditional_fun::f_query },
    {"u_at_om_location", "npc_at_om_location", jarg::member, &conditional_fun::f_at_om_location },
    {"u_near_om_location", "npc_near_om_location", jarg::member, &conditional_fun::f_near_om_location },
    { "follower_present", jarg::string, &conditional_fun::f_follower_present},
    {"expects_vars", jarg::member, &conditional_fun::f_expects_vars },
    {"npc_role_nearby", jarg::string, &conditional_fun::f_npc_role_nearby },
    {"npc_allies", jarg::member | jarg::array, &conditional_fun::f_npc_allies },
    {"npc_allies_global", jarg::member | jarg::array, &conditional_fun::f_npc_allies_global },
    {"u_service", "npc_service", jarg::member, &conditional_fun::f_npc_service },
    {"u_has_cash", jarg::member | jarg::array, &conditional_fun::f_u_has_cash },
    {"u_are_owed", jarg::member | jarg::array, &conditional_fun::f_u_are_owed },
    {"u_aim_rule", "npc_aim_rule", jarg::member, &conditional_fun::f_npc_aim_rule },
    {"u_engagement_rule", "npc_engagement_rule", jarg::member, &conditional_fun::f_npc_engagement_rule },
    {"u_cbm_reserve_rule", "npc_cbm_reserve_rule", jarg::member, &conditional_fun::f_npc_cbm_reserve_rule },
    {"u_cbm_recharge_rule", "npc_cbm_recharge_rule", jarg::member, &conditional_fun::f_npc_cbm_recharge_rule },
    {"u_rule", "npc_rule", jarg::member, &conditional_fun::f_npc_rule },
    {"u_override", "npc_override", jarg::member, &conditional_fun::f_npc_override },
    {"is_season", jarg::member, &conditional_fun::f_is_season },
    {"u_mission_goal", "mission_goal", jarg::member, &conditional_fun::f_mission_goal },
    {"u_mission_goal", "npc_mission_goal", jarg::member, &conditional_fun::f_mission_goal },
    {"roll_contested", jarg::member, &conditional_fun::f_roll_contested },
    {"u_know_recipe", jarg::member, &conditional_fun::f_u_know_recipe },
    {"one_in_chance", jarg::member | jarg::array, &conditional_fun::f_one_in_chance },
    {"x_in_y_chance", jarg::object, &conditional_fun::f_x_in_y_chance },
    {"line_of_sight", jarg::member, &conditional_fun::f_line_of_sight },
    {"u_has_worn_with_flag", "npc_has_worn_with_flag", jarg::member, &conditional_fun::f_has_worn_with_flag },
    {"u_has_wielded_with_flag", "npc_has_wielded_with_flag", jarg::member, &conditional_fun::f_has_wielded_with_flag },
    {"u_has_wielded_with_weapon_category", "npc_has_wielded_with_weapon_category", jarg::member, &conditional_fun::f_has_wielded_with_weapon_category },
    {"u_has_wielded_with_skill", "npc_has_wielded_with_skill", jarg::member, &conditional_fun::f_has_wielded_with_skill },
    {"u_has_wielded_with_ammotype", "npc_has_wielded_with_ammotype", jarg::member, &conditional_fun::f_has_wielded_with_ammotype },
    {"u_is_on_terrain", "npc_is_on_terrain", jarg::member, &conditional_fun::f_is_on_terrain },
    {"u_is_on_terrain_with_flag", "npc_is_on_terrain_with_flag", jarg::member, &conditional_fun::f_is_on_terrain_with_flag },
    {"u_is_on_furniture", "npc_is_on_furniture", jarg::member, &conditional_fun::f_is_on_furniture },
    {"u_is_on_furniture_with_flag", "npc_is_on_furniture_with_flag", jarg::member, &conditional_fun::f_is_on_furniture_with_flag },
    {"u_is_in_field", "npc_is_in_field", jarg::member, &conditional_fun::f_is_in_field },
    {"u_has_move_mode", "npc_has_move_mode", jarg::member, &conditional_fun::f_has_move_mode },
    {"u_can_see_location", "npc_can_see_location", jarg::member, &conditional_fun::f_can_see_location },
    {"is_weather", jarg::member, &conditional_fun::f_is_weather },
    {"map_terrain_with_flag", jarg::member, &conditional_fun::f_map_ter_furn_with_flag },
    {"map_furniture_with_flag", jarg::member, &conditional_fun::f_map_ter_furn_with_flag },
    {"map_is_passable", jarg::object, &conditional_fun::f_map_is_passable },
    {"map_terrain_id", jarg::member, &conditional_fun::f_map_ter_furn_id },
    {"map_furniture_id", jarg::member, &conditional_fun::f_map_ter_furn_id },
    {"map_field_id", jarg::member, &conditional_fun::f_map_ter_furn_id },
    {"map_is_outside", jarg::member, &conditional_fun::f_map_is_outside },
    {"map_in_city", jarg::member, &conditional_fun::f_map_in_city },
    {"mod_is_loaded", jarg::member, &conditional_fun::f_mod_is_loaded },
    {"u_has_faction_trust", jarg::member | jarg::array, &conditional_fun::f_has_faction_trust },
    {"math", jarg::member, &conditional_fun::f_math },
    {"overmap_at_point", jarg::member, &conditional_fun::f_overmap_at_point },
    {"compare_string", jarg::member, &conditional_fun::f_compare_string },
    {"compare_string_match_all", jarg::member, &conditional_fun::f_compare_string_match_all },
    {"get_condition", jarg::member, &conditional_fun::f_get_condition },
    {"test_eoc", jarg::member, &conditional_fun::f_test_eoc },
    {"u_has_part_flag", "npc_has_part_flag", jarg::string, &conditional_fun::f_has_part_flag },
};

// When updating this, please also update `dynamic_line_string_keys` in
// `lang/string_extractor/parsers/talk_topic.py` so the lines are properly
// extracted for translation
static const
std::vector<condition_parser>
parsers_simple = {
    {"u_male", "npc_male", &conditional_fun::f_is_male },
    {"u_female", "npc_female", &conditional_fun::f_is_female },
    {"u_is_travelling", "npc_is_travelling", &conditional_fun::f_npc_is_travelling },
    {"has_no_assigned_mission", &conditional_fun::f_no_assigned_mission },
    {"has_assigned_mission", &conditional_fun::f_has_assigned_mission },
    {"has_many_assigned_missions", &conditional_fun::f_has_many_assigned_missions },
    {"u_has_no_available_mission", "has_no_available_mission", &conditional_fun::f_no_available_mission },
    {"u_has_no_available_mission", "npc_has_no_available_mission", &conditional_fun::f_no_available_mission },
    {"u_has_available_mission", "has_available_mission", &conditional_fun::f_has_available_mission },
    {"u_has_available_mission", "npc_has_available_mission", &conditional_fun::f_has_available_mission },
    {"u_has_many_available_missions", "has_many_available_missions", &conditional_fun::f_has_many_available_missions },
    {"u_has_many_available_missions", "npc_has_many_available_missions", &conditional_fun::f_has_many_available_missions },
    {"u_mission_complete", "mission_complete", &conditional_fun::f_mission_complete },
    {"u_mission_complete", "npc_mission_complete", &conditional_fun::f_mission_complete },
    {"u_mission_incomplete", "mission_incomplete", &conditional_fun::f_mission_incomplete },
    {"u_mission_incomplete", "npc_mission_incomplete", &conditional_fun::f_mission_incomplete },
    {"u_mission_failed", "mission_failed", &conditional_fun::f_mission_failed },
    {"u_mission_failed", "npc_mission_failed", &conditional_fun::f_mission_failed },
    {"u_available", "npc_available", &conditional_fun::f_npc_available },
    {"u_following", "npc_following", &conditional_fun::f_npc_following },
    {"u_friend", "npc_friend", &conditional_fun::f_npc_friend },
    {"u_hostile", "npc_hostile", &conditional_fun::f_npc_hostile },
    {"u_train_skills", "npc_train_skills", &conditional_fun::f_npc_train_skills },
    {"u_train_styles", "npc_train_styles", &conditional_fun::f_npc_train_styles },
    {"u_train_spells", "npc_train_spells", &conditional_fun::f_npc_train_spells },
    {"u_at_safe_space", "at_safe_space", &conditional_fun::f_at_safe_space },
    {"u_at_safe_space", "npc_at_safe_space", &conditional_fun::f_at_safe_space },
    {"u_can_stow_weapon", "npc_can_stow_weapon", &conditional_fun::f_can_stow_weapon },
    {"u_can_drop_weapon", "npc_can_drop_weapon", &conditional_fun::f_can_drop_weapon },
    {"u_has_weapon", "npc_has_weapon", &conditional_fun::f_has_weapon },
    {"u_controlling_vehicle", "npc_controlling_vehicle", &conditional_fun::f_is_controlling_vehicle },
    {"u_driving", "npc_driving", &conditional_fun::f_is_driving },
    {"u_has_activity", "npc_has_activity", &conditional_fun::f_has_activity },
    {"u_is_riding", "npc_is_riding", &conditional_fun::f_is_riding },
    {"is_day", &conditional_fun::f_is_day },
    {"u_has_stolen_item", "npc_has_stolen_item", &conditional_fun::f_has_stolen_item },
    {"u_is_outside", "npc_is_outside", &conditional_fun::f_is_outside },
    {"u_is_underwater", "npc_is_underwater", &conditional_fun::f_is_underwater },
    {"u_has_camp", &conditional_fun::f_u_has_camp },
    {"npc_has_assigned_camp", &conditional_fun::f_npc_has_assigned_camp },
    {"u_has_pickup_list", "has_pickup_list", &conditional_fun::f_has_pickup_list },
    {"u_has_pickup_list", "npc_has_pickup_list", &conditional_fun::f_has_pickup_list },
    {"is_by_radio", &conditional_fun::f_is_by_radio },
    {"has_reason", &conditional_fun::f_has_reason },
    {"mission_has_generic_rewards", &conditional_fun::f_mission_has_generic_rewards },
    {"u_can_see", "npc_can_see", &conditional_fun::f_can_see },
    {"u_is_deaf", "npc_is_deaf", &conditional_fun::f_is_deaf },
    {"u_is_alive", "npc_is_alive", &conditional_fun::f_is_alive },
    {"u_is_warm", "npc_is_warm", &conditional_fun::f_is_warm },
    {"u_exists", "npc_exists", &conditional_fun::f_exists },
    {"u_is_avatar", "npc_is_avatar", &conditional_fun::f_is_avatar },
    {"u_is_npc", "npc_is_npc", &conditional_fun::f_is_npc },
    {"u_is_character", "npc_is_character", &conditional_fun::f_is_character },
    {"u_is_monster", "npc_is_monster", &conditional_fun::f_is_monster },
    {"u_is_item", "npc_is_item", &conditional_fun::f_is_item },
    {"u_is_furniture", "npc_is_furniture", &conditional_fun::f_is_furniture },
    {"u_is_vehicle", "npc_is_vehicle", &conditional_fun::f_is_vehicle },
    {"u_vehicle_owned_by_avatar", "npc_vehicle_owned_by_avatar", &conditional_fun::f_vehicle_owned_by_avatar },
    {"has_ammo", &conditional_fun::f_has_ammo },
    {"player_see_u", "player_see_npc", &conditional_fun::f_player_see },
    {"u_see_npc", "npc_see_u", &conditional_fun::f_see_opposite },
    {"u_see_npc_loc", "npc_see_u_loc", &conditional_fun::f_see_opposite_coordinates },
    {"has_alpha", &conditional_fun::f_has_alpha },
    {"has_beta", &conditional_fun::f_has_beta },
    {"u_is_driven", "npc_is_driven", &conditional_fun::f_is_driven },
    {"u_is_remote_controlled", "npc_is_remote_controlled", &conditional_fun::f_is_remote_controlled },
    {"u_can_fly", "npc_can_fly", &conditional_fun::f_can_fly },
    {"u_is_flying", "npc_is_flying", &conditional_fun::f_is_flying },
    {"u_can_float", "npc_can_float", &conditional_fun::f_can_float },
    {"u_is_floating", "npc_is_floating", &conditional_fun::f_is_floating },
    {"u_is_falling", "npc_is_falling", &conditional_fun::f_is_falling },
    {"u_is_skidding", "npc_is_skidding", &conditional_fun::f_is_skidding },
    {"u_is_sinking", "npc_is_sinking", &conditional_fun::f_is_sinking },
    {"u_is_on_rails", "npc_is_on_rails", &conditional_fun::f_is_on_rails },
    {"u_is_avatar_passenger", "npc_is_avatar_passenger", &conditional_fun::f_is_avatar_passenger },
    {"u_is_in_vehicle", "npc_is_in_vehicle", &conditional_fun::f_is_in_vehicle },
    {"is_rotten", &conditional_fun::f_is_rotten },
};

conditional_t::conditional_t( const JsonObject &jo )
{
    // improve the clarity of NPC setter functions
    bool found_sub_member = false;
    const auto parse_array = []( const JsonObject & jo, std::string_view type ) {
        std::vector<conditional_t> conditionals;
        for( const JsonValue entry : jo.get_array( type ) ) {
            if( entry.test_string() ) {
                conditional_t type_condition( entry.get_string() );
                conditionals.emplace_back( type_condition );
            } else {
                JsonObject cond = entry.get_object();
                conditional_t type_condition( cond );
                conditionals.emplace_back( type_condition );
            }
        }
        return conditionals;
    };
    if( jo.has_array( "and" ) ) {
        std::vector<conditional_t> and_conditionals = parse_array( jo, "and" );
        found_sub_member = true;
        condition = [acs = std::move( and_conditionals )]( const_dialogue const & d ) {
            return std::all_of( acs.begin(), acs.end(), [&d]( conditional_t const & cond ) {
                return cond( d );
            } );
        };
    } else if( jo.has_array( "or" ) ) {
        std::vector<conditional_t> or_conditionals = parse_array( jo, "or" );
        found_sub_member = true;
        condition = [ocs = std::move( or_conditionals )]( const_dialogue const & d ) {
            return std::any_of( ocs.begin(), ocs.end(), [&d]( conditional_t const & cond ) {
                return cond( d );
            } );
        };
    } else if( jo.has_object( "not" ) ) {
        JsonObject cond = jo.get_object( "not" );
        const conditional_t sub_condition = conditional_t( cond );
        found_sub_member = true;
        condition = [sub_condition]( const_dialogue const & d ) {
            return !sub_condition( d );
        };
    } else if( jo.has_string( "not" ) ) {
        const conditional_t sub_condition = conditional_t( jo.get_string( "not" ) );
        found_sub_member = true;
        condition = [sub_condition]( const_dialogue const & d ) {
            return !sub_condition( d );
        };
    }
    if( !found_sub_member ) {
        for( const std::string &sub_member : dialogue_data::complex_conds() ) {
            if( jo.has_member( sub_member ) ) {
                found_sub_member = true;
                break;
            }
        }
    }
    bool found = false;
    for( const condition_parser &p : parsers ) {
        if( p.has_beta ) {
            if( p.check( jo ) ) {
                condition = p.f_beta( jo, p.key_alpha, false );
                found = true;
            } else if( p.check( jo, true ) ) {
                condition = p.f_beta( jo, p.key_beta, true );
                found = true;
            }
        } else if( p.check( jo ) ) {
            condition = p.f( jo, p.key_alpha );
            if( jo.has_member( "math" ) ) {
                found_sub_member = true;
            }
            found = true;
        }
        if( found ) {
            break;
        }
    }
    if( !found ) {
        for( const std::string &sub_member : dialogue_data::simple_string_conds() ) {
            if( jo.has_string( sub_member ) ) {
                const conditional_t sub_condition( jo.get_string( sub_member ) );
                condition = [sub_condition]( const_dialogue const & d ) {
                    return sub_condition( d );
                };
                found_sub_member = true;
                break;
            }
        }
    }
    if( !found_sub_member ) {
        jo.throw_error( "unrecognized condition in " + jo.str() );
    }
}

conditional_t::conditional_t( std::string_view type )
{
    bool found = false;
    for( const condition_parser &p : parsers_simple ) {
        if( p.has_beta ) {
            if( type == p.key_alpha ) {
                condition = p.f_beta_simple( false );
                found = true;
            } else if( type == p.key_beta ) {
                condition = p.f_beta_simple( true );
                found = true;
            }
        } else if( type == p.key_alpha ) {
            condition = p.f_simple();
            found = true;
        }
        if( found ) {
            break;
        }
    }
    if( !found ) {
        condition = []( const_dialogue const & ) {
            return false;
        };
    }
}

const std::unordered_set<std::string> &dialogue_data::simple_string_conds()
{
    static std::unordered_set<std::string> ret;
    if( ret.empty() ) {
        for( const condition_parser &p : parsers_simple ) {
            ret.emplace( p.key_alpha );
            if( p.has_beta ) {
                ret.emplace( p.key_beta );
            }
        }
    }
    return ret;
}

const std::unordered_set<std::string> &dialogue_data::complex_conds()
{
    static std::unordered_set<std::string> ret;
    if( ret.empty() ) {
        for( const condition_parser &p : parsers ) {
            ret.emplace( p.key_alpha );
            if( p.has_beta ) {
                ret.emplace( p.key_beta );
            }
        }
    }
    return ret;
}
