local ccb = require("ccb")
local actions = ccb.content.dialogue_actions



ccb.content.define_dialogue_topic {
    id = "TALK_PERK_MENU_WELCOME_FIRST_LEVEL",
    line = ccb.content.text("How much experience should be required to get to the first level?"),
    replies = {
        {
            text = ccb.content.text("Default (100 exp)"),
            next_topic = "TALK_PERK_MENU_WELCOME_EXP_INCREMENT",
            actions = { actions.handler("dlg_act_perk_menu_welcome_first_level_perk_menu_welcome_exp_increment_2") },
        },
        {
            text = ccb.content.text("Custom Value"),
            next_topic = "TALK_PERK_MENU_WELCOME_EXP_INCREMENT",
            actions = { actions.handler("dlg_act_perk_menu_welcome_first_level_perk_menu_welcome_exp_increment") },
        },
        {
            text = ccb.content.text("Back"),
            next_topic = "TALK_PERK_MENU_WELCOME",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_PERK_MENU_WELCOME_EXP_INCREMENT",
    line = ccb.content.text("How much more experience should be required to get to each additional level?"),
    replies = {
        {
            text = ccb.content.text("Default (300 XP)"),
            next_topic = "TALK_PERK_MENU_WELCOME_REQUIREMENTS",
            actions = { actions.handler("dlg_act_perk_menu_4") },
        },
        {
            text = ccb.content.text("Custom Value"),
            next_topic = "TALK_PERK_MENU_WELCOME_REQUIREMENTS",
            actions = { actions.handler("dlg_act_perk_menu_welcome_exp_increment_perk_menu_welcome_requirements") },
        },
        {
            text = ccb.content.text("Back"),
            next_topic = "TALK_PERK_MENU_WELCOME_FIRST_LEVEL",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_PERK_MENU_WELCOME_REQUIREMENTS",
    line = ccb.content.text("Should some perks be allowed to be locked behind prerequisites?"),
    replies = {
        {
            text = ccb.content.text("Prerequisites (default)"),
            next_topic = "TALK_PERK_MENU_WELCOME_PLAYSTYLE",
            actions = { actions.handler("dlg_act_perk_menu_2"), actions.set_actor_value("speaker", "dialogue_perks_prereq_note", "Perks will have requirements.") },
        },
        {
            text = ccb.content.text("No Prerequisites"),
            next_topic = "TALK_PERK_MENU_WELCOME_PLAYSTYLE",
            actions = { actions.handler("dlg_act_perk_menu_3"), actions.set_actor_value("speaker", "dialogue_perks_prereq_note", "Perks will not have requirements.") },
        },
        {
            text = ccb.content.text("Back"),
            next_topic = "TALK_PERK_MENU_WELCOME_EXP_INCREMENT",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_PERK_MENU_WELCOME_PLAYSTYLE",
    line = ccb.content.text("Normal perks are considered lifestyle perks and are small bonuses to help your character progress.  Playstyle perks on the other hand can vary wildly in power, in some cases aren't well balanced, and will define your character's playstyle.  Do you want to enable playstyle perks and if so, how many lifestyle perks do you need before you can acquire one?"),
    replies = {
        {
            text = ccb.content.text("Default (6 lifestyle perks unlocks one playstyle perk)"),
            next_topic = "TALK_PERK_MENU_WELCOME_CONFIRM",
            actions = { actions.handler("dlg_act_perk_menu_welcome_playstyle_perk_menu_welcome_confirm"), actions.set_actor_value("speaker", "dialogue_perks_playstyle_note", "I will gain 1 playstyle perk option per 6 lifestyle perks.") },
        },
        {
            text = ccb.content.text("Enabled, Custom Cost"),
            next_topic = "TALK_PERK_MENU_WELCOME_CONFIRM",
            actions = { actions.handler("dlg_act_perk_menu_welcome_playstyle_perk_menu_welcome_confirm_3"), actions.set_actor_value("speaker", "dialogue_perks_playstyle_note", "I will gain 1 playstyle perk for a custom amount of lifestyle perks.") },
        },
        {
            text = ccb.content.text("Disabled"),
            next_topic = "TALK_PERK_MENU_WELCOME_CONFIRM",
            actions = { actions.handler("dlg_act_perk_menu_welcome_playstyle_perk_menu_welcome_confirm_2"), actions.set_actor_value("speaker", "dialogue_perks_playstyle_note", "I cannot select playstyle perks.") },
        },
        {
            text = ccb.content.text("Back"),
            next_topic = "TALK_PERK_MENU_WELCOME_REQUIREMENTS",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_PERK_MENU_WELCOME_CONFIRM",
    line = ccb.content.text("You are about to enable the mod with:\nFirst perk at: <u_val:exp_to_perk> exp.\nAdditional exp required per level: <u_val:exp_per_level>.\n<u_val:dialogue_perks_prereq_note>\n<u_val:dialogue_perks_playstyle_note>"),
    replies = {
        {
            text = ccb.content.text("Confirm"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_perk_menu_welcome_confirm"), actions.replace_mutation("speaker", "perk_perk_menu") },
        },
        {
            text = ccb.content.text("Back"),
            next_topic = "TALK_PERK_MENU_WELCOME_PLAYSTYLE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_PERK_MENU_WELCOME",
    line = ccb.content.text("Welcome to Bombastic Perks.  Once you complete this configuration, your character should receive a \"perk menu\" trait which you can use to check your EXP, level, and browse available perks.\nPlease configure the mod with the settings below."),
    replies = {
        {
            text = ccb.content.text("Use Default Settings"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_perk_menu_welcome_give_perk_menu") },
        },
        {
            text = ccb.content.text("Customize Settings"),
            next_topic = "TALK_PERK_MENU_WELCOME_FIRST_LEVEL",
        },
    },
}
