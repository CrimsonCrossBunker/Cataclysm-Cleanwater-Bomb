local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions

ccb.content.define_dialogue_topic {
    id = { "THI_CONTROL_START", "THI_CONTROL_BAY_RAMP_STATUS" },
    line = ccb.content.text("&●◐ Tristar Heavy Industries\nTHI-14 StarCrane\n\n**Welcome Captain.**\n"),
    replies = {
        {
            text = ccb.content.text("> Plot a course.  <color_light_red>ERROR: BAY RAMP MUST CLOSE BEFORE TAKEOFF</color>"),
            next_topic = "THI_CONTROL_START",
            when = predicates.handler("dlg_cond_thi_control_start_your_ship_ramp_up_2"),
        },
        {
            text = ccb.content.text("> Plot a course to a known destination."),
            next_topic = "THI_CONTROL_PLOT_KNOWN",
            when = predicates.handler("dlg_cond_thi_control_start_your_ship_ramp_up"),
        },
        {
            text = ccb.content.text("> Plot a manual course."),
            next_topic = "THI_CONTROL_MANUAL_READY",
            when = predicates.handler("dlg_cond_thi_control_start_your_ship_ramp_up"),
            actions = { actions.handler("dlg_act_thi_control_start_ship_thi_manual_query") },
        },
        {
            text = ccb.content.text("> Close bay ramp."),
            next_topic = "THI_CONTROL_BAY_RAMP_STATUS",
            when = predicates.handler("dlg_cond_thi_control_start_your_ship_ramp_up_2"),
            actions = { actions.handler("dlg_act_thi_control_start_ship_ramp") },
        },
        {
            text = ccb.content.text("Shut down."),
            next_topic = "TALK_DONE",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = { "THI_CONTROL_MANUAL_READY" },
    line = ccb.content.text("&************************************************\n\nINTEGRITY CHK : ███████████████ 100% (COMPLETE)\nNAV TRANSFER :  ███████████████ 100% (COMPLETE)\n\n************************************************\n*  Operation Successful                         *\n************************************************"),
    replies = {
        {
            text = ccb.content.text("<color_light_red>Invalid course.  Destination must be clear of obstacles and at least 5 map tiles away.</color>"),
            next_topic = "THI_CONTROL_START",
            when = predicates.handler("dlg_cond_thi_control_manual_ready_ship_can_travel"),
        },
        {
            text = ccb.content.text("Pilot the ship"),
            next_topic = "THI_CONTROL_CONTROL_READY",
            when = predicates.handler("dlg_cond_thi_control_manual_ready_ship_can_travel_2"),
            actions = { actions.handler("dlg_act_thi_control_manual_ready_ship_thi_manual_control") },
        },
        {
            text = ccb.content.text("Cancel."),
            next_topic = "THI_CONTROL_START",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = { "THI_CONTROL_BAY_RAMP_STATUS" },
    line = {
        when = predicates.handler("dlg_cond_thi_control_bay_ramp_status_line_your_ship_ramp_up"),
        yes = {
            choices = {
                ccb.content.text("BAY RAMP STATUS: GREEN"),
                ccb.content.text("The console shows a camera feed of the closing ramp."),
            },
        },
        no = ccb.content.text("**WARNING: OBSTRUCTION IN RAMP AREA.  MANUAL INTERVENTION REQUIRED.  ERROR.**"),
    },
}

ccb.content.define_dialogue_topic {
    id = { "THI_CONTROL_PLOT_KNOWN" },
    line = ccb.content.text("**Listing known local waypoints: **"),
    replies = {
        {
            text = ccb.content.text("High orbit over Salus IV"),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_thi_control_plot_known"),
            actions = { actions.handler("dlg_act_thi_control_plot_known_ship_thi_to_salus_orbit") },
            show_always = true,
            show_reason = "You are already in orbit.",
        },
        {
            text = ccb.content.text("Salus IV Spaceport"),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_thi_control_plot_known_2"),
            actions = { actions.handler("dlg_act_thi_control_plot_known_ship_thi_to_spaceport") },
            show_always = true,
            show_reason = "You are already at this location.",
        },
        {
            text = ccb.content.text("Cancel."),
            next_topic = "THI_CONTROL_START",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = { "THI_CONTROL_CONTROL_READY" },
    line = ccb.content.text("&************************************************\n\nINTEGRITY CHK : ███████████████ 100% (COMPLETE)\nNAV TRANSFER :  ███████████████ 100% (COMPLETE)\n\n************************************************\n*  Operation Successful                         *\n************************************************"),
    replies = { { text = ccb.content.text("Pilot the ship."), next_topic = "TALK_DONE" } },
}
