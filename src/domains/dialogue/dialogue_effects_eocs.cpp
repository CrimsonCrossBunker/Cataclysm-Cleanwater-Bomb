#include "dialogue_internal.h"
#include "game_inventory.h"

namespace ccb::internal::dialogue_split::talk_effect_fun
{

talk_effect_fun_t::func f_run_eoc_selector( const JsonObject &jo, std::string_view member,
        std::string_view src )
{

    std::vector < eoc_entry > eocs = load_eoc_vector_id_and_var( jo, member, src );
    if( eocs.empty() ) {
        jo.throw_error( "Invalid input for run_eocs" );
    }

    std::vector < translation_or_var > eoc_names;
    if( jo.has_array( "names" ) ) {
        for( const JsonValue &jv : jo.get_array( "names" ) ) {
            eoc_names.emplace_back( get_translation_or_var( jv, "names", true ) );
        }
    }

    std::vector < translation_or_var > eoc_descriptions;
    if( jo.has_array( "descriptions" ) ) {
        for( const JsonValue &jv : jo.get_array( "descriptions" ) ) {
            eoc_descriptions.emplace_back( get_translation_or_var( jv, "descriptions", true ) );
        }
    }

    std::vector < char > eoc_keys;
    if( jo.has_array( "keys" ) ) {
        for( const JsonValue &jv : jo.get_array( "keys" ) ) {
            std::string val = jv.get_string();
            if( val.size() != 1 ) {
                jo.throw_error( "Invalid input for run_eoc_selector, key strings must be exactly 1 character." );
            } else {
                eoc_keys.push_back( val[0] );
            }
        }
    }

    if( !eoc_names.empty() && eoc_names.size() != eocs.size() ) {
        jo.throw_error( "Invalid input for run_eoc_selector, size of eocs and names needs to be identical, or names need to be empty" );
    }

    if( !eoc_descriptions.empty() && eoc_descriptions.size() != eocs.size() ) {
        jo.throw_error( "Invalid input for run_eoc_selector, size of eocs and descriptions needs to be identical, or descriptions need to be empty" );
    }

    if( !eoc_keys.empty() && eoc_keys.size() != eocs.size() ) {
        jo.throw_error( "Invalid input for run_eoc_selector, size of eocs and keys needs to be identical, or keys need to be empty." );
    }

    std::vector < std::unordered_map < std::string, diag_value_or_var>> context;
    if( jo.has_array( "variables" ) ) {
        for( const JsonValue &member : jo.get_array( "variables" ) ) {
            const JsonObject &variables = member.get_object();
            std::unordered_map < std::string, diag_value_or_var > temp_context;
            for( const JsonMember &jv : variables ) {
                diag_value_or_var vov;
                mandatory( variables, false, jv.name(), vov );
                temp_context[jv.name()] = vov;
            }
            context.emplace_back( temp_context );
        }
    }

    if( !context.empty() && context.size() != 1 && context.size() != eocs.size() ) {
        jo.throw_error(
            string_format( "Invalid input for run_eoc_selector, size of vars needs to be 0 (no vars), 1 (all have the same vars), or the same size as the eocs (each has their own vars). Current size is: %d",
                           context.size() ) );
    }

    bool hide_failing = jo.get_bool( "hide_failing", false );
    bool allow_cancel = jo.get_bool( "allow_cancel", false );
    bool hilight_disabled = jo.get_bool( "hilight_disabled", false ) ;

    translation title = to_translation( "Select an option." );
    jo.read( "title", title );

    // Selector dialog can't be initialized in tests, so either cancel or activate first eoc
    if( test_mode ) {
        return [eocs, context, allow_cancel]( dialogue & d ) {
            if( allow_cancel ) {
                return;
            }

            dialogue newDialog( d );
            if( !context.empty() ) {
                for( const auto &val : context[0] ) {
                    newDialog.set_value( val.first, val.second.evaluate( d ) );
                }
            }
            const effect_on_condition_id first_eoc =
                eocs[0].var ? effect_on_condition_id( eocs[0].var->evaluate( d ) ) : eocs[0].id;
            first_eoc->activate( newDialog );
        };
    }

    return [eocs, context, title, eoc_names, eoc_keys, eoc_descriptions,
    hide_failing, allow_cancel, hilight_disabled]( dialogue & d ) {
        std::unique_ptr < talker > default_talker = get_talker_for( get_player_character() );
        talker &alpha = d.has_alpha ? *d.actor( false ) : *default_talker;
        talker &beta = d.has_beta ? *d.actor( true ) : *default_talker;

        std::string list_text = title.translated();
        parse_tags( list_text, alpha, beta, d );

        struct eoc_menu_item {
            int retval;
            bool enabled;
            std::optional<int> hotkey;
            std::string name;
            std::string description;
        };
        std::vector<eoc_menu_item> eoc_entries;

        for( size_t i = 0; i < eocs.size(); i++ ) {

            effect_on_condition_id eoc_id =
                eocs[i].var ? effect_on_condition_id( eocs[i].var->evaluate( d ) ) : eocs[i].id;
            // check and set condition
            bool display = false;
            if( eoc_id->has_condition ) {
                // if it has a condition check that it is true
                display = eoc_id->test_condition( d );
            } else {
                display = true;
            }

            if( hide_failing && !display ) {
                // skip hidden entries
                continue;
            }

            auto wrap60 = []( const std::string & text ) {
                return string_join( foldstring( text, 60 ), "\n" );
            };
            std::string name;
            std::string description;
            if( eoc_names.empty() ) {
                name = eoc_id.str();
            } else {
                name = eoc_names[i].evaluate( d ).translated();
                parse_tags( name, alpha, beta, d );
            }
            if( !eoc_descriptions.empty() ) {
                description = eoc_descriptions[i].evaluate( d ).translated();
                parse_tags( description, alpha, beta, d );
                description = wrap60( description );
            }

            eoc_entries.push_back( {
                static_cast<int>( i ), display,
                eoc_keys.empty() ? std::nullopt : std::optional<int>( eoc_keys[i] ),
                name, description
            } );
        }

        if( eoc_entries.empty() ) {
            // if we have no entries should exit with error
            debugmsg( "No options for EOC_LIST" );
            return;
        }

        std::vector<eoc_menu_choice> prompt_entries;
        prompt_entries.reserve( eoc_entries.size() );
        for( const eoc_menu_item &item : eoc_entries ) {
            prompt_entries.push_back( {
                item.retval, item.enabled, item.hotkey, item.name, item.description
            } );
        }
        const int chosen_ret = prompt_eoc_list(
                                   list_text, prompt_entries, allow_cancel, !eoc_descriptions.empty(), hilight_disabled );
        if( chosen_ret < 0 || static_cast<size_t>( chosen_ret ) >= eocs.size() ) {
            return;
        }

        // add context variables
        dialogue newDialog( d );
        int contextIndex = 0;
        if( context.size() > 1 ) {
            contextIndex = chosen_ret;
        }
        if( !context.empty() ) {
            for( const auto &val : context[contextIndex] ) {
                newDialog.set_value( val.first, val.second.evaluate( d ) );
            }
        }

        effect_on_condition_id chosen_eoc_id =
            eocs[chosen_ret].var ? effect_on_condition_id( eocs[chosen_ret].var->evaluate(
                    d ) ) : eocs[chosen_ret].id;
        chosen_eoc_id->activate( newDialog );
    };
}

talk_effect_fun_t::func f_run_npc_eocs( const JsonObject &jo,
                                        std::string_view member, std::string_view src, bool is_npc )
{
    const map &here = get_map();

    std::vector < effect_on_condition_id > eocs = load_eoc_vector( jo, member, src );
    std::vector < str_or_var > unique_ids;
    for( JsonValue jv : jo.get_array( "unique_ids" ) ) {
        unique_ids.emplace_back( get_str_or_var( jv, "unique_ids" ) );
    }

    bool local = jo.get_bool( "local", false );
    std::optional < int > npc_range;
    if( jo.has_int( "npc_range" ) ) {
        npc_range = jo.get_int( "npc_range" );
    }

    span_param z_span;
    z_span.has_min = jo.has_member( "z_min" );
    z_span.has_max = jo.has_member( "z_max" );
    optional( jo, false, "z_min", z_span.min, 0 );
    optional( jo, false, "z_max", z_span.max, 0 );

    bool npc_must_see = jo.get_bool( "npc_must_see", false );
    if( local ) {
        return [eocs, unique_ids, npc_must_see, npc_range, z_span, is_npc,
        &here]( dialogue const & d ) {
            tripoint_bub_ms actor_pos = d.actor( is_npc )->pos_bub( here );
            std::vector < std::string > ids;
            ids.reserve( unique_ids.size() );
            for( const str_or_var &id : unique_ids ) {
                ids.emplace_back( id.evaluate( d ) );
            }
            // optimization: avoid repeat evaluations in loops
            int z_min = z_span.min.evaluate( d );
            int z_max = z_span.max.evaluate( d );
            const std::vector < npc * > available = g->get_npcs_if( [npc_must_see, npc_range, z_span, z_min,
                z_max,
                actor_pos,
            ids, &here]( const npc & guy ) {
                bool id_valid = ids.empty();
                for( const std::string &id : ids ) {
                    if( id == guy.get_unique_id() ) {
                        id_valid = true;
                        break;
                    }
                }
                bool is_z_filter_set = z_span.has_min || z_span.has_max;
                return id_valid && ( !npc_range.has_value() || is_z_filter_set || actor_pos.z() == guy.posz() ) &&
                       ( !npc_must_see || guy.sees( here, actor_pos ) ) &&
                       ( !npc_range.has_value() || rl_dist( actor_pos, guy.pos_bub( here ) ) <= npc_range.value() ) &&
                       ( !z_span.has_min || guy.posz() >= z_min ) &&
                       ( !z_span.has_max || guy.posz() <= z_max );
            } );
            for( npc *target : available ) {
                for( const effect_on_condition_id &eoc : eocs ) {
                    dialogue newDialog( get_talker_for( target ), nullptr, d.get_conditionals(), d.get_context() );
                    eoc->activate( newDialog );
                }
            }
        };
    } else {
        return [eocs, unique_ids]( dialogue const & d ) {
            for( const str_or_var &target : unique_ids ) {
                const std::string target_id = target.evaluate( d );
                if( !g->unique_npc_exists( target_id ) ) {
                    continue;
                }
                // The unique NPC registry also prevents mapgen from respawning an NPC, so an
                // entry can legitimately outlive an NPC that was killed or otherwise removed.
                npc *target_npc = g->find_npc_by_unique_id( target_id );
                if( target_npc == nullptr ) {
                    continue;
                }
                for( const effect_on_condition_id &eoc : eocs ) {
                    dialogue newDialog( get_talker_for( target_npc ), nullptr, d.get_conditionals(),
                                        d.get_context() );
                    eoc->activate( newDialog );
                }
            }
        };
    }
}

talk_effect_fun_t::func f_run_monster_eocs( const JsonObject &jo,
        std::string_view member, std::string_view src, bool is_npc )
{
    const map &here = get_map();

    std::vector < effect_on_condition_id > eocs = load_eoc_vector( jo, member, src );
    std::vector < str_or_var > mtype_ids;
    for( JsonValue jv : jo.get_array( "mtype_ids" ) ) {
        mtype_ids.emplace_back( get_str_or_var( jv, "mtype_ids" ) );
    }
    std::optional < int > monster_range;
    if( jo.has_int( "monster_range" ) ) {
        monster_range = jo.get_int( "monster_range" );
    }

    span_param z_span;
    z_span.has_min = jo.has_member( "z_min" );
    z_span.has_max = jo.has_member( "z_max" );
    optional( jo, false, "z_min", z_span.min, 0 );
    optional( jo, false, "z_max", z_span.max, 0 );

    bool monster_must_see = jo.get_bool( "monster_must_see", false );
    return [eocs, mtype_ids, monster_must_see, monster_range, z_span, is_npc,
    &here]( dialogue const & d ) {
        std::vector < mtype_id > ids;
        ids.reserve( mtype_ids.size() );
        for( const str_or_var &id : mtype_ids ) {
            ids.emplace_back( id.evaluate( d ) );
        }
        tripoint_bub_ms actor_pos = d.actor( is_npc )->pos_bub( here );
        // optimization: avoid repeat evaluations in loops
        int z_min = z_span.min.evaluate( d );
        int z_max = z_span.max.evaluate( d );
        const std::vector < Creature * > available = g->get_creatures_if( [ids, monster_must_see,
        monster_range, z_span, z_min, z_max, actor_pos, &here ]( const Creature & critter ) {
            bool id_valid = ids.empty();
            bool creature_is_monster = critter.is_monster();
            if( creature_is_monster ) {
                for( const mtype_id &id : ids ) {
                    if( id == critter.as_monster()->type->id ) {
                        id_valid = true;
                        break;
                    }
                }
            }
            bool is_z_filter_set = z_span.has_min || z_span.has_max;
            return creature_is_monster && id_valid &&
                   ( !monster_range.has_value() || is_z_filter_set || actor_pos.z() == critter.posz() ) &&
                   ( !monster_must_see || critter.sees( here, actor_pos ) ) &&
                   ( !monster_range.has_value() ||
                     rl_dist( actor_pos, critter.pos_bub( here ) ) <= monster_range.value() ) &&
                   ( !z_span.has_min || critter.posz() >= z_min ) &&
                   ( !z_span.has_max || critter.posz() <= z_max );
        } );
        for( Creature *target : available ) {
            for( const effect_on_condition_id &eoc : eocs ) {
                dialogue newDialog( get_talker_for( target ), nullptr, d.get_conditionals(), d.get_context() );
                eoc->activate( newDialog );
            }
        }
    };
}

talk_effect_fun_t::func f_run_vehicle_eocs( const JsonObject &jo,
        std::string_view member, std::string_view src, bool is_npc )
{
    std::vector < effect_on_condition_id > eocs = load_eoc_vector( jo, member, src );
    std::optional < int > vehicle_range;
    if( jo.has_int( "vehicle_range" ) ) {
        vehicle_range = jo.get_int( "vehicle_range" );
    }
    span_param z_span;
    z_span.has_min = jo.has_member( "z_min" );
    z_span.has_max = jo.has_member( "z_max" );
    optional( jo, false, "z_min", z_span.min, 0 );
    optional( jo, false, "z_max", z_span.max, 0 );

    return [eocs, vehicle_range, z_span, is_npc]( dialogue const & d ) {
        tripoint_abs_ms actor_pos = d.actor( is_npc )->pos_abs();
        int z_min = z_span.min.evaluate( d );
        int z_max = z_span.max.evaluate( d );
        for( wrapped_vehicle &elem : get_map().get_vehicles() ) {
            vehicle &veh = *elem.v;
            const tripoint_abs_ms &pos_abs = veh.pos_abs();
            if( z_span.has_min && pos_abs.z() < z_min ) {
                continue;
            }
            if( z_span.has_max && pos_abs.z() > z_max ) {
                continue;
            }
            if( !vehicle_range.has_value() ||
                rl_dist( actor_pos, veh.pos_abs() ) <= vehicle_range.value() ) {
                for( const effect_on_condition_id &eoc : eocs ) {
                    dialogue newDialog( get_talker_for( veh ), nullptr, d.get_conditionals(), d.get_context() );
                    eoc->activate( newDialog );
                }
            }
        }
    };
}

talk_effect_fun_t::func f_run_fixed_zone_eocs( const JsonObject &jo,
        std::string_view member, std::string_view src, bool is_npc )
{
    std::vector < effect_on_condition_id > eocs = load_eoc_vector( jo, member, src );
    std::optional < int > zone_range;
    if( jo.has_int( "zone_range" ) ) {
        zone_range = jo.get_int( "zone_range" );
    }

    span_param z_span;
    z_span.has_min = jo.has_member( "z_min" );
    z_span.has_max = jo.has_member( "z_max" );
    optional( jo, false, "z_min", z_span.min, 0 );
    optional( jo, false, "z_max", z_span.max, 0 );

    return [eocs, zone_range, z_span, is_npc]( dialogue const & d ) {
        zone_manager &mgr = zone_manager::get_manager();
        tripoint_abs_ms actor_pos = d.actor( is_npc )->pos_abs();
        int z_min = z_span.min.evaluate( d );
        int z_max = z_span.max.evaluate( d );
        for( zone_data &zone : mgr.get_zones() ) {
            if( zone.get_is_personal() || zone.get_is_vehicle() ) {
                continue;
            }
            const tripoint_abs_ms &pos_abs = zone.get_start_point();
            if( z_span.has_min && pos_abs.z() < z_min ) {
                continue;
            }
            if( z_span.has_max && pos_abs.z() > z_max ) {
                continue;
            }
            if( !zone_range.has_value() ||
                rl_dist( actor_pos, zone.get_start_point() ) <= zone_range.value() ) {
                for( const effect_on_condition_id &eoc : eocs ) {
                    dialogue newDialog( get_talker_for( zone ), nullptr, d.get_conditionals(), d.get_context() );
                    eoc->activate( newDialog );
                }
            }
        }
    };
}

talk_effect_fun_t::func f_run_inv_eocs( const JsonObject &jo,
                                        std::string_view member, std::string_view src, bool is_npc )
{
    str_or_var option = get_str_or_var( jo.get_member( member ), member );
    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );
    std::vector < item_search_data > data;
    for( const JsonValue &search_data_jo : jo.get_array( "search_data" ) ) {
        data.emplace_back( search_data_jo );
    }
    translation_or_var title;
    optional( jo, false, "title", title );

