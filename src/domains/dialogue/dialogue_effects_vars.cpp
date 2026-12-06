#include "domains/systems/cata_assert.h"
#include "dialogue_internal.h"
#include "domains/systems/string_input_params.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"

namespace ccb::internal::dialogue_split::talk_effect_fun
{

talk_effect_fun_t::func f_add_var( const JsonObject &jo, std::string_view member,
                                   std::string_view, bool is_npc )
{
    const std::string var_name = get_talk_varname( jo, member );
    const bool time_check = jo.has_member( "time" ) && jo.get_bool( "time" );
    std::vector<std::string> choices = jo.get_string_array( "possible_values" );
    if( time_check ) {
        return ::dialogue_action::record_turn( is_npc, var_name );
    }
    if( choices.empty() ) {
        choices.push_back( jo.get_string( "value" ) );
    }
    return ::dialogue_action::set_actor_value( is_npc, var_name, std::move( choices ) );
}

talk_effect_fun_t::func f_remove_var( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc )
{
    const std::string var_name = get_talk_varname( jo, member );
    return ::dialogue_action::clear_actor_value( is_npc, var_name );
}

talk_effect_fun_t::func f_copy_var( const JsonObject &jo, std::string_view member,
                                    std::string_view /* src */ )
{
    var_info from = read_var_info( jo.get_member( member ) );
    var_info to = read_var_info( jo.get_member( "target_var" ) );

    return [from, to]( dialogue & d ) {
        diag_value const &fd = read_var_value( from, d );
        write_var_value( to.type, to.name, &d, fd );
    };
}

talk_effect_fun_t::func f_set_string_var( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    const bool i18n = jo.get_bool( "i18n", false );
    std::optional < string_input_params > input_params;
    if( jo.has_object( "string_input" ) ) {
        JsonObject input_obj = jo.get_object( "string_input" );
        input_params = string_input_params::parse_string_input_params( input_obj );
    }

    std::vector < str_or_var > str_vals;
    std::vector < translation_or_var > i18n_vals;
    if( jo.has_array( member ) ) {
        for( JsonValue value : jo.get_array( member ) ) {
            if( i18n ) {
                i18n_vals.emplace_back( get_translation_or_var( value, member ) );
            } else {
                str_vals.emplace_back( get_str_or_var( value, member ) );
            }
        }
    } else {
        if( i18n ) {
            i18n_vals.emplace_back( get_translation_or_var( jo.get_member( member ), member ) );
        } else {
            str_vals.emplace_back( get_str_or_var( jo.get_member( member ), member ) );
        }
    }
    bool parse = jo.get_bool( "parse_tags", false );
    var_info var = read_var_info( jo.get_member( "target_var" ) );
    if( !i18n && !input_params && !str_vals.empty() ) {
        return ::dialogue_action::set_string( std::move( var ), std::move( str_vals ), parse );
    }
    if( i18n && !input_params && !i18n_vals.empty() ) {
        return ::dialogue_action::set_translated_string( std::move( var ), std::move( i18n_vals ), parse );
    }
    return [i18n, input_params, str_vals, i18n_vals, var, parse]( dialogue & d ) {
        int index = ccb::sim::random::range( d.world(),  0,
                                             ( i18n ? i18n_vals.size() : str_vals.size() ) - 1 );
        std::string str =
            i18n ? i18n_vals[index].evaluate( d ).translated() : str_vals[index].evaluate( d );

        if( input_params.has_value() ) {
            string_var_input_params params;
            params.label = input_params.value().title ?
                           input_params.value().title->evaluate( d ).translated() : "";
            params.default_text = input_params.value().default_text ?
                                  input_params.value().default_text->evaluate( d ).translated() : "";
            params.description = input_params.value().description ?
                                 input_params.value().description->evaluate( d ).translated() : "";
            params.identifier = input_params.value().identifier ?
                                input_params.value().identifier->evaluate( d ) : "";
            params.width = input_params.value().width + static_cast<int>( params.label.size() );
            if( const std::optional<std::string> res = prompt_set_string_var( d.world(), params ) ) {
                str = *res;
            }
        }

        if( parse ) {
            expand_dialogue_variable_tags( str, d );
        }
        write_var_value( var.type, var.name, &d, str );
    };
}

talk_effect_fun_t::func f_sample_range( const JsonObject &jo, std::string_view member,
                                        std::string_view )
{
    JsonObject sample = jo.get_object( member );
    dbl_or_var count = get_dbl_or_var( sample, "count" );
    dbl_or_var min = get_dbl_or_var( sample, "min" );
    dbl_or_var max = get_dbl_or_var( sample, "max" );
    const bool replace = sample.get_bool( "replace", false );

    std::vector < var_info > target_vars;
    for( const JsonValue target : sample.get_array( "target_vars" ) ) {
        target_vars.push_back( read_var_info( target.get_object() ) );
    }
    if( target_vars.empty() ) {
        sample.throw_error( "sample_range target_vars must not be empty" );
    }

    return [count, min, max, replace, target_vars]( dialogue & d ) {
        int sample_count = static_cast < int >( std::round( count.evaluate( d ) ) );
        const int range_min = static_cast < int >( std::round( min.evaluate( d ) ) );
        const int range_max = static_cast < int >( std::round( max.evaluate( d ) ) );

        if( sample_count < 0 ) {
            debugmsg( "sample_range count must not be negative.  %s", d.get_callstack() );
            return;
        }
        if( range_min > range_max ) {
            debugmsg( "sample_range min must not be greater than max.  %s", d.get_callstack() );
            return;
        }

        const int population = range_max - range_min + 1;
        if( !replace && sample_count > population ) {
            debugmsg( "sample_range count is larger than the range without replacement.  %s",
                      d.get_callstack() );
            sample_count = population;
        }
        if( sample_count > static_cast < int >( target_vars.size() ) ) {
            debugmsg( "sample_range count is larger than target_vars.  %s", d.get_callstack() );
            sample_count = static_cast < int >( target_vars.size() );
        }

        std::vector < int > samples;
        samples.reserve( sample_count );
        if( replace ) {
            for( int i = 0; i < sample_count; ++i ) {
                samples.push_back( ccb::sim::random::range( d.world(),  range_min, range_max ) );
            }
        } else {
            std::vector < int > values;
            values.reserve( population );
            for( int value = range_min; value <= range_max; ++value ) {
                values.push_back( value );
            }
            for( int i = 0; i < sample_count; ++i ) {
                const int swap_index = ccb::sim::random::range( d.world(),  i, population - 1 );
                std::swap( values[i], values[swap_index] );
                samples.push_back( values[i] );
            }
        }

        for( int i = 0; i < static_cast < int >( samples.size() ); ++i ) {
            const var_info &target = target_vars[i];
            write_var_value( target.type, target.name, &d, static_cast < double >( samples[i] ) );
        }
    };
}

talk_effect_fun_t::func f_set_condition( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var value;
    value = get_str_or_var( jo.get_member( member ), member );

    std::function < bool( const_dialogue const & ) > cond;
    read_condition( jo, "condition", cond, false );
    return [value, cond]( dialogue & d ) {
        d.set_conditional( value.evaluate( d ), cond );
    };
}

talk_effect_fun_t::func f_set_flag( const JsonObject &jo, std::string_view member,
                                    std::string_view, bool is_npc )
{
    str_or_var flag = get_str_or_var( jo.get_member( member ), member, true );

    return [is_npc, flag]( dialogue & d ) {
        item_location *it = d.actor( is_npc )->get_item();

        if( it && it->get_item() ) {
            flag_id f_id( flag.evaluate( d ) );
            it->get_item()->set_flag( f_id );
        } else {
            debugmsg( "No valid %s talker.", is_npc ? "beta" : "alpha" );
        }
    };
}

talk_effect_fun_t::func f_unset_flag( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc )
{
    str_or_var flag = get_str_or_var( jo.get_member( member ), member, true );

    return [is_npc, flag]( dialogue & d ) {
        item_location *it = d.actor( is_npc )->get_item();

        if( it && it->get_item() ) {
            flag_id f_id( flag.evaluate( d ) );
            it->get_item()->unset_flag( f_id );
        } else {
            debugmsg( "No valid %s talker.", is_npc ? "beta" : "alpha" );
        }
    };
}

talk_effect_fun_t::func f_set_fault( const JsonObject &jo, std::string_view member,
                                     const std::string_view, bool is_npc )
{
    str_or_var fault_var = get_str_or_var( jo.get_member( member ), member, true );
    bool force = jo.get_bool( "force", false );
    bool msg = jo.get_bool( "message", true );
    return [fault_var, force, msg, is_npc]( dialogue const & d ) {
        item_location &it = *d.actor( is_npc )->get_item();
        const Character *holder = msg ? d.actor( is_npc )->get_character() : nullptr;
        ccb::domains::items::set_fault( *(it.get_item()),  fault_id( fault_var.evaluate( d ) ), force, holder, true );
    };
}

talk_effect_fun_t::func f_set_random_fault_of_type( const JsonObject &jo, std::string_view member,
        const std::string_view, bool is_npc )
{
    str_or_var fault_type_var = get_str_or_var( jo.get_member( member ), member, true );
    bool force = jo.get_bool( "force", false );
    bool msg = jo.get_bool( "message", true );
    return [fault_type_var, force, msg, is_npc]( dialogue const & d ) {
        item_location &it = *d.actor( is_npc )->get_item();
        const Character *holder = msg ? d.actor( is_npc )->get_character() : nullptr;
        ccb::domains::items::set_random_fault_of_type( *(it.get_item()),  fault_type_var.evaluate( d ), force, holder, true );
    };
}

talk_effect_fun_t::func f_activate( const JsonObject &jo, std::string_view member,
                                    std::string_view, bool is_npc )
{
    str_or_var method = get_str_or_var( jo.get_member( member ), member, true );
    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );

