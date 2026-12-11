#include "legacy_frontends/menus/debug_menu_split_internal.h"

namespace debug_menu
{

namespace
{

enum char_edit_choice {
    CHAR_D_DESC, CHAR_D_SKILLS, CHAR_D_THEORY, CHAR_D_PROF, CHAR_D_STATS, CHAR_D_SPELLS,
    CHAR_D_ITEMS, CHAR_D_DELETE_ITEMS, CHAR_D_DROP_ITEMS, CHAR_D_ITEM_WORN, CHAR_D_RADS,
    CHAR_D_HP, CHAR_D_STAMINA, CHAR_D_MORALE, CHAR_D_PAIN, CHAR_D_NEEDS, CHAR_D_NORMALIZE_BODY,
    CHAR_D_HEALTHY, CHAR_D_STATUS, CHAR_D_MISSION_ADD, CHAR_D_MISSION_EDIT,
    CHAR_D_TELE, CHAR_D_MUTATE, CHAR_D_BIONICS, CHAR_D_CLASS, CHAR_D_ATTITUDE,
    CHAR_D_OPINION, CHAR_D_PERSONALITY, CHAR_D_ADD_EFFECT, CHAR_D_ASTHMA, CHAR_D_PRINT_VARS,
    CHAR_D_WRITE_EOCS, CHAR_D_KILL_XP, CHAR_D_CHECK_TEMP, CHAR_D_EDIT_VARS, CHAR_D_FACTION,
    CHAR_D_ALPHA_EOC, CHAR_D_BETA_EOC
};

std::string build_npc_debug_summary( const npc &np )
{
    std::stringstream data;
    data << np.get_name() << " - " << ( np.get_gender() ? _( "Male" ) : _( "Female" ) ) << " " <<
         np.myclass->get_name() << " " << _( "class ID:" ) << np.myclass.obj().id << std::endl;
    if( !np.get_unique_id().empty() ) {
        data << string_format( _( "Unique Id: %s" ), np.get_unique_id() ) << std::endl;
    }
    data << string_format( _( "Faction: %s (API v%d)" ), np.get_faction()->id.str(),
                           np.get_faction_ver() ) << "; "
         << string_format( _( "Attitude: %s" ), npc_attitude_name( np.get_attitude() ) ) << std::endl;
    if( np.has_destination() ) {
        data << string_format(
                 _( "Destination: %s %s" ), np.goal.to_string(),
                 overmap_buffer.ter( np.goal )->get_name( om_vision_level::full ) ) << std::endl;
    }
    data << string_format( _( "Trust: %d" ), np.op_of_u.trust ) << " "
         << string_format( _( "Fear: %d" ), np.op_of_u.fear ) << " "
         << string_format( _( "Value: %d" ), np.op_of_u.value ) << " "
         << string_format( _( "Anger: %d" ), np.op_of_u.anger ) << std::endl;
    data << string_format( _( "Owed: %d" ), np.op_of_u.owed ) << " "
         << string_format( _( "Sold: %d" ), np.op_of_u.sold ) << std::endl;
    data << string_format( _( "Aggression: %d" ), static_cast<int>( np.personality.aggression ) ) << " "
         << string_format( _( "Bravery: %d" ), static_cast<int>( np.personality.bravery ) ) << " "
         << string_format( _( "Collector: %d" ), static_cast<int>( np.personality.collector ) ) << " "
         << string_format( _( "Altruism: %d" ), static_cast<int>( np.personality.altruism ) ) << std::endl;
    data << _( "Needs:" );
    for( const npc_need &need : np.needs ) {
        data << " " << npc::get_need_str_id( need );
    }
    data << std::endl;
    data << string_format( _( "Total morale: %d" ), np.get_morale_level() ) << std::endl;
    return data.str();
}

void populate_char_edit_menu( uilist &nmenu, const Character &you )
{
    nmenu.addentry( CHAR_D_DESC, true, 'D', "%s",
                    _( "Edit description - name, age, height or blood type" ) );
    nmenu.addentry( CHAR_D_SKILLS, true, 's', "%s", _( "Edit skills" ) );
    nmenu.addentry( CHAR_D_THEORY, true, 'T', "%s", _( "Edit theoretical skill knowledge" ) );
    nmenu.addentry( CHAR_D_PROF, true, 'P', "%s", _( "Edit proficiencies" ) );
    nmenu.addentry( CHAR_D_STATS, true, 't', "%s", _( "Edit stats" ) );
    nmenu.addentry( CHAR_D_SPELLS, true, 'l', "%s", _( "Edit spells" ) );
    nmenu.addentry( CHAR_D_ITEMS, true, 'i', "%s", _( "Grant items" ) );
    nmenu.addentry( CHAR_D_DELETE_ITEMS, true, 'd', "%s", _( "Delete (all) items" ) );
    nmenu.addentry( CHAR_D_DROP_ITEMS, true, 'D', "%s", _( "Drop items" ) );
    nmenu.addentry( CHAR_D_ITEM_WORN, true, 'w', "%s", _( "Wear/wield an item from player's inventory" ) );
    nmenu.addentry( CHAR_D_RADS, true, 'r', "%s", _( "Set radiation" ) );
    nmenu.addentry( CHAR_D_HP, true, 'h', "%s", _( "Set hit points" ) );
    nmenu.addentry( CHAR_D_STAMINA, true, 'S', "%s", _( "Set stamina" ) );
    nmenu.addentry( CHAR_D_MORALE, true, 'o', "%s", _( "Set morale" ) );
    nmenu.addentry( CHAR_D_PAIN, true, 'p', "%s", _( "Cause pain" ) );
    nmenu.addentry( CHAR_D_HEALTHY, true, 'a', "%s", _( "Set health" ) );
    nmenu.addentry( CHAR_D_NEEDS, true, 'n', "%s", _( "Set needs" ) );
    nmenu.addentry( CHAR_D_NORMALIZE_BODY, true, 'N', "%s", _( "Normalize body stats" ) );
    nmenu.addentry( CHAR_D_KILL_XP, true, 'X', "%s", _( "Set kill XP (for mods)" ) );
    nmenu.addentry( CHAR_D_MUTATE, true, 'u', "%s", _( "Mutate" ) );
    nmenu.addentry( CHAR_D_BIONICS, true, 'b', "%s", _( "Edit [b]ionics" ) );
    nmenu.addentry( CHAR_D_STATUS, true,
                    hotkey_for_action( ACTION_PL_INFO, /*maximum_modifier_count=*/1 ),
                    "%s", _( "Status window" ) );
    nmenu.addentry( CHAR_D_TELE, true, 'e', "%s", _( "Teleport" ) );
    nmenu.addentry( CHAR_D_ADD_EFFECT, true, 'E', "%s", _( "Add an effect" ) );
    nmenu.addentry( CHAR_D_CHECK_TEMP, true, 'U', "%s", _( "Print temperature" ) );
    nmenu.addentry( CHAR_D_ASTHMA, true, 'K', "%s", _( "Cause asthma attack" ) );
    nmenu.addentry( CHAR_D_MISSION_EDIT, true, 'M', "%s", _( "Edit missions (WARNING: Unstable!)" ) );
    nmenu.addentry( CHAR_D_PRINT_VARS, true, 'V', "%s", _( "Print vars to file" ) );
    nmenu.addentry( CHAR_D_WRITE_EOCS, true, 'W', "%s",
                    _( "Write effect_on_condition(s) to eocs.output" ) );
    nmenu.addentry( CHAR_D_EDIT_VARS, true, 'v', "%s", _( "Edit vars" ) );

    if( you.is_npc() ) {
        nmenu.addentry( CHAR_D_MISSION_ADD, true, 'm', "%s", _( "Add mission" ) );
        nmenu.addentry( CHAR_D_CLASS, true, 'c', "%s", _( "Randomize with class" ) );
        nmenu.addentry( CHAR_D_ATTITUDE, true, 'A', "%s", _( "Set attitude" ) );
        nmenu.addentry( CHAR_D_OPINION, true, 'O', "%s", _( "Set opinions" ) );
        nmenu.addentry( CHAR_D_PERSONALITY, true, 'P', "%s", _( "Set personality" ) );
        nmenu.addentry( CHAR_D_FACTION, true, 'F', "%s", _( "Set faction" ) );
        nmenu.addentry( CHAR_D_ALPHA_EOC, true, 'r', "%s",
                        _( "Run EOC with character as alpha talker (avatar as beta)" ) );
        nmenu.addentry( CHAR_D_BETA_EOC, true, 't', "%s",
                        _( "Run EOC with character as beta talker (avatar as alpha)" ) );
    }
}

void apply_char_edit_mutate( Character &you )
{
    uilist smenu;
    smenu.addentry( 0, true, 'm', _( "Mutate" ) );
    smenu.addentry( 1, true, 'c', _( "Mutate category" ) );
    smenu.addentry( 2, true, 'r', _( "Reset mutations" ) );
    smenu.query();
    if( smenu.ret == 0 ) {
        wishmutate( &you );
        return;
    }
    if( smenu.ret == 1 ) {
        uilist ssmenu;
        std::vector<std::pair<std::string, mutation_category_id>> mutation_categories_list;
        mutation_categories_list.reserve( mutations_category.size() );
        for( const auto &mut_cat : mutations_category ) {
            mutation_categories_list.emplace_back( mut_cat.first.c_str(), mut_cat.first );
        }
        ssmenu.text = _( "Choose mutation category:" );
        std::sort( mutation_categories_list.begin(), mutation_categories_list.end(), localized_compare );
        int menu_ind = 0;
        for( const auto &mut_cat : mutation_categories_list ) {
            ssmenu.addentry( menu_ind++, true, MENU_AUTOASSIGN, mut_cat.first );
        }
        ssmenu.query();
        if( ssmenu.ret >= 0 && ssmenu.ret < static_cast<int>( mutation_categories_list.size() ) ) {
            ccb::domains::character::give_all_mutations( you, mutation_category_trait::get_category(
                    mutation_categories_list[ssmenu.ret].second ),
                    query_yn( _( "Include post-threshold traits?" ) ) );
        }
        return;
    }
    if( smenu.ret == 2 && query_yn( _( "Remove all mutations?" ) ) ) {
        ccb::domains::character::unset_all_mutations( you );
    }
}

void apply_char_edit_healthy( Character &you )
{
    uilist smenu;
    smenu.addentry( 0, true, 'h', "%s: %d", _( "Health" ), you.get_lifestyle() );
    smenu.addentry( 1, true, 'm', "%s: %d", _( "Health modifier" ), you.get_daily_health() );
    smenu.addentry( 2, true, 'r', "%s: %d", _( "Radiation" ), you.get_rad() );
    smenu.query();
    int value = 0;
    if( smenu.ret == 0 ) {
        value = you.get_lifestyle();
        if( query_int( value, true, _( "Set lifestyle value to?" ) ) ) {
            you.set_lifestyle( value );
        }
    } else if( smenu.ret == 1 ) {
        value = you.get_daily_health();
        if( query_int( value, true, _( "Set the daily health value to?" ) ) ) {
            you.set_daily_health( value );
        }
    } else if( smenu.ret == 2 ) {
        value = you.get_rad();
        if( query_int( value, true, _( "Set the radiation to?" ) ) ) {
            you.set_rad( value );
        }
    }
}

void apply_char_edit_stats_items( Character &you, avatar &player_character, int choice )
{
    switch( choice ) {
        case CHAR_D_SKILLS:
            wishskill( &you );
            break;
        case CHAR_D_THEORY:
            wishskill( &you, true );
            break;
        case CHAR_D_STATS:
            character_edit_stats_menu( you );
            break;
        case CHAR_D_SPELLS:
            change_spells( you );
            break;
        case CHAR_D_PROF:
            wishproficiency( &you );
            break;
        case CHAR_D_ITEMS:
            wishitem( &you );
            break;
        case CHAR_D_DELETE_ITEMS:
            if( query_yn( _( "Delete all items from the target?" ) ) ) {
                you.inventory_state().worn.on_takeoff( you );
                ccb::domains::character::clear_worn( you );
                you.inventory_state().inv->clear();
                you.remove_weapon();
            }
            break;
        case CHAR_D_DROP_ITEMS:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                you.drop( game_menus::inv::multidrop( you ), you.pos_bub() );
            } );
            break;
        case CHAR_D_ITEM_WORN: {
            item_location loc = game_menus::inv::titled_menu( player_character, _( "Make target equip" ) );
            if( !loc ) {
                break;
            }
            item &to_wear = *loc;
            if( to_wear.is_armor() ) {
                ccb::domains::character::on_item_wear( you, to_wear );
                you.inventory_state().worn.wear_item( you, to_wear, false, false );
            } else if( !to_wear.is_null() ) {
                you.set_wielded_item( to_wear );
                item_location wielded = you.get_wielded_item();
                cata::event e = cata::event::make<event_type::character_wields_item>( you.getID(),
                                wielded->typeId() );
                get_event_bus().send_with_talker( &you, &wielded, e );
            }
            break;
        }
        case CHAR_D_RADS: {
            int value = you.get_rad();
            if( query_int( value, true, _( "Set rads to?" ) ) ) {
                you.set_rad( value );
            }
            break;
        }
        case CHAR_D_HP:
            character_edit_hp_menu( you );
            break;
        case CHAR_D_STAMINA: {
            int value = you.get_stamina();
            if( query_int( value, true, _( "Set stamina to?  Max: %d, Current:" ), you.get_stamina_max() ) ) {
                if( value >= 0 && value <= you.get_stamina_max() ) {
                    you.set_stamina( value );
                } else {
                    add_msg( m_bad, _( "Target stamina value out of bounds!" ) );
                }
            }
            break;
        }
        case CHAR_D_MORALE: {
            int value = you.get_morale_level();
            if( query_int( value, true, _( "Set the morale to?" ) ) ) {
                you.rem_morale( morale_perm_debug );
                const int morale_level_delta = value - you.get_morale_level();
                you.add_morale( morale_perm_debug, morale_level_delta );
                ccb::domains::character::apply_persistent_morale( you );
            }
            break;
        }
        case CHAR_D_KILL_XP: {
            int value = you.identity().kill_xp;
            if( query_int( value, true, _( "Set kill XP to?" ) ) ) {
                you.identity().kill_xp = value;
            }
            break;
        }
        case CHAR_D_DESC:
            character_edit_desc_menu( you );
            break;
        case CHAR_D_PAIN: {
            int value = 0;
            if( query_int( value, false, _( "Cause how much additional pain?  Current pain: %d" ),
                           you.get_pain() ) ) {
                you.mod_pain( value );
            }
            break;
        }
        case CHAR_D_NEEDS:
            character_edit_needs_menu( you );
            break;
        case CHAR_D_NORMALIZE_BODY:
            normalize_body( you );
            break;
        case CHAR_D_MUTATE:
            apply_char_edit_mutate( you );
            break;
        case CHAR_D_BIONICS:
            wishbionics( &you );
            break;
        case CHAR_D_HEALTHY:
            apply_char_edit_healthy( you );
            break;
        default:
            break;
    }
}

