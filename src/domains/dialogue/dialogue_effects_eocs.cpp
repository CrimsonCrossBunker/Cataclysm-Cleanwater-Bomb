#include "domains/systems/cata_assert.h"
#include "dialogue_internal.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace ccb::internal::dialogue_split::talk_effect_fun
{

talk_effect_fun_t::func f_run_eoc_selector( const JsonObject &jo, std::string_view member,
        std::string_view src )
{

    std::vector < eoc_entry > eocs = load_eoc_vector_id_and_var( jo, member, src );
    if( !jo.has_member( member ) ) {
        jo.throw_error( "Invalid input for run_eocs" );
    }

    if( jo.has_array( "names" ) ) {
        static_cast<void>( jo.get_array( "names" ) );
    }
    if( jo.has_array( "descriptions" ) ) {
        static_cast<void>( jo.get_array( "descriptions" ) );
    }
    if( jo.has_array( "keys" ) ) {
        static_cast<void>( jo.get_array( "keys" ) );
    }
    if( jo.has_array( "variables" ) ) {
        static_cast<void>( jo.get_array( "variables" ) );
    }
    static_cast<void>( jo.get_bool( "hide_failing", false ) );
    static_cast<void>( jo.get_bool( "allow_cancel", false ) );
    static_cast<void>( jo.get_bool( "hilight_disabled", false ) );
    translation title = to_translation( "Select an option." );
    jo.read( "title", title );

    return []( dialogue & ) {
    };
}

talk_effect_fun_t::func f_run_npc_eocs( const JsonObject &jo,
                                        std::string_view member, std::string_view src, bool )
{
    static_cast<void>( load_eoc_vector( jo, member, src ) );
    if( jo.has_array( "unique_ids" ) ) {
        static_cast<void>( jo.get_array( "unique_ids" ) );
    }
    static_cast<void>( jo.get_bool( "local", false ) );
    static_cast<void>( jo.has_int( "npc_range" ) );
    span_param z_span;
    optional( jo, false, "z_min", z_span.min, 0 );
    optional( jo, false, "z_max", z_span.max, 0 );
    static_cast<void>( jo.get_bool( "npc_must_see", false ) );
    return []( dialogue const & ) {
    };
}

talk_effect_fun_t::func f_run_monster_eocs( const JsonObject &jo,
        std::string_view member, std::string_view src, bool )
{
    static_cast<void>( load_eoc_vector( jo, member, src ) );
    if( jo.has_array( "mtype_ids" ) ) {
        static_cast<void>( jo.get_array( "mtype_ids" ) );
    }
    static_cast<void>( jo.has_int( "monster_range" ) );
    span_param z_span;
    optional( jo, false, "z_min", z_span.min, 0 );
    optional( jo, false, "z_max", z_span.max, 0 );
    static_cast<void>( jo.get_bool( "monster_must_see", false ) );
    return []( dialogue const & ) {
    };
}

talk_effect_fun_t::func f_run_vehicle_eocs( const JsonObject &jo,
        std::string_view member, std::string_view src, bool )
{
    static_cast<void>( load_eoc_vector( jo, member, src ) );
    static_cast<void>( jo.has_int( "vehicle_range" ) );
    span_param z_span;
    optional( jo, false, "z_min", z_span.min, 0 );
    optional( jo, false, "z_max", z_span.max, 0 );
    return []( dialogue const & ) {
    };
}

talk_effect_fun_t::func f_run_fixed_zone_eocs( const JsonObject &jo,
        std::string_view member, std::string_view src, bool )
{
    static_cast<void>( load_eoc_vector( jo, member, src ) );
    static_cast<void>( jo.has_int( "zone_range" ) );
    span_param z_span;
    optional( jo, false, "z_min", z_span.min, 0 );
    optional( jo, false, "z_max", z_span.max, 0 );
    return []( dialogue const & ) {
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
                std::vector<item_location> candidates;
                std::vector<ccb::protocol::ChoiceOption> options;
                for( const item_location &loc : guy->all_items_loc() ) {
                    if( loc && filter( loc ) ) {
                        options.push_back( { std::to_string( candidates.size() ), loc->tname(), true } );
                        candidates.push_back( loc );
                    }
                }
                if( candidates.empty() ) {
                    return item_location{};
                }
                const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                            guy->world() != nullptr ? guy->world() : d.world(),
                            ccb::protocol::ChoiceSpec::select_one(
                                "dialogue::run_inv_eoc_single",
                                title.evaluate( d ).translated(), std::move( options ) ) );
                if( !ans || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
                    static_cast<std::size_t>( *ans->selected_index ) >= candidates.size() ) {
                    return item_location{};
                }
                return candidates[*ans->selected_index];
            };
            const auto f_mul = [d, guy, title]( const item_location_filter & filter ) {
                drop_locations selected;
                std::vector<item_location> candidates;
                std::vector<ccb::protocol::ChoiceOption> options;
                for( const item_location &loc : guy->all_items_loc() ) {
                    if( loc && filter( loc ) ) {
                        options.push_back( { std::to_string( candidates.size() ), loc->tname(), true } );
                        candidates.push_back( loc );
                    }
                }
                if( candidates.empty() ) {
                    return selected;
                }
                const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                            guy->world() != nullptr ? guy->world() : d.world(),
                            ccb::protocol::ChoiceSpec::select_many(
                                "dialogue::run_inv_eoc_multi",
                                title.evaluate( d ).translated(), std::move( options ) ) );
                if( ans && !ans->cancelled ) {
                    for( const int idx : ans->selected_indices ) {
                        if( idx >= 0 && static_cast<std::size_t>( idx ) < candidates.size() ) {
                            selected.emplace_back( candidates[idx], candidates[idx]->count() );
                        }
                    }
                }
                return selected;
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
        talker *actor = d.has_actor( is_npc ) ? d.actor( is_npc ) : nullptr;
        const Creature *actor_creature = actor ? actor->get_creature() : nullptr;
        ccb::sim::WorldRuntime *const map_rt =
            ( actor_creature != nullptr && actor_creature->world() != nullptr )
            ? actor_creature->world()
            : d.world();
        cata_assert( map_rt != nullptr && map_rt->active_map_context() != nullptr );
        map &here = map_rt->current_map();
        tripoint_bub_ms center = here.get_bub( target_location );
        int max_radius = dov_max_radius.evaluate( d );
        int min_radius = dov_min_radius.evaluate( d );
        for( const tripoint_bub_ms &pos : here.points_in_radius( center, max_radius ) ) {
            if( rl_dist( center, pos ) >= min_radius && here.inbounds( pos ) ) {
                for( item &it : here.i_at( pos ) ) {
                    items.emplace_back( map_cursor( here, pos ), &it );
                }
            }
        }
        Character *guy = d.actor( is_npc )->get_character();
        ccb::sim::WorldRuntime *const rt =
            guy != nullptr && guy->world() != nullptr ? guy->world() : d.world();
        cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
        guy = guy ? guy : &rt->player();
        const auto f = [d, rt, guy, title, center, min_radius,
        max_radius, accessible]( const item_location_filter & filter ) {
            return prompt_inv_pick_map_item(
                       rt, *guy, title.evaluate( d ).translated(), center, min_radius, max_radius,
                       accessible, filter );
        };
        const item_menu_mul f_mul = [d, rt, guy, title, center, min_radius,
        max_radius, accessible]( const item_location_filter & filter ) {
            return prompt_inv_multipick_map_items(
                       rt, *guy, title.evaluate( d ).translated(), center, min_radius, max_radius,
                       accessible, filter );
        };
        run_item_eocs( d, is_npc, items, option.evaluate( d ), true_eocs, false_eocs, data,
                       f, f_mul );
    };
}

talk_effect_fun_t::func f_map_run_eocs( const JsonObject &jo, std::string_view member,
                                        std::string_view src, bool )
{
    static_cast<void>( load_eoc_vector( jo, member, src ) );
    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );
    std::function < bool( const_dialogue const & ) > cond;
    read_condition( jo, "condition", cond, true );
    static_cast<void>( get_dbl_or_var( jo, "range", false, 1 ) );
    std::optional < var_info > store_coordinates_in;
    optional( jo, false, "store_coordinates_in", store_coordinates_in );
    static_cast<void>( jo.get_bool( "stop_at_first", true ) );
    return []( dialogue & ) {
    };
}

} // namespace ccb::internal::dialogue_split::talk_effect_fun