    return [is_npc, method, target_var]( dialogue & d ) {
        Character *guy = d.actor( is_npc )->get_character();
        item_location *it = d.actor( !is_npc )->get_item();

        if( guy ) {
            const std::string method_str = method.evaluate( d );
            if( it && it->get_item() ) {
                if( !ccb::domains::items::get_usable_item( *(it->get_item()),  method_str ) ) {
                    add_msg_debug( debugmode::DF_NPC, "Invalid use action.  %s", method_str );
                    return;
                }
                if( target_var.has_value() ) {
                    ccb::sim::WorldRuntime *const rt = guy->world() != nullptr ? guy->world() : d.world();
                    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
                    map &here = rt->current_map();
                    tripoint_abs_ms target_pos = read_var_value( *target_var, d ).tripoint();
                    if( here.inbounds( target_pos ) ) {
                        guy->invoke_item( it->get_item(), method_str, here.get_bub( target_pos ) );
                        return;
                    }
                }
                guy->invoke_item( it->get_item(), method.evaluate( d ) );

            } else {
                debugmsg( "%s talker must be Item.", is_npc ? "alpha" : "beta" );
            }
        } else {
            debugmsg( "%s talker must be Character.", is_npc ? "beta" : "alpha" );
        }
    };
}

talk_effect_fun_t::func f_math( const JsonObject &jo, std::string_view member,
                                std::string_view )
{
    eoc_math math;
    math.from_json( jo, member, math_type_t::assign );
    return [math = std::move( math )]( dialogue & d ) {
        return math.act( d );
    };
}