bool apply_char_edit_npc_choice( Character &you, npc *np, int choice )
{
    switch( choice ) {
        case CHAR_D_OPINION:
            character_edit_opinion_menu( np );
            return true;
        case CHAR_D_PERSONALITY:
            character_edit_personality_menu( np );
            return true;
        case CHAR_D_MISSION_ADD: {
            uilist types;
            types.text = _( "Choose mission type" );
            const auto &all_missions = mission_type::get_all();
            std::vector<const mission_type *> mts;
            for( size_t i = 0; i < all_missions.size(); i++ ) {
                types.addentry( i, true, -1, all_missions[i].tname() );
                mts.push_back( &all_missions[i] );
            }
            types.query();
            if( types.ret >= 0 && types.ret < static_cast<int>( mts.size() ) ) {
                np->add_new_mission( get_missions().reserve_new( mts[types.ret]->id, np->getID() ) );
            }
            return true;
        }
        case CHAR_D_CLASS: {
            uilist classes;
            classes.text = _( "Choose new class" );
            std::vector<npc_class_id> ids;
            size_t i = 0;
            for( const npc_class &cl : npc_class::get_all() ) {
                ids.push_back( cl.id );
                classes.addentry( i++, true, -1, string_format( _( "%1$s (ID: %2$s)" ), cl.get_name(),
                                  cl.id.c_str() ) );
            }
            classes.query();
            if( classes.ret < static_cast<int>( ids.size() ) && classes.ret >= 0 ) {
                np->bind_world( &g->runtime() );
                np->randomize( ids[classes.ret] );
            }
            return true;
        }
        case CHAR_D_ATTITUDE: {
            uilist attitudes_ui;
            attitudes_ui.text = _( "Choose new attitude" );
            std::vector<npc_attitude> attitudes;
            for( int i = NPCATT_NULL; i < NPCATT_END; i++ ) {
                npc_attitude att_id = static_cast<npc_attitude>( i );
                std::string att_name = npc_attitude_name( att_id );
                attitudes.push_back( att_id );
                if( att_name != _( "Unknown attitude" ) ) {
                    attitudes_ui.addentry( i, true, -1, att_name );
                }
            }
            attitudes_ui.query();
            if( attitudes_ui.ret < static_cast<int>( attitudes.size() ) && attitudes_ui.ret >= 0 ) {
                np->set_attitude( attitudes[attitudes_ui.ret] );
            }
            return true;
        }
        case CHAR_D_FACTION:
            if( const faction *fac = select_faction() ) {
                you.as_npc()->set_fac( fac->id );
            }
            return true;
        default:
            return false;
    }
}

