#include "dialogue_internal.h"
#include "domains/items/item_thermal_ops.h"

using namespace ccb::internal::dialogue_split;

talk_response::talk_response()
{
    truefalse_condition = []( const_dialogue const & ) {
        return true;
    };
    mission_selected = nullptr;
    // Why aren't these null ids? Well, it turns out most responses give
    // empty ids, so things like the training code check for these empty ids
    // and when it's given a null id, it breaks
    // FIXME: Use null ids
    skill = skill_id();
    style = matype_id();
    proficiency = proficiency_id();
    dialogue_spell = spell_id();
}

talk_response::talk_response( const JsonObject &jo, std::string_view src )
{
    if( jo.has_member( "truefalsetext" ) ) {
        JsonObject truefalse_jo = jo.get_object( "truefalsetext" );
        read_condition( truefalse_jo, "condition", truefalse_condition, true );
        truefalse_jo.read( "true", truetext );
        truefalse_jo.read( "false", falsetext );
    } else {
        jo.read( "text", truetext );
        truefalse_condition = []( const_dialogue const & ) {
            return true;
        };
    }
    if( jo.has_member( "trial" ) ) {
        JsonObject trial_obj = jo.get_object( "trial" );
        trial = talk_trial( trial_obj );
    }
    if( jo.has_member( "success" ) ) {
        JsonObject success_obj = jo.get_object( "success" );
        success = talk_effect_t( success_obj, "effect", src );
    } else if( jo.has_string( "topic" ) ) {
        // This is for simple topic switching without a possible failure
        success.next_topic = talk_topic( jo.get_string( "topic" ) );
        success.load_effect( jo, "effect", src );
    } else if( jo.has_object( "topic" ) ) {
        success.next_topic = load_inline_topic( jo.get_object( "topic" ), src );
    }
    if( trial && !jo.has_member( "failure" ) ) {
        jo.throw_error( "the failure effect is mandatory if a talk_trial has been defined" );
    }
    if( jo.has_member( "failure" ) ) {
        JsonObject failure_obj = jo.get_object( "failure" );
        failure = talk_effect_t( failure_obj, "effect", src );
    }
    if( jo.has_member( "show_always" ) ) {
        show_always = jo.get_bool( "show_always" );
    }
    if( jo.has_member( "show_reason" ) ) {
        show_reason = jo.get_string( "show_reason" );
    }
    if( jo.has_member( "show_condition" ) ) {
        if( show_always ) {
            jo.throw_error( "show_always and show_condition cannot both be defined" );
        }
        read_condition( jo, "show_condition", show_condition, false );
    }
    // TODO: mission_selected
    // TODO: skill
    // TODO: style
}

json_talk_repeat_response::json_talk_repeat_response( const JsonObject &jo,
        std::string_view src )
{
    if( jo.has_bool( "is_npc" ) ) {
        is_npc = true;
    }
    if( jo.has_bool( "include_containers" ) ) {
        include_containers = true;
    }
    if( jo.has_string( "for_item" ) ) {
        for_item.emplace_back( jo.get_string( "for_item" ) );
    } else if( jo.has_array( "for_item" ) ) {
        for( const std::string line : jo.get_array( "for_item" ) ) {
            for_item.emplace_back( line );
        }
    } else if( jo.has_string( "for_category" ) ) {
        for_category.emplace_back( jo.get_string( "for_category" ) );
    } else if( jo.has_array( "for_category" ) ) {
        for( const std::string line : jo.get_array( "for_category" ) ) {
            for_category.emplace_back( line );
        }
    } else {
        jo.throw_error( "Repeat response with no repeat information!" );
    }
    if( for_item.empty() && for_category.empty() ) {
        jo.throw_error( "Repeat response with empty repeat information!" );
    }
    if( jo.has_object( "response" ) ) {
        JsonObject response_obj = jo.get_object( "response" );
        response = json_talk_response( response_obj, src );
    } else {
        jo.throw_error( "Repeat response with no response!" );
    }
}