talk_effect_fun_t::func f_run_eocs( const JsonObject &jo, std::string_view member,
                                    std::string_view src )
{
    std::vector < eoc_entry > eocs = load_eoc_vector_id_and_var( jo, member, src );
    if( !jo.has_member( member ) ) {
        jo.throw_error( "Invalid input for run_eocs" );
    }

    std::optional < dbl_or_var > iterations;
    optional( jo, false, "iterations", iterations );
    std::optional < std::function < bool( const_dialogue const & )>> cond;
    if( jo.has_object( "condition" ) ) {
        std::function < bool( const_dialogue const & ) > cond_;
        read_condition( jo, "condition", cond_, false );
        cond = { std::move( cond_ ) };
    }

    std::optional < duration_or_var > dov_time;
    bool random_time = false;
    if( jo.has_member( "time_in_future" ) ) {
        if( iterations || cond ) {
            jo.throw_error_at(
                "time_in_future",
                R"("time_in_future" cannot be used with loops ("condition" or "iterations"). Use nested EOCs instead.)" );
        }
        mandatory( jo, false, "time_in_future", dov_time );
        random_time = jo.get_bool( "randomize_time_in_future", false );
    }

    std::unordered_map < std::string, diag_value_or_var > context;
    if( jo.has_object( "variables" ) ) {
        const JsonObject &variables = jo.get_object( "variables" );
        for( const JsonMember &jv : variables ) {
            diag_value_or_var vov;
            mandatory( variables, false, jv.name(), vov );
            context[jv.name()] = vov;
        }
    }

    std::optional < str_or_var > alpha_var;
    std::optional < var_info > alpha_loc;
    std::optional < str_or_var > beta_var;
    std::optional < var_info > beta_loc;

    if( jo.has_member( "beta_loc" ) ) {
        beta_loc = read_var_info( jo.get_object( "beta_loc" ) );
    } else if( jo.has_member( "beta_talker" ) ) {
        beta_var = get_str_or_var( jo.get_member( "beta_talker" ), "beta_talker" );
    }

    if( jo.has_member( "alpha_loc" ) ) {
        alpha_loc = read_var_info( jo.get_object( "alpha_loc" ) );
    } else if( jo.has_member( "alpha_talker" ) ) {
        alpha_var = get_str_or_var( jo.get_member( "alpha_talker" ), "alpha_talker" );
    }

    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );

    return [eocs, cond, iterations, dov_time, random_time, alpha_var, beta_var, alpha_loc,
    beta_loc, false_eocs, context]( dialogue & d ) {

        std::unique_ptr < talker > alpha = get_talker( d, alpha_var, alpha_loc, false );
        std::unique_ptr < talker > beta = get_talker( d, beta_var, beta_loc, true );
        if( !alpha && !beta ) {
            run_eoc_vector( false_eocs, d );
            return;
        }

        dialogue newDialog{ std::move( alpha ), std::move( beta ), d.get_conditionals(),
                            d.get_context() };

        for( const auto &val : context ) {
            newDialog.set_value( val.first, val.second.evaluate( d ) );
        }

        if( dov_time ) {
            queue_eocs( eocs, d, newDialog, *dov_time, random_time );
        } else {
            run_eocs( eocs, d, newDialog, iterations, cond );
        }
    };
}