void apply_char_edit_misc_and_npc( Character &you, npc *np, avatar &player_character, map &here,
                                   int choice )
{
    if( apply_char_edit_npc_choice( you, np, choice ) ) {
        return;
    }
    switch( choice ) {
        case CHAR_D_STATUS:
            you.disp_info( true );
            break;
        case CHAR_D_MISSION_EDIT:
            mission_debug::edit( you );
            break;
        case CHAR_D_TELE:
            if( const std::optional<tripoint_bub_ms> newpos = g->look_around() ) {
                you.setpos( here, *newpos );
                if( &you == &get_avatar() ) {
                    if( you.is_mounted() ) {
                        you.body_state().mounted_creature->setpos( here, *newpos );
                    }
                    g->update_map( player_character );
                }
            }
            break;
        case CHAR_D_ADD_EFFECT:
            wisheffect( you );
            break;
        case CHAR_D_CHECK_TEMP:
            for( const bodypart_id &bp : you.get_all_body_parts() ) {
                add_msg( string_format( "%s: temperature: %f K, temperature conv: %f K, wetness: %d", bp->name,
                                        units::to_kelvin( you.get_part_temp_cur( bp ) ),
                                        units::to_kelvin( you.get_part_temp_conv( bp ) ),
                                        you.get_part_wetness( bp ) ) );
            }
            break;
        case CHAR_D_ASTHMA:
            you.set_mutation( trait_ASTHMA );
            you.add_effect( effect_asthma, 10_minutes );
            break;
        case CHAR_D_PRINT_VARS:
            write_to_file( "var_list.output", [&you]( std::ostream & testfile ) {
                testfile << "Character Name: " + you.get_name() << std::endl;
                testfile << "|;key;value;" << std::endl;
                for( const auto &value : you.get_values() ) {
                    testfile << "|;" << value.first << ";" << value.second.to_string() << ";" << std::endl;
                }
            }, "var_list" );
            popup( _( "Var list written to var_list.output" ) );
            break;
        case CHAR_D_WRITE_EOCS:
            popup( _( "C++ EOC runtime has been retired." ) );
            break;
        case CHAR_D_EDIT_VARS: {
            global_variables::impl_t &vals = you.get_values();
            edit_vars( string_format( _( "Edit %s's variables" ), you.disp_name() ), vals );
            break;
        }
        case CHAR_D_ALPHA_EOC:
            run_eoc_menu( &you, true );
            break;
        case CHAR_D_BETA_EOC:
            run_eoc_menu( &you );
            break;
        default:
            break;
    }
}

} // namespace