json_talk_response::json_talk_response( const JsonObject &jo, std::string_view src )
    : actual_response( jo, src )
{
    load_condition( jo, src );
    get_raw_debug_fields( jo, actual_response.debug_info );
    actual_response.condition = condition;
}

void json_talk_response::set_rules( const talk_response_rules &rules )
{
    if( rules.condition ) {
        condition = rules.condition;
        actual_response.condition = condition;
        actual_response.debug_info["condition"] = "Lua dialogue predicate";
        has_condition_ = true;
    }
    if( rules.show_condition ) {
        actual_response.show_condition = rules.show_condition;
    }
    if( rules.success_actions ) {
        actual_response.success.append_actions( *rules.success_actions );
        actual_response.debug_info.try_emplace( "effect", "Lua dialogue actions" );
    }
    if( rules.failure_actions ) {
        actual_response.failure.append_actions( *rules.failure_actions );
    }
    if( rules.trial_condition ) {
        actual_response.trial.condition = rules.trial_condition;
    }
    if( rules.text_condition ) {
        actual_response.truefalse_condition = rules.text_condition;
    }
    if( rules.false_text ) {
        actual_response.falsetext = *rules.false_text;
    }
}

void json_talk_response::load_condition( const JsonObject &jo, std::string_view )
{
    has_condition_ = jo.has_member( "condition" );
    is_switch = jo.get_bool( "switch", false );
    is_default = jo.get_bool( "default", false );
    read_condition( jo, "condition", condition, true );

    optional( jo, true, "failure_explanation", failure_explanation );
    optional( jo, true, "failure_topic", failure_topic );
}

bool json_talk_response::test_condition( dialogue &d ) const
{
    if( condition ) {
        return condition( d );
    }
    //if condition doesn't exist, it evaluates to true if tested
    return true;
}

const talk_response &json_talk_response::get_actual_response() const
{
    return actual_response;
}

bool json_talk_response::gen_responses( dialogue &d, bool switch_done )
{
    bool condition_result = test_condition( d );

    if( !is_switch || !switch_done || d.debug_ignore_conditionals ) {
        if( condition_result || show_anyways( d ) || d.debug_ignore_conditionals ) {
            actual_response.ignore_conditionals = !condition_result && ( show_anyways( d ) ||
                d.debug_ignore_conditionals );
            d.add_gen_response( actual_response, false, !!condition, condition_result );
            return is_switch && !is_default;
        } else if( !failure_explanation.empty() || !failure_topic.empty() ) {
            // build additional talk responses for failed options with an explanation if details are given
            talk_response tr = talk_response();
            tr.truetext = no_translation(
                              string_format( pgettext( "failure_explanation: actual_response", "*%s: %s" ),
                                             failure_explanation.translated(), actual_response.truetext.translated() ) );
            if( !failure_topic.empty() ) {
                // Default is TALK_NONE otherwise go to the failure topic provided
                tr.success.next_topic = talk_topic( failure_topic );
            }
            d.add_gen_response( tr, false, !!condition, condition_result );
        }
    }
    return false;
}

// repeat responses always go in front
bool json_talk_response::gen_repeat_response( dialogue &d, const itype_id &item_id,
        bool switch_done ) const
{
    if( !is_switch || !switch_done ) {
        if( test_condition( d ) ) {
            talk_response result = actual_response;
            result.success.next_topic.item_type = item_id;
            result.failure.next_topic.item_type = item_id;
            d.add_gen_response( result, !!condition, true, true );
            return is_switch && !is_default;
        }
    }
    return false;
}

static std::string translate_gendered_line(
    const std::string &line,
    const std::vector < std::string > &relevant_genders,
    const dialogue &d
)
{
    GenderMap gender_map;
    for( const std::string &subject : relevant_genders ) {
        if( subject == "npc" ) {
            gender_map[subject] = d.actor( true )->get_grammatical_genders();
        } else if( subject == "u" ) {
            gender_map[subject] = d.actor( false )->get_grammatical_genders();
        } else {
            debugmsg( "Unsupported subject '%s' for grammatical gender in dialogue", subject );
        }
    }
    return gettext_gendered( gender_map, line );
}