    return [option, true_eocs, false_eocs, data, is_npc, title]( dialogue & d ) {
        Character *guy = d.actor( is_npc )->get_character();
        if( guy ) {
            const auto f = [d, guy, title]( const item_location_filter & filter ) {
                return game_menus::inv::titled_filter_menu( filter, *guy, title.evaluate( d ).translated() );
            };
            const auto f_mul = [d, guy, title]( const item_location_filter & filter ) {
                return game_menus::inv::titled_multi_filter_menu( filter, *guy, title.evaluate( d ).translated() );
            };
            run_item_eocs( d, is_npc, guy->all_items_loc(), option.evaluate( d ), true_eocs, false_eocs, data,
                           f, f_mul );
        }
    };
}

talk_effect_fun_t::func f_map_run_item_eocs( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc )
{
    str_or_var option = get_str_or_var( jo.get_member( member ), member );
    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );
    std::vector < item_search_data > data;
    for( const JsonValue &search_data_jo : jo.get_array( "search_data" ) ) {
        data.emplace_back( search_data_jo );
    }
    translation_or_var title;
    optional( jo, false, "title", title );

    std::optional < var_info > loc_var;
    optional( jo, false, "loc", loc_var );
    dbl_or_var dov_min_radius = get_dbl_or_var( jo, "min_radius", false, 0 );
    dbl_or_var dov_max_radius = get_dbl_or_var( jo, "max_radius", false, 0 );
    bool accessible = jo.get_bool( "accessible", true );

    return [is_npc, option, true_eocs, false_eocs, data, loc_var, dov_min_radius, dov_max_radius,
    title, accessible]( dialogue & d ) {
        tripoint_abs_ms target_location;
        if( loc_var ) {
            target_location = read_var_value( *loc_var, d ).tripoint();
        } else {
            target_location = d.actor( is_npc )->pos_abs();
        }
        std::vector < item_location > items;
        map &here = get_map();
        tripoint_bub_ms center = here.get_bub( target_location );
        int max_radius = dov_max_radius.evaluate( d );
        int min_radius = dov_min_radius.evaluate( d );
        for( const tripoint_bub_ms &pos : here.points_in_radius( center, max_radius ) ) {
            if( rl_dist( center, pos ) >= min_radius && here.inbounds( pos ) ) {
                for( item &it : here.i_at( pos ) ) {
                    items.emplace_back( map_cursor( pos ), &it );
                }
            }
        }
        Character *guy = d.actor( is_npc )->get_character();
        guy = guy ? guy : &get_player_character();
        const auto f = [d, guy, title, center, min_radius,
        max_radius, accessible]( const item_location_filter & filter ) {
            return prompt_inv_pick_map_item(
                       *guy, title.evaluate( d ).translated(), center, min_radius, max_radius,
                       accessible, filter );
        };
        const item_menu_mul f_mul = [d, guy, title, center, min_radius,
        max_radius, accessible]( const item_location_filter & filter ) {
            return prompt_inv_multipick_map_items(
                       *guy, title.evaluate( d ).translated(), center, min_radius, max_radius,
                       accessible, filter );
        };
        run_item_eocs( d, is_npc, items, option.evaluate( d ), true_eocs, false_eocs, data,
                       f, f_mul );
    };
}

