local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions

ccb.content.define_dialogue_topic {
    id = "OFFWORLD_ACQUISITIONS_ASSETS_COMPUTER_MAIN",
    line = ccb.content.text("&This computer still has power, but the screen displays a simple message: \"ERROR, access denied.  Assets storage is restricted to appropriate personnel.\"  A panel below the screen seems ready to accept some sort of id."),
    replies = {
        {
            text = ccb.content.text("Swipe credentials."),
            when = predicates.has_item("speaker", "id_industrial"),
            next_topic = "OFFWORLD_ACQUISITIONS_ASSETS_COMPUTER_ID",
        },
        { text = ccb.content.text("Leave."), next_topic = "TALK_DONE" },
    },
}

ccb.content.define_dialogue_topic {
    id = "OFFWORLD_ACQUISITIONS_ASSETS_COMPUTER_ID",
    line = ccb.content.text("&You swipe the id and are rewarded with a fresh login screen and a picture of someone that you're pretty sure you had to put down to get here.  There's no hint about the password, though."),
    replies = {
        {
            text = ccb.content.text("Try hacking the computer"),
            trial = { kind = "skill_check", difficulty = 5, skill = "computer" },
            success = { next_topic = "OFFWORLD_ACQUISITIONS_ASSETS_COMPUTER_HACK_SUCCESS", actions = { actions.handler("dlg_act_offworld_acquisitions_assets_computer_id_success_offworld") } },
            failure = { next_topic = "OFFWORLD_ACQUISITIONS_ASSETS_COMPUTER_HACK_FAILURE", actions = { actions.handler("dlg_act_offworld_acquisitions_assets_computer_id_failure_offworld") } },
        },
        {
            text = ccb.content.text("Maybe later."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "OFFWORLD_ACQUISITIONS_ASSETS_COMPUTER_HACK_SUCCESS",
    line = ccb.content.text("&With a satisfying flash of the screen, you manage to log in."),
    replies = {
        {
            text = ccb.content.text("Unlock assets storage doors."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_offworld_acquisitions") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "OFFWORLD_ACQUISITIONS_ASSETS_COMPUTER_HACK_FAILURE",
    line = ccb.content.text("&After one too many failed attempts, you're greeted with a message informing you that you're locked out and need to see your systems administrator to regain access, and a loud clang from the other side of the door.  You certainly haven't made it any easier to get inside."),
    replies = {
        {
            text = ccb.content.text("Hmm."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_offworld_acquisitions_assets_computer_hack_failure") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "OFFWORLD_ACQUISITIONS_RAW_MATERIALS_COMPUTER_MAIN",
    line = ccb.content.text("&This computer still has power, but the screen displays a simple message: \"ERROR, access denied.  Raw materials access requires appropriate clearance.  Please contact your supervisor if you have received this message in error.\"  A panel below the screen seems ready to accept some sort of id."),
    replies = {
        {
            text = ccb.content.text("Swipe credentials."),
            when = predicates.has_item("speaker", "id_science"),
            next_topic = "OFFWORLD_ACQUISITIONS_RAW_MATERIALS_COMPUTER_ID",
        },
        { text = ccb.content.text("Leave."), next_topic = "TALK_DONE" },
    },
}

ccb.content.define_dialogue_topic {
    id = "OFFWORLD_ACQUISITIONS_RAW_MATERIALS_COMPUTER_ID",
    line = ccb.content.text("&You swipe the id and are rewarded with a fresh login screen and a picture of someone that you're pretty sure you had to put down to get here.  There's no hint about the password, though."),
    replies = {
        {
            text = ccb.content.text("Try hacking the computer"),
            trial = { kind = "skill_check", difficulty = 6, skill = "computer" },
            success = { next_topic = "OFFWORLD_ACQUISITIONS_RAW_MATERIALS_COMPUTER_HACK_SUCCESS", actions = { actions.handler("dlg_act_offworld_acquisitions_raw_materials_computer_id_success") } },
            failure = { next_topic = "OFFWORLD_ACQUISITIONS_RAW_MATERIALS_COMPUTER_HACK_FAILURE", actions = { actions.handler("dlg_act_offworld_acquisitions_raw_materials_computer_id_failure") } },
        },
        {
            text = ccb.content.text("Maybe later."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "OFFWORLD_ACQUISITIONS_RAW_MATERIALS_COMPUTER_HACK_SUCCESS",
    line = ccb.content.text("&With a satisfying flash of the screen, you manage to log in."),
    replies = {
        {
            text = ccb.content.text("Unlock raw materials storage doors."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_offworld_acquisitions") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "OFFWORLD_ACQUISITIONS_RAW_MATERIALS_COMPUTER_HACK_FAILURE",
    line = ccb.content.text("&After one too many failed attempts, you're greeted with a message informing you that you're locked out and need to see your systems administrator to regain access.  Also, and perhaps more importantly, an alarm goes off."),
    replies = {
        {
            text = ccb.content.text("Uh oh."),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_offworld_acquisitions_raw_materials_computer_hack_failure") },
        },
    },
}