dynamic_line_t dynamic_line_t::choose( std::vector<dynamic_line_t> lines )
{
    return dynamic_line_t( [lines = std::move( lines )]( dialogue & d ) {
        return random_entry_ref( d.world(),  lines )( d );
    } );
}

dynamic_line_t dynamic_line_t::join( std::vector<dynamic_line_t> lines )
{
    return dynamic_line_t( [lines = std::move( lines )]( dialogue & d ) {
        std::string result;
        for( const dynamic_line_t &line : lines ) {
            result += line( d );
        }
        return result;
    } );
}

dynamic_line_t dynamic_line_t::gendered( std::string line, std::vector<std::string> subjects )
{
    return dynamic_line_t( [line = std::move( line ),
    subjects = std::move( subjects )]( dialogue & d ) {
        return translate_gendered_line( line, subjects, d );
    } );
}

dynamic_line_t dynamic_line_t::branch( talk_predicate test, dynamic_line_t yes, dynamic_line_t no )
{
    return dynamic_line_t( [test = std::move( test ), yes = std::move( yes ), no = std::move( no )]
    ( dialogue & d ) {
        return ( test( d ) ? yes : no )( d );
    } );
}

dynamic_line_t dynamic_line_t::hint()
{
    return dynamic_line_t( []( dialogue & ) {
        return get_hint();
    } );
}

dynamic_line_t dynamic_line_t::use_reason()
{
    return dynamic_line_t( []( dialogue & d ) {
        return std::exchange( d.reason, {} );
    } );
}

dynamic_line_t dynamic_line_t::list_faction_camp_sites()
{
    return dynamic_line_t( []( dialogue & ) {
        const auto &sites = recipe_group::get_recipes_by_id( "all_faction_base_types" );
        if( sites.empty() ) {
            return std::string( _( "I can't think of a single place I can build a camp." ) );
        }
        std::string tmp = "I can start a new camp as a ";
        tmp += enumerate_as_string( sites.begin(), sites.end(),
        []( const std::pair < recipe_id, translation > &site ) {
            return site.second.translated();
        },
        enumeration_conjunction::or_ );
        return tmp;
    } );
}

dynamic_line_t dynamic_line_t::from_member( const JsonObject &jo,
        std::string_view member_name )
{
    if( jo.has_array( member_name ) ) {
        return dynamic_line_t( jo.get_array( member_name ) );
    } else if( jo.has_object( member_name ) ) {
        JsonObject dl = jo.get_object( member_name );
        if( dl.has_member( "str" ) ) {
            dl.allow_omitted_members();
            translation line;
            jo.read( member_name, line );
            return dynamic_line_t( line );
        } else {
            return dynamic_line_t( dl );
        }
    } else if( jo.has_string( member_name ) ) {
        translation line;
        jo.read( member_name, line );
        return dynamic_line_t( line );
    } else {
        return dynamic_line_t{};
    }
}

dynamic_line_t::dynamic_line_t( const translation &line )
{
    function = [line]( const dialogue & ) {
        return line.translated();
    };
}

