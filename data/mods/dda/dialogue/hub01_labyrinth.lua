local ccb = require("ccb")
local hooks = require("ccb_hooks")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

ccb.runtime.handler("dlg_cond_comp_ls_entrance_controls_labyrinth_access_points_3", function(ctx)
    return ((not ("yes" == (dlg.var_str(dlg.u(ctx), "rubik_told_about_exodii_wrist_computer", "")))) and (dlg.global_num("labyrinth_access_points") > 0) and ("yes" == (dlg.var_str(dlg.u(ctx), "rubik_told_about_labyrinth", ""))) and ((not (dlg.var_exists(dlg.u(ctx), "timer_exodii_labyrinth_cooldown"))) or (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_exodii_labyrinth_cooldown"), 1) >= 432000)))
end)

ccb.runtime.handler("dlg_cond_comp_ls_entrance_controls_labyrinth_access_points_2", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "rubik_told_about_exodii_wrist_computer", ""))) and (dlg.has_item(dlg.u(ctx), "exodii_wrist_computer") or dlg.has_item(dlg.u(ctx), "exodii_wrist_computer_on")) and (dlg.global_num("labyrinth_access_points") > 0) and ("yes" == (dlg.var_str(dlg.u(ctx), "rubik_told_about_labyrinth", ""))) and ((not (dlg.var_exists(dlg.u(ctx), "timer_exodii_labyrinth_cooldown"))) or (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_exodii_labyrinth_cooldown"), 1) >= 432000)))
end)

ccb.runtime.handler("dlg_cond_comp_ls_entrance_controls_labyrinth_access_points_4", function(ctx)
    return (((not ("yes" == (dlg.var_str(dlg.u(ctx), "rubik_told_about_exodii_wrist_computer", "")))) or ((not (dlg.has_item(dlg.u(ctx), "exodii_wrist_computer"))) and (not (dlg.has_item(dlg.u(ctx), "exodii_wrist_computer_on"))))) and (dlg.global_num("labyrinth_access_points") == 0) and ("yes" == (dlg.var_str(dlg.u(ctx), "rubik_told_about_labyrinth", ""))) and ((not (dlg.var_exists(dlg.u(ctx), "timer_exodii_labyrinth_cooldown"))) or (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_exodii_labyrinth_cooldown"), 1) >= 432000)))
end)

ccb.runtime.handler("dlg_cond_comp_ls_entrance_controls_labyrinth_access_points", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "rubik_told_about_exodii_wrist_computer", ""))) and (dlg.has_item(dlg.u(ctx), "exodii_wrist_computer") or dlg.has_item(dlg.u(ctx), "exodii_wrist_computer_on")) and (dlg.global_num("labyrinth_access_points") == 0) and ("yes" == (dlg.var_str(dlg.u(ctx), "rubik_told_about_labyrinth", ""))) and ((not (dlg.var_exists(dlg.u(ctx), "timer_exodii_labyrinth_cooldown"))) or (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_exodii_labyrinth_cooldown"), 1) >= 432000)))
end)

ccb.runtime.handler("dlg_cond_comp_ls_entrance_controls_comp_ls_entrance_controls2_wait", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "rubik_told_about_labyrinth", ""))) and dlg.var_exists(dlg.u(ctx), "timer_exodii_labyrinth_cooldown") and (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_exodii_labyrinth_cooldown"), 1) < 432000))
end)

local LABYRINTH_GROUP_1 = {
    { "dlg_cond_comp_ls_passcode_door_comp_ls_passcode_door2", "LS_door_requests" },
    { "dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_6", "LS_bridge_requests" },
}
for _, entry in ipairs(LABYRINTH_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.var_num(dlg.npc(ctx), entry[2]) < 1)
    end)
end

local LABYRINTH_GROUP_2 = {
    { "dlg_cond_comp_ls_passcode_door_comp_ls_passcode_door3", 1 },
    { "dlg_cond_comp_ls_passcode_door_comp_ls_passcode_door4", 2 },
    { "dlg_cond_comp_ls_passcode_door_comp_ls_passcode_door5", 3 },
}
for _, entry in ipairs(LABYRINTH_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.var_num(dlg.npc(ctx), "LS_door_requests") == entry[2])
    end)
end

local LABYRINTH_GROUP_3 = {
    { "dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_7", "LS_Passcode_0" },
    { "dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_2", "LS_Passcode_1" },
    { "dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_5", "LS_Passcode_2" },
    { "dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control", "LS_Passcode_3" },
}
for _, entry in ipairs(LABYRINTH_GROUP_3) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.var_num(dlg.npc(ctx), "LS_bridge_requests") < 1) and (dlg.has_trait(dlg.u(ctx), entry[2]) == 1))
    end)
end

