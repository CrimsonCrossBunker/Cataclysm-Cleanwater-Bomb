#include "domains/systems/cata_assert.h"
#include "dialogue_internal.h"
#include "domains/character/player_session_state.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/missions/mission.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

using namespace ccb::internal::dialogue_split;

talk_effect_fun_t::talk_effect_fun_t( const talkfunction_ptr &ptr )
{
    function = [ptr]( dialogue const & d ) {
        if( d.actor( true )->get_npc() ) {
            ptr( *d.actor( true )->get_npc() );
        }
    };
}

talk_effect_fun_t::talk_effect_fun_t( const std::function < void( npc &p ) > &ptr )
{
    function = [ptr]( dialogue const & d ) {
        if( d.actor( true )->get_npc() ) {
            ptr( *d.actor( true )->get_npc() );
        }
    };
}

talk_effect_fun_t::talk_effect_fun_t( func &&fun )
{
    function = fun;
}

talk_effect_fun_t::likely_rewards_t &talk_effect_fun_t::get_likely_rewards()
{
    return likely_rewards;
}

talk_effect_fun_t::func dialogue_action::clear_actor_value( bool is_npc, std::string var_name )
{
    return [is_npc, var_name]( dialogue const & d ) {
        d.actor( is_npc )->remove_value( var_name );
    };
}

talk_effect_fun_t::func dialogue_action::assign_mission( str_or_var mission_name,
        dbl_or_var deadline )
{
    return [mission_name, deadline]( dialogue & d ) {
        Character *player_character = mission_dialogue::resolve_dialogue_character( d, false );
        if( player_character == nullptr ) {
            return;
        }
        const character_action_guard player_guard( *player_character );
        if( !player_guard ) {
            return;
        }
        const mission_type_id mission_type( mission_name.evaluate( d ) );
        if( !mission_type.is_valid() ) {
            return;
        }
        ccb::sim::WorldRuntime *const rt = d.world();
        cata_assert( rt != nullptr && rt->missions() != nullptr );
        mission *new_mission = rt->missions()->reserve_new( mission_type, character_id() );
        if( new_mission == nullptr ) {
            return;
        }
        const mission_dialogue::mission_selection_identity identity =
            mission_dialogue::identify_mission( new_mission );
        new_mission->assign( *player_character );
        if( !player_guard ) {
            return;
        }
        mission *live_mission = ccb::internal::dialogue_split::resolve_live_mission(
                                    d.world(), identity );
        if( live_mission == nullptr ||
            live_mission->get_assigned_player_id() != player_character->getID() ) {
            return;
        }
        // mission::assign assigns the type's deadline (which is often 0!), so if we want our specific
        // deadline to be kept, it must always be done after assignment
        const double deadline_dbl = deadline.evaluate( d );
        if( deadline_dbl ) {
            live_mission->set_deadline( calendar::turn_zero + time_duration::from_turns( deadline_dbl ) );
        }
    };
}