dynamic_line_t::dynamic_line_t( const JsonObject &jo )
{
    if( jo.has_member( "concatenate" ) ) {
        std::vector < dynamic_line_t > lines;
        for( const JsonValue entry : jo.get_array( "concatenate" ) ) {
            if( entry.test_string() ) {
                translation line;
                entry.read( line );
                lines.emplace_back( line );
            } else if( entry.test_array() ) {
                lines.emplace_back( entry.get_array() );
            } else if( entry.test_object() ) {
                JsonObject dl = entry.get_object();
                if( dl.has_member( "str" ) ) {
                    dl.allow_omitted_members();
                    translation line;
                    entry.read( line );
                    lines.emplace_back( line );
                } else {
                    lines.emplace_back( dl );
                }
            } else {
                entry.throw_error( "invalid format: must be string, array or object" );
            }
        }
        *this = join( std::move( lines ) );
    } else if( jo.get_bool( "give_hint", false ) ) {
        *this = hint();
    } else if( jo.get_bool( "use_reason", false ) ) {
        *this = use_reason();
    } else if( jo.get_bool( "list_faction_camp_sites", false ) ) {
        *this = list_faction_camp_sites();
    } else if( jo.has_string( "gendered_line" ) ) {
        std::string line;
        mandatory( jo, false, "gendered_line", line, text_style_check_reader() );
        if( !jo.has_array( "relevant_genders" ) ) {
            jo.throw_error(
                R"(dynamic line with "gendered_line" must also have "relevant_genders")" );
        }
        std::vector < std::string > relevant_genders;
        for( const std::string gender : jo.get_array( "relevant_genders" ) ) {
            relevant_genders.push_back( gender );
            if( gender != "npc" && gender != "u" ) {
                jo.throw_error( "Unexpected subject in relevant_genders; expected 'npc' or 'u'" );
            }
        }
        *this = gendered( std::move( line ), std::move( relevant_genders ) );
    } else {
        conditional_t dcondition;
        const dynamic_line_t yes = from_member( jo, "yes" );
        const dynamic_line_t no = from_member( jo, "no" );
        for( const std::string &sub_member : dialogue_data::simple_string_conds() ) {
            if( jo.has_bool( sub_member ) ) {
                // This also marks the member as visited.
                if( !jo.get_bool( sub_member ) ) {
                    jo.throw_error_at( sub_member, "value must be true" );
                }
                dcondition = conditional_t( sub_member );
                function = [dcondition, yes, no]( dialogue & d ) {
                    return ( dcondition( d ) ? yes : no )( d );
                };
                return;
            } else if( jo.has_member( sub_member ) ) {
                dcondition = conditional_t( sub_member );
                const dynamic_line_t yes_member = from_member( jo, sub_member );
                function = [dcondition, yes_member, no]( dialogue & d ) {
                    return ( dcondition( d ) ? yes_member : no )( d );
                };
                return;
            }
        }
        for( const std::string &sub_member : dialogue_data::complex_conds() ) {
            if( jo.has_member( sub_member ) ) {
                dcondition = conditional_t( jo );
                function = [dcondition, yes, no]( dialogue & d ) {
                    return ( dcondition( d ) ? yes : no )( d );
                };
                return;
            }
        }
        jo.throw_error( "dynamic line not supported" );
    }
}

dynamic_line_t::dynamic_line_t( const JsonArray &ja )
{
    std::vector < dynamic_line_t > lines;
    for( const JsonValue entry : ja ) {
        if( entry.test_string() ) {
            translation line;
            entry.read( line );
            lines.emplace_back( line );
        } else if( entry.test_array() ) {
            lines.emplace_back( entry.get_array() );
        } else if( entry.test_object() ) {
            JsonObject dl = entry.get_object();
            if( dl.has_member( "str" ) ) {
                dl.allow_omitted_members();
                translation line;
                entry.read( line );
                lines.emplace_back( line );
            } else {
                lines.emplace_back( dl );
            }
        } else {
            entry.throw_error( "invalid format: must be string, array or object" );
        }
    }
    *this = choose( std::move( lines ) );
}

json_dynamic_line_effect::json_dynamic_line_effect( const JsonObject &jo,
        const std::string &id, std::string_view src )
{
    talk_predicate test;
    read_condition( jo, "condition", test, true );
    effect = talk_effect_t( jo, "effect", src );
    get_raw_debug_fields( jo, debug_info );
    const std::optional<std::string> sentinel = jo.has_string( "sentinel" ) ?
        std::optional<std::string>( jo.get_string( "sentinel" ) ) : std::nullopt;
    configure( std::move( test ), id, sentinel );
}

