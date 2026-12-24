local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions

ccb.content.define_dialogue_topic {
    id = { "TALK_FRIEND", "TALK_GIVE_ITEM", "TALK_USE_ITEM", "TALK_RADIO" },
    replies = {
        {
            text = ccb.content.text("You said that you have experience in electrical engineering…"),
            next_topic = "TALK_ENG_LIGHTHOUSE",
            when = predicates.all({ predicates.has_any_trait("interlocutor", { "Exp_Eng_Electrical2", "Exp_Eng_Electrical1Fake2", "Exp_Eng_Electrical0Fake2" }), predicates.has_mission("MISSION_lighthouse_man_5") }),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_ENG_LIGHTHOUSE",
    line = ccb.content.text("I did, actually.  Why are you asking?"),
    replies = {
        {
            text = ccb.content.text("We're here.  Ready to start?"),
            next_topic = "TALK_ENG_LIGHTHOUSE_2",
            when = predicates.handler("dlg_cond_eng_lighthouse_eng_lighthouse_2"),
            actions = { "leave", "assign_guard" },
        },
        {
            text = ccb.content.text("Can you repair the mechanism of the lighthouse?"),
            next_topic = "TALK_ENG_LIGHTHOUSE_1",
        },
        {
            text = ccb.content.text_without_extraction("<done_conversation_section>"),
            next_topic = "TALK_NONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_ENG_LIGHTHOUSE_1",
    line = ccb.content.text("Sure thing, boss.  Take me there and in a few days it will be like new."),
    replies = {
        {
            text = ccb.content.text_without_extraction("<done_conversation_section>"),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_ENG_LIGHTHOUSE_2",
    line = ccb.content.text("Hmm, looks shitty.  I'll do my best."),
    replies = {
        {
            text = ccb.content.text("Start working."),
            next_topic = "TALK_DONE",
            actions = { actions.set_first_topic("TALK_ENG_LIGHTHOUSE_WORKING"), actions.handler("dlg_act_eng_lighthouse_2") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_ENG_LIGHTHOUSE_WORKING",
    line = {
        when = predicates.handler("dlg_cond_eng_lighthouse_working_line"),
        yes = {
            when = predicates.has_trait("interlocutor", "Exp_Eng_Electrical1Fake2"),
            yes = ccb.content.gendered_line("Boss, here's the thing… just don't be mad, please.  I lied that I'm good at this… I thought I could figure it out, but it's far beyond my comprehension.  I'm sorry.", { "interlocutor" }),
            no = {
                when = predicates.has_trait("interlocutor", "Exp_Eng_Electrical0Fake2"),
                yes = ccb.content.gendered_line("Boss, here's the thing… just don't be mad, please.  I lied that I know something about this… I thought I could figure it out, but it's far beyond my comprehension.  I'm sorry.", { "interlocutor" }),
                no = ccb.content.text("All done, boss.  Tell that fisherman to try it in action."),
            },
        },
        no = ccb.content.text("I'm still working, boss."),
    },
    on_enter = {
        { when = predicates.handler("dlg_cond_eng_lighthouse_working_on_enter"), once = "done", actions = { actions.set_actor_value("speaker", "global_safe_space_lighthouse_fixed", "ready") } },
    },
    replies = {
        {
            text = ccb.content.text("Thanks for wasting my time, <name_b>.  <end_talking>"),
            false_text = ccb.content.text("We're done here.  <end_talking>"),
            text_when = predicates.has_any_trait("interlocutor", { "Exp_Eng_Electrical1Fake2", "Exp_Eng_Electrical0Fake2" }),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_eng_lighthouse_working_lighthouse_man_5"),
            actions = { "follow" },
        },
        {
            text = ccb.content.text("Good."),
            next_topic = "TALK_DONE",
        },
    },
}
