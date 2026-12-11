local ccb = require("ccb")
local actions = ccb.content.dialogue_actions

ccb.content.define_dialogue_topic {
    id = "TALK_XEDRA_MERC_MAIN",
    line = ccb.content.text("As you approach you feel compelled to touch the creature encased in glass.  The corpse inside is screaming, it needs your help."),
    replies = {
        {
            text = ccb.content.text("Say: \"Is someone there?\""),
            next_topic = "TALK_XEDRA_MERC_SCREEM",
        },
        { text = ccb.content.text("Touch it."), next_topic = "TALK_XEDRA_MERC_HAUNTING" },
        { text = ccb.content.text("Back away."), next_topic = "TALK_DONE" },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_XEDRA_MERC_SCREEM",
    line = ccb.content.text("An almost human voice erupts in your mind:\n\"FREE ME!\""),
    replies = {
        { text = ccb.content.text("Touch it."), next_topic = "TALK_XEDRA_MERC_HAUNTING" },
        { text = ccb.content.text("Back away."), next_topic = "TALK_DONE" },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_XEDRA_MERC_HAUNTING",
    line = ccb.content.text("With a terrible shriek the mercenary falls off the spike and begins to move.  It stares right at you before vanishing.  In the distance you can hear a radio squelch:\n\"Target acquired.  Falling back, regroup and prepare to attack the intruder.\""),
    replies = {
        {
            text = ccb.content.text("You can hear the rushing of boots all around you, and the chattering of radios.  It must still be close and you are their target."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_xedra_merc_haunting_timer_haunting_spawn") },
        },
    },
}
