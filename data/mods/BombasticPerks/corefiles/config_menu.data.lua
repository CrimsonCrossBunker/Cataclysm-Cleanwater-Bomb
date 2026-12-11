local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions

ccb.content.define_dialogue_topic {
    id = "TALK_PERK_MENU_CONFIG",
    line = ccb.content.text("What settings would you like to modify?"),
    replies = {
        {
            text = ccb.content.text("Notifications"),
            next_topic = "TALK_PERK_MENU_CONFIG_NOTIFICATIONS",
        },
        {
            text = ccb.content.text("Exp to level"),
            next_topic = "TALK_PERK_MENU_CONFIG_EXP_TO_LEVEL",
        },
        { text = ccb.content.text("Requirements"), next_topic = "TALK_PERK_MENU_REQUIREMENTS" },
        { text = ccb.content.text("Back"), next_topic = "TALK_PERK_MENU_MAIN" },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_PERK_MENU_CONFIG_NOTIFICATIONS",
    line = ccb.content.text("Should the perk menu pop up on level up?"),
    replies = {
        {
            text = ccb.content.text("Yes"),
            next_topic = "TALK_PERK_MENU_CONFIG",
            when = predicates.handler("dlg_cond_perk_menu_config_notifications_2"),
            actions = { actions.handler("dlg_act_perk_menu_config_notifications") },
            failure_topic = "TALK_PERK_MENU_CONFIG",
            failure_explanation = ccb.content.text("Current Setting"),
        },
        {
            text = ccb.content.text("No"),
            next_topic = "TALK_PERK_MENU_CONFIG",
            when = predicates.handler("dlg_cond_perk_menu_config_notifications"),
            actions = { actions.handler("dlg_act_perk_menu_config_notifications_2") },
            failure_topic = "TALK_PERK_MENU_CONFIG",
            failure_explanation = ccb.content.text("Current Setting"),
        },
        {
            text = ccb.content.text("Back"),
            next_topic = "TALK_PERK_MENU_CONFIG",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_PERK_MENU_CONFIG_EXP_TO_LEVEL",
    line = ccb.content.text("Set exp required per level.  Does not affect levels already gained, or current level."),
    replies = {
        {
            text = ccb.content.text("None (0 exp)"),
            next_topic = "TALK_PERK_MENU_CONFIG",
            when = predicates.handler("dlg_cond_perk_menu_config_exp_to_level_3"),
            actions = { actions.handler("dlg_act_perk_menu_config_exp_to_level_2") },
            failure_topic = "TALK_PERK_MENU_CONFIG",
            failure_explanation = ccb.content.text("Current Setting"),
        },
        {
            text = ccb.content.text("Normal (300 XP)"),
            next_topic = "TALK_PERK_MENU_CONFIG",
            when = predicates.handler("dlg_cond_perk_menu_config_exp_to_level_4"),
            actions = { actions.handler("dlg_act_perk_menu_4") },
            failure_topic = "TALK_PERK_MENU_CONFIG",
            failure_explanation = ccb.content.text("Current Setting"),
        },
        {
            text = ccb.content.text("Large (1000 XP)"),
            next_topic = "TALK_PERK_MENU_CONFIG",
            when = predicates.handler("dlg_cond_perk_menu_config_exp_to_level_2"),
            actions = { actions.handler("dlg_act_perk_menu_config_exp_to_level") },
            failure_topic = "TALK_PERK_MENU_CONFIG",
            failure_explanation = ccb.content.text("Current Setting"),
        },
        {
            text = ccb.content.text("Very Large (10000 XP)"),
            next_topic = "TALK_PERK_MENU_CONFIG",
            when = predicates.handler("dlg_cond_perk_menu_config_exp_to_level"),
            actions = { actions.handler("dlg_act_perk_menu_config_exp_to_level_3") },
            failure_topic = "TALK_PERK_MENU_CONFIG",
            failure_explanation = ccb.content.text("Current Setting"),
        },
        {
            text = ccb.content.text("Back"),
            next_topic = "TALK_PERK_MENU_CONFIG",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_PERK_MENU_REQUIREMENTS",
    line = ccb.content.text("Should there be requirements to get perks?"),
    replies = {
        {
            text = ccb.content.text("Prerequisites"),
            next_topic = "TALK_PERK_MENU_CONFIG",
            when = predicates.handler("dlg_cond_perk_menu_requirements_perk_menu_config"),
            actions = { actions.handler("dlg_act_perk_menu_2") },
            failure_topic = "TALK_PERK_MENU_CONFIG",
            failure_explanation = ccb.content.text("Current Setting"),
        },
        {
            text = ccb.content.text("No Prerequisites"),
            next_topic = "TALK_PERK_MENU_CONFIG",
            when = predicates.handler("dlg_cond_perk_menu_requirements_perk_menu_config_2"),
            actions = { actions.handler("dlg_act_perk_menu_3") },
            failure_topic = "TALK_PERK_MENU_CONFIG",
            failure_explanation = ccb.content.text("Current Setting"),
        },
        {
            text = ccb.content.text("Back"),
            next_topic = "TALK_PERK_MENU_CONFIG",
        },
    },
}
