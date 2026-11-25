#include "dialogue_internal.h"

using namespace ccb::internal::dialogue_split;

namespace
{
struct sub_effect_parser {
    using f_t = talk_effect_fun_t::func( * )( const JsonObject &, std::string_view,
        std::string_view src );
    using f_t_beta = talk_effect_fun_t::func( * )( const JsonObject &, std::string_view,
        std::string_view src, bool );
    using f_t_effect = talk_effect_fun_t ( * )( const JsonObject &, std::string_view,
        std::string_view src );
    using f_t_beta_effect = talk_effect_fun_t ( * )( const JsonObject &, std::string_view,
        std::string_view src, bool );

    sub_effect_parser( std::string_view key_alpha_, jarg arg_, f_t f_ ) : key_alpha( key_alpha_ ),
        arg( arg_ ) {
        f = [f_]( const JsonObject & jo, std::string_view key, std::string_view src, bool ) {
            return talk_effect_fun_t( f_( jo, key, src ) );
        };
    }
    sub_effect_parser( std::string_view key_alpha_, std::string_view key_beta_, jarg arg_,
                       f_t_beta f_ ) : key_alpha( key_alpha_ ), key_beta( key_beta_ ), arg( arg_ ) {
        f = [f_]( const JsonObject & jo, std::string_view key, std::string_view src, bool beta ) {
            return talk_effect_fun_t( f_( jo, key, src, beta ) );
        };
        has_beta = true;
    }
    sub_effect_parser( std::string_view key_alpha_,
                       jarg arg_, f_t_effect f_ )
        : key_alpha( key_alpha_ ), arg( arg_ ) {
        f = [f_]( const JsonObject & jo, std::string_view key, std::string_view src, bool ) {
            return f_( jo, key, src );
        };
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
    std::function
    < talk_effect_fun_t( const JsonObject &, std::string_view, std::string_view src, bool ) >
    f;
};
} // namespace

void talk_effect_t::set_effect( talkfunction_ptr ptr )
{
    if( ptr == &talk_function::assign_mission ) {
        set_effect_consequence(
        talk_effect_fun_t( []( dialogue & d ) {
            mission_dialogue::assign_selected_mission( d );
        } ), dialogue_consequence::none );
        return;
    }
    if( ptr == &talk_function::mission_success ) {
        set_effect_consequence(
        talk_effect_fun_t( []( dialogue & d ) {
            mission_dialogue::succeed_selected_mission( d );
        } ), dialogue_consequence::none );
        return;
    }
    if( ptr == &talk_function::mission_failure ) {
        set_effect_consequence(
        talk_effect_fun_t( []( dialogue & d ) {
            mission_dialogue::fail_selected_mission( d );
        } ), dialogue_consequence::none );
        return;
    }
    if( ptr == &talk_function::clear_mission ) {
        set_effect_consequence(
        talk_effect_fun_t( []( dialogue & d ) {
            mission_dialogue::clear_selected_mission( d );
        } ), dialogue_consequence::none );
        return;
    }
    if( ptr == &talk_function::start_training ) {
        set_effect_consequence( talk_effect_fun_t( []( dialogue & d ) {
            mission_dialogue::start_selected_training( d );
        } ), dialogue_consequence::none );
        return;
    }
    if( ptr == &talk_function::start_training_npc ) {
        set_effect_consequence( talk_effect_fun_t( []( dialogue & d ) {
            mission_dialogue::start_selected_training_npc( d );
        } ), dialogue_consequence::none );
        return;
    }
    if( ptr == &talk_function::start_training_seminar ) {
        set_effect_consequence( talk_effect_fun_t( []( dialogue & d ) {
            mission_dialogue::start_selected_training_seminar( d );
        } ), dialogue_consequence::none );
        return;
    }
    if( ptr == &talk_function::mission_reward ) {
        set_effect_consequence(
        talk_effect_fun_t( []( dialogue & d ) {
            mission_dialogue::reward_selected_mission( d );
        } ), dialogue_consequence::none );
        return;
    }
    if( ptr == &talk_function::start_trade ) {
        set_effect_consequence( talk_effect_fun_t( talk_function::start_trade_for_dialogue ),
                                dialogue_consequence::none );
        return;
    }
    const auto set_character_npc_effect =
        [this]( void ( *fn )( npc &, Character & ),
    dialogue_consequence con = dialogue_consequence::none ) {
        set_effect_consequence(
        talk_effect_fun_t( [fn]( dialogue & d ) {
            Character *u = mission_dialogue::resolve_dialogue_character( d, false );
            npc *p = mission_dialogue::resolve_dialogue_npc( d, true );
            if( u != nullptr && p != nullptr && d.has_beta ) {
                fn( *p, *u );
            }
        } ), con );
    };
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::give_equipment ) ) {
        set_character_npc_effect( &talk_function::give_equipment );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::lesser_give_aid ) ) {
        set_character_npc_effect( &talk_function::lesser_give_aid );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::lesser_give_all_aid ) ) {
        set_character_npc_effect( &talk_function::lesser_give_all_aid );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::give_aid ) ) {
        set_character_npc_effect( &talk_function::give_aid );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::give_all_aid ) ) {
        set_character_npc_effect( &talk_function::give_all_aid );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::repair_bionic_limbs ) ) {
        set_character_npc_effect( &talk_function::repair_bionic_limbs );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::buy_haircut ) ) {
        set_character_npc_effect( &talk_function::buy_haircut );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::buy_shave ) ) {
        set_character_npc_effect( &talk_function::buy_shave );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::morale_chat_activity ) ) {
        set_character_npc_effect( &talk_function::morale_chat_activity );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::follow ) ) {
        set_character_npc_effect( &talk_function::follow );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::drop_stolen_item ) ) {
        set_character_npc_effect( &talk_function::drop_stolen_item );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::player_weapon_away ) ) {
        set_character_npc_effect( &talk_function::player_weapon_away,
                                  dialogue_consequence::helpless );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::player_weapon_drop ) ) {
        set_character_npc_effect( &talk_function::player_weapon_drop,
                                  dialogue_consequence::helpless );
        return;
    }
    if( ptr == static_cast < talkfunction_ptr >( &talk_function::lead_to_safety ) ) {
        set_character_npc_effect( &talk_function::lead_to_safety );
        return;
    }
    if( ptr == &talk_function::select_vehicle_part_service ||
        ptr == static_cast < talkfunction_ptr >( &talk_function::barber_beard ) ||
        ptr == static_cast < talkfunction_ptr >( &talk_function::barber_hair ) ||
        ptr == static_cast < talkfunction_ptr >( &talk_function::bionic_install ) ||
        ptr == &talk_function::bionic_install_allies ||
        ptr == static_cast < talkfunction_ptr >( &talk_function::bionic_remove ) ||
        ptr == &talk_function::bionic_remove_allies ||
        ptr == &talk_function::copy_npc_rules ||
        ptr == &talk_function::set_npc_pickup ||
        ptr == &talk_function::pick_style ||
        ptr == &talk_function::reveal_stats ||
        ptr == &talk_function::assign_camp ) {
        set_effect_consequence(
        talk_effect_fun_t( [ptr]( dialogue & d ) {
            Character *u = mission_dialogue::resolve_dialogue_character( d, false );
            npc *p = mission_dialogue::resolve_dialogue_npc( d, true );
            if( u == &get_avatar() && p != nullptr && d.has_beta ) {
                ptr( *p );
            }
        } ), dialogue_consequence::none );
        return;
    }
    talk_effect_fun_t npctalk_setter( ptr );
    dialogue_consequence response;
    if( ptr == &talk_function::hostile ) {
        response = dialogue_consequence::hostile;
    } else if( ptr == static_cast < talkfunction_ptr >( &talk_function::player_weapon_drop ) ||
               ptr == static_cast < talkfunction_ptr >( &talk_function::player_weapon_away ) ||
               ptr == &talk_function::start_mugging ) {
        response = dialogue_consequence::helpless;
    } else {
        response = dialogue_consequence::none;
    }
    set_effect_consequence( npctalk_setter, response );
}

