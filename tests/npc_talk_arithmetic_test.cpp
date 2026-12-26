#include "npc_talk_test_helpers.h"
#include "domains/character/char_progression_social_ops.h"

static const bionic_id bio_power_storage( "bio_power_storage" );

static const item_category_id item_category_food( "food" );
static const item_category_id item_category_manual( "manual" );

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_bottle_glass( "bottle_glass" );

static const morale_type morale_haircut( "morale_haircut" );

static const mtype_id mon_zombie( "mon_zombie" );

static const proficiency_id proficiency_prof_test( "prof_test" );

static const skill_id skill_driving( "driving" );

static const spell_id spell_test_spell_json( "test_spell_json" );
static const spell_id spell_test_spell_lava( "test_spell_lava" );
static const spell_id spell_test_spell_pew( "test_spell_pew" );

static const trait_id trait_test_trait( "test_trait" );

TEST_CASE( "npc_compare_int", "[npc_talk]" )
{
    calendar::turn = calendar::turn_zero;
    calendar::start_of_cataclysm = calendar::turn_zero;
    calendar::start_of_game = calendar::turn_zero;

    dialogue d;
    npc &beta = prep_test( d );
    Character &player_character = get_avatar();
    clear_avatar();

    player_character.set_str_bonus( 0 );
    player_character.set_dex_bonus( 0 );
    player_character.set_int_bonus( 0 );
    player_character.set_per_bonus( 0 );
    player_character.set_str_base( 4 );
    player_character.set_dex_base( 4 );
    player_character.set_int_base( 4 );
    player_character.set_per_base( 4 );
    beta.set_str_bonus( 0 );
    beta.set_dex_bonus( 0 );
    beta.set_int_bonus( 0 );
    beta.set_per_bonus( 0 );
    beta.set_str_base( 8 );
    beta.set_dex_base( 8 );
    beta.set_int_base( 8 );
    beta.set_per_base( 8 );
    player_character.identity().kill_xp = 50;
    for( npc *guy : g->allies() ) {
        talk_function::leave( *guy );
    }
    player_character.identity().cash = 0;
    beta.op_of_u.owed = 0;
    const skill_id skill = skill_driving;
    player_character.set_skill_level( skill, 0 );

    tripoint_bub_ms loc = get_avatar().pos_bub() + tripoint::east;
    monster &dummy_monster = spawn_test_monster( "mon_dragon_dummy", loc );

    get_weather().temperature = units::from_fahrenheit( 19 );
    get_weather().windspeed = 20;
    get_weather().weather_precise->temperature = units::from_fahrenheit( 19 );
    get_weather().weather_precise->windpower = 20;
    get_weather().weather_precise->humidity = 20;
    get_weather().weather_precise->pressure = 20;
    get_weather().clear_temp_cache();
    player_character.set_stored_kcal( 118169 );
    player_character.remove_items_with( []( const item & it ) {
        return ccb::domains::items::get_category_shallow( it ).get_id() == item_category_manual ||
               ccb::domains::items::get_category_shallow( it ).get_id() == item_category_food ||
               it.typeId() == itype_bottle_glass;
    } );
    player_character.remove_value( "test_var_time_test_test" );
    calendar::turn = calendar::turn_zero;

    int expected_answers = 7;
    if( player_character.progression().magic->max_mana( player_character ) == 900 ) {
        expected_answers++;
    }

    d.add_topic( "TALK_TEST_COMPARE_INT" );
    gen_response_lines( d, expected_answers );
    CHECK( d.responses[ 0 ].text == "This is a math test response that increments by 1." );
    CHECK( d.responses[ 1 ].text == "This is a math test response that increments by 2." );
    CHECK( d.responses[ 2 ].text == "This is a u_add_var time test response." );
    CHECK( d.responses[expected_answers - 2].text == "Exp of Pew, Pew is -1." );
    CHECK( d.responses[expected_answers - 1].text ==
           "Test Proficiency total learning time is 24 hours." );

    beta.set_str_base( 9 );
    beta.set_dex_base( 10 );
    beta.set_int_base( 11 );
    beta.set_per_base( 12 );
    time_point then = calendar::turn;
    calendar::turn = calendar::turn + time_duration( 4_days );
    REQUIRE( then < calendar::turn );
    // Increment the u var by 1, so that it has a value of 1.
    talk_effect_t &effects = d.responses[ 0 ].success;
    effects.apply( d );
    // Increment the npc var by 2, so that it has a value of 2.
    effects = d.responses[ 1 ].success;
    effects.apply( d );
    // Create a u time variable.
    effects = d.responses[ 2 ].success;
    effects.apply( d );
    talk_function::follow( beta );
    player_character.identity().cash = 13;
    beta.op_of_u.owed = 14;
    player_character.set_skill_level( skill, 8 );
    get_weather().weather_precise->temperature = units::from_fahrenheit( 21 );
    get_weather().weather_precise->windpower = 15;
    get_weather().weather_precise->humidity = 16;
    get_weather().weather_precise->pressure = 17;
    get_weather().clear_temp_cache();
    player_character.setpos( tripoint_abs_ms{ -1, -2, -3 } );
    player_character.set_pain( 21 );
    player_character.add_bionic( bio_power_storage );
    player_character.set_power_level( 22_mJ );
    ccb::domains::character::set_max_power_level( player_character,  44_mJ );
    player_character.clear_morale();
    player_character.add_morale( morale_haircut, 23 );
    player_character.set_hunger( 26 );
    player_character.set_thirst( 27 );
    player_character.set_stored_kcal( 118169 );
    player_character.inventory_state().worn.wear_item( player_character, item( itype_backpack ), false,
            false );
    player_character.inventory_state().inv->add_item( item( itype_bottle_glass ) );
    player_character.inventory_state().inv->add_item( item( itype_bottle_glass ) );
    player_character.inventory_state().inv->add_item( item( itype_bottle_glass ) );
    cata::event e = cata::event::make<event_type::character_kills_monster>(
                        get_player_character().getID(), mon_zombie, 0 );
    get_event_bus().send_with_talker( get_player_character().as_character(), dummy_monster.as_monster(),
                                      e );
    player_character.progression().magic->learn_spell( spell_test_spell_json, player_character, false );
    player_character.set_mutation( trait_test_trait ); // Give the player the spell scool test_trait
    player_character.progression().magic->set_spell_level( spell_test_spell_json, 1,
            &player_character );
    player_character.progression().magic->learn_spell( spell_test_spell_pew, player_character, true );
    player_character.progression().magic->set_spell_level( spell_test_spell_pew, 4, &player_character );
    player_character.progression().magic->learn_spell( spell_test_spell_lava, player_character, true );
    player_character.progression().magic->set_spell_level( spell_test_spell_lava, 12,
            &player_character );
    ccb::domains::character::set_proficiency_practice( player_character,  proficiency_prof_test,
            12_hours );
    // Set focus after killing monster, since the character
    // gains weakpoint proficiency practice which lowers focus
    // (see kill_tracker::notify() -> weakpoint_families::practice_kill())
    ccb::domains::character::set_focus( player_character,  24 );
    player_character.set_str_bonus( 0 );
    player_character.set_dex_bonus( 0 );
    player_character.set_int_bonus( 0 );
    player_character.set_per_bonus( 0 );
    player_character.set_str_base( 5 );
    player_character.set_dex_base( 6 );
    player_character.set_int_base( 7 );
    player_character.set_per_base( 8 );
    player_character.progression().magic->set_mana( 25 );

    // Each response is separated out into a single line for easier browsing.
    // TODO: Reliably test the random number generator.
    std::vector<std::string> expected_responses = {
        "This is a math test response that increments by 1.",
        "This is a math test response that increments by 2.",
        "PC strength is five.",
        "PC dexterity is six.",
        "PC intelligence is seven.",
        "PC perception is eight.",
        "NPC strength is nine.",
        "NPC dexterity is ten.",
        "NPC intelligence is eleven.",
        "NPC perception is twelve.",
        "PC Custom var is one.",
        "NPC Custom var is two.",
        "This is a u_var time test response for > 3_days.",
        "time_since_cataclysm > 3_days.",
        "time_since_cataclysm in days > 3", //NOTE: Extra conditional response inserted after this for next part of test, ctrl+f "insert" if reordering/removing this element!
        "Allies equals 1",
        "Cash equals 13",
        "Owed amount equals 14",
        "Driving skill more than or equal to 5",
        "Temperature is 21.",
        "Windpower is 15.",
        "Humidity is 16.",
        "Pressure is 17.",
        "Pos_x is -1.",
        "Pos_y is -2.",
        "Pos_z is -3.",
        "Pain level is 21.",
        "Bionic power is 22.",
        "Bionic power max is 44.",
        "Bionic power is at 50%.",
        "Morale is 23.",
        "Focus is 24.",
        "Mana is 25.",
        "Mana max is 900.",
        "Mana is at 2%.",
        "Hunger is 26.",
        "Thirst is 27.",
        "Stored kcal is 118'169.",
        "Has 3 glass bottles.",
        "Has more or equal to 35 experience.",
        "Highest spell level in school test_trait is 1.",
        "Spell level of Pew, Pew is 4.",
        "Spell level of highest spell is 12.",
        "Exp of Pew, Pew is 11006.",
        "Test Proficiency learning is 50% out of 100%.",
        "Test Proficiency learning done is 12 hours total.",
        "Test Proficiency learning is 50% learnt.",
        "Test Proficiency learning is 500 permille learnt.",
        "Test Proficiency total learning time is 24 hours.",
        "Test Proficiency time lest to learn is 12h."
    };

    expected_answers = expected_responses.size();
    gen_response_lines( d, expected_answers );
    for( int i = 0; i < expected_answers; i++ ) {
        // Offset by one here for human ease-of-use. Vectors count from 0, people don't.
        const std::string TEST_INFO = string_format( "Response # %d of %d", i + 1, expected_answers );
        CAPTURE( TEST_INFO );
        CHECK( d.responses[ i ].text == expected_responses[i] );
    }

    // This activates a new response, so we add it to the container and check again.
    calendar::turn = calendar::turn + time_duration( 4_days );
    const std::string extra_test_response = "This is a time since u_var test response for > 3_days.";

    const int extra_response_pos = std::distance( expected_responses.begin(),
                                   std::find( expected_responses.begin(), expected_responses.end(),
                                           "time_since_cataclysm in days > 3" ) ) + 1;
    expected_responses.insert( expected_responses.begin() + extra_response_pos, extra_test_response );
    expected_answers = expected_responses.size();
    gen_response_lines( d, expected_answers );
    CHECK( d.responses[ extra_response_pos ].text == expected_responses[extra_response_pos] );

    // Teardown
    player_character.remove_value( "test_var_time_test_test" );
}