json_dynamic_line_effect::json_dynamic_line_effect( const talk_entry_rules &rules,
        const std::string &id )
    : effect( rules.actions )
{
    if( rules.condition || rules.once ) {
        debug_info.emplace( "condition", "Lua dialogue predicate" );
    }
    debug_info.emplace( "effect", "Lua dialogue actions" );
    configure( rules.condition, id, rules.once );
}

void json_dynamic_line_effect::configure( talk_predicate test, const std::string &id,
        const std::optional<std::string> &sentinel )
{
    if( !test ) {
        test = []( const const_dialogue & ) {
            return true;
        };
    }
    // if the topic has a sentinel, it means implicitly add a check for the sentinel value
    // and do not run the effects if it is set.  if it is not set, run the effects and
    // set the sentinel
    if( sentinel ) {
        const std::string varname = "sentinel_" + id + "_" + *sentinel;
        condition = [varname, test = std::move( test )]( dialogue & d ) {
            return d.actor( false )->get_value( varname ).str() != "yes" && test( d );
        };
        effect.effects.emplace_back( talk_effect_fun_t::func( [varname]( dialogue & d ) {
            d.actor( false )->set_value( varname, "yes" );
        } ) );
    } else {
        condition = std::move( test );
    }
}

bool json_dynamic_line_effect::test_condition( dialogue &d ) const
{
    return condition( d );
}

void json_dynamic_line_effect::apply( dialogue &d ) const
{
    effect.apply( d );
}

void json_talk_topic::load( const JsonObject &jo, std::string_view src,
                            const talk_topic_rules *rules )
{
    if( rules && rules->line ) {
        dynamic_line = *rules->line;
    } else if( jo.has_member( "dynamic_line" ) ) {
        dynamic_line = dynamic_line_t::from_member( jo, "dynamic_line" );
    }
    if( jo.has_member( "speaker_effect" ) || ( rules && !rules->on_enter.empty() ) ) {
        std::string id = "no_id";
        if( jo.has_string( "id" ) ) {
            id = jo.get_string( "id" );
        } else if( jo.has_array( "id" ) ) {
            id = jo.get_array( "id" ).next_string();
        }
        if( jo.has_object( "speaker_effect" ) ) {
            JsonObject speaker_effect = jo.get_object( "speaker_effect" );
            speaker_effects.emplace_back( speaker_effect, id, src );
        } else if( jo.has_array( "speaker_effect" ) ) {
            for( JsonObject speaker_effect : jo.get_array( "speaker_effect" ) ) {
                speaker_effects.emplace_back( speaker_effect, id, src );
            }
        }
        if( rules ) {
            for( const talk_entry_rules &entry : rules->on_enter ) {
                speaker_effects.emplace_back( entry, id );
            }
        }
    }
    bool insert_above_bottom = false;
    if( jo.has_bool( "insert_before_standard_exits" ) ) {
        insert_above_bottom = jo.get_bool( "insert_before_standard_exits" );
    }
    int dec_count = 0;
    if( insert_above_bottom && !responses.empty() ) {
        if( responses.back().get_actual_response().success.next_topic.id == "TALK_DONE" ) {
            dec_count = 1;
        }
        if( responses.size() >= 2 &&
            responses[ responses.size() - 2].get_actual_response().success.next_topic.id == "TALK_NONE" ) {
            dec_count = 2;
        }
    }
    std::size_t index = 0;
    for( JsonObject response : jo.get_array( "responses" ) ) {
        const auto entry = responses.emplace( responses.end() - dec_count, response, src );
        if( rules ) {
            entry->set_rules( rules->responses.at( index++ ) );
        }
    }
    index = 0;
    const auto add_repeat = [&]( const JsonObject & repeat ) {
        repeat_responses.emplace_back( repeat, src );
        if( rules ) {
            repeat_responses.back().response.set_rules( rules->repeats.at( index++ ) );
        }
    };
    if( jo.has_object( "repeat_responses" ) ) {
        add_repeat( jo.get_object( "repeat_responses" ) );
    } else if( jo.has_array( "repeat_responses" ) ) {
        for( JsonObject elem : jo.get_array( "repeat_responses" ) ) {
            add_repeat( elem );
        }
    }
    if( responses.empty() ) {
        jo.throw_error_at( "responses", "no responses for talk topic defined" );
    }
    replace_built_in_responses = jo.get_bool( "replace_built_in_responses",
        replace_built_in_responses );
}