talk_topic talk_effect_t::apply( dialogue &d ) const
{
    if( !mission_dialogue::participants_live( d ) ) {
        return talk_topic( "TALK_DONE" );
    }
    if( d.has_beta ) {
        // Need to get the selected mission value before effects are applied, because effects can remove the mission
        const mission *miss = d.actor( true )->selected_mission();
        const bool had_selected_mission = miss != nullptr;
        const int selected_mission_value = had_selected_mission ? miss->get_value() : 0;
        for( const talk_effect_fun_t &effect : effects ) {
            effect( d );
            if( !mission_dialogue::participants_live( d ) ) {
                return talk_topic( "TALK_DONE" );
            }
        }
        d.actor( true )->add_opinion( opinion );
        if( had_selected_mission &&
            ( mission_opinion.trust || mission_opinion.fear ||
              mission_opinion.value || mission_opinion.anger ) ) {
            const int m_value = d.actor( true )->cash_to_favor( selected_mission_value );
            npc_opinion op;
            op.trust = mission_opinion.trust ? m_value / mission_opinion.trust : 0;
            op.fear = mission_opinion.fear ? m_value / mission_opinion.fear : 0;
            op.value = mission_opinion.value ? m_value / mission_opinion.value : 0;
            op.anger = mission_opinion.anger ? m_value / mission_opinion.anger : 0;
            d.actor( true )->add_opinion( op );
        }
        if( d.actor( true )->turned_hostile() ) {
            d.actor( true )->make_angry();
            return talk_topic( "TALK_DONE" );
        }
    } else {
        for( const talk_effect_fun_t &effect : effects ) {
            effect( d );
            if( !mission_dialogue::participants_live( d ) ) {
                return talk_topic( "TALK_DONE" );
            }
        }
    }

    return next_topic;
}