ccb.runtime.handler("dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_4", function(ctx)
    return (dlg.var_num(dlg.npc(ctx), "LS_bridge_requests") > 1)
end)

ccb.runtime.handler("dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_3", function(ctx)
    return ((dlg.char_skill(dlg.u(ctx), "computer") > 2) and (dlg.var_num(dlg.npc(ctx), "LS_bridge_requests") == 2))
end)

ccb.runtime.handler("dlg_cond_comp_labyrinthine_safehouse_missions_list_nl_boiler_placed", function(ctx)
    return (dlg.global_num("nl_boiler_placed") ~= 1)
end)

local LABYRINTH_GROUP_4 = {
    { "dlg_cond_comp_labyrinthine_safehouse_missions_list_nl_autodoc_obelisk", "nl_autodoc_obelisk_placed" },
    { "dlg_cond_comp_labyrinthine_safehouse_missions_list_nl_utility_space", "nl_utility_space_obelisk_placed" },
    { "dlg_cond_comp_labyrinthine_safehouse_missions_list_nl_water_cooler", "nl_water_cooler_placed" },
}
for _, entry in ipairs(LABYRINTH_GROUP_4) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.global_num(entry[2]) ~= 1) and (dlg.global_num("nl_boiler_placed") == 1))
    end)
end

ccb.runtime.handler("dlg_cond_comp_labyrinthine_safehouse_missions_list_nl_living_space_1", function(ctx)
    return ((dlg.global_num("nl_living_space_1_obelisk_placed") ~= 1) and (dlg.global_num("nl_boiler_placed") == 1) and (dlg.global_num("nl_water_cooler_placed") == 1))
end)

ccb.runtime.handler("dlg_cond_comp_sd_exodii_distress_beacon_string_dimension_flipped_2", function(ctx)
    return (not (dlg.global_num("string_dimension_flipped_switched") >= 1))
end)

local LABYRINTH_GROUP_5 = {
    { "dlg_cond_comp_sd_exodii_distress_beacon_string_dimension_flipped_4", 1 },
    { "dlg_cond_comp_sd_exodii_distress_beacon_string_dimension_flipped", 2 },
    { "dlg_cond_comp_sd_exodii_distress_beacon_string_dimension_flipped_3", 3 },
}
for _, entry in ipairs(LABYRINTH_GROUP_5) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.global_num("string_dimension_flipped_switched") == entry[2])
    end)
end

ccb.runtime.handler("dlg_act_comp_ls2_map_2_vitamin_blood_redcells", function(ctx)
    local _a103 = dlg.u(ctx)
    local _vg104 = dlg.safe_id("vitamin", "blood")
    if _a103 and _vg104 then services.needs.modify_vitamin(_a103, _vg104, math.floor(-(6250))) end
    local _a105 = dlg.u(ctx)
    local _vg106 = dlg.safe_id("vitamin", "redcells")
    if _a105 and _vg106 then services.needs.modify_vitamin(_a105, _vg106, math.floor(-(6250))) end
    local _pos107 = dlg.creature_pos(dlg.u(ctx))
    if _pos107 then services.overmap.reveal_native(_pos107:project_to("omt"), 30) end
    services.messages.add(ctx:expand_text(services.translate("You place your hand on the stone.  There is a pinch, then a wet, mechanical hiss, as something draws a lot of blood.  The terminal immediately displays a topological map of the surrounding labyrinthian structures.")), "neutral")
end)

local LABYRINTH_GROUP_6 = {
    { "dlg_act_comp_ls_passcode_door_comp_ls_passcode_door2", "LS_door_requests", 1 },
    { "dlg_act_comp_ls_bridge_control_deadend_1_retract_on_enter", "LS_bridge_requests", 2 },
}
for _, entry in ipairs(LABYRINTH_GROUP_6) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.npc(ctx), entry[2], entry[3])
    end)
end

ccb.runtime.handler("dlg_act_comp_ls_passcode_door_comp_ls_passcode_door3", function(ctx)
    dlg.set_var(dlg.npc(ctx), "LS_door_requests", (dlg.var_num(dlg.npc(ctx), "LS_door_requests")) + (1))
end)

ccb.runtime.handler("dlg_act_comp_ls_passcode_door4sudo_vitamin_blood_redcells", function(ctx)
    local _a108 = dlg.u(ctx)
    local _vg109 = dlg.safe_id("vitamin", "blood")
    if _a108 and _vg109 then services.needs.modify_vitamin(_a108, _vg109, math.floor(-(-12500))) end
    local _a110 = dlg.u(ctx)
    local _vg111 = dlg.safe_id("vitamin", "redcells")
    if _a110 and _vg111 then services.needs.modify_vitamin(_a110, _vg111, math.floor(-(-12500))) end
    dlg.set_var(dlg.npc(ctx), "LS_door_requests", (dlg.var_num(dlg.npc(ctx), "LS_door_requests")) + (1))
end)

