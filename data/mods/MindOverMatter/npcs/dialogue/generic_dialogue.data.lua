local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions

ccb.content.define_dialogue_topic {
    id = "TALK_STOLE_ITEM",
    replies = {
        {
            text = ccb.content.text("[Telepathy Check] What are you talking about?  This is mine."),
            when = predicates.handler("dlg_cond_shared_8"),
            switch = true,
            trial = { kind = "condition", when = predicates.handler("dlg_cond_stole_item_trial_telepathically_stole_recently") },
            success = { next_topic = "TALK_TELEPATHY_ALLOW_KEEP_ITEM" },
            failure = { next_topic = "TALK_DISALLOW_KEEP_ITEM" },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_TELEPATHY_ALLOW_KEEP_ITEM",
    line = {
        choices = {
            ccb.content.text("Oh, I…I don't know what I was thinking.  I…sorry."),
            ccb.content.text("It is?  Oh, it…it is.  Right.  Right."),
            ccb.content.text("I…I thought that…never mind."),
            ccb.content.text("But you…no, I thought…I just…"),
            ccb.content.text("What?  But that's…we've had…how did you…"),
        },
    },
    replies = {
        {
            text = ccb.content.text("That's right."),
            next_topic = "TALK_DONE",
            actions = { "remove_stolen_status", actions.handler("dlg_act_telepathy_allow_keep_item_telepathically_stole_recently") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_MUG_TELEKINESIS_USED",
    line = {
        when = predicates.actor_state("interlocutor", "male"),
        yes = {
            choices = {
                ccb.content.text("*'s weapon flies out of his hands.\n\n\"<freaking> <name_b>!  You some kind of witch?\""),
                ccb.content.text("*'s weapon flies out of his hands and he lets out a startled yelp."),
            },
        },
        no = {
            choices = {
                ccb.content.text("*'s weapon flies out of her hands.\n\n\"<freaking> <name_b>!  You some kind of witch?\""),
                ccb.content.text("*'s weapon flies out of her hands and she lets out a startled yelp."),
            },
        },
    },
    replies = {
        {
            text = ccb.content.text("Get out of here before I do worse."),
            trial = { kind = "intimidate", difficulty = 10, modifiers = { { score = "FEAR", scale = 3 } } },
            success = { next_topic = "TALK_DONE", native_actions = { "flee" } },
            failure = { next_topic = "TALK_DONE", native_actions = { "hostile" } },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_STRANGER_SCARED",
    replies = {
        {
            text = ccb.content.text("[Mood Stablization Check] I'm not going to hurt you."),
            when = predicates.handler("dlg_cond_stranger"),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_stranger_trial") },
            success = { next_topic = "TALK_STRANGER_NEUTRAL", actions = { "stranger_neutral" }, opinion = { trust = 3, fear = -1 } },
            failure = { next_topic = "TALK_DONE", actions = { "flee", actions.handler("dlg_act_stranger_failure") } },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_STRANGER_WARY",
    replies = {
        {
            text = ccb.content.text("[Mood Stablization Check] I'm not going to hurt you."),
            when = predicates.handler("dlg_cond_stranger"),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_stranger_trial") },
            success = { next_topic = "TALK_STRANGER_NEUTRAL", actions = { "stranger_neutral" }, opinion = { trust = 3, fear = -1 } },
            failure = { next_topic = "TALK_DONE", actions = { "flee", actions.handler("dlg_act_stranger_failure") } },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = { "TALK_MUG", "TALK_STRANGER_AGGRESSIVE" },
    replies = {
        {
            text = ccb.content.text("[Far Hand Check] *Try to rip their weapon out of their hands*."),
            when = predicates.handler("dlg_cond_mug_3"),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_mug_trial_2") },
            success = { next_topic = "TALK_MUG_TELEKINESIS_USED", actions = { "drop_weapon" }, opinion = { fear = 3 } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_mug_failure_5") } },
        },
        {
            text = ccb.content.text("[Brilliant Flash Check] *blind <npc_name>*"),
            when = predicates.handler("dlg_cond_mug_json_flag_flash_protection"),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_mug_trial") },
            success = { next_topic = "TALK_DONE", actions = { "hostile", actions.add_effect("interlocutor", "blind", { turns = 10 }), actions.add_effect("interlocutor", "stunned", { turns = 2 }) } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_mug_failure_4") } },
        },
        {
            text = ccb.content.text("[Mood Stablization Check] You don't want to hurt me."),
            when = predicates.handler("dlg_cond_mug_6"),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_mug_trial_3") },
            success = { next_topic = "TALK_STRANGER_NEUTRAL", actions = { "stranger_neutral" }, opinion = { trust = 3, fear = -1 } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_mug_failure_6") } },
        },
        {
            text = ccb.content.text("[Sensory Deprivation Check] *Shut off <npc_name>'s senses*."),
            when = predicates.handler("dlg_cond_mug_4"),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_mug_trial_4") },
            success = { next_topic = "TALK_DONE", actions = { "hostile", actions.add_effect("interlocutor", "blind", { turns = 10 }), actions.add_effect("interlocutor", "deaf", { turns = 10, intensity = 3 }) } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_mug_failure_7") } },
        },
        {
            text = ccb.content.text("[Neural Spasms Check] *Paralyze <npc_name>*."),
            when = predicates.handler("dlg_cond_mug_2"),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_mug_trial_5") },
            success = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_mug_success_electrokin_paralysis_npc") } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_mug_failure_3") } },
        },
        {
            text = ccb.content.text("[Synaptic Overload Check] *Attack <npc_name>'s mind*."),
            when = predicates.handler("dlg_cond_mug_5"),
            trial = { kind = "condition", when = predicates.handler("dlg_cond_mug_trial_6") },
            success = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_mug_success"), actions.add_effect("interlocutor", "stunned", { turns = 2 }) } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_mug_failure_2") } },
        },
    },
}
