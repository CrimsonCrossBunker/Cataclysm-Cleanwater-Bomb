local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions



ccb.content.define_dialogue_topic {
    id = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
    line = ccb.content.text("Okay.  What about the steel grade?  Tempering will make your weapon much more durable and a little sharper."),
    replies = {
        {
            text = ccb.content.text("No, high carbon steel is fine."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_PAYMENT",
            actions = { actions.set_string({ scope = "speaker", key = "general_artisans_blacksmith_weapon" }, { "hc_<u_val:general_artisans_blacksmith_weapon_type>" }, true) },
        },
        {
            text = ccb.content.text("[+50 merch, +2 days] Yes, tempered steel would be excellent."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_PAYMENT",
            actions = { actions.set_string({ scope = "speaker", key = "general_artisans_blacksmith_weapon" }, { "qt_<u_val:general_artisans_blacksmith_weapon_type>" }, true), actions.handler("dlg_act_blacksmith_weaponsmith_steel_blacksmith_weaponsmith_payment") },
        },
        {
            text = ccb.content.text("Forget it."),
            next_topic = "TALK_BLACKSMITH_SERVICES",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_BLACKSMITH_WEAPONSMITH_PAYMENT",
    line = ccb.content.text("Great, so I can make your <item_name:<u_val:general_artisans_blacksmith_weapon>> for <u_val:number_artisans_blacksmith_weapon_cost> merch and in <u_val:number_artisans_blacksmith_weapon_wait> days.  Deal?"),
    replies = {
        {
            text = ccb.content.text("[<u_val:number_artisans_blacksmith_weapon_cost> merch] Deal.  See you in <u_val:number_artisans_blacksmith_weapon_wait> days."),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_blacksmith_weaponsmith_payment"),
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_payment"), actions.set_actor_value("speaker", "dialogue_artisans_u_current_project", "weapon"), actions.set_actor_value("speaker", "dialogue_artisans_blacksmith_crafting", "yes"), actions.handler("dlg_act_blacksmith_weaponsmith_payment_2") },
            switch = true,
        },
        {
            text = ccb.content.text("Um… wait, I don't have that kind of money right now."),
            next_topic = "TALK_BLACKSMITH_SERVICES",
            switch = true,
        },
        {
            text = ccb.content.text("Forget it."),
            next_topic = "TALK_BLACKSMITH_SERVICES",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_BLACKSMITH_WEAPONSMITH",
    line = {
        when = predicates.any_equal({ "", { scope = "speaker", key = "general_artisans_blacksmith_weapon" } }),
        yes = ccb.content.gendered_line("Sure.  After what you've done for me, I'll forge you the finest work of art.  The price and waiting time depend on the size of the weapon in question, but it will take me a fair amount of money to buy the quality steel I need from the scavengers, and even forging a short blade will take a few days.\n\nI can also temper your weapon, but that will cost an additional 50 merch and take an additional 2 days, but I assure you, it's worth it.", { "speaker" }),
        no = ccb.content.text("Do you still want to order your <item_name:<u_val:general_artisans_blacksmith_weapon>> or would you like to choose something else?"),
    },
    replies = {
        {
            text = ccb.content.text("Forget it."),
            next_topic = "TALK_BLACKSMITH_SERVICES",
        },
        {
            text = ccb.content.text("Yes, I want to order it."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_PAYMENT",
            when = predicates.negate(predicates.any_equal({ "", { scope = "speaker", key = "general_artisans_blacksmith_weapon" } })),
        },
        {
            text = ccb.content.text("[200 merch, 3 days] I need a mace."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_9") },
        },
        {
            text = ccb.content.text("[250 merch, 4 days] I need a war hammer."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_8") },
        },
        {
            text = ccb.content.text("[200 merch, 3 days] I need a steelshod quarterstaff."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_5") },
        },
        {
            text = ccb.content.text("[250 merch, 4 days] I need a battle axe."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_2") },
        },
        {
            text = ccb.content.text("[250 merch, 4 days] I need a longsword."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_15") },
        },
        {
            text = ccb.content.text("[250 merch, 4 days] I need a nodachi."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_10") },
        },
        {
            text = ccb.content.text("[250 merch, 4 days] I need a zweihander."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_7") },
        },
        {
            text = ccb.content.text("[200 merch, 3 days] I need an arming sword."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_14") },
        },
        {
            text = ccb.content.text("[200 merch, 3 days] I need a broadsword."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_13") },
        },
        {
            text = ccb.content.text("[200 merch, 3 days] I need a cavalry saber."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_11") },
        },
        {
            text = ccb.content.text("[200 merch, 3 days] I need a cutlass."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_3") },
        },
        {
            text = ccb.content.text("[200 merch, 3 days] I need a katana."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_16") },
        },
        {
            text = ccb.content.text("[170 merch, 3 days] I need a wakizashi."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_4") },
        },
        {
            text = ccb.content.text("[150 merch, 2 days] I need a kukri."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_17") },
        },
        {
            text = ccb.content.text("[250 merch, 4 days] I need an estoc."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_12") },
        },
        {
            text = ccb.content.text("[200 merch, 3 days] I need a rapier."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name") },
        },
        {
            text = ccb.content.text("[70 merch, 2 days] I need a trench knife."),
            next_topic = "TALK_BLACKSMITH_WEAPONSMITH_STEEL",
            actions = { actions.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_6") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_BLACKSMITH_WEAPON_READY",
    line = {
        when = predicates.handler("dlg_cond_blacksmith_weapon_ready_line_blacksmith_services"),
        yes = ccb.content.text("It's all done!  Sorry for the long wait; hopefully it's worth it."),
        no = ccb.content.text("Still working on it."),
    },
    replies = {
        {
            text = ccb.content.text("Thanks."),
            next_topic = "TALK_BLACKSMITH_SERVICES",
            when = predicates.handler("dlg_cond_blacksmith_weapon_ready_line_blacksmith_services"),
            actions = { actions.set_actor_value("speaker", "dialogue_artisans_blacksmith_crafting", "no"), actions.set_actor_value("speaker", "dialogue_artisans_u_current_project", "none"), actions.handler("dlg_act_blacksmith_weapon_ready_blacksmith_weapon_cleanup") },
            switch = true,
        },
        {
            text = ccb.content.text("See you when it's done."),
            next_topic = "TALK_DONE",
            switch = true,
        },
    },
}