local LABYRINTH_GROUP_7 = {
    { "dlg_act_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_3", "LS_Passcode_0" },
    { "dlg_act_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_2", "LS_Passcode_1" },
    { "dlg_act_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_deadend", "LS_Passcode_2" },
    { "dlg_act_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_4", "LS_Passcode_3" },
}
for _, entry in ipairs(LABYRINTH_GROUP_7) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.npc(ctx), "LS_bridge_requests", 1)
        dlg.lose_trait(dlg.u(ctx), entry[2])
    end)
end

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_computer_blood_tax_vitamin_redcells", function(ctx)
    local _a112 = dlg.u(ctx)
    local _vg113 = dlg.safe_id("vitamin", "blood")
    if _a112 and _vg113 then services.needs.modify_vitamin(_a112, _vg113, math.floor(-(500))) end
    local _a114 = dlg.u(ctx)
    local _vg115 = dlg.safe_id("vitamin", "redcells")
    if _a114 and _vg115 then services.needs.modify_vitamin(_a114, _vg115, math.floor(-(500))) end
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_computer_blood_tax_reenter_vitamin", function(ctx)
    local _a116 = dlg.u(ctx)
    local _vg117 = dlg.safe_id("vitamin", "blood")
    if _a116 and _vg117 then services.needs.modify_vitamin(_a116, _vg117, math.floor(-(250))) end
    local _a118 = dlg.u(ctx)
    local _vg119 = dlg.safe_id("vitamin", "redcells")
    if _a118 and _vg119 then services.needs.modify_vitamin(_a118, _vg119, math.floor(-(250))) end
end)

ccb.runtime.handler("dlg_act_comp_ls_sd_download_data", function(ctx)
    dlg.consume_item(dlg.u(ctx), "exodii_usb_stick", 1, 0)
    dlg.receive_item(dlg.u(ctx), "exodii_usb_stick_full", 1, nil)
end)

local LABYRINTH_GROUP_8 = {
    { "dlg_act_comp_sd_exodii_distress_beacon_string_dimension_flipped_switched", 1, "ter_local_sd_distress_beacon_1" },
    { "dlg_act_comp_sd_exodii_distress_beacon_string_dimension_flipped_2", 2, "ter_local_sd_distress_beacon_2" },
    { "dlg_act_comp_sd_exodii_distress_beacon_string_dimension_flipped_3", 3, "ter_local_sd_distress_beacon_3" },
}
for _, entry in ipairs(LABYRINTH_GROUP_8) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_global("string_dimension_flipped_switched", entry[2])
        dlg.transform_radius(dlg.u(ctx), 2, entry[3])
    end)
end

ccb.runtime.handler("dlg_act_comp_sd_exodii_distress_beacon_comp_sd_exodii_distress_beacon_4", function(ctx)
    dlg.transform_radius(dlg.u(ctx), 2, "ter_local_sd_distress_beacon_3")
end)

ccb.runtime.handler("dlg_cond_comp_labyrinthine_safehouse_portal_storm_condition_flag_2", function(ctx)
    return hooks.query("dda:portal_storm.condition_flag_dimensional_anchor", { actor = dlg.u(ctx) })
end)

ccb.runtime.handler("dlg_cond_comp_labyrinthine_safehouse_portal_storm_condition_flag", function(ctx)
    return (not (hooks.query("dda:portal_storm.condition_flag_dimensional_anchor", { actor = dlg.u(ctx) })))
end)

local function creature_npc(ctx)
    local npc = dlg.npc(ctx)
    return type(npc) == "userdata" and npc or nil
end

ccb.runtime.handler("dlg_act_comp_ls_entrance_controls2_labyrinth_access_points_ls_teleport", function(ctx)
    dlg.set_global("labyrinth_access_points", (dlg.global_num("labyrinth_access_points")) - (1))
    dlg.set_var(dlg.u(ctx), "timer_exodii_labyrinth_cooldown", services.turn())
    hooks.call("dda:portal_storm.ls_teleport_to_labyrinth", { actor = dlg.u(ctx), target = creature_npc(ctx) })
end)