void character_edit_menu()
{
    map &here = get_map();

    std::vector<tripoint_bub_ms> locations;
    uilist charmenu;
    charmenu.title = _( "Edit which character?" );
    int charnum = 0;
    avatar &player_character = get_avatar();
    charmenu.addentry( charnum++, true, MENU_AUTOASSIGN, "%s", _( "You" ) );
    locations.emplace_back( player_character.pos_bub() );
    for( const npc &guy : g->all_npcs() ) {
        charmenu.addentry( charnum++, true, MENU_AUTOASSIGN, guy.get_name() );
        locations.emplace_back( guy.pos_bub() );
    }

    pointmenu_cb callback( locations );
    charmenu.callback = &callback;
    charmenu.query();
    if( charmenu.ret < 0 || static_cast<size_t>( charmenu.ret ) >= locations.size() ) {
        return;
    }
    npc *np = get_creature_tracker().creature_at<npc>( locations[charmenu.ret], false );
    Character &you = np ? *np->as_character() : *player_character.as_character();

    uilist nmenu;
    nmenu.text = np != nullptr ? build_npc_debug_summary( *np ) : _( "Player" );
    populate_char_edit_menu( nmenu, you );
    nmenu.query();

    apply_char_edit_stats_items( you, player_character, nmenu.ret );
    apply_char_edit_misc_and_npc( you, np, player_character, here, nmenu.ret );
}

