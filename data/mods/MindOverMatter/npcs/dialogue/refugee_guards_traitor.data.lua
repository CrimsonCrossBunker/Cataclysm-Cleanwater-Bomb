local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions

ccb.content.define_dialogue_topic {
    id = { "TALK_EVAC_GUARD3" },
    replies = {
        {
            text = ccb.content.text("[Premonition] *Check for anything amiss*"),
            next_topic = "TALK_EVAC_GUARD3_danger_sense",
            when = predicates.handler("dlg_cond_shared_6"),
        },
        {
            text = ccb.content.text("[Sense Hostility] *Determine if <npc_name> is a threat*"),
            next_topic = "TALK_EVAC_GUARD3_sense_hostility",
            when = predicates.handler("dlg_cond_shared_7"),
        },
        {
            text = ccb.content.text("[Telepathy] *Read <npc_name>'s mind*"),
            next_topic = "TALK_EVAC_GUARD3_scan",
            when = predicates.handler("dlg_cond_shared_8"),
        },
        {
            text = ccb.content.text("It's you."),
            next_topic = "TALK_EVAC_GUARD3_direct_accusation",
            when = predicates.any_equal({ "yes", { scope = "speaker", key = "dialogue_refugee_center_traitor_deep_scanned_evac_guard_3" } }),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = { "TALK_EVAC_GUARD3_danger_sense" },
    line = ccb.content.text("&You open up your senses and the hair on the back of your neck immediately stands up.  Something could go very wrong for you at any moment."),
    replies = { { text = ccb.content.text("…"), next_topic = "TALK_EVAC_GUARD3" } },
}

ccb.content.define_dialogue_topic {
    id = { "TALK_EVAC_GUARD3_sense_hostility" },
    line = ccb.content.text("&You barely open up your senses before you're met with an overpowering sense of menace.  <npc_name> isn't planning to kill you at this exact second but that could change at any moment."),
    replies = { { text = ccb.content.text("…"), next_topic = "TALK_EVAC_GUARD3" } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EVAC_GUARD3_scan",
    line = {
        choices = {
            ccb.content.text("«Just what I need.  Come on, leave me alone.»"),
            ccb.content.text("«How am I supposed to…ugh, just go away.»"),
            ccb.content.text("«Who does this asshole think he is?»"),
        },
    },
    replies = {
        {
            text = ccb.content.text("…"),
            next_topic = "TALK_EVAC_GUARD3",
        },
        {
            text = ccb.content.text("[Telepathy 8+] *Go deeper*."),
            next_topic = "TALK_EVAC_GUARD3_deep_scan",
            when = predicates.handler("dlg_cond_evac_guard3_scan_evac_guard3_deep_scan"),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = { "TALK_EVAC_GUARD3_deep_scan" },
    line = ccb.content.text("&It's only a moment, but that's enough.  You are looking from behind a tree onto a road where a crude roadblock has been set up.  There's a refugee bus, one of the same ones parked outside the refugee center, stopped at the roadblock, and as the driver gets out to look at the roadblock, there's a loud crack and two spots of red appear on his chest and leg.  As he begins to fall and the people in the bus start screaming, the raiders emerge from the trees, already running with guns raised."),
    replies = {
        {
            text = ccb.content.text("*Withdraw from <npc_name>'s mind*."),
            actions = {
                actions.set_actor_value("speaker", "dialogue_refugee_center_traitor_deep_scanned_evac_guard_3", "yes"),
            },
            next_topic = "TALK_EVAC_GUARD3_post_scan",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = { "TALK_EVAC_GUARD3_post_scan" },
    line = ccb.content.text("&Only a few moments have passed.  <npc_name> hasn't noticed anything amiss."),
    replies = {
        { text = ccb.content.text("…"), next_topic = "TALK_EVAC_GUARD3" },
        {
            text = ccb.content.text("It's you."),
            next_topic = "TALK_EVAC_GUARD3_direct_accusation",
            when = predicates.any_equal({ "yes", { scope = "speaker", key = "dialogue_refugee_center_traitor_deep_scanned_evac_guard_3" } }),
        },
    },
}

ccb.content.define_dialogue_topic {
    id = { "TALK_EVAC_GUARD3_direct_accusation" },
    line = ccb.content.text("What the hell are you talking about?"),
    replies = {
        {
            text = ccb.content.text("He was only a child, <npc_name>, and you killed him.  Do you remember the blood on his Superman shirt?"),
            next_topic = "TALK_EVAC_GUARD3_witch",
            opinion = { fear = 4 },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = { "TALK_EVAC_GUARD3_witch" },
    line = ccb.content.text("I didn't tell you my na-\"  <npc_name>'s face goes white.  \"What the fuck!  You some kind of freak?"),
    replies = {
        {
            text = ccb.content.text("It's over.  Give up."),
            next_topic = "TALK_EVAC_GUARD3_DEAD",
            actions = { actions.handler("dlg_act_evac_guard3_witch_faction_hells_raiders") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EVAC_GUARD3_WEAPON_TELEPORT_DISAMED",
    line = ccb.content.text("*stares at you with eyes wide as their weapon vanishes into thin air.  Their mouth works silently but no sounds come out."),
    replies = {
        {
            text = ccb.content.text("Get out of here or you'll be next."),
            trial = { kind = "intimidate", difficulty = 8, modifiers = { { score = "FEAR", scale = 6 } } },
            success = { next_topic = "TALK_EVAC_GUARD3_SUCCESS_TELEPORT_LEAVE", actions = { "flee", actions.handler("dlg_act_evac_guard3_weapon_teleport_disamed_success_faction_old_guard") } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile" } },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EVAC_GUARD3_WEAPON_TELEKIN_DISAMED",
    line = ccb.content.text("*starts as the weapon is ripped out of their hands and falls to the floor.  \"Holy shit!  What the fuck?!\""),
    replies = {
        {
            text = ccb.content.text("Leave or I'll do the same to you."),
            trial = { kind = "intimidate", difficulty = 10, modifiers = { { score = "FEAR", scale = 5 } } },
            success = { next_topic = "TALK_EVAC_GUARD3_SUCCESS_TELEKIN_LEAVE", actions = { "flee", actions.handler("dlg_act_evac_guard3_weapon_telekin_disamed_success_faction_old_guard") } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile" } },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EVAC_GUARD3_DEAD",
    replies = {
        {
            text = ccb.content.text("[Telekinesis Check] *Try to rip <npc_name>'s weapon away*"),
            when = predicates.has_trait("speaker", "TELEKINETIC"),
            switch = false,
            trial = { kind = "condition", when = predicates.handler("dlg_cond_evac_guard3_dead_trial_3") },
            success = { next_topic = "TALK_EVAC_GUARD3_WEAPON_TELEKIN_DISAMED", actions = { "drop_weapon" }, opinion = { fear = 3 } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile" } },
        },
        {
            text = ccb.content.text("[Brilliant Flash Check] *blind <npc_name>*"),
            when = predicates.handler("dlg_cond_mug_json_flag_flash_protection"),
            switch = true,
            trial = { kind = "condition", when = predicates.handler("dlg_cond_mug_trial") },
            success = { next_topic = "TALK_DONE", actions = { "hostile", actions.add_effect("interlocutor", "blind", { turns = 10 }), actions.add_effect("interlocutor", "stunned", { turns = 2 }) } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_mug_failure_6") } },
        },
        {
            text = ccb.content.text("[Sensory Deprivation Check] *Shut off <npc_name>'s senses*."),
            when = predicates.handler("dlg_cond_mug_4"),
            switch = false,
            trial = { kind = "condition", when = predicates.handler("dlg_cond_evac_guard3_dead_trial_5") },
            success = { next_topic = "TALK_DONE", actions = { "hostile", actions.add_effect("interlocutor", "blind", { turns = 10 }), actions.add_effect("interlocutor", "deaf", { turns = 10 }) } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_mug_failure_7") } },
        },
        {
            text = ccb.content.text("[Synaptic Overload Check] *Attack <npc_name>'s mind*."),
            when = predicates.handler("dlg_cond_evac_guard3_dead_2"),
            switch = false,
            trial = { kind = "condition", when = predicates.handler("dlg_cond_evac_guard3_dead_trial_4") },
            success = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_evac_guard3_dead_success"), actions.add_effect("interlocutor", "stunned", { turns = 2 }) } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_mug_failure_2") } },
        },
        {
            text = ccb.content.text("[Transposition Check] *Teleport away <npc_name>'s weapon*."),
            when = predicates.handler("dlg_cond_evac_guard3_dead"),
            switch = false,
            trial = { kind = "condition", when = predicates.handler("dlg_cond_evac_guard3_dead_trial") },
            success = { next_topic = "TALK_EVAC_GUARD3_WEAPON_TELEPORT_DISAMED", actions = { actions.handler("dlg_act_evac_guard3_dead_success_item_spear_knife_proper_spear_pipe") }, opinion = { fear = 5 } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_evac_guard3_dead_failure_2") } },
        },
        {
            text = ccb.content.text("[Oubliette Check] *Banish <npc_name> to another dimension*."),
            when = predicates.handler("dlg_cond_evac_guard3_dead_3"),
            switch = false,
            trial = { kind = "condition", when = predicates.handler("dlg_cond_evac_guard3_dead_trial_2") },
            success = { next_topic = "TALK_DONE", actions = { actions.add_effect("interlocutor", "stunned", { turns = 2 }), actions.handler("dlg_act_evac_guard3_dead_success_timer_remove_refugee_center_traitor"), actions.finish_mission("MISSION_OLD_GUARD_REP_2", { step = 1 }), actions.handler("dlg_act_evac_guard3_dead_success_achievement_mom_oublietted_refugee") } },
            failure = { next_topic = "TALK_DONE", actions = { "hostile", actions.handler("dlg_act_evac_guard3_dead_failure") } },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EVAC_GUARD3_SUCCESS_TELEKIN_LEAVE",
    line = ccb.content.text("Alright, alright, I'm leaving.  Holy shit."),
    replies = {
        {
            text = ccb.content.text("Good."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_evac_guard3_success_tele_timer_remove_refugee_center_traitor"), actions.finish_mission("MISSION_OLD_GUARD_REP_2", { step = 1 }) },
        },
        {
            text = ccb.content.text("I changed my mind.  You're better off in the ground."),
            next_topic = "TALK_DONE",
            actions = { "hostile", actions.handler("dlg_act_evac_guard3_success_telekin_leave_faction_hells_raiders") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EVAC_GUARD3_SUCCESS_TELEPORT_LEAVE",
    line = ccb.content.text("*immediately backs away.  They never turn their back on you, but in a few moments they go out the door and are gone."),
    replies = {
        {
            text = ccb.content.text("…"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_evac_guard3_success_tele_timer_remove_refugee_center_traitor"), actions.finish_mission("MISSION_OLD_GUARD_REP_2", { step = 1 }) },
        },
    },
}

ccb.content.define_mapgen {
    kind = "update",
    id = "remove_refugee_center_traitor_because_banished",
    layout = {
        npc_removals = { { id = "evac_guard3", x = 0, y = 0 } },
    },
}