local LABYRINTH_GROUP_9 = {
    { "dlg_act_comp_ls_exit_controls_ls_safehouse_exit_labyrinth", "dda:portal_storm.ls_safehouse_exit_labyrinth" },
    { "dlg_act_comp_ls_exit_controls_temp_overgrown2_safehouse_ls_safehouse", "dda:portal_storm.ls_safehouse_exit_labyrinth_temp" },
    { "dlg_act_comp_ls_passcode_door3_ls_lock", "dda:portal_storm.ls_lock" },
    { "dlg_act_comp_ls_passcode_door4blood_ls_reallyunlock", "dda:refugee_factions.ls_reallyunlock" },
    { "dlg_act_comp_ls_bridge_control_deadend_1_extend_passcode0_ls_bridge", "dda:portal_storm.ls_bridge_control_deadend_1_passcode0" },
    { "dlg_act_comp_ls_bridge_control_deadend_1_extend_passcode1_ls_bridge", "dda:portal_storm.ls_bridge_control_deadend_1_passcode1" },
    { "dlg_act_comp_ls_bridge_control_deadend_1_extend_passcode2_ls_bridge", "dda:portal_storm.ls_bridge_control_deadend_1_passcode2" },
    { "dlg_act_comp_ls_bridge_control_deadend_1_extend_passcode3_ls_bridge", "dda:portal_storm.ls_bridge_control_deadend_1_passcode3" },
    { "dlg_act_comp_ls_boiler_exit_controls2_ls_mission_boiler_teleport_to", "dda:refugee_factions.ls_mission_boiler_teleport_to_safehouse" },
    { "dlg_act_comp_ls_water_cooler_exit_controls_ls_mission_water_cooler", "dda:refugee_factions.ls_mission_water_cooler_teleport_to_safehouse" },
    { "dlg_act_comp_labyrinthine_safehouse_computer_blood_tax_yes_ls_safehouse", "dda:portal_storm.ls_safehouse_teleport_to_labyrinth" },
    { "dlg_act_comp_labyrinthine_safehouse_computer_blood_tax_reenter_yes_ls", "dda:portal_storm.ls_safehouse_teleport_to_labyrinth_reenter" },
    { "dlg_act_comp_labyrinthine_safehouse_missions_boiler_ls_mission_boiler", "dda:refugee_factions.ls_mission_boiler_teleport_to_labyrinth" },
    { "dlg_act_comp_labyrinthine_safehouse_missions_water_cooler_ls_mission", "dda:refugee_factions.ls_mission_water_coolor_teleport_to_labyrinth" },
    { "dlg_act_comp_labyrinthine_safehouse_earth_jaunt2_ls_earth_jaunt_4hours", "dda:portal_storm.ls_earth_jaunt_4hours" },
    { "dlg_act_comp_ls_sd_entrance_controls2_ls_sd_teleport_to_labyrinth", "dda:portal_storm.ls_sd_teleport_to_labyrinth" },
}
for _, entry in ipairs(LABYRINTH_GROUP_9) do
    ccb.runtime.handler(entry[1], function(ctx)
        hooks.call(entry[2], { actor = dlg.u(ctx), target = creature_npc(ctx) })
    end)
end

ccb.runtime.handler("dlg_act_comp_ls_passcode_door2_ls_unlock_ls_passcode_generator", function(ctx)
    hooks.call("dda:portal_storm.ls_unlock", { actor = dlg.u(ctx), target = creature_npc(ctx) })
    hooks.call("dda:portal_storm.ls_passcode_generator", { actor = dlg.u(ctx), target = creature_npc(ctx) })
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_missions_utility_space_ls_safehouse", function(ctx)
    hooks.call("dda:portal_storm.ls_safehouse_update_utility_space_obelisk", { actor = dlg.u(ctx), target = creature_npc(ctx) })
    ccb.presentation.notice(ctx:expand_text(services.translate("The ground shakes for a moment, then you hear a distant, mechanical grinding.")))
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_missions_autodoc_ls_safehouse", function(ctx)
    hooks.call("dda:portal_storm.ls_safehouse_update_autodoc_obelisk", { actor = dlg.u(ctx), target = creature_npc(ctx) })
    ccb.presentation.notice(ctx:expand_text(services.translate("The ground shakes for a moment, then you hear a distant, mechanical grinding.")))
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_missions_living_space_1_ls", function(ctx)
    hooks.call("dda:portal_storm.ls_safehouse_update_living_space_1_obelisk", { actor = dlg.u(ctx), target = creature_npc(ctx) })
    ccb.presentation.notice(ctx:expand_text(services.translate("The ground shakes for a moment, then you hear a distant, mechanical grinding.")))
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_earth_jaunt_vitamin", function(ctx)
    dlg.adjust_vitamin(dlg.u(ctx), "blood", 500, "-=")
    dlg.adjust_vitamin(dlg.u(ctx), "redcells", 500, "-=")
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_string_dimension_tunnel_ls_sd_enter", function(ctx)
    hooks.call("dda:portal_storm.ls_sd_enter_tunnel", { actor = dlg.u(ctx), target = creature_npc(ctx) })
    dlg.lose_trait(dlg.u(ctx), "LS_Passcode_string_dimension")
end)
