local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions

ccb.content.define_npc {
    id = "balthazar_intercom",
    unique_name = ccb.content.text("balthazar"),
    class = "NC_BALTHAZAR_INTERCOM",
    attitude = 0,
    mission = "SHOPKEEP",
    chat = "TALK_BALTHAZAR_INTERCOM",
    faction = "balthazar_fac",
    missions_offered = "MISSION_GET_SOLAR_PANELS_BALTHAZAR",
}

-- trading will be implemented later
ccb.content.define_npc_class {
    id = "NC_BALTHAZAR_INTERCOM",
    name = ccb.content.text("bunker voice"),
    job_description = ccb.content.text("Locked in a bunker."),
    common = false,
    carry = "EMPTY_GROUP",
    worn = "EMPTY_GROUP",
    weapon = "EMPTY_GROUP",
    sells_belongings = false,
}

ccb.content.define_dialogue_topic {
    id = "TALK_BALTHAZAR_INTERCOM",
    line = {
        when = predicates.any_equal({ "yes", { scope = "speaker", key = "dialogue_balthazar_u_discovered_balthazar_fac" } }),
        yes = {
            choices = {
                ccb.content.text("As soon as you walk up to the intercom it turns on"),
                ccb.content.text("Once you get close enough, the intercom crackles on"),
                ccb.content.text("The wiring on this intercom is out for anyone to see"),
                ccb.content.text("You hear some static come through the tinny speaker"),
            },
        },
        no = ccb.content.text("After some brief static you hear a voice coming through with a crackle and a pop \"..llo?  Hello?  Is someone there?\""),
    },
    replies = {
        {
            text = ccb.content.text("Hello?"),
            next_topic = "TALK_BALTHAZAR_INTERCOM_MAIN",
            when = predicates.any_equal({ "yes", { scope = "speaker", key = "dialogue_balthazar_u_discovered_balthazar_fac" } }),
        },
        {
            text = ccb.content.text("[Clear your throat.]"),
            next_topic = "TALK_BALTHAZAR_INTERCOM_MAIN",
            when = predicates.any_equal({ "yes", { scope = "speaker", key = "dialogue_balthazar_u_discovered_balthazar_fac" } }),
        },
        {
            text = ccb.content.text("I'm here."),
            when = predicates.negate(predicates.any_equal({ "yes", { scope = "speaker", key = "dialogue_balthazar_u_discovered_balthazar_fac" } })),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_balthazar_intercom_trial_balthazar_power") },
            success = { next_topic = "TALK_BALTHAZAR_MEET_WEAK" },
            failure = { next_topic = "TALK_BALTHAZAR_MEET_STRONG" },
        },
        {
            text = ccb.content.text("Who is this?"),
            when = predicates.negate(predicates.any_equal({ "yes", { scope = "speaker", key = "dialogue_balthazar_u_discovered_balthazar_fac" } })),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_balthazar_intercom_trial_balthazar_power") },
            success = { next_topic = "TALK_BALTHAZAR_MEET_WEAK" },
            failure = { next_topic = "TALK_BALTHAZAR_MEET_STRONG" },
        },
        {
            text = ccb.content.text("Walk away."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_BALTHAZAR_INTERCOM_MAIN",
    line = {
        choices = {
            ccb.content.text("Yes?"),
            ccb.content.text("Hmm?"),
            ccb.content.text("What is it?"),
        },
    },
    replies = {
        {
            text = ccb.content.text("Can we trade?"),
            next_topic = "TALK_BALTHAZAR_NO_TRADE_YET",
        },
        {
            text = ccb.content.text("Tell me your story."),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_balthazar_intercom_trial_balthazar_power") },
            success = { next_topic = "TALK_BALTHAZAR_SELF_WEAK" },
            failure = { next_topic = "TALK_BALTHAZAR_SELF_STRONG" },
        },
        {
            text = ccb.content.text("Why don't these robots attack me?"),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_balthazar_intercom_trial_balthazar_power") },
            success = { next_topic = "TALK_BALTHAZAR_ROBOTS_WEAK" },
            failure = { next_topic = "TALK_BALTHAZAR_ROBOTS_STRONG" },
        },
        {
            text = ccb.content.text("Here are the solar panels."),
            next_topic = "TALK_BALTHAZAR_SOLAR_PANEL",
            when = predicates.has_mission("MISSION_GET_SOLAR_PANELS_BALTHAZAR"),
        },
        {
            text = ccb.content.text("Walk away."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_BALTHAZAR_SOLAR_PANEL",
    line = ccb.content.text("You brought solar panels?!"),
    replies = {
        {
            text = ccb.content.text("Here you go."),
            next_topic = "TALK_BALTHAZAR_SOLAR_PANEL_REWARD_SMALL",
            when = predicates.handler("dlg_cond_balthazar_solar_panel_balthazar_solar_panel_reward_small"),
            switch = true,
        },
        {
            text = ccb.content.text("Here you go."),
            next_topic = "TALK_BALTHAZAR_SOLAR_PANEL_REWARD_MEDIUM",
            when = predicates.handler("dlg_cond_balthazar_solar_panel_balthazar_solar_panel_reward_medium"),
            switch = true,
        },
        {
            text = ccb.content.text("Here you go."),
            next_topic = "TALK_BALTHAZAR_SOLAR_PANEL_REWARD_BIG",
            when = predicates.handler("dlg_cond_balthazar_solar_panel_balthazar_solar_panel_reward_big"),
            switch = true,
        },
        {
            text = ccb.content.text("On second thought, I need a bit longer."),
            next_topic = "TALK_BALTHAZAR_INTERCOM_MAIN",
        },
        {
            text = ccb.content.text("Walk away."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_BALTHAZAR_SOLAR_PANEL_REWARD_SMALL",
    line = ccb.content.text("Thank you so much, I'll send some bullets and a gun over."),
    on_enter = {
        { actions = { actions.handler("dlg_act_balthazar_solar_panel_reward_small_on_enter"), actions.finish_mission("MISSION_GET_SOLAR_PANELS_BALTHAZAR", { success = true }), actions.handler("dlg_act_balthazar_solar_panel_reward_small_on_enter_2") } },
    },
    replies = {
        {
            text = ccb.content.text("Thanks."),
            next_topic = "TALK_BALTHAZAR_INTERCOM_MAIN",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_BALTHAZAR_SOLAR_PANEL_REWARD_MEDIUM",
    line = ccb.content.text("Thank you so much, I'll give you all I have to give right now."),
    on_enter = {
        { actions = { actions.handler("dlg_act_balthazar_solar_panel_reward_medium_on_enter"), actions.finish_mission("MISSION_GET_SOLAR_PANELS_BALTHAZAR", { success = true }), actions.handler("dlg_act_balthazar_solar_panel_reward_medium_on_enter_2") } },
    },
    replies = {
        {
            text = ccb.content.text("Thanks."),
            next_topic = "TALK_BALTHAZAR_INTERCOM_MAIN",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_BALTHAZAR_SOLAR_PANEL_REWARD_BIG",
    line = ccb.content.text("Thank you so much.  As promised, all I can spare and a bot."),
    on_enter = {
        { actions = { actions.handler("dlg_act_balthazar_solar_panel_reward_big_on_enter_2"), actions.finish_mission("MISSION_GET_SOLAR_PANELS_BALTHAZAR", { success = true }), actions.handler("dlg_act_balthazar_solar_panel_reward_big_on_enter") } },
    },
    replies = {
        {
            text = ccb.content.text("Thanks."),
            next_topic = "TALK_BALTHAZAR_INTERCOM_MAIN",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_BALTHAZAR_NO_TRADE_YET",
    line = ccb.content.text("I'll first need to gather up some supplies before I can even consider trading."),
    replies = { { text = ccb.content.text("Alright then."), next_topic = "TALK_BALTHAZAR_INTERCOM_MAIN" } },
}