talk_effect_fun_t::func f_weighted_list_eocs( const JsonObject &jo,
        std::string_view member, std::string_view )
{
    for( JsonArray ja : jo.get_array( member ) ) {
        static_cast<void>( ja.next_value() );
        dbl_or_var eoc_weight;
        eoc_weight.deserialize( ja.next_value() );
    }
    return []( dialogue & ) {
    };
}

talk_effect_fun_t::func f_if( const JsonObject &jo, std::string_view member,
                              std::string_view src )
{
    std::function < bool( const_dialogue const & ) > cond;
    talk_effect_t then_effect;
    talk_effect_t else_effect;
    read_condition( jo, std::string( member ), cond, false );
    then_effect.load_effect( jo, "then", src );
    if( jo.has_member( "else" ) || jo.has_array( "else" ) ) {
        else_effect.load_effect( jo, "else", src );
    }

    return [cond, then_effect, else_effect]( dialogue & d ) {
        if( cond( d ) ) {
            then_effect.apply( d );
        } else {
            else_effect.apply( d );
        }
    };
}

talk_effect_fun_t::func f_switch( const JsonObject &jo, std::string_view member,
                                  std::string_view src )
{
    dbl_or_var eoc_switch = get_dbl_or_var( jo, member );
    std::vector < std::pair < dbl_or_var, talk_effect_t>> case_pairs;
    for( const JsonValue jv : jo.get_array( "cases" ) ) {
        JsonObject array_case = jv.get_object();
        talk_effect_t case_effect;
        case_effect.load_effect( array_case, "effect", src );
        case_pairs.emplace_back( get_dbl_or_var( array_case, "case" ), case_effect );
    }
    return [eoc_switch, case_pairs]( dialogue & d ) {
        const double switch_int = eoc_switch.evaluate( d );
        talk_effect_t case_effect;
        for( const std::pair < dbl_or_var, talk_effect_t > &case_pair :
             case_pairs ) {
            if( switch_int >= case_pair.first.evaluate( d ) ) {
                case_effect = case_pair.second;
            }
        }
        case_effect.apply( d );
    };
}

