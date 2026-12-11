local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions

ccb.content.define_dialogue_topic {
    id = "TALK_LUMBERMILL_FABRICATE",
    line = {
        joined = {
            {
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_8"),
            yes = ccb.content.text("&Your current order.  Total: $<npc_val:number_fabricate_price>.  Waiting time: <npc_val:number_fabricate_wait> days."),
            no = ccb.content.text("We offer various specialty cuts direct to our customers.  Here's a list of available materials.  Order waiting time depends on the amount of lumber ordered.  So, what would you like?"),
        },
            {
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_6"),
            yes = ccb.content.text("\n<item_name:2x4>: <npc_val:number_fabricate_2x4> pcs."),
        },
            {
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined"),
            yes = ccb.content.text("\n<item_name:plank_short>: <npc_val:number_fabricate_plank_short> pcs."),
        },
            {
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_4"),
            yes = ccb.content.text("\n<item_name:plank_long>: <npc_val:number_fabricate_plank_long> pcs."),
        },
            {
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_5"),
            yes = ccb.content.text("\n<item_name:wooden_post>: <npc_val:number_fabricate_wooden_post> pcs."),
        },
            {
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_9"),
            yes = ccb.content.text("\n<item_name:wooden_post_short>: <npc_val:number_fabricate_wooden_post_short> pcs."),
        },
            {
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_10"),
            yes = ccb.content.text("\n<item_name:wooden_post_long>: <npc_val:number_fabricate_wooden_post_long> pcs."),
        },
            {
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_7"),
            yes = ccb.content.text("\n<item_name:wood_panel>: <npc_val:number_fabricate_wood_panel> pcs."),
        },
            {
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_2"),
            yes = ccb.content.text("\n<item_name:wood_sheet>: <npc_val:number_fabricate_wood_sheet> pcs."),
        },
            {
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_11"),
            yes = ccb.content.text("\n<item_name:wood_beam>: <npc_val:number_fabricate_wood_beam> pcs."),
        },
            {
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_3"),
            yes = ccb.content.text("\n<item_name:log>: <npc_val:number_fabricate_log> pcs."),
        },
        },
    },
    replies = {
        {
            text = ccb.content.text("[<item_name:2x4>, $1 a piece, max 200]"),
            next_topic = "TALK_LUMBERMILL_FABRICATE",
            actions = { actions.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_6") },
        },
        {
            text = ccb.content.text("[<item_name:plank_short>, $0.7 a piece, max 200]"),
            next_topic = "TALK_LUMBERMILL_FABRICATE",
            actions = { actions.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_4") },
        },
        {
            text = ccb.content.text("[<item_name:plank_long>, $1.5 a piece, max 200]"),
            next_topic = "TALK_LUMBERMILL_FABRICATE",
            actions = { actions.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_3") },
        },
        {
            text = ccb.content.text("[<item_name:wooden_post>, $1 a piece, max 100]"),
            next_topic = "TALK_LUMBERMILL_FABRICATE",
            actions = { actions.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_10") },
        },
        {
            text = ccb.content.text("[<item_name:wooden_post_short>, $0.7 a piece, max 100]"),
            next_topic = "TALK_LUMBERMILL_FABRICATE",
            actions = { actions.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name") },
        },
        {
            text = ccb.content.text("[<item_name:wooden_post_long>, $1.5 a piece, max 100]"),
            next_topic = "TALK_LUMBERMILL_FABRICATE",
            actions = { actions.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_9") },
        },
        {
            text = ccb.content.text("[<item_name:wood_panel>, $8 a piece, max 100]"),
            next_topic = "TALK_LUMBERMILL_FABRICATE",
            actions = { actions.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_2") },
        },
        {
            text = ccb.content.text("[<item_name:wood_sheet>, $16 a piece, max 100]"),
            next_topic = "TALK_LUMBERMILL_FABRICATE",
            actions = { actions.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_8") },
        },
        {
            text = ccb.content.text("[<item_name:wood_beam>, $25 a piece, max 50]"),
            next_topic = "TALK_LUMBERMILL_FABRICATE",
            actions = { actions.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_5") },
        },
        {
            text = ccb.content.text("[<item_name:log>, $5 a piece, max 100]"),
            next_topic = "TALK_LUMBERMILL_FABRICATE",
            actions = { actions.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_7") },
        },
        {
            text = ccb.content.text("<color_light_red>[Reset.]</color>"),
            next_topic = "TALK_LUMBERMILL_FABRICATE",
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_8"),
            actions = { actions.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_cleanup") },
        },
        {
            text = ccb.content.text("<color_light_green>[$<npc_val:number_fabricate_price>] That's all.  I'm ready to pay.</color>"),
            next_topic = "TALK_NPC_LUMBERMILL_MERCHANT_INTRO",
            when = predicates.handler("dlg_cond_lumbermill_fabricate_joined_8"),
            actions = { actions.handler("dlg_act_lumbermill_fabricate_file") },
        },
        {
            text = ccb.content.text("Actually, I don't want to place an order."),
            next_topic = "TALK_NPC_LUMBERMILL_MERCHANT_INTRO",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_LUMBERMILL_FABRICATE_FINISHED",
    line = {
        when = predicates.handler("dlg_cond_lumbermill_fabricate_finished_line"),
        yes = ccb.content.text("Let me check…  <u_name>…  Yes, all your lumber are ready, you can pick it up."),
        no = ccb.content.text("Your order?  No, sorry, we're still working on it."),
    },
    replies = {
        {
            text = ccb.content.text("Thanks.  <end_talking_bye>"),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_lumbermill_fabricate_finished_line"),
            actions = { actions.handler("dlg_act_lumbermill_fabricate_finished_name_item_v_item") },
            switch = true,
        },
        {
            text = ccb.content.text("I see."),
            next_topic = "TALK_NPC_LUMBERMILL_MERCHANT_INTRO",
            switch = true,
        },
    },
}
