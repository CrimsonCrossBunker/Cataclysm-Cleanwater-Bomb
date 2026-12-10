-- aftershock_exoplanet dialogue handlers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_mercurial_doctor_bionics_char_cash", function(ctx)
    return ((not H.creature_has_effect(H.npc(ctx), "currently_busy")) and (H.char_cash(H.u(ctx)) >= (0)))
end)

ccb.runtime.handler("dlg_cond_bgss_sadie_story1_joined_4", function(ctx)
    return (((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true)
end)

ccb.runtime.handler("dlg_cond_bgss_sadie_story1_joined_6", function(ctx)
    return H.char_at_om_location(H.npc(ctx), "field")
end)

ccb.runtime.handler("dlg_cond_bgss_sadie_story1_joined_2", function(ctx)
    return H.char_at_om_location(H.npc(ctx), "water")
end)

ccb.runtime.handler("dlg_cond_bgss_sadie_story1_joined_3", function(ctx)
    return H.char_at_om_location(H.npc(ctx), "subterranean")
end)

ccb.runtime.handler("dlg_cond_bgss_sadie_story1_joined_8", function(ctx)
    return H.char_at_om_location(H.npc(ctx), "forest")
end)

ccb.runtime.handler("dlg_cond_bgss_sadie_story1_joined_7", function(ctx)
    return H.char_at_om_location(H.npc(ctx), "swamp")
end)

ccb.runtime.handler("dlg_cond_bgss_sadie_story1_joined", function(ctx)
    return H.char_at_om_location(H.npc(ctx), "Lab")
end)

ccb.runtime.handler("dlg_cond_bgss_sadie_story1_joined_5", function(ctx)
    return H.char_at_om_location(H.npc(ctx), "Mansion_Road_1")
end)

ccb.runtime.handler("dlg_cond_augustmoon_genetech_trader", function(ctx)
    return H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "dialogue_gave_you_the_esper_genetech_warning") and 1 or 0))
end)

ccb.runtime.handler("dlg_cond_augustmoon_genetech_trader_augustmoon_genetech_esper_warning", function(ctx)
    return (H.char_has_any_trait(H.u(ctx), { "ESPER_ADVANCEMENT_OKAY", "ESPER_STARTER_ADVANCEMENT_OKAY" }) and (not (H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "dialogue_gave_you_the_esper_genetech_warning") and 1 or 0)))))
end)

ccb.runtime.handler("dlg_cond_salvor_ripper_trial", function(ctx)
    return (H.char_skill(H.u(ctx), "computer") > 2)
end)

ccb.runtime.handler("dlg_cond_augustmoon_shipping_chief_text_when_know_spaceport", function(ctx)
    return H.truthy((H.var_exists("global", nil, ctx, "know_spaceport") and 1 or 0))
end)

ccb.runtime.handler("dlg_cond_augustmoon_shipping_chief_know_spaceport", function(ctx)
    return ((not (H.truthy((H.var_exists("global", nil, ctx, "know_spaceport") and 1 or 0)))) and (not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "augustmoon_kit") and 1 or 0)))))
end)

ccb.runtime.handler("dlg_cond_computer_generic_salvage_locked_trial", function(ctx)
    return ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "computer"))) > (12))
end)

ccb.runtime.handler("dlg_cond_thi_control_bay_ramp_status_line_your_ship_ramp_up", function(ctx)
    return (H.global_var_num("your_ship_ramp_up") == 1)
end)

ccb.runtime.handler("dlg_act_friend_afs_leadership_act_2", function(ctx)
    H.set_var("global", nil, ctx, "afs_leadership_act", 1)
end)

ccb.runtime.handler("dlg_act_friend_afs_leadership_act", function(ctx)
    H.set_var("global", nil, ctx, "afs_leadership_act", 0)
end)

ccb.runtime.handler("dlg_act_augustmoon_genetech_esper_warning", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "dialogue_gave_you_the_esper_genetech_warning", 1)
end)

ccb.runtime.handler("dlg_act_salvor_ripper_bribe_success_on_enter_skill_speech", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "cash", (H.var_num(H.u(ctx), "cash")) - (400))
    local _a1 = H.npc(ctx)
    local _skg2 = H.safe_id("skill", "speech")
    if _a1 and _skg2 then
        local _lv3 = math.max(0, math.min(10, 8))
        local _sr4 = services.skills.get(_a1, _skg2)
        local _kv5 = (_sr4.ok and _sr4.value and _sr4.value.knowledge) or 0
        services.skills.set(_a1, _skg2, { practical = _lv3, knowledge = math.max(_kv5, _lv3) })
    end
end)

ccb.runtime.handler("dlg_act_salvor_ripper_mercurial_idents_sell_on_enter", function(ctx)
    local _a6 = H.u(ctx)
    if _a6 then services.characters.adjust(_a6, { cash = 6000000 }) end
end)

ccb.runtime.handler("dlg_act_salvor_ripper_mercurial_idents_favour_on_enter", function(ctx)
    local _a7 = H.u(ctx)
    if _a7 then services.characters.adjust(_a7, { cash = 2000000 }) end
end)

ccb.runtime.handler("dlg_act_espod_control_ready_espod_control_continue", function(ctx)
    H.transform_radius(H.u(ctx), 3, "afs_unlock_metal_doors")
end)

ccb.runtime.handler("dlg_cond_mercurial_doctor_aid_char_cash_2", function(ctx)
    return ((not H.creature_has_effect(H.npc(ctx), "currently_busy")) and (H.char_cash(H.u(ctx)) >= (120000)))
end)

