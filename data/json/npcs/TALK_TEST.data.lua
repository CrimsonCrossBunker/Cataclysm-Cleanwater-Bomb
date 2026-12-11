local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_START",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = { { text = ccb.content.text("This is a basic test response."), next_topic = "TALK_DONE" } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_FAIL_RESPONSE",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("Never See this."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_show_when"),
            failure_topic = "TALK_TEST_START",
            failure_explanation = ccb.content.text("Impossible Test"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SIMPLE_STATS",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        { text = ccb.content.text("This is a basic test response."), next_topic = "TALK_DONE" },
        {
            text = ccb.content.text("This is a strength test response."),
            next_topic = "TALK_DONE",
            when = predicates.minimum_attribute("speaker", "strength", 7),
        },
        {
            text = ccb.content.text("This is a dexterity test response."),
            next_topic = "TALK_DONE",
            when = predicates.minimum_attribute("speaker", "dexterity", 7),
        },
        {
            text = ccb.content.text("This is an intelligence test response."),
            next_topic = "TALK_DONE",
            when = predicates.minimum_attribute("speaker", "intelligence", 7),
        },
        {
            text = ccb.content.text("This is a perception test response."),
            next_topic = "TALK_DONE",
            when = predicates.minimum_attribute("speaker", "perception", 7),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_NEGATED_STATS",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        { text = ccb.content.text("This is a basic test response."), next_topic = "TALK_DONE" },
        {
            text = ccb.content.text("This is a low strength test response."),
            next_topic = "TALK_DONE",
            when = predicates.negate(predicates.minimum_attribute("speaker", "strength", 7)),
        },
        {
            text = ccb.content.text("This is a low dexterity test response."),
            next_topic = "TALK_DONE",
            when = predicates.negate(predicates.minimum_attribute("speaker", "dexterity", 7)),
        },
        {
            text = ccb.content.text("This is a low intelligence test response."),
            next_topic = "TALK_DONE",
            when = predicates.negate(predicates.minimum_attribute("speaker", "intelligence", 7)),
        },
        {
            text = ccb.content.text("This is a low perception test response."),
            next_topic = "TALK_DONE",
            when = predicates.negate(predicates.minimum_attribute("speaker", "perception", 7)),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_WEARING_AND_TRAIT",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        { text = ccb.content.text("This is a basic test response."), next_topic = "TALK_DONE" },
        {
            text = ccb.content.text("This is a trait test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_any_trait("speaker", { "CANINE_EARS", "LUPINE_EARS", "FELINE_EARS", "URSINE_EARS", "ELFA_EARS" }),
        },
        {
            text = ccb.content.text("This is a short trait test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_trait("speaker", "ELFA_EARS"),
        },
        {
            text = ccb.content.text("This is a wearing test response."),
            next_topic = "TALK_DONE",
            when = predicates.wears("speaker", "badge_marshal"),
        },
        {
            text = ccb.content.text("This is an NPC trait test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_any_trait("interlocutor", { "CANINE_EARS", "LUPINE_EARS", "FELINE_EARS", "URSINE_EARS", "ELFA_EARS" }),
        },
        {
            text = ccb.content.text("This is an NPC short trait test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_trait("interlocutor", "ELFA_EARS"),
        },
        {
            text = ccb.content.text("This is a trait flags test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_flag("speaker", "PSYCHOPATH"),
        },
        {
            text = ccb.content.text("This is an NPC trait flags test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_flag("interlocutor", "SAPIOVORE"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_EFFECT",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        { text = ccb.content.text("This is a basic test response."), next_topic = "TALK_DONE" },
        {
            text = ccb.content.text("This is an NPC effect test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_effect("interlocutor", "gave_quest_item"),
        },
        {
            text = ccb.content.text("This is a player effect test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_effect("speaker", "gave_quest_item"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SERVICE",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a cash test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_text_when_char_cash"),
        },
        {
            text = ccb.content.text("This is an NPC service test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_service_char_cash"),
        },
        {
            text = ccb.content.text("This is an NPC available test response."),
            next_topic = "TALK_DONE",
            when = predicates.actor_state("interlocutor", "available"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_LOCATION",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a om_location_field test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_location_2"),
        },
        {
            text = ccb.content.text("This is a faction camp any test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_location"),
        },
        {
            text = ccb.content.text("This is a om_location_field direction variant response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_location_3"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_NPC_ROLE",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a nearby role test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_npc_role"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_NPC_CLASS",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a class test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_npc_class"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_NPC_ALLIES",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is an NPC allies 1 test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_npc_allies_count_allies"),
        },
        {
            text = ccb.content.text("This an error!  npc allies 2 test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_npc_allies_count_allies_2"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_NPC_RULES",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is an NPC engagement rule test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_npc_rules_3"),
        },
        {
            text = ccb.content.text("This is an NPC aim rule test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_npc_rules"),
        },
        {
            text = ccb.content.text("This is an NPC rule test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_npc_rules_2"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_NPC_NEEDS",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is an NPC thirst test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_npc_needs"),
        },
        {
            text = ccb.content.text("This is an NPC hunger test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_npc_needs_2"),
        },
        {
            text = ccb.content.text("This is an NPC sleepiness test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_npc_needs_no"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_MISSION_GOAL",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a mission goal test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_mission_goal_text_when"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SEASON",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a season spring test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_season_5"),
        },
        {
            text = ccb.content.text("This is a days since Cataclysm 30 test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_shared_line"),
        },
        {
            text = ccb.content.text("This is a season summer test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_season_choices_2"),
        },
        {
            text = ccb.content.text("This is a days since Cataclysm 120 test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_season_2"),
        },
        {
            text = ccb.content.text("This is a season autumn test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_season_4"),
        },
        {
            text = ccb.content.text("This is a days since Cataclysm 210 test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_season"),
        },
        {
            text = ccb.content.text("This is a season winter test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_season_choices"),
        },
        {
            text = ccb.content.text("This is a days since Cataclysm 300 test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_season_3"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_TIME",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        { text = ccb.content.text("This is a basic test response."), next_topic = "TALK_DONE" },
        {
            text = ccb.content.text("This is a is day test response."),
            next_topic = "TALK_DONE",
            when = predicates.conversation_state("daylight"),
        },
        {
            text = ccb.content.text("This is a is night test response."),
            next_topic = "TALK_DONE",
            when = predicates.negate(predicates.conversation_state("daylight")),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SWITCH",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a switch 1 test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_text_when_char_cash"),
            switch = true,
        },
        {
            text = ccb.content.text("This is a switch 2 test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_switch_char_cash_2"),
            switch = true,
        },
        {
            text = ccb.content.text("This is a switch default 1 test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_switch_char_cash"),
            switch = true,
            default = true,
        },
        {
            text = ccb.content.text("This is a switch default 2 test response."),
            next_topic = "TALK_DONE",
            switch = true,
            default = true,
        },
        {
            text = ccb.content.text("This is another basic test response."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_OR",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is an or trait test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_or_char_cash"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_AND",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is an and cash, available, trait test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_and_char_cash"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_NESTED",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a complex nested test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_nested_char_cash"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_TRUE_FALSE_CONDITIONAL",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a true/false true response."),
            false_text = ccb.content.text("This is a true/false false response."),
            text_when = predicates.handler("dlg_cond_test_text_when_char_cash"),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a conditional trial response."),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_test_text_when_char_cash") },
            success = { next_topic = "TALK_TEST_TRUE_CONDITION_NEXT" },
            failure = { next_topic = "TALK_TEST_FALSE_CONDITION_NEXT" },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_EFFECTS",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a u_add_effect - infection response"),
            next_topic = "TALK_DONE",
            actions = { actions.add_effect("speaker", "infection", { turns = 10 }) },
        },
        {
            text = ccb.content.text("This is an npc_add_effect - infection response"),
            next_topic = "TALK_DONE",
            actions = { actions.add_effect("interlocutor", "infection", { permanent = true }) },
        },
        {
            text = ccb.content.text("This is a u_lose_effect - infection response"),
            next_topic = "TALK_DONE",
            actions = { actions.remove_effects("speaker", { "infection" }) },
        },
        {
            text = ccb.content.text("This is an npc_lose_effect - infection response"),
            next_topic = "TALK_DONE",
            actions = { actions.remove_effects("interlocutor", { "infection" }) },
        },
        {
            text = ccb.content.text("This is a u_add_trait - FED MARSHALL response"),
            next_topic = "TALK_DONE",
            actions = { actions.replace_mutation("speaker", "PROF_FED") },
        },
        {
            text = ccb.content.text("This is an npc_add_trait - FED MARSHALL response"),
            next_topic = "TALK_DONE",
            actions = { actions.replace_mutation("interlocutor", "PROF_FED") },
        },
        {
            text = ccb.content.text("This is a u_lose_trait - FED MARSHALL response"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_effects_6") },
        },
        {
            text = ccb.content.text("This is an npc_lose_trait - FED MARSHALL response"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_effects_3") },
        },
        {
            text = ccb.content.text("This is a u_buy_item bottle of beer response"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_effects_beer_bottle_glass") },
        },
        {
            text = ccb.content.text("This is a u_spawn_item plastic bottle response"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_effects_8") },
        },
        {
            text = ccb.content.text("This is a u_spend_cash response"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_effects") },
        },
        {
            text = ccb.content.text("This is a multi-effect response"),
            next_topic = "TALK_DONE",
            actions = { actions.add_effect("speaker", "infected", { turns = 10 }), actions.add_effect("interlocutor", "infected", { permanent = true }), actions.replace_mutation("speaker", "PROF_SWAT"), actions.replace_mutation("interlocutor", "PROF_SWAT"), actions.handler("dlg_act_test_effects_4"), "hostile" },
        },
        {
            text = ccb.content.text("This is an opinion response"),
            next_topic = "TALK_DONE",
            opinion = { trust = 10, fear = 11, value = 12, anger = 13, owed = 14 },
        },
        {
            text = ccb.content.text("This is a u_sell_item plastic bottle response"),
            next_topic = "TALK_DONE",
            actions = { actions.transfer_items("bottle_plastic"), actions.transfer_items("beer", 2) },
        },
        {
            text = ccb.content.text("This is an npc_consume_item beer response"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_effects_5") },
        },
        {
            text = ccb.content.text("This is a u_spawn_item beer response"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_effects_2") },
        },
        {
            text = ccb.content.text("This is a u_consume_item beer response"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_effects_7") },
        },
        {
            text = ccb.content.text("This is an npc_class_change response"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_effects_npc_class_nc_none") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_HAS_ITEM",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a u_has_item beer test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_item("speaker", "beer"),
        },
        {
            text = ccb.content.text("This is a u_has_item bottle_glass test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_item("speaker", "bottle_glass"),
        },
        {
            text = ccb.content.text("This is a u_has_items beer test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_inventory("speaker", "beer", 2),
        },
        {
            text = ccb.content.text("Test failure!  This is a u_has_items test response."),
            next_topic = "TALK_DONE",
            when = predicates.has_inventory("speaker", "bottle_glass", 2),
        },
        {
            text = ccb.content.text("This is a u_has_item_category manuals test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_has_item_3"),
        },
        {
            text = ccb.content.text("This is a u_has_item_category manuals count 2 test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_has_item"),
        },
        {
            text = ccb.content.text("Failure!  This is a u_has_item_category manuals count 3 test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_has_item_2"),
        },
    },
    repeat_replies = {
        {
            items = { "manual_speech" },
            reply = {
                text = ccb.content.text("This is a repeated item manual_speech test response"),
                next_topic = "TALK_DONE",
            },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_ITEM_REPEAT",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = { { text = ccb.content.text("This is a basic test response."), next_topic = "TALK_DONE" } },
    repeat_replies = {
        {
            items = { "beer", "bottle_glass" },
            reply = {
                text = ccb.content.text("This is a repeated item beer, bottle_glass test response"),
                next_topic = "TALK_DONE",
            },
        },
        {
            categories = { "manuals" },
            reply = {
                text = ccb.content.text("This is a repeated category manuals test response"),
                next_topic = "TALK_DONE",
            },
        },
        {
            categories = { "manuals", "food" },
            reply = {
                text = ccb.content.text("This is a repeated category manuals, food test response"),
                next_topic = "TALK_DONE",
            },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_ITEM_WIELDED",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a u_has_wielded_with_weapon_category LONG_SWORDS test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_item_wielded"),
        },
        {
            text = ccb.content.text("This is a u_has_wielded_with_weapon_category KNIVES test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_item_wielded_2"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_VARS",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        { text = ccb.content.text("This is a basic test response."), next_topic = "TALK_DONE" },
        {
            text = ccb.content.text("This is a u_add_var test response."),
            next_topic = "TALK_DONE",
            actions = { actions.set_actor_value("speaker", "test_var_test_test", "beer") },
            when = predicates.negate(predicates.any_equal({ "beer", { scope = "speaker", key = "test_var_test_test" } })),
        },
        {
            text = ccb.content.text("This is an npc_add_var test response."),
            next_topic = "TALK_DONE",
            actions = { actions.set_actor_value("interlocutor", "test_var_test_test", "reeb") },
            when = predicates.negate(predicates.any_equal({ "beer", { scope = "speaker", key = "test_var_test_test" } })),
        },
        {
            text = ccb.content.text("This is a compare_string, u_remove_var test response."),
            next_topic = "TALK_DONE",
            when = predicates.any_equal({ "beer", { scope = "speaker", key = "test_var_test_test" } }),
            actions = { actions.clear_actor_value("speaker", "test_var_test_test") },
        },
        {
            text = ccb.content.text("This is a compare_string, npc_remove_var test response."),
            next_topic = "TALK_DONE",
            when = predicates.any_equal({ "reeb", { scope = "interlocutor", key = "test_var_test_test" } }),
            actions = { actions.clear_actor_value("interlocutor", "test_var_test_test") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_VARS_TIME",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a u_add_var time test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_vars_time_2"),
            actions = { actions.handler("dlg_act_test_vars_time") },
        },
        {
            text = ccb.content.text("This is an npc_add_var time test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_vars_time_2"),
            actions = { actions.handler("dlg_act_test_vars_time_2") },
        },
        {
            text = ccb.content.text("This is a u_compare_var time test response for > 3_days."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_vars_time"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_BIONICS",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a u_has_bionics bio_ads test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_bionics_bio_ads_2"),
        },
        {
            text = ccb.content.text("Failure!  This is an npc_has_bionics bio_ads test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_bionics_bio_ads"),
        },
        {
            text = ccb.content.text("This is an npc_has_bionics ANY response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_bionics"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SPEAKER_EFFECT_SIMPLE",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    on_enter = {
        { actions = { actions.handler("dlg_act_test_speaker_effect_simple_on_enter") } },
    },
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SPEAKER_EFFECT_SIMPLE_CONDITIONAL",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    on_enter = {
        { when = predicates.handler("dlg_cond_test_speaker_effect_simple_conditional_on_enter_char_cash"), actions = { actions.handler("dlg_act_test_speaker_effect_simple_conditional_on_enter") } },
    },
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SPEAKER_EFFECT_SENTINEL",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    on_enter = {
        { once = "spend500", actions = { actions.handler("dlg_act_test_speaker_effect_sentinel_on_enter") } },
    },
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SPEAKER_EFFECT_SENTINEL_CONDITIONAL",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    on_enter = {
        { when = predicates.handler("dlg_cond_test_speaker_effect_on_enter"), once = "spend500", actions = { actions.handler("dlg_act_test_speaker_effect_sentinel_conditional_on_enter") } },
    },
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SPEAKER_EFFECT_COMPOUND",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    on_enter = {
        { actions = { actions.handler("dlg_act_test_speaker_effect_compound_on_enter") } },
        { actions = { actions.handler("dlg_act_test_speaker_effect_compound_on_enter_2") } },
    },
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SPEAKER_EFFECT_COMPOUND_CONDITIONAL",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    on_enter = {
        { when = predicates.handler("dlg_cond_test_speaker_effect_compound_conditional_on_enter"), actions = { actions.handler("dlg_act_test_speaker_effect_compound_conditional_on_enter") } },
        { when = predicates.handler("dlg_cond_test_speaker_effect_on_enter"), actions = { actions.handler("dlg_act_test_speaker_effect_compound_conditional_on_enter_2") } },
    },
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SPEAKER_EFFECT_COMPOUND_SENTINEL",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    on_enter = {
        { once = "spend250", actions = { actions.handler("dlg_act_test_speaker_effect_compound_sentinel_on_enter_2") } },
        { actions = { actions.handler("dlg_act_test_speaker_effect_compound_sentinel_on_enter") } },
    },
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SPEAKER_EFFECT_COMPOUND_SENTINEL_CONDITIONAL",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    on_enter = {
        { when = predicates.handler("dlg_cond_test_speaker_effect_on_enter"), once = "spend250", actions = { actions.handler("dlg_act_test_speaker_effect_compound_sentinel_conditional_on_enter") } },
        { when = predicates.handler("dlg_cond_test_speaker_effect_on_enter"), once = "spend500", actions = { actions.handler("dlg_act_test_speaker_effect_compound_sentinel_conditional_on_enter_2") } },
    },
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_MAPGEN",
    line = {
        choices = {
            ccb.content.text("This is an example of mapgen_update effect variations"),
        },
    },
    replies = {
        {
            text = ccb.content.text("Please test some simple remote mapgen"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_mapgen") },
        },
        {
            text = ccb.content.text("Please test mapgen_update multiples"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_mapgen_3") },
        },
        {
            text = ccb.content.text("Please test mapgen_update linked"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_mapgen_2") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SIMPLE_SKILLS",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a driving test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_simple_skills"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_NEGATED_SKILLS",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("This is a low driving test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_negated_skills"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SET_TOPIC",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        { text = ccb.content.text("This is a basic test response."), next_topic = "TALK_DONE" },
        {
            text = ccb.content.text("This is an npc_first_topic test response."),
            next_topic = "TALK_DONE",
            actions = { actions.set_first_topic("TALK_TEST_SET_TOPIC") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_COMPARE_INT_OP",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("Two = five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_13"),
        },
        {
            text = ccb.content.text("Two == five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_13"),
        },
        {
            text = ccb.content.text("Two != five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_10"),
        },
        {
            text = ccb.content.text("Two <= five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_11"),
        },
        {
            text = ccb.content.text("Two >= five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_3"),
        },
        {
            text = ccb.content.text("Two < five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_17"),
        },
        {
            text = ccb.content.text("Two > five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_7"),
        },
        {
            text = ccb.content.text("Five = five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_2"),
        },
        {
            text = ccb.content.text("Five == five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_2"),
        },
        {
            text = ccb.content.text("Five != five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_8"),
        },
        {
            text = ccb.content.text("Five <= five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_5"),
        },
        {
            text = ccb.content.text("Five >= five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_6"),
        },
        {
            text = ccb.content.text("Five < five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_18"),
        },
        {
            text = ccb.content.text("Five > five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op"),
        },
        {
            text = ccb.content.text("Five = two."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_4"),
        },
        {
            text = ccb.content.text("Five == two."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_4"),
        },
        {
            text = ccb.content.text("Five != two."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_14"),
        },
        {
            text = ccb.content.text("Five <= two."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_9"),
        },
        {
            text = ccb.content.text("Five >= two."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_12"),
        },
        {
            text = ccb.content.text("Five < two."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_15"),
        },
        {
            text = ccb.content.text("Five > two."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_op_16"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_TAGS",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("Avatar tag is set to <u_val:test_var>."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("NPC tag is set to <npc_val:test_var>."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("Global tag is set to <global_val:test_var>."),
            next_topic = "TALK_DONE",
        },
        { text = ccb.content.text("Item name is <item_name:test_rock>."), next_topic = "TALK_DONE" },
        {
            text = ccb.content.text("Item description is <item_description:test_rock>"),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("Trait name is <trait_name:TEST_ENCH_MUTATION>."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("Trait description is <trait_description:TEST_ENCH_MUTATION>"),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("Context tag is set to <context_val:test_var>."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_COMPARE_INT",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a math test response that increments by 1."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_compare_int_2") },
        },
        {
            text = ccb.content.text("This is a math test response that increments by 2."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_compare_int_3") },
        },
        {
            text = ccb.content.text("This is a u_add_var time test response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_2"),
            actions = { actions.handler("dlg_act_test_compare_int") },
        },
        {
            text = ccb.content.text("PC strength is five."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_44"),
        },
        {
            text = ccb.content.text("PC dexterity is six."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_18"),
        },
        {
            text = ccb.content.text("PC intelligence is seven."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_11"),
        },
        {
            text = ccb.content.text("PC perception is eight."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_34"),
        },
        {
            text = ccb.content.text("NPC strength is nine."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_37"),
        },
        {
            text = ccb.content.text("NPC dexterity is ten."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_8"),
        },
        {
            text = ccb.content.text("NPC intelligence is eleven."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_42"),
        },
        {
            text = ccb.content.text("NPC perception is twelve."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_3"),
        },
        {
            text = ccb.content.text("PC Custom var is one."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_23"),
        },
        {
            text = ccb.content.text("NPC Custom var is two."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_32"),
        },
        {
            text = ccb.content.text("This is a u_var time test response for > 3_days."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_19"),
        },
        {
            text = ccb.content.text("time_since_cataclysm > 3_days."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_36"),
        },
        {
            text = ccb.content.text("time_since_cataclysm in days > 3"),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_31"),
        },
        {
            text = ccb.content.text("This is a time since u_var test response for > 3_days."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_41"),
        },
        {
            text = ccb.content.text("Allies equals 1"),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_count_allies"),
        },
        {
            text = ccb.content.text("Cash equals 13"),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_char_cash"),
        },
        {
            text = ccb.content.text("Owed amount equals 14"),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_6"),
        },
        {
            text = ccb.content.text("Driving skill more than or equal to 5"),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_39"),
        },
        {
            text = ccb.content.text("Temperature is 21."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_4"),
        },
        {
            text = ccb.content.text("Windpower is 15."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_28"),
        },
        {
            text = ccb.content.text("Humidity is 16."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_15"),
        },
        {
            text = ccb.content.text("Pressure is 17."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_46"),
        },
        {
            text = ccb.content.text("Pos_x is -1."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_30"),
        },
        {
            text = ccb.content.text("Pos_y is -2."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_5"),
        },
        {
            text = ccb.content.text("Pos_z is -3."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_29"),
        },
        {
            text = ccb.content.text("Pain level is 21."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_33"),
        },
        {
            text = ccb.content.text("Bionic power is 22."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_35"),
        },
        {
            text = ccb.content.text("Bionic power max is 44."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_25"),
        },
        {
            text = ccb.content.text("Bionic power is at 50%."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_45"),
        },
        {
            text = ccb.content.text("Morale is 23."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_16"),
        },
        {
            text = ccb.content.text("Focus is 24."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_10"),
        },
        {
            text = ccb.content.text("Mana is 25."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_9"),
        },
        {
            text = ccb.content.text("Mana max is 900."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_20"),
        },
        {
            text = ccb.content.text("Mana is at 2%."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_13"),
        },
        {
            text = ccb.content.text("Hunger is 26."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_21"),
        },
        {
            text = ccb.content.text("Thirst is 27."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_38"),
        },
        {
            text = ccb.content.text("Stored kcal is 118'169."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_12"),
        },
        {
            text = ccb.content.text("Has 3 glass bottles."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_item_bottle_glass"),
        },
        {
            text = ccb.content.text("Has more or equal to 35 experience."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_22"),
        },
        {
            text = ccb.content.text("Highest spell level in school test_trait is 1."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int"),
        },
        {
            text = ccb.content.text("Spell level of Pew, Pew is 4."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_26"),
        },
        {
            text = ccb.content.text("Spell level of highest spell is 12."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_43"),
        },
        {
            text = ccb.content.text("Exp of Pew, Pew is -1."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_7"),
        },
        {
            text = ccb.content.text("Exp of Pew, Pew is 11006."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_47"),
        },
        {
            text = ccb.content.text("Test Proficiency learning is 50% out of 100%."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_14"),
        },
        {
            text = ccb.content.text("Test Proficiency learning done is 12 hours total."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_27"),
        },
        {
            text = ccb.content.text("Test Proficiency learning is 50% learnt."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_14"),
        },
        {
            text = ccb.content.text("Test Proficiency learning is 500 permille learnt."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_17"),
        },
        {
            text = ccb.content.text("Test Proficiency total learning time is 24 hours."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_24"),
        },
        {
            text = ccb.content.text("Test Proficiency time lest to learn is 12h."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_compare_int_40"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_ARITHMETIC",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("Sets time since cataclysm to 1."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_17") },
        },
        {
            text = ccb.content.text("Sets temperature to 2."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic") },
        },
        {
            text = ccb.content.text("Sets windpower to 3."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_12") },
        },
        {
            text = ccb.content.text("Sets humidity to 4."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_5") },
        },
        {
            text = ccb.content.text("Sets pressure to 5."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_9") },
        },
        {
            text = ccb.content.text("Sets base strength to 6."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_strength_base") },
        },
        {
            text = ccb.content.text("Sets base dexterity to 7."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_dexterity_base") },
        },
        {
            text = ccb.content.text("Sets base intelligence to 8."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_intelligence_base") },
        },
        {
            text = ccb.content.text("Sets base perception to 9."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_perception_base") },
        },
        {
            text = ccb.content.text("Sets custom var to 10."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_16") },
        },
        {
            text = ccb.content.text("Sets owed to 12."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_owed") },
        },
        {
            text = ccb.content.text("Sets skill level in driving to 10."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_skill_driving") },
        },
        {
            text = ccb.content.text("Moves character one tile to the west."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_20") },
        },
        {
            text = ccb.content.text("Moves character two tiles to the south."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_15") },
        },
        {
            text = ccb.content.text("Sets character z level to -3."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_3") },
        },
        {
            text = ccb.content.text("Sets pain to 17."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_19") },
        },
        {
            text = ccb.content.text("Sets power to 18."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_10") },
        },
        {
            text = ccb.content.text("Sets power to 20%."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_18") },
        },
        {
            text = ccb.content.text("Sets focus to 19."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_4") },
        },
        {
            text = ccb.content.text("Sets mana to 21."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_8") },
        },
        {
            text = ccb.content.text("Sets mana to 25%."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_14") },
        },
        {
            text = ccb.content.text("Sets thirst to 22."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_11") },
        },
        {
            text = ccb.content.text("Sets calories to 23."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_13") },
        },
        {
            text = ccb.content.text("Sets pew pew's level to -1."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_spell_4") },
        },
        {
            text = ccb.content.text("Sets pew pew's level to 4."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_spell_2") },
        },
        {
            text = ccb.content.text("Sets pew pew's exp to -1."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_spell") },
        },
        {
            text = ccb.content.text("Sets pew pew's exp to 11006."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_spell_3") },
        },
        {
            text = ccb.content.text("Sets Test Proficiency learning done to 12 hours total."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_6") },
        },
        {
            text = ccb.content.text("Sets Test Proficiency learning done to -1."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_21") },
        },
        {
            text = ccb.content.text("Sets Test Proficiency learning done to 24h."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_7") },
        },
        {
            text = ccb.content.text("Learns Test Proficiency for 1h"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_arithmetic_2") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_FACTION_TRUST",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("Faction trust is at least 20."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_faction_trust_npc_faction_trust"),
        },
        {
            text = ccb.content.text("Add 50 to faction trust."),
            next_topic = "TALK_DONE",
            actions = { actions.adjust_faction_trust(50) },
        },
        {
            text = ccb.content.text("Start trade."),
            next_topic = "TALK_DONE",
            actions = { "start_trade" },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_META",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
        },
        {
            text = ccb.content.text("Mod TESTING DATA is loaded."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_meta_test_data"),
        },
        {
            text = ccb.content.text("Mod Innawood is loaded."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_meta_innawood"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_TOPIC_ITEM_MUTATOR",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = { { text = ccb.content.text("This is a basic test response."), next_topic = "TALK_DONE" } },
    repeat_replies = {
        {
            items = { "bottle_glass" },
            reply = {
                text = ccb.content.text("This is a repeated item bottle_glass test response"),
                next_topic = "TALK_TEST_TOPIC_ITEM_MUTATOR_2",
            },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_TOPIC_ITEM_MUTATOR_2",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("This is a basic test response."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_test_topic_item_mutator_2_key1") },
        },
    },
}

ccb.content.define_npc_class {
    id = "test_shop_class",
    name = ccb.content.text("Test NPC class"),
    job_description = ccb.content.text("Participating in unit tests."),
    common = false,
    strength = { rng = { -4, 0 } },
    dexterity = { rng = { -2, 0 } },
    intelligence = { rng = { 1, 5 } },
    skills = {
        {
            skill = "ALL",
            level = {
                mul = { { one_in = 3 }, { sum = { { dice = { 2, 2 } }, { constant = -2 }, { one_in = 4 } } } },
            },
        },
    },
    shop_groups = {
        { id = "test_npc_belt" },
        { id = "test_npc_eyes", trust = 10 },
        { id = "test_npc_hat", trust = 40, strict = true },
    },
}

-- NPC in unit tests
ccb.content.define_npc {
    id = "test_shopkeep",
    suffix = ccb.content.text("Tester"),
    class = "test_shop_class",
    attitude = 1,
    mission = "NULL",
    chat = "TALK_TEST_FACTION_TRUST",
    faction = "free_merchants",
}

-- NPC in unit tests
ccb.content.define_npc {
    id = "test_talker",
    suffix = ccb.content.text("Tester"),
    class = "NC_DOCTOR",
    attitude = 1,
    mission = "NULL",
    chat = "TALK_TEST_START",
    faction = "tacoma_commune",
    friend_guard_chat = "TALK_TEST_GUARD",
}

ccb.content.define_dialogue_topic {
    id = { "TALK_TEST_GUARD" },
    replies = {
        {
            text = ccb.content.text("I have a custom response to a common topic"),
            next_topic = "TALK_TEST_FACTION_TRUST",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SHOW_ALWAYS",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("You should see this response but not be able to select it (except in debug mode)."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_show_when"),
            show_always = true,
        },
        {
            text = ccb.content.text("All done"),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SHOW_ALWAYS3",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("You should always see this response and be able to select it."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_show_show_when"),
            show_always = true,
        },
        {
            text = ccb.content.text("All done"),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SHOW_ALWAYS2",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("You should see this response but not be able to select it (except in debug mode) because"),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_show_when"),
            show_always = true,
            show_reason = "zero isn't greater than one.",
        },
        {
            text = ccb.content.text("All done"),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SHOW_CONDITION",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("You should see this response but not be able to select it (except in debug mode) because"),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_show_when"),
            show_when = predicates.handler("dlg_cond_test_show_show_when"),
            show_reason = "zero isn't greater than one.",
        },
        {
            text = ccb.content.text("All done"),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_SHOW_CONDITION2",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("You should not see this response."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_show_when"),
            show_when = predicates.handler("dlg_cond_test_show_when"),
            show_reason = "zero isn't greater than one.",
        },
        {
            text = ccb.content.text("All done"),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TEST_RANDOM",
    line = ccb.content.text("This is a test conversation that shouldn't appear in the game."),
    replies = {
        {
            text = ccb.content.text("You will see this response half of the time."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_test_random"),
        },
        {
            text = ccb.content.text("All done"),
            next_topic = "TALK_DONE",
        },
    },
}