void faction_edit_opinion_menu( faction *fac )
{
    uilist smenu;
    smenu.addentry( 0, true, 'l', "%s: %d", _( "Like" ), fac->likes_u );
    smenu.addentry( 1, true, 'r', "%s: %d", _( "Respect" ), fac->respects_u );
    smenu.addentry( 2, true, 't', "%s: %d", _( "Trust" ), fac->trusts_u );

    smenu.query();
    int value;
    switch( smenu.ret ) {
        case 0:
            value = fac->likes_u;
            if( query_int( value, true, _( "Change like to?" ) ) ) {
                fac->likes_u = value;
            }
            break;
        case 1:
            value = fac->respects_u;
            if( query_int( value, true, _( "Change respect to?" ) ) ) {
                fac->respects_u = value;
            }
            break;
        case 2:
            value = fac->trusts_u;
            if( query_int( value, true, _( "Change trust to?" ) ) ) {
                fac->trusts_u = value;
            }
            break;
    }
}

void faction_edit_larder_menu( faction *fac )
{
    std::vector<cata::list<std::pair<time_point, nutrients>>::iterator> supplies_by_expiry;
    fac->prune_food_supply();
    cata::list<std::pair<time_point, nutrients>> &food_supply = fac->debug_food_supply();
    supplies_by_expiry.reserve( food_supply.size() );
    for( auto it = food_supply.begin(); it != food_supply.end(); ++it ) {
        supplies_by_expiry.push_back( it );
    }

    uilist entry_query;
    entry_query.ret = 0;
    entry_query.title = _( "Edit which entry?" );
    for( size_t i = 0; i < supplies_by_expiry.size(); ++i ) {
        entry_query.addentry( i, true, 0, _( "%d kcal, expires %s" ), supplies_by_expiry[i]->second.kcal(),
                              to_string( supplies_by_expiry[i]->first ) );
    }

    while( entry_query.ret != UILIST_CANCEL ) {
        entry_query.query();

        if( entry_query.ret < 0 || static_cast<size_t>( entry_query.ret ) >= supplies_by_expiry.size() ) {
            break;
        }
        nutrients &entry = supplies_by_expiry[entry_query.ret]->second;

        uilist smenu;
        smenu.addentry( 0, true, 'l', _( "kcal: have stored %i" ), entry.kcal() );
        const auto &vits = vitamin::all();
        for( const vitamin &v : vits ) {
            smenu.addentry( -1, true, 0, _( "%s: have stored %d" ), v.name(),
                            entry.get_vitamin( v.id ) );
        }

        smenu.query();
        int value;
        switch( smenu.ret ) {
            case 0:
                value = entry.kcal();
                if( query_int( value, true, _( "Change food to?" ) ) ) {
                    entry.calories = ( value * 1000 );
                }
                break;
            default:
                if( smenu.ret >= 1 && smenu.ret < static_cast<int>( vits.size() + 1 ) ) {
                    const vitamin &vit = *std::next( vits.begin(), smenu.ret - 1 );
                    value = entry.get_vitamin( vit.id );
                    if( query_int( value, true, _( "Set %s to?" ), vit.name() ) ) {
                        entry.set_vitamin( vit.id, value );
                    }
                }
        }
    }
}