talk_effect_fun_t::func dialogue_action::offer_mission( str_or_var mission_id )
{
    return [mission_id]( dialogue & d ) {
        mission_dialogue::add_mission_for_dialogue(
            d, mission_type_id( mission_id.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func dialogue_action::finish_mission( str_or_var mission_name, bool success,
        std::optional<int> step )
{
    return [mission_name, success, step]( dialogue & d ) {
        mission_dialogue::finish_mission_by_type_for_dialogue(
            d, mission_type_id( mission_name.evaluate( d ) ),
            success, step.value_or( -1 ) );
    };
}

talk_effect_fun_t::func dialogue_action::set_first_topic( str_or_var chat_topic )
{
    return [chat_topic]( dialogue const & d ) {
        d.actor( true )->set_first_topic( chat_topic.evaluate( d ) );
    };
}

talk_effect_fun_t::func dialogue_action::adjust_faction_trust( dbl_or_var dov )
{
    return [dov]( dialogue & d ) {
        d.actor( true )->get_faction()->trusts_u += dov.evaluate( d );
    };
}

talk_effect_fun_t::func dialogue_action::add_effect( bool is_npc, str_or_var new_effect,
        duration_or_var dov_duration,
        str_or_var target, bool permanent, bool force, dbl_or_var dov_intensity )
{
    return [is_npc, new_effect, dov_duration, target, permanent, force,
            dov_intensity]( dialogue & d ) {
        d.actor( is_npc )->add_effect( efftype_id( new_effect.evaluate( d ) ),
                                       dov_duration.evaluate( d ),
                                       target.evaluate( d ), permanent, force,
                                       dov_intensity.evaluate( d ) );
    };
}

talk_effect_fun_t::func dialogue_action::remove_effects( bool is_npc,
        std::vector<str_or_var> old_effects,
        str_or_var target )
{
    return [is_npc, old_effects, target]( dialogue const & d ) {
        if( target.evaluate( d ) == "ALL" ) {
            std::vector < bodypart_id > all_bprts = d.actor( is_npc )->get_all_body_parts(
                    get_body_part_flags::none );
            all_bprts.emplace_back( "bp_null" );
            for( const str_or_var &old_effect : old_effects ) {
                for( bodypart_id bp : all_bprts ) {
                    d.actor( is_npc )->remove_effect( efftype_id( old_effect.evaluate( d ) ), bp.id().c_str() );
                }
            }
        } else {
            for( const str_or_var &old_effect : old_effects ) {
                d.actor( is_npc )->remove_effect( efftype_id( old_effect.evaluate( d ) ), target.evaluate( d ) );
            }
        }
    };
}

talk_effect_fun_t::func dialogue_action::replace_mutation( bool is_npc, str_or_var new_trait,
        str_or_var new_variant )
{
    return [is_npc, new_trait, new_variant]( dialogue const & d ) {
        const trait_id trait = trait_id( new_trait.evaluate( d ) );
        const mutation_variant *variant = trait->variant( new_variant.evaluate( d ) );

        Character *guy = d.actor( is_npc )->get_character();
        if( !guy ) {
            debugmsg( "f_add_trait: No valid character." );
            return;
        }

        const auto &new_types = trait->types;

        for( const trait_id &existing : guy->get_mutations() ) {
            if( existing == trait ) {
                continue;
            }
            const auto &existing_types = existing->types;
            for( const std::string &t : existing_types ) {
                bool match = false;
                if constexpr( std::is_same_v < decltype( new_types ), const std::set < std::string> & > ) {
                    match = new_types.count( t ) > 0;
                } else {
                    match = new_types.find( t ) != new_types.end();
                }
                if( match ) {
                    guy->unset_mutation( existing );
                    break;
                }
            }
        }

        d.actor( is_npc )->set_mutation( trait, variant );
    };
}

talk_effect_fun_t::func dialogue_action::remove_items( bool is_npc, str_or_var item_name )
{
    return [is_npc, item_name]( dialogue const & d ) {
        itype_id item_id = itype_id( item_name.evaluate( d ) );
        d.actor( is_npc )->remove_items_with( [item_id]( const item & it ) {
            return it.typeId() == item_id;
        } );
    };
}

talk_effect_fun_t::func dialogue_action::set_ally_rule( str_or_var rule, bool enabled )
{
    return [rule = std::move( rule ), enabled]( dialogue const & d ) {
        if( enabled ) {
            d.actor( true )->set_ai_rule( "ally_rule", rule.evaluate( d ) );
        } else {
            d.actor( true )->clear_ai_rule( "ally_rule", rule.evaluate( d ) );
        }
    };
}

std::function<bool( dialogue & )> dialogue_action::purchase_pet( str_or_var monster_type,
        dbl_or_var cost,
        dbl_or_var count, bool pacified, translation_or_var name )
{
    return [monster_type, cost, count, pacified, name]( dialogue & d ) {
        const mtype_id type( monster_type.evaluate( d ) );
        const translation pet_name = no_translation( name.evaluate( d ).translated() );
        return d.actor( false )->buy_monster( *d.actor( true ), type, cost.evaluate( d ),
                                              count.evaluate( d ), pacified, pet_name );
    };
}

std::function<bool( dialogue & )> dialogue_action::transfer_items( str_or_var item_name,
        dbl_or_var count,
        dbl_or_var cost )
{
    return [item_name, cost, count]( dialogue & d ) {
        int current_count = count.evaluate( d );
        itype_id current_item_name = itype_id( item_name.evaluate( d ) );
        Character *alpha = mission_dialogue::resolve_dialogue_character( d, false );
        ccb::sim::WorldRuntime *const rt =
            ( alpha != nullptr && alpha->world() != nullptr ) ? alpha->world() : d.world();
        const bool is_local_avatar =
            alpha != nullptr && rt != nullptr && rt->primary_avatar() != nullptr &&
            alpha == &rt->u();
        if( item::count_by_charges( current_item_name ) &&
            d.actor( false )->has_charges( current_item_name, current_count ) ) {
            for( item &it : d.actor( false )->use_charges( current_item_name, current_count ) ) {
                it.set_owner( d.actor( true )->get_faction()->id );
                d.actor( true )->i_add( it );
            }
        } else if( d.actor( false )->has_amount( current_item_name, current_count ) ) {
            for( item &it : d.actor( false )->use_amount( current_item_name, current_count ) ) {
                it.set_owner( d.actor( true )->get_faction()->id );
                d.actor( true )->i_add( it );
            }
        } else {
            if( is_local_avatar ) {
                //~ %1$s is a translated item name
                notify_or_popup_dialogue( d.world(), "npctalk::transfer_items",
                                          string_format( _( "You don't have a %1$s!" ),
                                                  item::nname( current_item_name ) ) );
            }
            return false;
        }
        if( is_local_avatar ) {
            if( current_count == 1 ) {
                //~ %1%s is the NPC name, %2$s is an item
                notify_or_popup_dialogue( d.world(), "npctalk::transfer_items",
                                          string_format( _( "You give %1$s a %2$s." ), d.actor( true )->disp_name(),
                                                  item::nname( current_item_name ) ) );
            } else {
                //~ %1%s is the NPC name, %2$d is a number of items, %3$s are items
                notify_or_popup_dialogue( d.world(), "npctalk::transfer_items",
                                          string_format( _( "You give %1$s %2$d %3$s." ), d.actor( true )->disp_name(),
                                                  current_count, item::nname( current_item_name, current_count ) ) );
            }
        }
        d.actor( true )->add_debt( cost.evaluate( d ) );
        return true;
    };
}

namespace ccb::internal::dialogue_split
{
talk_effect_fun_t::func apply_dialogue_map_update( mission_target_params target_params,
        std::vector<str_or_var> update_ids, std::optional<var_info> target_var,
        duration_or_var dov_time_in_future, str_or_var key )
{
    return [target_params, update_ids, target_var, dov_time_in_future, key]( dialogue & d ) {
        tripoint_abs_omt omt_pos;
        if( target_var.has_value() ) {
            const tripoint_abs_ms abs_ms = read_var_value( *target_var, d ).tripoint();
            omt_pos = project_to < coords::omt > ( abs_ms );
        } else {
            mission_target_params update_params = target_params;
            if( d.has_beta ) {
                update_params.guy = d.actor( true )->get_npc();
            }
            omt_pos = mission_util::get_om_terrain_pos( update_params, d );
        }
        time_duration future = dov_time_in_future.evaluate( d );
        ccb::sim::WorldRuntime *const rt = d.world();
        cata_assert( rt != nullptr );
        if( future > 0_seconds ) {
            time_point tif = calendar::now( rt ) + future + 1_seconds;
            //Timed events happen before the player turn and eocs are during so we add a second here to sync them up using the same variable
            cata_assert( rt->timed_events() != nullptr );
            for( const str_or_var &mapgen_update_id : update_ids ) {
                rt->timed_events()->add(
                    timed_event_type::UPDATE_MAPGEN, tif, -1,
                    project_to < coords::ms > ( omt_pos ),
                    0, mapgen_update_id.evaluate( d ), key.evaluate( d ) );
            }

        } else {
            for( const str_or_var &mapgen_update_id : update_ids ) {
                run_mapgen_update_func( rt, update_mapgen_id( mapgen_update_id.evaluate( d ) ),
                                        omt_pos, {}, d.actor( d.has_beta )->selected_mission() );
                set_queued_points( *rt );
            }
            if( map *bubble = rt->primary_map() ) {
                bubble->invalidate_map_cache( omt_pos.z() );
            }
        }
    };
}
} // namespace ccb::internal::dialogue_split

talk_effect_fun_t::func dialogue_action::update_map( str_or_var update_id, str_or_var terrain )
{
    mission_target_params target;
    target.overmap_terrain = std::move( terrain );
    target.search_range = OMAPX * 3;
    return apply_dialogue_map_update( std::move( target ), { std::move( update_id ) },
                                      std::nullopt, duration_or_var( 0_turns ), {} );
}

talk_effect_fun_t::func dialogue_action::record_time( var_info target )
{
    return [target = std::move( target )]( dialogue & d ) {
        write_var_value( target.type, target.name, &d,
                         to_turns<double>( calendar::now( d.world() ) - calendar::turn_zero ) );
    };
}

talk_effect_fun_t::func dialogue_action::set_actor_value( bool is_npc, std::string key,
        std::vector<std::string> choices )
{
    return [is_npc, key = std::move( key ), choices = std::move( choices )]( dialogue & d ) {
        const std::string &value = choices[ccb::sim::random::range( d.world(),  0, choices.size() - 1 )];
        d.actor( is_npc )->set_value( key, value );
        ccb::sim::WorldRuntime *const rt = d.world();
        cata_assert( rt != nullptr && rt->events() != nullptr );
        rt->events()->send<event_type::u_var_changed>( key, value );
    };
}

talk_effect_fun_t::func dialogue_action::record_turn( bool is_npc, std::string key )
{
    return [is_npc, key = std::move( key )]( dialogue & d ) {
        d.actor( is_npc )->set_value( key, string_format( "%d",
                                      to_turn<int>( calendar::now( d.world() ) ) ) );
    };
}

static bool is_notify_player_recipient( const Character *actor )
{
    return actor != nullptr &&
           ( actor->script_actor_kind() == "avatar" ||
             actor->has_native_player_control() ||
             ( actor->world() != nullptr && actor->world()->controls() != nullptr &&
               actor->world()->controls()->controlled( *actor ) ) );
}

talk_effect_fun_t::func dialogue_action::notify_player( translation_or_var message,
        game_message_type severity )
{
    return [message = std::move( message ), severity]( const dialogue & d ) {
        Character *actor = d.actor( false )->get_character();
        if( is_notify_player_recipient( actor ) ) {
            std::string text = message.evaluate( d ).translated();
            expand_dialogue_variable_tags( text, d );
            ccb::sim::WorldRuntime *const rt =
                actor->world() != nullptr ? actor->world() : d.world();
            if( rt != nullptr && rt->primary_avatar() != nullptr && actor == &rt->player() ) {
                popup_dialogue_message( rt, text, PF_NONE );
            }
            actor->add_msg_if_player( severity, text );
        }
    };
}

std::function<bool( const dialogue & )> dialogue_action::open_conversation( str_or_var topic )
{
    return [topic = std::move( topic )]( const dialogue & d ) {
        const std::string actual_topic = topic.evaluate( d );
        Character *speaker = d.actor( false )->get_character();
        ccb::sim::WorldRuntime *const rt =
            ( speaker != nullptr && speaker->world() != nullptr ) ? speaker->world() : d.world();
        if( !speaker || rt == nullptr || rt->primary_avatar() == nullptr ||
            speaker != &rt->player() ) {
            return false;
        }
        Character &player_character = rt->u();
        if( actual_topic.empty() ) {
            ccb::domains::character::talk_to( player_character, d.actor( true )->clone() );
        } else {
            ccb::domains::character::talk_to(
                player_character, talker::create( std::vector<std::string> { actual_topic } ),
                false, false, true );
        }
        return true;
    };
}

template<typename Value>
static talk_effect_fun_t::func set_dialogue_string( var_info target, std::vector<Value> values,
        bool expand_tags )
{
    return [target = std::move( target ), values = std::move( values ), expand_tags]( dialogue & d ) {
        const auto chosen = values[ccb::sim::random::range( d.world(),  0,
                                                            values.size() - 1 )].evaluate( d );
        std::string value;
        if constexpr( std::is_same_v<Value, translation_or_var> ) {
            value = chosen.translated();
        } else {
            value = chosen;
        }
        if( expand_tags ) {
            expand_dialogue_variable_tags( value, d );
        }
        write_var_value( target.type, target.name, &d, value );
    };
}

talk_effect_fun_t::func dialogue_action::set_string( var_info target,
        std::vector<str_or_var> values, bool expand_tags )
{
    return set_dialogue_string( std::move( target ), std::move( values ), expand_tags );
}

talk_effect_fun_t::func dialogue_action::set_translated_string( var_info target,
        std::vector<translation_or_var> values, bool expand_tags )
{
    return set_dialogue_string( std::move( target ), std::move( values ), expand_tags );
}

talk_effect_fun_t dialogue_action::mission_item_reward( const std::string &id, int count,
        const std::string &container, bool group, bool preview )
{
    talk_effect_fun_t reward( [id, count, container, group]( dialogue & d ) {
        const tripoint_abs_ms pos = d.actor( false )->pos_abs();
        if( group ) {
            ccb::internal::dialogue_split::receive_item_group( item_group_id( id ), d, false, {}, true, pos );
        } else {
            ccb::internal::dialogue_split::receive_item( itype_id( id ), count, itype_id( container ), d,
                    false, {}, true,
                    pos );
        }
    } );
    if( preview ) {
        reward.get_likely_rewards().emplace_back( dbl_or_var( count ), str_or_var( id ) );
    }
    return reward;
}

void talk_effect_t::set_effect_consequence( const talk_effect_fun_t &fun,
        dialogue_consequence con )
{
    effects.push_back( fun );
    guaranteed_consequence = std::max( guaranteed_consequence, con );
}

void talk_effect_t::set_effect_consequence( const std::function < void( npc &p ) > &ptr,
        dialogue_consequence con )
{
    talk_effect_fun_t npctalk_setter( ptr );
    set_effect_consequence( npctalk_setter, con );
}

void talk_effect_t::set_effect( const talk_effect_fun_t &fun )
{
    effects.push_back( fun );
    guaranteed_consequence = std::max( guaranteed_consequence, dialogue_consequence::none );
}

void talk_effect_t::append_actions( const talk_effect_t &actions )
{
    effects.insert( effects.end(), actions.effects.begin(), actions.effects.end() );
    guaranteed_consequence = std::max( guaranteed_consequence, actions.guaranteed_consequence );
}

talk_effect_fun_t dialogue_action::give_equipment( const int allowance,
        std::vector<trial_mod> modifiers )
{
    return talk_effect_fun_t( [modifiers = std::move( modifiers ), allowance]( dialogue const & d ) {
        int debt = allowance;
        for( const trial_mod &this_mod : modifiers ) {
            if( this_mod.first == "TOTAL" ) {
                debt *= this_mod.second;
            } else {
                debt += parse_mod( d, this_mod.first, this_mod.second );
            }
        }
        if( npc *const p = d.actor( true )->get_npc() ) {
            if( Character *const u = mission_dialogue::resolve_dialogue_character( d, false ) ) {
                talk_function::give_equipment_allowance( *p, *u, debt );
            }
        }
    } );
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

namespace
{

void apply_builtin_effect_member( talk_effect_t &target, const JsonObject &jo,
                                  const std::string &member_name, std::string_view src )
{
    if( jo.has_string( member_name ) ) {
        const std::string type = jo.get_string( member_name );
        if( !dialogue_action::apply_builtin_action( target, type, src ) ) {
            jo.throw_error_at( member_name, "unsupported dialogue effect string" );
        }
        return;
    }
    if( !jo.has_array( member_name ) ) {
        jo.throw_error_at( member_name, "JSON object effects are retired; use Lua dialogue actions" );
    }
    for( const JsonValue entry : jo.get_array( member_name ) ) {
        if( !entry.test_string() ) {
            jo.throw_error_at( member_name, "JSON object effects are retired; use Lua dialogue actions" );
        }
        if( !dialogue_action::apply_builtin_action( target, entry.get_string(), src ) ) {
            jo.throw_error_at( member_name, "unsupported dialogue effect string" );
        }
    }
}

} // namespace

talk_effect_t::talk_effect_t( const JsonObject &jo, const std::string &member_name,
                              std::string_view src )
{
    if( jo.has_member( "opinion" ) ) {
        JsonValue jv = jo.get_member( "opinion" );
        opinion.deserialize( jv );
    }
    if( jo.has_member( "mission_opinion" ) ) {
        JsonValue jv = jo.get_member( "mission_opinion" );
        mission_opinion.deserialize( jv );
    }
    if( jo.has_member( member_name ) ) {
        apply_builtin_effect_member( *this, jo, member_name, src );
    }
    if( jo.has_object( "topic" ) ) {
        next_topic = load_inline_topic( jo.get_object( "topic" ), src );
    } else if( jo.has_string( "topic" ) ) {
        next_topic = talk_topic( jo.get_string( "topic" ) );
    }
}