TEST_CASE( "npc_arithmetic", "[npc_talk]" )
{
    tripoint_abs_ms pos;

    dialogue d;
    npc &beta = prep_test( d );
    Character &player_character = get_avatar();

    d.add_topic( "TALK_TEST_ARITHMETIC" );
    gen_response_lines( d, 31 );

    // make sure tested scenarios haven't messed with our start time
    calendar::start_of_cataclysm = calendar::turn_zero;
    calendar::start_of_game = calendar::turn_zero;
    calendar::turn = calendar::turn_zero;
    REQUIRE( calendar::turn == time_point( 0 ) );
    // "Sets time since cataclysm to 1."
    talk_effect_t &effects = d.responses[ 0 ].success;
    effects.apply( d );
    CHECK( calendar::turn == time_point( 1 ) );

    get_weather().weather_precise->temperature = units::from_fahrenheit( 20 );
    get_weather().clear_temp_cache();
    // "Sets temperature to 2."
    effects = d.responses[ 1 ].success;
    effects.apply( d );
    CHECK( units::to_fahrenheit( get_weather().weather_precise->temperature ) == Approx( 2 ).margin(
               0.01 ) );

    get_weather().weather_precise->windpower = 20;
    get_weather().clear_temp_cache();
    // "Sets windpower to 3."
    effects = d.responses[ 2 ].success;
    effects.apply( d );
    CHECK( get_weather().weather_precise->windpower == 3 );

    get_weather().weather_precise->humidity = 20;
    get_weather().clear_temp_cache();
    // "Sets humidity to 4."
    effects = d.responses[ 3 ].success;
    effects.apply( d );
    CHECK( get_weather().weather_precise->humidity == 4 );

    get_weather().weather_precise->pressure = 20;
    get_weather().clear_temp_cache();
    // "Sets pressure to 5."
    effects = d.responses[ 4 ].success;
    effects.apply( d );
    CHECK( get_weather().weather_precise->pressure == 5 );

    player_character.set_str_base( 10 );
    // "Sets base strength to 6."
    effects = d.responses[ 5 ].success;
    effects.apply( d );
    CHECK( player_character.get_str_base() == 6 );

    player_character.set_dex_base( 10 );
    // "Sets base dexterity to 7."
    effects = d.responses[ 6 ].success;
    effects.apply( d );
    CHECK( player_character.get_dex_base() == 7 );

    player_character.set_int_base( 10 );
    // "Sets base intelligence to 8."
    effects = d.responses[ 7 ].success;
    effects.apply( d );
    CHECK( player_character.get_int_base() == 8 );

    player_character.set_per_base( 10 );
    // "Sets base perception to 9."
    effects = d.responses[ 8 ].success;
    effects.apply( d );
    CHECK( player_character.get_per_base() == 9 );

    std::string var_name = "test_var_time_test_test";
    player_character.set_value( var_name, 1 );
    // "Sets custom var to 10."
    effects = d.responses[ 9 ].success;
    effects.apply( d );
    CHECK( player_character.get_value( var_name ) == 10 );

    beta.op_of_u.owed = 0;
    // "Sets owed to 12."
    effects = d.responses[ 10 ].success;
    effects.apply( d );
    CHECK( beta.op_of_u.owed == 12 );

    const skill_id skill = skill_driving;
    // "Sets skill level in driving to 10."
    effects = d.responses[ 11 ].success;
    effects.apply( d );
    CHECK( static_cast<int>( player_character.get_skill_level( skill ) ) == 10 );

    // "Move character position one tile west."
    pos = player_character.pos_abs();
    effects = d.responses[ 12 ].success;
    effects.apply( d );
    CHECK( player_character.pos_abs().x() == pos.x() - 1 );

    // "Move character position two tiles north."
    pos = player_character.pos_abs();
    effects = d.responses[ 13 ].success;
    effects.apply( d );
    CHECK( player_character.pos_abs().y() == pos.y() + 2 );

    // "Sets character z level to -3."
    effects = d.responses[ 14 ].success;
    effects.apply( d );
    CHECK( player_character.posz() == -3 );

    // "Sets pain to 17."
    effects = d.responses[ 15 ].success;
    effects.apply( d );
    CHECK( player_character.get_pain() == 17 );

    player_character.add_bionic( bio_power_storage );
    player_character.set_power_level( 10_mJ );
    ccb::domains::character::set_max_power_level( player_character,  44_mJ );
    // "Sets power to 18."
    effects = d.responses[ 16 ].success;
    effects.apply( d );
    CHECK( player_character.get_power_level().value() == 18 );

    // "Sets power to 20%."
    effects = d.responses[ 17 ].success;
    effects.apply( d );
    CHECK( player_character.get_power_level().value() == 8 );

    // "Sets focus to 19."
    effects = d.responses[ 18 ].success;
    effects.apply( d );
    CHECK( player_character.get_focus() == 19 );

    // "Sets mana to 21."
    effects = d.responses[ 19 ].success;
    effects.apply( d );
    CHECK( player_character.progression().magic->available_mana() == 21 );

    // "Sets mana to 25%."
    effects = d.responses[ 20 ].success;
    effects.apply( d );
    CHECK( player_character.progression().magic->available_mana() ==
           ( player_character.progression().magic->max_mana(
                 player_character ) * 25 ) / 100 );

    // "Sets thirst to 22."
    effects = d.responses[ 21 ].success;
    effects.apply( d );
    CHECK( player_character.get_thirst() == 22 );

    // "Sets stored_kcal to 23."
    effects = d.responses[ 22 ].success;
    effects.apply( d );
    CHECK( player_character.get_stored_kcal() == 23 );

    // Spell tests setup
    if( player_character.progression().magic->knows_spell( spell_test_spell_pew ) ) {
        player_character.progression().magic->forget_spell( spell_test_spell_pew,
                player_character.world() );
    }
    CHECK( player_character.progression().magic->knows_spell( spell_test_spell_pew ) == false );

    // "Sets pew pew's level to -1."
    effects = d.responses[23].success;
    effects.apply( d );
    CHECK( player_character.progression().magic->knows_spell( spell_test_spell_pew ) == false );

    // "Sets pew pew's level to 4."
    effects = d.responses[24].success;
    effects.apply( d );
    CHECK( player_character.progression().magic->knows_spell( spell_test_spell_pew ) == true );
    CHECK( player_character.progression().magic->get_spell( spell_test_spell_pew ).get_level(
               player_character.world() ) == 4 );

    // "Sets pew pew's level to -1."
    effects = d.responses[23].success;
    effects.apply( d );
    CHECK( player_character.progression().magic->knows_spell( spell_test_spell_pew ) == false );

    // "Sets pew pew's exp to 11006."
    effects = d.responses[26].success;
    effects.apply( d );
    CHECK( player_character.progression().magic->knows_spell( spell_test_spell_pew ) == true );
    CHECK( player_character.progression().magic->get_spell( spell_test_spell_pew ).get_level(
               player_character.world() ) == 4 );

    // "Sets pew pew's exp to -1."
    effects = d.responses[25].success;
    effects.apply( d );
    CHECK( player_character.progression().magic->knows_spell( spell_test_spell_pew ) == false );

    // Setup proficiency tests
    if( player_character.has_proficiency( proficiency_prof_test ) ) {
        ccb::domains::character::lose_proficiency( player_character,  proficiency_prof_test, true );
    }
    std::vector<proficiency_id> proficiencies_vector = ccb::domains::character::learning_proficiencies(
                player_character );
    if( std::count( proficiencies_vector.begin(),
                    proficiencies_vector.end(),
                    proficiency_prof_test ) != 0 ) {
        ccb::domains::character::set_proficiency_practiced_time( player_character,  proficiency_prof_test,
                -1 );
    }

    // "Sets Test Proficiency learning done to -1."
    effects = d.responses[28].success;
    effects.apply( d );
    CHECK( player_character.has_proficiency( proficiency_prof_test ) == false );
    proficiencies_vector = ccb::domains::character::learning_proficiencies( player_character );
    CHECK( std::count( proficiencies_vector.begin(),
                       proficiencies_vector.end(),
                       proficiency_prof_test ) == 0 );

    // "Sets Test Proficiency learning done to 24h."
    effects = d.responses[29].success;
    effects.apply( d );
    add_msg( m_bad, "%s: %g", proficiency_prof_test.str(),
             player_character.get_proficiency_practice( proficiency_prof_test ) );
    CHECK( player_character.has_proficiency( proficiency_prof_test ) == true );
    proficiencies_vector = ccb::domains::character::learning_proficiencies( player_character );
    CHECK( std::count( proficiencies_vector.begin(),
                       proficiencies_vector.end(),
                       proficiency_prof_test ) == 0 );

    // "Sets Test Proficiency learning done to 12 hours total."
    effects = d.responses[27].success;
    effects.apply( d );
    CHECK( player_character.has_proficiency( proficiency_prof_test ) == false );
    proficiencies_vector = ccb::domains::character::learning_proficiencies( player_character );
    CHECK( std::count( proficiencies_vector.begin(),
                       proficiencies_vector.end(),
                       proficiency_prof_test ) != 0 );

    // "Sets Test Proficiency learning done to -1."
    effects = d.responses[28].success;
    effects.apply( d );
    CHECK( player_character.has_proficiency( proficiency_prof_test ) == false );
    proficiencies_vector = ccb::domains::character::learning_proficiencies( player_character );
    CHECK( std::count( proficiencies_vector.begin(),
                       proficiencies_vector.end(),
                       proficiency_prof_test ) == 0 );


    // Proficency learning without 'direct': true is impacted by focus
    const auto prof_xp = [&player_character]() {
        return to_seconds<int>( ccb::domains::character::get_proficiency_practiced_time( player_character,
                                proficiency_prof_test ) );
    };

    // For 100 focus
    ccb::domains::character::set_focus( player_character,  100 );
    // No starting XP
    REQUIRE( prof_xp() == 0 );

    // "Learns Test Proficiency for 1h"
    effects = d.responses[30].success;
    effects.apply( d );

    int amt_100 = prof_xp();
    CAPTURE( amt_100 );

    CHECK( player_character.has_proficiency( proficiency_prof_test ) == false );
    proficiencies_vector = ccb::domains::character::learning_proficiencies( player_character );
    CHECK( std::count( proficiencies_vector.begin(),
                       proficiencies_vector.end(),
                       proficiency_prof_test ) == 1 );

    // Reset progress
    ccb::domains::character::set_proficiency_practice( player_character,  proficiency_prof_test,
            0_seconds );
    REQUIRE( prof_xp() == 0 );

    // For 5 focus
    ccb::domains::character::set_focus( player_character,  5 );

    // "Learns Test Proficiency for 1h"
    effects = d.responses[30].success;
    effects.apply( d );

    int amt_5 = prof_xp();
    CAPTURE( amt_5 );

    CHECK( player_character.has_proficiency( proficiency_prof_test ) == false );
    proficiencies_vector = ccb::domains::character::learning_proficiencies( player_character );
    CHECK( std::count( proficiencies_vector.begin(),
                       proficiencies_vector.end(),
                       proficiency_prof_test ) == 1 );

    // Simply check that they're less, don't need to get any fancier
    CHECK( amt_5 < amt_100 );


    // Teardown
    player_character.remove_value( var_name );
}