talk_effect_fun_t::func f_map_run_eocs( const JsonObject &jo, std::string_view member,
                                        std::string_view src, bool is_npc )
{
    std::vector < effect_on_condition_id > eocs = load_eoc_vector( jo, member, src );
    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );
    std::function < bool( const_dialogue const & ) > cond;
    read_condition( jo, "condition", cond, true );
    dbl_or_var range = get_dbl_or_var( jo, "range", false, 1 );

    std::optional < var_info > store_coordinates_in;
    optional( jo, false, "store_coordinates_in", store_coordinates_in );
    bool stop_at_first = jo.get_bool( "stop_at_first", true );

    return [is_npc, eocs, target_var, cond, range, store_coordinates_in,
    stop_at_first]( dialogue & d ) {

        tripoint_abs_ms pos;
        if( target_var.has_value() ) {
            pos = read_var_value( *target_var, d ).tripoint();
        } else {
            pos = d.actor( is_npc )->pos_abs();
        }

        std::vector < tripoint_abs_ms > adjacent = closest_points_first( pos, range.evaluate( d ) );

        for( tripoint_abs_ms point : adjacent ) {
            if( store_coordinates_in ) {
                write_var_value( store_coordinates_in->type, store_coordinates_in->name, &d, point );
            }
            for( effect_on_condition_id eoc_id : eocs ) {
                if( cond( d ) ) {
                    eoc_id->activate( d );
                    if( stop_at_first ) {
                        return;
                    }
                }
            }
        }
    };
}

} // namespace ccb::internal::dialogue_split::talk_effect_fun