void faction_edit_menu()
{

    faction *const fac = select_faction();

    if( fac == nullptr ) {
        return;
    }

    uilist nmenu;

    std::stringstream data;
    data << fac->get_name() << std::endl;
    data << fac->describe() << std::endl;
    data << string_format( _( "Id: %s" ), fac->id.c_str() ) << std::endl;
    data << string_format( _( "Wealth: %d" ), fac->wealth ) << " | "
         << string_format( _( "Currency: %s" ), fac->currency.obj().nname( fac->wealth ) ) << std::endl;
    data << string_format( _( "Size: %d" ), fac->size ) << " | "
         << string_format( _( "Power: %d" ), fac->power ) << " | "
         << string_format( _( "Food Supply: %d" ), fac->food_supply().kcal() ) << std::endl;
    data << string_format( _( "Like: %d" ), fac->likes_u ) << " | "
         << string_format( _( "Respect: %d" ), fac->respects_u ) << " | "
         << string_format( _( "Trust: %d" ), fac->trusts_u ) << std::endl;
    data << string_format( _( "Known by you: %s" ), fac->known_by_u ? "true" : "false" ) << " | "
         << string_format( _( "Lone wolf: %s" ), fac->lone_wolf_faction ? "true" : "false" ) << std::endl;
    data << string_format( _( "Steal mode: %s" ),
                           fac->steal_persist ? ( *fac->steal_persist ? "thief" : "honest" ) : "ask" ) << std::endl;

    nmenu.text = data.str();

    enum {
        D_WEALTH, D_SIZE, D_POWER, D_FOOD, D_OPINION, D_KNOWN, D_LONE, D_THIEF
    };
    nmenu.addentry( D_WEALTH, true, 'w', "%s", _( "Set wealth" ) );
    nmenu.addentry( D_SIZE, true, 's', "%s", _( "Set size" ) );
    nmenu.addentry( D_POWER, true, 'p', "%s", _( "Set power" ) );
    nmenu.addentry( D_FOOD, true, 'f', "%s", _( "Set food supply" ) );
    nmenu.addentry( D_OPINION, true, 'o', "%s", _( "Set opinions" ) );
    nmenu.addentry( D_KNOWN, true, 'n', "%s", _( "Toggle Known by you" ) );
    nmenu.addentry( D_LONE, true, 'l', "%s", _( "Toggle Lone wolf" ) );
    nmenu.addentry( D_THIEF, true, 't', "%s", _( "Reset steal mode" ) );

    nmenu.query();
    int value;
    switch( nmenu.ret ) {
        case D_WEALTH:
            value = fac->wealth;
            if( query_int( value, true, _( "Change wealth to?" ) ) ) {
                fac->wealth = value;
            }
            break;
        case D_SIZE:
            value = fac->size;
            if( query_int( value, true, _( "Change size to?" ) ) ) {
                fac->size = value;
            }
            break;
        case D_POWER:
            value = fac->power;
            if( query_int( value, true, _( "Change power to?" ) ) ) {
                fac->power = value;
            }
            break;
        case D_FOOD:
            faction_edit_larder_menu( fac );
            break;
        case D_OPINION:
            faction_edit_opinion_menu( fac );
            break;
        case D_KNOWN:
            fac->known_by_u = !fac->known_by_u;
            break;
        case D_LONE:
            fac->lone_wolf_faction = !fac->lone_wolf_faction;
            break;
        case D_THIEF:
            fac->steal_persist = std::nullopt;
            break;
    }
}


} // namespace debug_menu