bool json_talk_topic::gen_responses( dialogue &d )
{
    d.responses.reserve( responses.size() ); // A wild guess, can actually be more or less

    bool switch_done = false;
    for( json_talk_response &r : responses ) {
        switch_done |= r.gen_responses( d, switch_done );
    }
    for( const json_talk_repeat_response &repeat : repeat_responses ) {
        talker *actor =  d.actor( repeat.is_npc );
        std::function < bool( const item & ) > filter = return_true < item >;
        for( const itype_id &item_id : repeat.for_item ) {
            if( actor->charges_of( item_id ) > 0 || actor->has_amount( item_id, 1 ) ) {
                switch_done |= repeat.response.gen_repeat_response( d, item_id, switch_done );
            }
        }
        for( const item_category_id &category_id : repeat.for_category ) {
            const bool include_containers = repeat.include_containers;
            const auto items_with = actor->items_with( [category_id,
            include_containers]( const item & it ) {
                if( include_containers ) {
                    return ccb::domains::items::get_category_of_contents( it ).get_id() == category_id;
                }
                return it.type && it.type->category_force == category_id;
            } );
            for( item * const &it : items_with ) {
                switch_done |= repeat.response.gen_repeat_response( d, it->typeId(), switch_done );
            }
        }
    }

    return replace_built_in_responses;
}

cata::flat_set < std::string > json_talk_topic::get_directly_reachable_topics(
    bool only_unconditional ) const
{
    std::vector < std::string > result;

    auto add_reachable_for_response = [&]( const json_talk_response & json_response ) {
        const talk_response &response = json_response.get_actual_response();
        if( !only_unconditional || !json_response.has_condition() ) {
            result.push_back( response.success.next_topic.id );
            result.push_back( response.failure.next_topic.id );
        }
    };

    for( const json_talk_response &r : responses ) {
        add_reachable_for_response( r );
    }
    for( const json_talk_repeat_response &r : repeat_responses ) {
        add_reachable_for_response( r.response );
    }

    return cata::flat_set < std::string > ( result.begin(), result.end() );
}

std::vector < json_talk_response > json_talk_topic::get_responses()
{
    return responses;
}

std::string json_talk_topic::get_dynamic_line( dialogue &d ) const
{
    return dynamic_line( d );
}

std::vector < json_dynamic_line_effect > json_talk_topic::get_speaker_effects() const
{
    return speaker_effects;
}

void json_talk_topic::check_consistency() const
{
    // TODO: check that all referenced topic actually exist. This is currently not possible
    // as they only exist as built in strings, not in the json_talk_topics map.
}

void unload_talk_topics()
{
    talk_topics_map().clear();
}

void load_talk_topic( const JsonObject &jo, std::string_view src )
{
    load_ordered_talk_topic( jo, src, nullptr );
}

void load_ordered_talk_topic( const JsonObject &jo, std::string_view src,
                              const talk_topic_rules *rules )
{
    if( jo.has_array( "id" ) ) {
        for( auto &id : jo.get_string_array( "id" ) ) {
            talk_topics_map()[id].load( jo, src, rules );
        }
    } else {
        const std::string id = jo.get_string( "id" );
        talk_topics_map()[id].load( jo, src, rules );
    }
}

const json_talk_topic *get_talk_topic( const std::string &id )
{
    auto it = talk_topics_map().find( id );
    if( it == talk_topics_map().end() ) {
        return nullptr;
    }
    return &it->second;
}

std::vector < std::string > get_all_talk_topic_ids()
{
    std::vector < std::string > dialogue_ids;
    dialogue_ids.reserve( talk_topics_map().size() );
    for( auto &elem : talk_topics_map() ) {
        dialogue_ids.push_back( elem.first );
    }
    return dialogue_ids;
}
