local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions

ccb.content.define_dialogue_topic {
    id = "TALK_CHRONOMANCER_INSIGHT_MENU_MAIN",
    line = ccb.content.text("As a chronomancer, you have a nigh-unique ability to alter the flow of time to your benefit.  However, in order to improve your abilities you must have insight into time.\n\nYou may gain chronal insight in several ways:\n #1: Using any chronomancy spell will temporarily allow you to gain insight on killing any enemy for a short time based on the difficulty of the spell.\n #2: Killing time altered creatures, such as monochrome zombies, will give you immediate insight based on the difficulty of that enemy.\n #3: You will gain a small amount of insight every day, proportionally increased by the amount of negative temporal traits you have.\n\n Current Insight: <u_val:xedra_chronomancer_insight_count>"),
    replies = {
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_time_bubble>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_10"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_9"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_time_bubble>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_time_bubble>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_time_bubble" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_time_bubble>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_select"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_5"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_time_bubble>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_time_bubble>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_time_bubble" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_time_freeze_target>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_15"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_24"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_time_freeze_target>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_time_freeze_target>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_time_freeze_target" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_normalize_time>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_17"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_19"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_normalize_time>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_normalize_time>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_normalize_time" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_entropic_burst>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_5"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_26"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_entropic_burst>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_entropic_burst>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_entropic_burst" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight and Level 16 <spell_name:xedra_chronomancer_time_bubble>" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_entropic_burst>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_14"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_21"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_entropic_burst>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_entropic_burst>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_entropic_burst" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_revert_wound>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_6"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_30"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_revert_wound>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_revert_wound>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_revert_wound" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_revert_wound>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_4"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_3"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_revert_wound>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_revert_wound>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_revert_wound" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_time_loop>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_8"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_11"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_time_loop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_time_loop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_time_loop" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_time_loop>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_5"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_31"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_time_loop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_time_loop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_time_loop" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_time_stop>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_14"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_23"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_time_stop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_time_stop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_time_stop" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight and Level 20 <spell_name:xedra_chronomancer_time_freeze_target>" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_2") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_time_stop>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_16"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_4"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_time_stop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_time_stop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_time_stop" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_revert_location>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_15"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_revert_location>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_revert_location>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_revert_location" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight and Level 16 <spell_name:xedra_chronomancer_stable_loop> + Level 16 <spell_name:xedra_chronomancer_revert_wound>" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_4") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_revert_location>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_10"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_29"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_revert_location>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_revert_location>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_revert_location" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_cement_time>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_2"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_22"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_cement_time>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_cement_time>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_cement_time" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight and Level 16 <spell_name:xedra_chronomancer_time_freeze_target> + Level 16 <spell_name:xedra_chronomancer_time_bubble>" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_3") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_cement_time>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_11"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_8"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_cement_time>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_cement_time>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_cement_time" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_paradox>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_3"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_16"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_paradox>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_paradox>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_paradox" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight and Level 15 <spell_name:xedra_chronomancer_cement_time> + Level 15 <spell_name:xedra_chronomancer_entropic_burst> + Level 15 <spell_name:xedra_chronomancer_stable_loop>" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_8") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_paradox>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_7"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_7"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_paradox>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_paradox>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_paradox" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_chronal_acceleration>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_7"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_27"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_chronal_acceleration>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_chronal_acceleration>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_chronal_acceleration" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_chronal_acceleration>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_8"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_25"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_chronal_acceleration>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_chronal_acceleration>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_chronal_acceleration" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_stable_loop>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_12"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_20"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_stable_loop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_stable_loop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_stable_loop" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight and Level 16 <spell_name:xedra_chronomancer_time_loop>" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_7") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_stable_loop>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_2"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_10"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_stable_loop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_stable_loop>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_stable_loop" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_destabilizing_strikes>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_28"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_destabilizing_strikes>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_destabilizing_strikes>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_destabilizing_strikes" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_destabilizing_strikes>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_12"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_13"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_destabilizing_strikes>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_destabilizing_strikes>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_destabilizing_strikes" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_stabilize_timeline>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_9"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_18"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_stabilize_timeline>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_stabilize_timeline>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_stabilize_timeline" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_stabilize_timeline>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_3"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_2"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_stabilize_timeline>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_stabilize_timeline>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_stabilize_timeline" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_reverse_entropy>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_11"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_17"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_reverse_entropy>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_reverse_entropy>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_reverse_entropy" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_reverse_entropy>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_9"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_15"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_reverse_entropy>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_reverse_entropy>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_reverse_entropy" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_rewrite_wound_causality>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_4"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_14"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_rewrite_wound_causality>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_rewrite_wound_causality>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_rewrite_wound_causality" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight and Level 10 <spell_name:xedra_chronomancer_revert_wound>" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_6") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_rewrite_wound_causality>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_13"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_6"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_rewrite_wound_causality>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_rewrite_wound_causality>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_rewrite_wound_causality" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Learn [<spell_name:xedra_chronomancer_rewrite_equipment_causality>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_13"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_12"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_rewrite_equipment_causality>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_rewrite_equipment_causality>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_rewrite_equipment_causality" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight and Level 10 <spell_name:xedra_chronomancer_reverse_entropy>" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_9") },
        },
        {
            text = ccb.content.text("Level [<spell_name:xedra_chronomancer_rewrite_equipment_causality>]"),
            next_topic = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_6"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_32"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<spell_name:xedra_chronomancer_rewrite_equipment_causality>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<spell_description:xedra_chronomancer_rewrite_equipment_causality>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "xedra_chronomancer_rewrite_equipment_causality" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "Requires <u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Resolve [<trait_name:XEDRA_CHRONOMANCER_LOOPING_WOUND>]"),
            next_topic = "TALK_CHRONOMANCER_TRAIT_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_trait_menu_select_2"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_trait_menu_select"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<trait_name:XEDRA_CHRONOMANCER_LOOPING_WOUND>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<trait_description:XEDRA_CHRONOMANCER_LOOPING_WOUND>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "XEDRA_CHRONOMANCER_LOOPING_WOUND" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Resolve [<trait_name:XEDRA_CHRONOMANCER_TIME_SLOWDOWN>]"),
            next_topic = "TALK_CHRONOMANCER_TRAIT_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_trait_menu_select"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_trait_menu_select"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<trait_name:XEDRA_CHRONOMANCER_TIME_SLOWDOWN>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<trait_description:XEDRA_CHRONOMANCER_TIME_SLOWDOWN>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "XEDRA_CHRONOMANCER_TIME_SLOWDOWN" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Resolve [<trait_name:XEDRA_CHRONOMANCER_UNSTABLE_POWERS>]"),
            next_topic = "TALK_CHRONOMANCER_TRAIT_MENU_SELECT",
            when = predicates.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_trait_menu_select_3"),
            actions = { actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_trait_menu_select"), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_name" }, { "<trait_name:XEDRA_CHRONOMANCER_UNSTABLE_POWERS>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_description" }, { "<trait_description:XEDRA_CHRONOMANCER_UNSTABLE_POWERS>" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_choice_id" }, { "XEDRA_CHRONOMANCER_UNSTABLE_POWERS" }), actions.set_string({ scope = "conversation", key = "chronomancer_menu_requirement_description" }, { "<u_val:chronomancer_menu_insight_cost> Insight" }), actions.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5") },
        },
        {
            text = ccb.content.text("Options"),
            next_topic = "TALK_CHRONOMANCER_MENU_SETTINGS",
        },
        {
            text = ccb.content.text("Quit."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_CHRONOMANCER_SPELL_MENU_FAIL",
    line = ccb.content.text("You either don't have enough insight or you fail to meet the prerequisites for this power."),
    replies = {
        { text = ccb.content.text("Go Back."), next_topic = "TALK_CHRONOMANCER_INSIGHT_MENU_MAIN" },
        { text = ccb.content.text("Quit."), next_topic = "TALK_DONE" },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_CHRONOMANCER_TRAIT_MENU_FAIL",
    line = ccb.content.text("You either don't have enough insight or you fail to meet the prerequisites to resolve this issue."),
    replies = {
        { text = ccb.content.text("Go Back."), next_topic = "TALK_CHRONOMANCER_INSIGHT_MENU_MAIN" },
        { text = ccb.content.text("Quit."), next_topic = "TALK_DONE" },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_CHRONOMANCER_SPELL_MENU_SELECT",
    line = ccb.content.text("<context_val:chronomancer_menu_choice_name>: \"<context_val:chronomancer_menu_choice_description>\"\nSpell Difficulty:<context_val:chronomancer_menu_difficulty>\n<context_val:chronomancer_menu_requirement_description>.\n<context_val:chronomancer_menu_additional_details>"),
    replies = {
        {
            text = ccb.content.text("Learn Power."),
            next_topic = "TALK_CHRONOMANCER_INSIGHT_MENU_MAIN",
            when = predicates.handler("dlg_cond_chronomancer_chronomancer_menu_spell_conditions"),
            actions = { actions.handler("dlg_act_chronomancer_spell_menu_select_chronomancer_menu_choice_id") },
            failure_topic = "TALK_CHRONOMANCER_SPELL_MENU_FAIL",
            failure_explanation = ccb.content.text("Requirements Not Met"),
        },
        {
            text = ccb.content.text("Go Back."),
            next_topic = "TALK_CHRONOMANCER_INSIGHT_MENU_MAIN",
            actions = { actions.set_string({ scope = "conversation", key = "chronomancer_menu_additional_details" }, { "" }) },
        },
        {
            text = ccb.content.text("Quit."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_CHRONOMANCER_SPELL_LEVEL_SELECT",
    line = ccb.content.text("<context_val:chronomancer_menu_choice_name>: \"<context_val:chronomancer_menu_choice_description>\"\nSpell Level:<context_val:chronomancer_spell_level>\n<context_val:chronomancer_menu_requirement_description>.\n<context_val:chronomancer_menu_additional_details>"),
    replies = {
        {
            text = ccb.content.text("Level Power."),
            next_topic = "TALK_CHRONOMANCER_INSIGHT_MENU_MAIN",
            when = predicates.handler("dlg_cond_chronomancer_chronomancer_menu_spell_conditions"),
            actions = { actions.handler("dlg_act_chronomancer_spell_level_select_chronomancer_menu_choice_id") },
            failure_topic = "TALK_CHRONOMANCER_SPELL_MENU_FAIL",
            failure_explanation = ccb.content.text("Requirements Not Met"),
        },
        {
            text = ccb.content.text("Go Back."),
            next_topic = "TALK_CHRONOMANCER_INSIGHT_MENU_MAIN",
            actions = { actions.set_string({ scope = "conversation", key = "chronomancer_menu_additional_details" }, { "" }) },
        },
        {
            text = ccb.content.text("Quit."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_CHRONOMANCER_TRAIT_MENU_SELECT",
    line = ccb.content.text("<context_val:chronomancer_menu_choice_name>: \"<context_val:chronomancer_menu_choice_description>\"\n<context_val:chronomancer_menu_requirement_description>.\n<context_val:chronomancer_menu_additional_details>"),
    replies = {
        {
            text = ccb.content.text("Resolve Problem."),
            next_topic = "TALK_CHRONOMANCER_INSIGHT_MENU_MAIN",
            when = predicates.handler("dlg_cond_chronomancer_chronomancer_menu_spell_conditions"),
            actions = { actions.handler("dlg_act_chronomancer_trait_menu_select_chronomancer_menu_choice_id") },
            failure_topic = "TALK_CHRONOMANCER_TRAIT_MENU_FAIL",
            failure_explanation = ccb.content.text("Requirements Not Met"),
        },
        {
            text = ccb.content.text("Go Back."),
            next_topic = "TALK_CHRONOMANCER_INSIGHT_MENU_MAIN",
            actions = { actions.set_string({ scope = "conversation", key = "chronomancer_menu_additional_details" }, { "" }) },
        },
        {
            text = ccb.content.text("Quit."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_CHRONOMANCER_MENU_SETTINGS",
    line = ccb.content.text("Chronomancy Settings:"),
    replies = {
        {
            text = ccb.content.text("Disable Insight Gain Messages."),
            next_topic = "TALK_CHRONOMANCER_MENU_SETTINGS",
            when = predicates.handler("dlg_cond_chronomancer_menu_settings_global_xedra_chronomancy_setting_2"),
            actions = { actions.handler("dlg_act_chronomancer_menu_settings_global_xedra_chronomancy_setting") },
        },
        {
            text = ccb.content.text("Enable Insight Gain Messages."),
            next_topic = "TALK_CHRONOMANCER_MENU_SETTINGS",
            when = predicates.handler("dlg_cond_chronomancer_menu_settings_global_xedra_chronomancy_setting"),
            actions = { actions.handler("dlg_act_chronomancer_menu_settings_global_xedra_chronomancy_setting_2") },
        },
        {
            text = ccb.content.text("Main Menu."),
            next_topic = "TALK_CHRONOMANCER_INSIGHT_MENU_MAIN",
            actions = { actions.set_string({ scope = "conversation", key = "chronomancer_menu_additional_details" }, { "" }) },
        },
        {
            text = ccb.content.text("Quit."),
            next_topic = "TALK_DONE",
        },
    },
}