void talk_effect_t::update_missions( dialogue &d )
{
    auto &ma = d.missions_assigned;
    ma.clear();
    if( !mission_dialogue::participants_live( d ) ) {
        return;
    }
    if( d.has_beta ) {
        const character_id owner_id =
            ( d.has_alpha && d.const_actor( false )->get_const_character() != nullptr )
            ? d.const_actor( false )->getID()
            : character_id();
        // Update the missions we can talk about (must only be current, non-complete ones)
        if( owner_id.is_valid() ) {
            for( mission *&mission : d.actor( true )->assigned_missions() ) {
                if( mission != nullptr && mission->get_assigned_player_id() == owner_id ) {
                    ma.push_back( mission );
                }
            }
        }
        d.actor( true )->update_missions( ma );
    }
}

talk_effect_t::talk_effect_t( const JsonObject &jo, const std::string &member_name,
                              std::string_view src )
{
    load_effect( jo, member_name, src );
    if( jo.has_object( "topic" ) ) {
        next_topic = load_inline_topic( jo.get_object( "topic" ), src );
    } else if( jo.has_string( "topic" ) ) {
        next_topic = talk_topic( jo.get_string( "topic" ) );
    }
}

static const
std::vector < sub_effect_parser >
parsers = {
    { "u_add_effect", "npc_add_effect", jarg::member, &talk_effect_fun::f_add_effect },
    { "u_lose_effect", "npc_lose_effect", jarg::member, &talk_effect_fun::f_remove_effect },
    { "u_add_var", "npc_add_var", jarg::string, &talk_effect_fun::f_add_var },
    { "u_lose_var", "npc_lose_var", jarg::string, &talk_effect_fun::f_remove_var },
    { "u_add_trait", "npc_add_trait", jarg::member, &talk_effect_fun::f_add_trait },
    { "u_lose_trait", "npc_lose_trait", jarg::member, &talk_effect_fun::f_remove_trait },
    { "u_lose_category", "npc_lose_category", jarg::member, &talk_effect_fun::f_remove_category },
    { "u_lose_mutation_type", "npc_lose_mutation_type", jarg::member, &talk_effect_fun::f_remove_mutation_type },
    { "u_deactivate_trait", "npc_deactivate_trait", jarg::member, &talk_effect_fun::f_deactivate_trait },
    { "u_activate_trait", "npc_activate_trait", jarg::member, &talk_effect_fun::f_activate_trait },
    { "u_mutate", "npc_mutate", jarg::member | jarg::array, &talk_effect_fun::f_mutate },
    { "u_mutate_category", "npc_mutate_category", jarg::member, &talk_effect_fun::f_mutate_category },
    { "u_mutate_towards", "npc_mutate_towards", jarg::member, &talk_effect_fun::f_mutate_towards},
    { "u_set_trait_purifiability", "npc_set_trait_purifiability", jarg::member, &talk_effect_fun::f_set_trait_purifiability},
    { "u_learn_martial_art", "npc_learn_martial_art", jarg::member, &talk_effect_fun::f_learn_martial_art },
    { "u_forget_martial_art", "npc_forget_martial_art", jarg::member, &talk_effect_fun::f_forget_martial_art },
    { "u_location_variable", "npc_location_variable", jarg::object, &talk_effect_fun::f_location_variable },
    { "dimension_name", jarg::object, &talk_effect_fun::f_dimension_name },
    { "u_transform_radius", "npc_transform_radius", jarg::member | jarg::array, &talk_effect_fun::f_transform_radius },
    { "u_explosion", "npc_explosion", jarg::member, &talk_effect_fun::f_explosion },
    { "u_query_tile", "npc_query_tile", jarg::member, &talk_effect_fun::f_query_tile },
    { "u_query_omt", "npc_query_omt", jarg::member, &talk_effect_fun::f_query_omt },
    { "u_choose_adjacent_highlight", "npc_choose_adjacent_highlight", jarg::member, &talk_effect_fun::f_choose_adjacent_highlight },
    { "u_set_goal", "npc_set_goal", jarg::member, &talk_effect_fun::f_npc_goal },
    { "u_set_guard_pos", "npc_set_guard_pos", jarg::member, &talk_effect_fun::f_guard_pos },
    { "u_level_spell_class", "npc_level_spell_class", jarg::member, &talk_effect_fun::f_level_spell_class },
    { "u_learn_recipe", "npc_learn_recipe", jarg::member, &talk_effect_fun::f_learn_recipe },
    { "u_forget_recipe", "npc_forget_recipe", jarg::member, &talk_effect_fun::f_forget_recipe },
    { "u_message", "npc_message", jarg::member, &talk_effect_fun::f_message },
    { "u_add_wet", "npc_add_wet", jarg::member | jarg::array, &talk_effect_fun::f_add_wet },
    { "u_assign_activity", "npc_assign_activity", jarg::member, &talk_effect_fun::f_assign_activity },
    { "u_make_sound", "npc_make_sound", jarg::member, &talk_effect_fun::f_make_sound },
    { "u_run_npc_eocs", "npc_run_npc_eocs", jarg::array, &talk_effect_fun::f_run_npc_eocs },
    { "u_run_monster_eocs", "npc_run_monster_eocs", jarg::array, &talk_effect_fun::f_run_monster_eocs },
    { "u_run_vehicle_eocs", "npc_run_vehicle_eocs", jarg::array, &talk_effect_fun::f_run_vehicle_eocs },
    { "u_run_fixed_zone_eocs", "npc_run_fixed_zone_eocs", jarg::array, &talk_effect_fun::f_run_fixed_zone_eocs },
    { "u_run_inv_eocs", "npc_run_inv_eocs", jarg::member, &talk_effect_fun::f_run_inv_eocs },
    { "u_roll_remainder", "npc_roll_remainder", jarg::member, &talk_effect_fun::f_roll_remainder },
    { "u_set_fac_relation", "npc_set_fac_relation", jarg::member, &talk_effect_fun::f_set_fac_relation },
    { "u_add_morale", "npc_add_morale", jarg::member, &talk_effect_fun::f_add_morale },
    { "u_lose_morale", "npc_lose_morale", jarg::member, &talk_effect_fun::f_lose_morale },
    { "u_add_addiction", "npc_add_addiction", jarg::member, &talk_effect_fun::f_add_addiction },
    { "u_lose_addiction", "npc_lose_addiction", jarg::member, &talk_effect_fun::f_lose_addiction },
    { "u_fall_asleep", "npc_fall_asleep", jarg::member | jarg::array, &talk_effect_fun::f_fall_asleep },
    { "u_heal_all", "npc_heal_all", jarg::member | jarg::array, &talk_effect_fun::f_heal_all },
    { "u_hurt_all", "npc_hurt_all", jarg::member | jarg::array, &talk_effect_fun::f_hurt_all },
    { "u_fill_stomach", "npc_fill_stomach", jarg::member | jarg::array, &talk_effect_fun::f_fill_stomach },
    { "u_marlossify", "npc_marlossify", jarg::object, &talk_effect_fun::f_marlossify_location },
    { "u_add_memorial", "npc_add_memorial", jarg::member, &talk_effect_fun::f_add_memorial },
    { "u_add_bionic", "npc_add_bionic", jarg::member, &talk_effect_fun::f_add_bionic },
    { "u_lose_bionic", "npc_lose_bionic", jarg::member, &talk_effect_fun::f_lose_bionic },
    { "u_attack", "npc_attack", jarg::member, &talk_effect_fun::f_attack },
    { "u_die", "npc_die", jarg::object, &talk_effect_fun::f_die_advanced},
    { "u_spawn_monster", "npc_spawn_monster", jarg::member, &talk_effect_fun::f_spawn_monster },
    { "u_spawn_npc", "npc_spawn_npc", jarg::member, &talk_effect_fun::f_spawn_npc },
    { "set_trap", jarg::member, &talk_effect_fun::f_set_trap },
    { "set_terrain", jarg::member, &talk_effect_fun::f_set_terrain },
    { "set_furniture", jarg::member, &talk_effect_fun::f_set_furniture },
    { "u_set_field", "npc_set_field", jarg::member, &talk_effect_fun::f_field },
    { "u_emit", "npc_emit", jarg::member, &talk_effect_fun::f_emit },
    { "u_teleport", "npc_teleport", jarg::object, &talk_effect_fun::f_teleport },
    { "u_travel_to_dimension", jarg::member, &talk_effect_fun::f_travel_to_dimension},
    { "u_set_flag", "npc_set_flag", jarg::member, &talk_effect_fun::f_set_flag },
    { "u_unset_flag", "npc_unset_flag", jarg::member, &talk_effect_fun::f_unset_flag },
    { "u_set_fault", "npc_set_fault", jarg::member, &talk_effect_fun::f_set_fault },
    { "u_set_random_fault_of_type", "npc_set_random_fault_of_type", jarg::member, &talk_effect_fun::f_set_random_fault_of_type },
    { "u_activate", "npc_activate", jarg::member, &talk_effect_fun::f_activate },
    { "u_consume_item", "npc_consume_item", jarg::member, &talk_effect_fun::f_consume_item },
    { "u_consume_item_sum", "npc_consume_item_sum", jarg::array, &talk_effect_fun::f_consume_item_sum },
    { "u_remove_item_with", "npc_remove_item_with", jarg::member, &talk_effect_fun::f_remove_item_with },
    { "u_bulk_trade_accept", "npc_bulk_trade_accept", jarg::member, &talk_effect_fun::f_bulk_trade_accept },
    { "u_deal_damage", "npc_deal_damage", jarg::member, &talk_effect_fun::f_deal_damage },
    { "u_bulk_donate", "npc_bulk_donate", jarg::member, &talk_effect_fun::f_bulk_trade_accept },
    { "u_cast_spell", "npc_cast_spell", jarg::member, &talk_effect_fun::f_cast_spell },
    { "u_map_run_eocs", "npc_map_run_eocs", jarg::member, &talk_effect_fun::f_map_run_eocs },
    { "u_map_run_item_eocs", "npc_map_run_item_eocs", jarg::member, &talk_effect_fun::f_map_run_item_eocs },
    { "u_pickup_items", "npc_pickup_items", jarg::object, &talk_effect_fun::f_pickup_items },
    { "companion_mission", jarg::string, &talk_effect_fun::f_companion_mission },
    { "copy_var", jarg::member, &talk_effect_fun::f_copy_var },
    { "sample_range", jarg::object, &talk_effect_fun::f_sample_range },
    { "reveal_map", jarg::object, &talk_effect_fun::f_reveal_map },
    { "reveal_route", jarg::object, &talk_effect_fun::f_reveal_route },
    { "closest_city", jarg::object, &talk_effect_fun::f_closest_city },
    { "u_spend_cash", jarg::member | jarg::array, &talk_effect_fun::f_u_spend_cash },
    { "npc_change_faction", jarg::member, &talk_effect_fun::f_npc_change_faction },
    { "npc_change_class", jarg::member, &talk_effect_fun::f_npc_change_class },
    { "u_faction_rep", jarg::member | jarg::array, &talk_effect_fun::f_change_faction_rep },
    { "add_mission", jarg::member, &talk_effect_fun::f_add_mission },
    { "u_sell_item", jarg::member, &talk_effect_fun::f_u_sell_item },
    { "u_buy_item", jarg::member, &talk_effect_fun::f_u_buy_item },
    { "quote_npc_trade_item", jarg::member, &talk_effect_fun::f_quote_npc_trade_item },
    { "u_spawn_item", jarg::member, &talk_effect_fun::f_spawn_item },
    { "u_pick_bodypart", "npc_pick_bodypart", jarg::member, &talk_effect_fun::f_pick_bodypart },
    { "u_add_wound", "npc_add_wound", jarg::member, &talk_effect_fun::f_add_wound },
    { "u_remove_wound", "npc_remove_wound", jarg::member, &talk_effect_fun::f_remove_wound },
    { "u_recalculate_enchantment_cache", "npc_recalculate_enchantment_cache", jarg::member, &talk_effect_fun::f_recalculate_enchantment_cache },
    { "toggle_npc_rule", jarg::member, &talk_effect_fun::f_toggle_npc_rule },
    { "set_npc_rule", jarg::member, &talk_effect_fun::f_set_npc_rule },
    { "clear_npc_rule", jarg::member, &talk_effect_fun::f_clear_npc_rule },
    { "set_npc_engagement_rule", jarg::member, &talk_effect_fun::f_npc_engagement_rule },
    { "set_npc_aim_rule", jarg::member, &talk_effect_fun::f_npc_aim_rule },
    { "set_npc_cbm_reserve_rule", jarg::member, &talk_effect_fun::f_npc_cbm_reserve_rule },
    { "set_npc_cbm_recharge_rule", jarg::member, &talk_effect_fun::f_npc_cbm_recharge_rule },
    { "map_spawn_item", jarg::member, &talk_effect_fun::f_spawn_item },
    { "clear_dimension", jarg::member, &talk_effect_fun::f_clear_dimension },
    { "mapgen_update", jarg::member, &talk_effect_fun::f_mapgen_update },
    { "alter_timed_events", jarg::member, &talk_effect_fun::f_alter_timed_events },
    { "revert_location", jarg::member, &talk_effect_fun::f_revert_location },
    { "copy_location", jarg::member, &talk_effect_fun::f_copy_location },
    { "place_override", jarg::member, &talk_effect_fun::f_place_override },
    { "transform_line", jarg::member, &talk_effect_fun::f_transform_line },
    { "location_variable_adjust", jarg::member, &talk_effect_fun::f_location_variable_adjust },
    { "u_buy_monster", jarg::member, &talk_effect_fun::f_u_buy_monster },
    { "u_add_faction_trust", jarg::member | jarg::array, &talk_effect_fun::f_add_faction_trust },
    { "npc_first_topic", jarg::member, &talk_effect_fun::f_npc_first_topic },
    { "sound_effect", jarg::member, &talk_effect_fun::f_sound_effect },
    { "give_achievement", jarg::member, &talk_effect_fun::f_give_achievment },
    { "assign_mission", jarg::member, &talk_effect_fun::f_assign_mission },
    { "finish_mission", jarg::member, &talk_effect_fun::f_finish_mission },
    { "remove_active_mission", jarg::member, &talk_effect_fun::f_remove_active_mission },
    { "offer_mission", jarg::array | jarg::string, &talk_effect_fun::f_offer_mission },
    { "run_eocs", jarg::member | jarg::array, &talk_effect_fun::f_run_eocs },
    { "run_eoc_selector", jarg::member, &talk_effect_fun::f_run_eoc_selector },
    { "weighted_list_eocs", jarg::array, &talk_effect_fun::f_weighted_list_eocs },
    { "if", jarg::member, &talk_effect_fun::f_if },
    { "switch", jarg::member, &talk_effect_fun::f_switch },
    { "foreach", jarg::string, &talk_effect_fun::f_foreach },
    { "math", jarg::array, &talk_effect_fun::f_math },
    { "custom_light_level", jarg::member | jarg::array, &talk_effect_fun::f_custom_light_level },
    { "mirror_coordinates", jarg::member, &talk_effect_fun::f_mirror_coordinates },
    { "u_knockback", "npc_knockback", jarg::member, &talk_effect_fun::f_knockback },
    { "give_equipment", jarg::object, &talk_effect_fun::f_give_equipment },
    { "set_string_var", jarg::member | jarg::array, &talk_effect_fun::f_set_string_var },
    { "set_condition", jarg::member, &talk_effect_fun::f_set_condition },
    { "set_item_category_spawn_rates", jarg::member | jarg::array, &talk_effect_fun::f_set_item_category_spawn_rates },
    { "open_dialogue", jarg::member, &talk_effect_fun::f_open_dialogue },
    { "take_control", jarg::member, &talk_effect_fun::f_take_control },
    { "trigger_event", jarg::member, &talk_effect_fun::f_trigger_event },
    { "add_debt", jarg::array, &talk_effect_fun::f_add_debt },
    { "u_set_talker", "npc_set_talker", jarg::member, &talk_effect_fun::f_set_talker },
    { "turn_cost", jarg::member, &talk_effect_fun::f_turn_cost },
    { "transform_item", jarg::member, &talk_effect_fun::f_transform_item },
    { "signal_hordes", jarg::member, &talk_effect_fun::f_signal_hordes },
    { "set_browsed", jarg::member, &talk_effect_fun::f_set_browsed },
    // since parser checks all effects in order, having "message" field in any another effect (like in f_roll_remainder)
    // would cause parser to think it's a "message" effect
    { "message", "message", jarg::member, &talk_effect_fun::f_message },
};