ccb.runtime.handler("dlg_cond_mercurial_doctor_aid_char_cash", function(ctx)
    return ((not H.creature_has_effect(H.npc(ctx), "currently_busy")) and (H.char_cash(H.u(ctx)) >= (240000)))
end)

ccb.runtime.handler("dlg_cond_computer_generic_salvage_success_condition_can_data_salvage", function(ctx)
    return H.test_eoc("EOC_CONDITION_CAN_DATA_SALVAGE", ctx)
end)

ccb.runtime.handler("dlg_cond_computer_generic_salvage_success_trial", function(ctx)
    return ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "computer"))) > (12))
end)

ccb.runtime.handler("dlg_cond_computer_generic_salvage_copied_text_when_computer_salvageable", function(ctx)
    return (H.global_var_num("computer_salvageable") == 1)
end)

ccb.runtime.handler("dlg_cond_thi_control_start_your_ship_ramp_up_2", function(ctx)
    return (H.global_var_num("your_ship_ramp_up") ~= 1)
end)

ccb.runtime.handler("dlg_cond_thi_control_start_your_ship_ramp_up", function(ctx)
    return (H.global_var_num("your_ship_ramp_up") == 1)
end)

ccb.runtime.handler("dlg_cond_thi_control_manual_ready_ship_can_travel", function(ctx)
    return (H.global_var_num("ship_can_travel") ~= 1)
end)

ccb.runtime.handler("dlg_cond_thi_control_manual_ready_ship_can_travel_2", function(ctx)
    return (H.global_var_num("ship_can_travel") == 1)
end)

ccb.runtime.handler("dlg_cond_thi_control_plot_known", function(ctx)
    return (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "high_orbit_salus_4tp", 2) end)()))
end)

ccb.runtime.handler("dlg_cond_thi_control_plot_known_2", function(ctx)
    return (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "afs_shuttlepad_salvors_a2_2", 5) end)()))
end)

ccb.runtime.handler("dlg_act_mercurial_doctor_aid_mercurial_doctor_aid_done_2", function(ctx)
    if H.u(ctx) then services.characters.adjust(H.u(ctx), { cash = -120000 }) end
end)

ccb.runtime.handler("dlg_act_mercurial_doctor_aid_mercurial_doctor_aid_done", function(ctx)
    if H.u(ctx) then services.characters.adjust(H.u(ctx), { cash = -240000 }) end
end)

ccb.runtime.handler("dlg_act_uica_vehicle_merchant_buy_vehicle_earth_2", function(ctx)
    if H.u(ctx) then services.characters.adjust(H.u(ctx), { cash = -3000000 }) end
end)

ccb.runtime.handler("dlg_act_uica_vehicle_merchant_buy_vehicle_pass_2", function(ctx)
    if H.u(ctx) then services.characters.adjust(H.u(ctx), { cash = -4000000 }) end
end)

ccb.runtime.handler("dlg_act_augustmoon_landing", function(ctx)
    if H.u(ctx) then services.characters.adjust(H.u(ctx), { cash = -100000 }) end
end)

ccb.runtime.handler("dlg_act_augustmoon_kit", function(ctx)
    if H.u(ctx) then services.characters.adjust(H.u(ctx), { cash = -366000 }) end
end)

ccb.runtime.handler("dlg_act_uica_ground_quartermaster_bribe_success", function(ctx)
    if H.u(ctx) then services.characters.adjust(H.u(ctx), { cash = -300000 }) end
end)

ccb.runtime.handler("dlg_act_spaceport_portmaster_up", function(ctx)
    if H.u(ctx) then services.characters.adjust(H.u(ctx), { cash = -1250000 }) end
end)

ccb.runtime.handler("dlg_act_computer_generic_salvage_computer_generic_salvage_fail", function(ctx)
    H.run_eoc("EOC_COMPUTER_GENERIC_SALVAGE_FAIL", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_computer_generic_salvage_copied_on_enter_computer_salvageable", function(ctx)
    H.set_var("global", nil, ctx, "computer_salvageable", (H.global_var_num("computer_salvageable")) + (1))
end)

ccb.runtime.handler("dlg_act_computer_generic_salvage_copied_computer_salvageable_data", function(ctx)
    if H.global_var_num("computer_salvageable") == 1 then
        H.run_eoc("EOC_DATA_SALVAGE", ctx, { ["data_type"] = "generic_ruin" }, nil, nil)
        local _u1 = H.u(ctx)
        if _u1 then services.characters.adjust(_u1, { moves = -math.floor((0.05) * 100) }) end
    end
end)

ccb.runtime.handler("dlg_act_thi_control_start_ship_thi_manual_query", function(ctx)
    H.run_eoc("EOC_SHIP_THI_MANUAL_QUERY", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_thi_control_start_ship_ramp", function(ctx)
    H.run_eoc("EOC_SHIP_RAMP", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_thi_control_manual_ready_ship_thi_manual_control", function(ctx)
    H.run_eoc("EOC_SHIP_THI_MANUAL_CONTROL", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_thi_control_plot_known_ship_thi_to_salus_orbit", function(ctx)
    H.run_eoc("EOC_SHIP_THI_TO_SALUS_ORBIT", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_thi_control_plot_known_ship_thi_to_spaceport", function(ctx)
    H.run_eoc("EOC_SHIP_THI_TO_SPACEPORT", ctx, nil, nil, nil)
end)