talk_effect_fun_t::func f_foreach( const JsonObject &jo, std::string_view member,
                                   std::string_view src )
{
    std::string type = jo.get_string( member );
    var_info itr = read_var_info( jo.get_object( "var" ) );
    talk_effect_t effect;
    effect.load_effect( jo, "effect", src );
    std::string target;
    std::vector < str_or_var > array;
    if( jo.has_string( "target" ) ) {
        target = jo.get_string( "target" );
    } else if( jo.has_array( "target" ) ) {
        for( const JsonValue &jv : jo.get_array( "target" ) ) {
            array.emplace_back( get_str_or_var( jv, "target" ) );
        }
    }
    return [type, itr, effect, target, array]( dialogue & d ) {
        std::vector < std::string > list;

        if( type == "ids" ) {
            if( target == "bodypart" ) {
                for( const body_part_type &bp : body_part_type::get_all() ) {
                    list.push_back( bp.id.str() );
                }
            } else if( target == "flag" ) {
                for( const json_flag &f : json_flag::get_all() ) {
                    list.push_back( f.id.str() );
                }
            } else if( target == "trait" ) {
                for( const mutation_branch &m : mutation_branch::get_all() ) {
                    list.push_back( m.id.str() );
                }
            } else if( target == "vitamin" ) {
                for( const vitamin &v : vitamin::all() ) {
                    list.push_back( v.id.str() );
                }
            }
        } else if( type == "item_group" ) {
            item_group_id ig( target );
            for( const itype *type : item_group::every_possible_item_from( ig ) ) {
                list.push_back( type->get_id().str() );
            }
        } else if( type == "monstergroup" ) {
            mongroup_id mg( target );
            for( const auto &m : MonsterGroupManager::GetMonstersFromGroup( mg, true ) ) {
                list.push_back( m.str() );
            }
        } else if( type == "array" ) {
            for( const str_or_var &v : array ) {
                list.emplace_back( v.evaluate( d ) );
            }
        }

        for( std::string_view str : list ) {
            write_var_value( itr.type, itr.name, &d, std::string{ str } );
            effect.apply( d );
        }
    };
}

talk_effect_fun_t::func f_roll_remainder( const JsonObject &jo,
        std::string_view member, std::string_view src, bool is_npc )
{
    std::vector < str_or_var > list;
    for( JsonValue jv : jo.get_array( member ) ) {
        list.emplace_back( get_str_or_var( jv, member ) );
    }
    str_or_var type = get_str_or_var( jo.get_member( "type" ), "type", true );
    translation_or_var message;
    optional( jo, false, "message", message );

    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );

    return [list, type, is_npc, true_eocs, false_eocs, message]( dialogue const & d ) {
        std::vector < std::string > not_had;
        for( const str_or_var &cur_string : list ) {
            if( type.evaluate( d ) == "bionic" ) {
                if( !d.actor( is_npc )->has_bionic( bionic_id( cur_string.evaluate( d ) ) ) ) {
                    not_had.push_back( cur_string.evaluate( d ) );
                }
            } else if( type.evaluate( d ) == "mutation" ) {
                if( !d.actor( is_npc )->has_trait( trait_id( cur_string.evaluate( d ) ) ) ) {
                    not_had.push_back( cur_string.evaluate( d ) );
                }
            } else if( type.evaluate( d ) == "spell" ) {
                if( d.actor( is_npc )->get_spell_level( spell_id( cur_string.evaluate( d ) ) ) == - 1 ) {
                    not_had.push_back( cur_string.evaluate( d ) );
                }
            } else if( type.evaluate( d ) == "recipe" ) {
                if( !d.actor( is_npc )->has_recipe( recipe_id( cur_string.evaluate( d ) ) ) ) {
                    not_had.push_back( cur_string.evaluate( d ) );
                }
            } else {
                debugmsg( "Invalid roll remainder type.  %s", d.get_callstack() );
            }
        }
        if( !not_had.empty() ) {
            int index = ccb::sim::random::range( d.world(),  0, not_had.size() - 1 );
            std::string cur_choice = not_had[index];
            std::string name;
            if( type.evaluate( d ) == "bionic" ) {
                bionic_id bionic( cur_choice );
                d.actor( is_npc )->add_bionic( bionic );
                name = bionic->name.translated();
            } else if( type.evaluate( d ) == "mutation" ) {
                trait_id trait( cur_choice );
                d.actor( is_npc )->set_mutation( trait );
                name = trait->name();
            } else if( type.evaluate( d ) == "spell" ) {
                spell_id spell( cur_choice );
                d.actor( is_npc )->set_spell_level( spell, 1 );
                name = spell->name.translated();
            } else if( type.evaluate( d ) == "recipe" ) {
                recipe_id recipe( cur_choice );
                d.actor( is_npc )->learn_recipe( recipe );
                name = recipe->result_name();
            } else {
                debugmsg( "Invalid roll remainder type.  %s", d.get_callstack() );
            }
            std::string cur_message = message.evaluate( d ).translated();
            if( !cur_message.empty() ) {
                Character *target = d.actor( is_npc )->get_character();
                if( target ) {
                    target->add_msg_if_player( cur_message, name );
                }
            }
            run_eoc_vector( true_eocs, d );
        } else {
            run_eoc_vector( false_eocs, d );
        }
    };
}

} // namespace ccb::internal::dialogue_split::talk_effect_fun