void talk_effect_t::parse_sub_effect( const JsonObject &jo, std::string_view src )
{
    for( const sub_effect_parser &p : parsers ) {
        if( p.has_beta ) {
            if( p.check( jo ) ) {
                set_effect( p.f( jo, p.key_alpha, src, false ) );
                return;
            } else if( p.check( jo, true ) ) {
                set_effect( p.f( jo, p.key_beta, src, true ) );
                return;
            }
        } else if( p.check( jo ) ) {
            set_effect( p.f( jo, p.key_alpha, src, false ) );
            return;
        }
    }
    jo.throw_error( "invalid sub effect syntax: " + jo.str() );
}

void talk_effect_t::parse_string_effect( const std::string &effect_id, const JsonObject &jo,
        std::string_view src )
{
    if( effect_id == "assign_mission" ) {
        set_effect( &talk_function::assign_mission );
        return;
    }
    if( effect_id == "mission_success" ) {
        set_effect( &talk_function::mission_success );
        return;
    }
    if( effect_id == "mission_failure" ) {
        set_effect( &talk_function::mission_failure );
        return;
    }
    if( effect_id == "clear_mission" ) {
        set_effect( &talk_function::clear_mission );
        return;
    }
    if( effect_id == "mission_reward" ) {
        set_effect( &talk_function::mission_reward );
        return;
    }
    static const std::unordered_map < std::string, void( * )( npc & ) > static_functions_map = {
        {
#define WRAP( function ) { #function, &talk_function::function }
            WRAP( assign_mission ),
            WRAP( mission_success ),
            WRAP( mission_failure ),
            WRAP( clear_mission ),
            WRAP( mission_reward ),
            WRAP( start_trade ),
            WRAP( sort_loot ),
            WRAP( find_mount ),
            WRAP( dismount ),
            WRAP( do_chop_plank ),
            WRAP( do_vehicle_deconstruct ),
            WRAP( do_vehicle_repair ),
            WRAP( select_vehicle_part_service ),
            WRAP( quote_vehicle_full_repair ),
            WRAP( start_vehicle_full_repair ),
            WRAP( do_chop_trees ),
            WRAP( do_fishing ),
            WRAP( do_construction ),
            WRAP( do_mining ),
            WRAP( do_mopping ),
            WRAP( do_read ),
            WRAP( do_eread ),
            WRAP( do_read_repeatedly ),
            WRAP( do_study ),
            WRAP( do_craft ),
            WRAP( do_butcher ),
            WRAP( do_farming ),
            WRAP( assign_guard ),
            WRAP( assign_camp ),
            WRAP( abandon_camp ),
            WRAP( stop_guard ),
            WRAP( return_to_camp_duties ),
            WRAP( start_camp ),
            WRAP( buy_cow ),
            WRAP( buy_chicken ),
            WRAP( buy_horse ),
            WRAP( basecamp_mission ),
            WRAP( wake_up ),
            WRAP( reveal_stats ),
            WRAP( end_conversation ),
            WRAP( insult_combat ),
            WRAP( give_equipment ),
            WRAP( lesser_give_aid ),
            WRAP( lesser_give_all_aid ),
            WRAP( give_aid ),
            WRAP( give_all_aid ),
            WRAP( barber_beard ),
            WRAP( barber_hair ),
            WRAP( buy_haircut ),
            WRAP( buy_shave ),
            WRAP( morale_chat_activity ),
            WRAP( bionic_install ),
            WRAP( bionic_install_allies ),
            WRAP( bionic_remove ),
            WRAP( bionic_remove_allies ),
            WRAP( repair_bionic_limbs ),
            WRAP( drop_items_in_place ),
            WRAP( follow ),
            WRAP( follow_only ),
            WRAP( deny_follow ),
            WRAP( deny_lead ),
            WRAP( deny_equipment ),
            WRAP( deny_train ),
            WRAP( deny_personal_info ),
            WRAP( hostile ),
            WRAP( flee ),
            WRAP( leave ),
            WRAP( stop_following ),
            WRAP( revert_activity ),
            WRAP( goto_location ),
            WRAP( stranger_neutral ),
            WRAP( start_mugging ),
            WRAP( player_leaving ),
            WRAP( drop_weapon ),
            WRAP( drop_stolen_item ),
            WRAP( remove_stolen_status ),
            WRAP( player_weapon_away ),
            WRAP( player_weapon_drop ),
            WRAP( lead_to_safety ),
            WRAP( start_training ),
            WRAP( start_training_npc ),
            WRAP( start_training_seminar ),
            WRAP( copy_npc_rules ),
            WRAP( set_npc_pickup ),
            WRAP( npc_thankful ),
            WRAP( clear_overrides ),
            WRAP( pick_style ),
            WRAP( do_disassembly ),
            WRAP( distribute_food_auto ),
            WRAP( nothing )
#undef WRAP
        }
    };
    const auto iter = static_functions_map.find( effect_id );
    if( iter != static_functions_map.end() ) {
        set_effect( iter->second );
        return;
    }

    if( effect_id == "u_bulk_trade_accept" || effect_id == "npc_bulk_trade_accept" ||
        effect_id == "u_bulk_donate" || effect_id == "npc_bulk_donate" ) {
        bool is_npc = effect_id == "npc_bulk_trade_accept" || effect_id == "npc_bulk_donate";
        set_effect( talk_effect_fun_t( talk_effect_fun::f_bulk_trade_accept( jo, effect_id, src,
                is_npc ) ) );
        return;
    }

    if( effect_id == "lightning" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_lightning() ) );
        return;
    }

    if( effect_id == "u_vomit" || effect_id == "npc_vomit" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_vomit( effect_id == "npc_vomit" ) ) );
        return;
    }

    if( effect_id == "u_marlossify" || effect_id == "npc_marlossify" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_marlossify( effect_id == "npc_marlossify" ) ) );
        return;
    }

    if( effect_id == "u_die" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_die( false ) ) );
        return;
    }

    if( effect_id == "npc_die" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_die( true ) ) );
        return;
    }

    if( effect_id == "u_cancel_activity" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_cancel_activity( false ) ) );
        return;
    }

    if( effect_id == "npc_cancel_activity" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_cancel_activity( true ) ) );
        return;
    }


    if( effect_id == "u_prevent_death" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_prevent_death( false ) ) );
        return;
    }

    if( effect_id == "npc_prevent_death" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_prevent_death( true ) ) );
        return;
    }

    if( effect_id == "next_weather" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_next_weather() ) );
        return;
    }

    if( effect_id == "npc_gets_item" || effect_id == "npc_gets_item_to_use" ) {
        bool to_use = effect_id == "npc_gets_item_to_use";
        set_effect( talk_effect_fun_t( talk_effect_fun::f_npc_gets_item( to_use ) ) );
        return;
    }

    if( effect_id == "u_ranged_attack" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_ranged_attack( false ) ) );
        return;
    }

    if( effect_id == "npc_ranged_attack" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_ranged_attack( true ) ) );
        return;
    }

    if( effect_id == "open_dialogue" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_open_dialogue( jo, "", src ) ) );
        return;
    }
    if( effect_id == "take_control" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_take_control( jo, "", src ) ) );
        return;
    }
    if( effect_id == "take_control_menu" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_take_control_menu() ) );
        return;
    }
    if( effect_id == "u_make_radio_representative" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_make_radio_representative( false ) ) );
        return;
    }
    if( effect_id == "npc_make_radio_representative" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_make_radio_representative( true ) ) );
        return;
    }
    if( effect_id == "u_wants_to_talk" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_wants_to_talk( false ) ) );
        return;
    }
    if( effect_id == "npc_wants_to_talk" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_wants_to_talk( true ) ) );
        return;
    }
    if( effect_id == "npc_rules_menu" ) {
        set_effect( talk_effect_fun_t( talk_effect_fun::f_npc_rules_menu() ) );
        return;
    }
    jo.throw_error_at( effect_id, "unknown effect string" );
}

