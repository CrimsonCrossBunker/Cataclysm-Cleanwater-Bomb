#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "dialogue_internal.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"

static const std::string EOC_CABLE_RELOCATION_TURN_VAR( "eoc_cable_relocation_turn" );

namespace ccb::internal::dialogue_split
{

std::map<std::string, json_talk_topic> &talk_topics_map()
{
    static std::map<std::string, json_talk_topic> topics;
    return topics;
}

item_search_data::item_search_data( const JsonObject &jo )
{

    if( jo.has_array( "id" ) ) {
        for( JsonValue jv : jo.get_array( "id" ) ) {
            id.emplace_back( get_str_or_var( jv, "id" ) );
        }
    }
    if( jo.has_object( "id" ) || jo.has_string( "id" ) ) {
        id.emplace_back( get_str_or_var( jo.get_member( "id" ), "id" ) );
    }

    if( jo.has_array( "id_blacklist" ) ) {
        for( JsonValue jv : jo.get_array( "id_blacklist" ) ) {
            id_blacklist.emplace_back( get_str_or_var( jv, "id_blacklist" ) );
        }
    }
    if( jo.has_object( "id_blacklist" ) || jo.has_string( "id_blacklist" ) ) {
        id_blacklist.emplace_back( get_str_or_var( jo.get_member( "id_blacklist" ), "id_blacklist" ) );
    }

    if( jo.has_array( "category" ) ) {
        for( JsonValue jv : jo.get_array( "category" ) ) {
            category.emplace_back( get_str_or_var( jv, "category" ) );
        }
    }
    if( jo.has_object( "category" ) || jo.has_string( "category" ) ) {
        category.emplace_back( get_str_or_var( jo.get_member( "category" ), "category" ) );
    }

    if( jo.has_array( "material" ) ) {
        for( JsonValue jv : jo.get_array( "material" ) ) {
            material.emplace_back( get_str_or_var( jv, "material" ) );
        }
    }
    if( jo.has_object( "material" ) || jo.has_string( "material" ) ) {
        material.emplace_back( get_str_or_var( jo.get_member( "material" ), "material" ) );
    }

    if( jo.has_array( "flags" ) ) {
        for( JsonValue jv : jo.get_array( "flags" ) ) {
            flags.emplace_back( get_str_or_var( jv, "flags" ) );
        }
    }
    if( jo.has_object( "flags" ) || jo.has_string( "flags" ) ) {
        flags.emplace_back( get_str_or_var( jo.get_member( "flags" ), "flags" ) );
    }

    if( jo.has_array( "excluded_flags" ) ) {
        for( JsonValue jv : jo.get_array( "excluded_flags" ) ) {
            excluded_flags.emplace_back( get_str_or_var( jv, "excluded_flags" ) );
        }
    }
    if( jo.has_object( "excluded_flags" ) || jo.has_string( "excluded_flags" ) ) {
        excluded_flags.emplace_back( get_str_or_var( jo.get_member( "excluded_flags" ),
                "excluded_flags" ) );
    }
    if( jo.has_member( "condition" ) ) {
        read_condition( jo, "condition", condition, false );
        has_condition = true;
    }
    if( jo.has_member( "uses_energy" ) ) {
        uses_energy.emplace( jo.get_member( "uses_energy" ) );
    }
    if( jo.has_member( "is_chargeable" ) ) {
        is_chargeable.emplace( jo.get_member( "is_chargeable" ) );
    }

    worn_only = jo.get_bool( "worn_only", false );
    wielded_only = jo.get_bool( "wielded_only", false );
    held_only = jo.get_bool( "held_only", false );
}

bool item_search_data::check( const Character *guy, const item_location &loc,
                              const_dialogue const &d )
{

    bool match;

    if( !id.empty() ) {
        std::vector < itype_id > id_evaluated;
        id_evaluated.reserve( id.size() );
        for( const str_or_var &id_eval : id ) {
            id_evaluated.emplace_back( id_eval.evaluate( d ) );
        }
        match = false;
        for( itype_id id : id_evaluated ) {
            if( id == loc->typeId() ) {
                match = true;
            }
        }
        if( !id_evaluated.empty() && !match ) {
            return false;
        }
    }

    if( !id_blacklist.empty() ) {
        std::vector < itype_id > id_blacklist_evaluated;
        id_blacklist_evaluated.reserve( id_blacklist.size() );
        for( const str_or_var &id_blacklist_eval : id_blacklist ) {
            id_blacklist_evaluated.emplace_back( id_blacklist_eval.evaluate( d ) );
        }
        match = false;
        for( itype_id id : id_blacklist_evaluated ) {
            if( id == loc->typeId() ) {
                match = true;
            }
        }
        if( !id_blacklist_evaluated.empty() && match ) {
            return false;
        }
    }

    if( !category.empty() ) {
        std::vector < item_category_id > category_evaluated;
        category_evaluated.reserve( category.size() );
        for( const str_or_var &category_eval : category ) {
            category_evaluated.emplace_back( category_eval.evaluate( d ) );
        }
        match = false;
        for( item_category_id category : category_evaluated ) {
            if( category == ccb::domains::items::get_category_shallow( *(loc) ).id ) {
                match = true;
            }
        }
        if( !category_evaluated.empty() && !match ) {
            return false;
        }
    }

    if( !material.empty() ) {
        std::vector < material_id > material_evaluated;
        material_evaluated.reserve( material.size() );
        for( const str_or_var &material_eval : material ) {
            material_evaluated.emplace_back( material_eval.evaluate( d ) );
        }
        match = false;
        for( material_id id : material_evaluated ) {
            if( loc->made_of( id ) > 0 ) {
                match = true;
            }
        }
        if( !material_evaluated.empty() && !match ) {
            return false;
        }
    }

    if( !flags.empty() ) {
        std::vector < flag_id > flags_evaluated;
        flags_evaluated.reserve( flags.size() );
        for( const str_or_var &flags_eval : flags ) {
            flags_evaluated.emplace_back( flags_eval.evaluate( d ) );
        }
        match = false;
        for( flag_id flag : flags_evaluated ) {
            if( loc->has_flag( flag ) ) {
                match = true;
            }
        }
        if( !flags_evaluated.empty() && !match ) {
            return false;
        }
    }

    if( !excluded_flags.empty() ) {
        std::vector < flag_id > excluded_flags_evaluated;
        excluded_flags_evaluated.reserve( excluded_flags.size() );
        for( const str_or_var &excluded_flags_eval : excluded_flags ) {
            excluded_flags_evaluated.emplace_back( excluded_flags_eval.evaluate( d ) );
        }
        match = false;
        for( flag_id flag : excluded_flags_evaluated ) {
            if( loc->has_flag( flag ) ) {
                match = true;
            }
        }
        if( !excluded_flags_evaluated.empty() && match ) {
            return false;
        }
    }

    if( uses_energy.has_value() && ccb::domains::items::uses_energy( *(loc) ) != uses_energy.value() ) {
        return false;
    }

    if( is_chargeable.has_value() && ( ( is_chargeable.value() && !ccb::domains::items::is_chargeable( *(loc) ) ) ||
                                       ( !is_chargeable.value() && ( ccb::domains::items::is_chargeable( *(loc) ) || !ccb::domains::items::uses_energy( *(loc) ) ) ) ) ) {
        return false;
    }

    if( worn_only && !guy->is_worn( *loc ) ) {
        return false;
    }
    if( wielded_only && !guy->is_wielding( *loc ) ) {
        return false;
    }
    if( held_only && !( guy->is_worn( *loc ) || guy->is_wielding( *loc ) ) ) {
        return false;
    }

    if( has_condition ) {
        const_dialogue dial( d.const_actor( false )->const_clone(), get_const_talker_for( loc ) );
        if( !condition( dial ) ) {
            return false;
        }
    }

    return true;
}

void run_eoc_vector( const std::vector < effect_on_condition_id > &, const dialogue & )
{
}

std::vector < effect_on_condition_id > load_eoc_vector( const JsonObject &jo,
        std::string_view member, std::string_view )
{
    if( jo.has_member( member ) ) {
        static_cast<void>( jo.get_member( member ) );
    }
    return {};
}

std::vector < eoc_entry >
load_eoc_vector_id_and_var(
    const JsonObject &jo, std::string_view member, std::string_view )
{
    if( jo.has_member( member ) ) {
        static_cast<void>( jo.get_member( member ) );
    }
    return {};
}

std::string bye_message( const npc *npc_actor )
{
    // some dialogues do not have beta actor
    if( !npc_actor ) {
        return "";
    }
    const std::optional < std::string > bye_snippet = npc_actor->myclass->bye_message_override;
    // if no bye_snippet, use default bye snippet
    if( !bye_snippet.has_value() ) {
        return npc_actor->chat_snippets().snip_bye.translated();
    }
    // if null, we want npc to mute bye message
    // snippet categories do not have their own type,
    // therefore do not have type::NULL_ID(), so check it against plain string
    if( bye_snippet.value() == "null" ) {
        return "";
    }
    const std::optional < translation > &bye_message = SNIPPET.random_from_category(
                bye_snippet.value(), ( npc_actor != nullptr ? npc_actor->world() : nullptr ) );
    return bye_message.value_or( no_translation( string_format( "No snippet value for %s",
            bye_snippet.value() ) ) ).translated();
}

talk_topic load_inline_topic( const JsonObject &jo, std::string_view src )
{
    const std::string id = jo.get_string( "id" );
    talk_topics_map()[id].load( jo, src );
    return talk_topic( id );
}

Character *get_character_from_id( const std::string &id_str, ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    // Return the character with character_id, return nullptr if counldn't find the character with character_id
    Character *temp_guy = nullptr;

    character_id char_id;
    try {
        char_id = character_id( std::stoi( id_str ) );
    } catch( const std::exception & ) {
        return nullptr;
    }

    // Check Avatar
    if( world->primary_avatar() != nullptr ) {
        Character &player_character = world->u();
        if( char_id == player_character.getID() ) {
            return &player_character;
        }
    }

    // Check visible NPC
    if( world->creatures() != nullptr ) {
        for( npc *guy : world->creatures()->get_npcs_if( [char_id]( const npc & guy ) {
            return guy.getID() == char_id;
        } ) ) {
            temp_guy = guy;
        }
    }

    // Check NPC in the OverMapBuffer
    if( temp_guy == nullptr && world->overmaps() != nullptr ) {
        temp_guy = world->overmaps()->find_npc( char_id ).get();
    }
    return temp_guy;
}

void run_item_eocs( const dialogue &d, bool is_npc,
                    const std::vector < item_location > &items,
                    std::string_view option, const std::vector < effect_on_condition_id > &true_eocs,
                    const std::vector < effect_on_condition_id > &false_eocs,
                    const std::vector < item_search_data > &data,
                    const item_menu &f, const item_menu_mul &f_mul )
{
    Character *guy = d.actor( is_npc )->get_character();
    const Creature *actor_creature = d.has_actor( is_npc ) ? d.actor( is_npc )->get_creature() :
                                     nullptr;
    if( guy == nullptr ) {
        ccb::sim::WorldRuntime *const rt =
            ( actor_creature != nullptr && actor_creature->world() != nullptr )
            ? actor_creature->world()
            : d.world();
        cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
        guy = &rt->player();
    }
    std::vector < item_location > true_items;
    for( const item_location &loc : items ) {
        // Check if item matches any search_data.
        bool true_tgt = data.empty();
        for( item_search_data datum : data ) {
            if( datum.check( guy, loc, d ) ) {
                true_tgt = true;
                break;
            }
        }
        if( true_tgt ) {
            true_items.push_back( loc );
        }
    }
    const auto run_eoc = []( item_location &,
    const std::vector < effect_on_condition_id > & ) {
    };
    auto filter = [true_items]( const item_location & it ) {
        for( const item_location &true_it : true_items ) {
            if( true_it == it ) {
                return true;
            }
        }
        return false;
    };
    if( option == "all" ) {
        for( item_location target : true_items ) {
            run_eoc( target, true_eocs );
        }
        if( true_items.empty() ) {
            run_eoc_vector( false_eocs, d );
        }
    } else if( option == "random" ) {
        if( !true_items.empty() ) {
            std::shuffle( true_items.begin(), true_items.end(),
                          ccb::sim::random::engine( ( guy != nullptr ? guy->world() : nullptr ) ) );
            run_eoc( true_items.back(), true_eocs );
            true_items.pop_back();
        } else {
            run_eoc_vector( false_eocs, d );
        }
    } else if( option == "manual" ) {
        item_location selected = f( filter );
        run_eoc( selected, true_eocs );
        if( selected.get_item() == nullptr ) {
            run_eoc_vector( false_eocs, d );
        }
    } else if( option == "manual_mult" ) {
        const drop_locations &selected = f_mul( filter );
        for( item_location target : true_items ) {
            bool true_eoc = false;
            for( const drop_location &dloc : selected ) {
                if( target == dloc.first ) {
                    true_eoc = true;
                    break;
                }
            }
            if( true_eoc ) {
                run_eoc( target, true_eocs );
            }
        }
        if( true_items.empty() ) {
            run_eoc_vector( false_eocs, d );
        }
    }
}

void expand_dialogue_variable_tags( std::string &text, const dialogue &d )
{
    const Creature *actor_creature = d.has_alpha ? d.actor( false )->get_creature() :
                                     ( d.has_beta ? d.actor( true )->get_creature() : nullptr );
    ccb::sim::WorldRuntime *const rt =
        ( actor_creature != nullptr && actor_creature->world() != nullptr )
        ? actor_creature->world()
        : d.world();
    cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
    std::unique_ptr<talker> default_talker = talker::create( rt->player() );
    talker &alpha = d.has_alpha ? *d.actor( false ) : *default_talker;
    talker &beta = d.has_beta ? *d.actor( true ) : *default_talker;
    parse_tags( text, alpha, beta, d );
}

void popup_dialogue_message( ccb::sim::WorldRuntime *const world, const std::string &message,
                             const PopupFlags flags )
{
    notify_or_popup_dialogue( world, "npctalk::dialogue_message", message, flags );
    if( world != nullptr ) {
        ccb::domains::game::cancel_activity_or_ignore_query( *world, distraction_type::eoc, "" );
    }
}

void translate_submap_linked_items( submap &sm, const tripoint_rel_ms &offset )
{
    for( int x = 0; x < SEEX; x++ ) {
        for( int y = 0; y < SEEY; y++ ) {
            for( item &it : sm.get_items( point_sm_ms( x, y ) ) ) {
                translate_linked_items( it, offset );
            }
        }
    }
}

void process_eoc( const effect_on_condition_id &, dialogue &, time_duration )
{
}

void queue_eocs( const std::vector < eoc_entry > &, dialogue &, dialogue,
                 duration_or_var const &, bool )
{
}

void run_eocs( const std::vector < eoc_entry > &, dialogue &, dialogue,
               std::optional < dbl_or_var > const &,
               std::optional < std::function < bool( dialogue & )>> const & )
{
}

std::unique_ptr < talker > get_talker( dialogue const &d, std::optional < str_or_var > const &var,
                                       std::optional < var_info > loc, bool parent_beta )
{
    if( !var && !loc ) {
        if( d.has_actor( parent_beta ) ) {
            return d.actor( parent_beta )->clone();
        }
        return {};
    }

    Creature *crit = nullptr;

    if( var ) {
        std::string str = var->evaluate( d );

        if( str.empty() ) {
            return {};
        } else if( str == "u" && d.has_alpha ) {
            return  d.actor( false )->clone();
        } else if( str == "npc" && d.has_beta ) {
            return d.actor( true )->clone();
        } else if( str == "avatar" ) {
            const Creature *actor_creature = d.has_alpha ? d.actor( false )->get_creature() :
                                             ( d.has_beta ? d.actor( true )->get_creature() : nullptr );
            ccb::sim::WorldRuntime *const rt =
                ( actor_creature != nullptr && actor_creature->world() != nullptr )
                ? actor_creature->world()
                : d.world();
            cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
            return talker::create( rt->u() );
        } else {
            const Creature *actor_creature = d.has_alpha ? d.actor( false )->get_creature() :
                                             ( d.has_beta ? d.actor( true )->get_creature() : nullptr );
            ccb::sim::WorldRuntime *const rt =
                ( actor_creature != nullptr && actor_creature->world() != nullptr )
                ? actor_creature->world()
                : d.world();
            crit = get_character_from_id( str, rt );
        }

    } else if( loc ) {
        ccb::sim::WorldRuntime *const rt = d.world();
        if( rt != nullptr && rt->creatures() != nullptr ) {
            crit = rt->creatures()->creature_at( read_var_value( *loc, d ).tripoint() );
        }
    }

    if( crit != nullptr ) {
        return talker::create( *crit );
    }

    debugmsg( R"(run_eocs error: no valid talker\n%s)", d.get_callstack() );
    return {};
}

void translate_linked_items( visitable &items, const tripoint_rel_ms &offset )
{
    items.visit_items( [&]( item * it, item * ) {
        if( ccb::domains::items::has_link_data( *(it) ) && !ccb::domains::items::has_no_links( *(it) ) &&
            ccb::domains::items::link( *(it) ).t_abs_pos != tripoint_abs_ms::invalid ) {
            ccb::domains::items::link( *(it) ).t_abs_pos += offset;
            ccb::domains::items::link( *(it) ).s_bub_pos = tripoint_bub_ms::invalid;
            it->set_var( EOC_CABLE_RELOCATION_TURN_VAR, -1 );
        }
        return VisitResponse::NEXT;
    } );
}

} // namespace ccb::internal::dialogue_split

void translate_vehicle_linked_items( vehicle &veh, const tripoint_rel_ms &offset )
{
    for( const vpart_reference &vpr : veh.get_all_parts() ) {
        for( item &it : veh.get_items( veh.part( vpr.part_index() ) ) ) {
            ccb::internal::dialogue_split::translate_linked_items( it, offset );
        }
    }
    for( const rider_data &rider : veh.get_riders() ) {
        if( rider.psg != nullptr ) {
            if( Character *character = rider.psg->as_character() ) {
                ccb::internal::dialogue_split::translate_linked_items( *character, offset );
            }
        }
    }
}