void talk_effect_t::load_effect( const JsonObject &jo, const std::string &member_name,
                                 std::string_view src )
{
    if( jo.has_member( "opinion" ) ) {
        JsonValue jv = jo.get_member( "opinion" );
        // Same format as when saving a game (-:
        opinion.deserialize( jv );
    }
    if( jo.has_member( "mission_opinion" ) ) {
        JsonValue jv = jo.get_member( "mission_opinion" );
        // Same format as when saving a game (-:
        mission_opinion.deserialize( jv );
    }
    if( !jo.has_member( member_name ) ) {
        return;
    } else if( jo.has_string( member_name ) ) {
        const std::string type = jo.get_string( member_name );
        parse_string_effect( type, jo, src );
    } else if( jo.has_object( member_name ) ) {
        JsonObject sub_effect = jo.get_object( member_name );
        parse_sub_effect( sub_effect, src );
    } else if( jo.has_array( member_name ) ) {
        for( const JsonValue entry : jo.get_array( member_name ) ) {
            if( entry.test_string() ) {
                const std::string type = entry.get_string();
                parse_string_effect( type, jo, src );
            } else if( entry.test_object() ) {
                JsonObject sub_effect = entry.get_object();
                parse_sub_effect( sub_effect, src );
            } else {
                jo.throw_error_at( member_name, "invalid effect array syntax" );
            }
        }
    } else {
        jo.throw_error_at( member_name, "invalid effect syntax" );
    }
}
