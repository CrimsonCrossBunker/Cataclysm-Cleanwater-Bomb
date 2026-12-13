--- Dialogue conditions and actions for Aftershock: Exoplanet NPCs and terminals.
local ccb = require("ccb")
local services = ccb.services
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")

local function speaker_of(ctx)
    return ctx and ctx:speaker() or nil
end

local function npc_of(ctx)
    return ctx and ctx:interlocutor() or nil
end

local function register_cond(name, fn)
    ccb.runtime.handler(name, function(ctx)
        return fn(speaker_of(ctx), npc_of(ctx)) == true
    end)
end

local function register_act(name, fn)
    ccb.runtime.handler(name, function(ctx)
        fn(speaker_of(ctx), npc_of(ctx))
    end)
end

-- NPC dialogue conditions

register_cond("dlg_cond_mercurial_doctor_bionics_char_cash", function(u, npc)
    return not H.has_effect(npc, "currently_busy") and H.char_cash(u) >= 0
end)

register_cond("dlg_cond_mercurial_doctor_aid_char_cash_2", function(u, npc)
    return not H.has_effect(npc, "currently_busy") and H.char_cash(u) >= 120000
end)

register_cond("dlg_cond_mercurial_doctor_aid_char_cash", function(u, npc)
    return not H.has_effect(npc, "currently_busy") and H.char_cash(u) >= 240000
end)

register_cond("dlg_cond_bgss_sadie_story1_joined_4", function(u, _)
    local snap = H.char_snap(u)
    return snap ~= nil and snap.environment ~= nil and snap.environment.safe_space == true
end)

local SADIE_OM_CONDS = {
    dlg_cond_bgss_sadie_story1_joined = "Lab",
    dlg_cond_bgss_sadie_story1_joined_2 = "water",
    dlg_cond_bgss_sadie_story1_joined_3 = "subterranean",
    dlg_cond_bgss_sadie_story1_joined_5 = "Mansion_Road_1",
    dlg_cond_bgss_sadie_story1_joined_6 = "field",
    dlg_cond_bgss_sadie_story1_joined_7 = "swamp",
    dlg_cond_bgss_sadie_story1_joined_8 = "forest",
}

for handler_id, om_loc in pairs(SADIE_OM_CONDS) do
    register_cond(handler_id, function(_, npc)
        return H.at_om_location(npc, om_loc)
    end)
end

register_cond("dlg_cond_augustmoon_genetech_trader", function(_, npc)
    return H.var_exists(npc, "dialogue_gave_you_the_esper_genetech_warning")
end)

register_cond("dlg_cond_augustmoon_genetech_trader_augustmoon_genetech_esper_warning", function(u, npc)
    return H.has_any_trait(u, { "ESPER_ADVANCEMENT_OKAY", "ESPER_STARTER_ADVANCEMENT_OKAY" })
        and not H.var_exists(npc, "dialogue_gave_you_the_esper_genetech_warning")
end)

register_cond("dlg_cond_salvor_ripper_trial", function(u, _)
    return H.skill_level(u, "computer") > 2
end)

register_cond("dlg_cond_augustmoon_shipping_chief_text_when_know_spaceport", function(_, _)
    return H.global_exists("know_spaceport")
end)

register_cond("dlg_cond_augustmoon_shipping_chief_know_spaceport", function(u, _)
    return not H.global_exists("know_spaceport") and not H.var_exists(u, "augustmoon_kit")
end)

register_cond("dlg_cond_computer_generic_salvage_locked_trial", function(u, _)
    return (H.rand_int(1, 10) + H.skill_level(u, "computer")) > 12
end)

register_cond("dlg_cond_computer_generic_salvage_success_condition_can_data_salvage", function(u, _)
    return hooks.query("aftershock_exoplanet:missions_encounters.can_data_salvage", { actor = u }) == true
end)

register_cond("dlg_cond_computer_generic_salvage_success_trial", function(u, _)
    return (H.rand_int(1, 10) + H.skill_level(u, "computer")) > 12
end)

register_cond("dlg_cond_computer_generic_salvage_copied_text_when_computer_salvageable", function(_, _)
    return H.global_num("computer_salvageable", 0) == 1
end)

register_cond("dlg_cond_thi_control_bay_ramp_status_line_your_ship_ramp_up", function(_, _)
    return H.global_num("your_ship_ramp_up", 0) == 1
end)

register_cond("dlg_cond_thi_control_start_your_ship_ramp_up_2", function(_, _)
    return H.global_num("your_ship_ramp_up", 0) ~= 1
end)

register_cond("dlg_cond_thi_control_start_your_ship_ramp_up", function(_, _)
    return H.global_num("your_ship_ramp_up", 0) == 1
end)

register_cond("dlg_cond_thi_control_manual_ready_ship_can_travel", function(_, _)
    return H.global_num("ship_can_travel", 0) ~= 1
end)

register_cond("dlg_cond_thi_control_manual_ready_ship_can_travel_2", function(_, _)
    return H.global_num("ship_can_travel", 0) == 1
end)

register_cond("dlg_cond_thi_control_plot_known", function(u, _)
    return not H.near_om_location(u, "high_orbit_salus_4tp", 2)
end)

register_cond("dlg_cond_thi_control_plot_known_2", function(u, _)
    return not H.near_om_location(u, "afs_shuttlepad_salvors_a2_2", 5)
end)

-- NPC & terminal dialogue actions

register_act("dlg_act_friend_afs_leadership_act_2", function(_, _)
    H.set_global("afs_leadership_act", 1)
end)

register_act("dlg_act_friend_afs_leadership_act", function(_, _)
    H.set_global("afs_leadership_act", 0)
end)

register_act("dlg_act_augustmoon_genetech_esper_warning", function(_, npc)
    H.set_var(npc, "dialogue_gave_you_the_esper_genetech_warning", 1)
end)

register_act("dlg_act_salvor_ripper_bribe_success_on_enter_skill_speech", function(u, npc)
    H.adjust_var_num(u, "cash", -400, "+=")
    local skg = H.safe_id("skill", "speech")
    if npc and skg then
        local lv = 8
        local sr = services.skills.get(npc, skg)
        local kv = (sr.ok and sr.value and sr.value.knowledge) or 0
        services.skills.set(npc, skg, { practical = lv, knowledge = math.max(kv, lv) })
    end
end)

local CASH_DELTAS = {
    dlg_act_salvor_ripper_mercurial_idents_sell_on_enter = 6000000,
    dlg_act_salvor_ripper_mercurial_idents_favour_on_enter = 2000000,
    dlg_act_mercurial_doctor_aid_mercurial_doctor_aid_done_2 = -120000,
    dlg_act_mercurial_doctor_aid_mercurial_doctor_aid_done = -240000,
    dlg_act_uica_vehicle_merchant_buy_vehicle_earth_2 = -3000000,
    dlg_act_uica_vehicle_merchant_buy_vehicle_pass_2 = -4000000,
    dlg_act_augustmoon_landing = -100000,
    dlg_act_augustmoon_kit = -366000,
    dlg_act_uica_ground_quartermaster_bribe_success = -300000,
    dlg_act_spaceport_portmaster_up = -1250000,
}

for handler_id, delta in pairs(CASH_DELTAS) do
    register_act(handler_id, function(u, _)
        if u then
            services.characters.adjust(u, { cash = delta })
        end
    end)
end

register_act("dlg_act_espod_control_ready_espod_control_continue", function(u, _)
    H.transform_radius(u, 3, "afs_unlock_metal_doors")
end)

register_act("dlg_act_computer_generic_salvage_computer_generic_salvage_fail", function(u, npc)
    hooks.call("aftershock_exoplanet:missions_encounters.computer_generic_salvage_fail", {
        actor = u,
        target = npc,
    })
end)

register_act("dlg_act_computer_generic_salvage_copied_on_enter_computer_salvageable", function(_, _)
    H.adjust_global_num("computer_salvageable", 1, "+=")
end)

register_act("dlg_act_computer_generic_salvage_copied_computer_salvageable_data", function(u, npc)
    if H.global_num("computer_salvageable", 0) == 1 then
        hooks.call("aftershock_exoplanet:missions_encounters.data_salvage", {
            actor = u,
            target = npc,
            data_type = "generic_ruin",
        })
        if u then
            services.characters.adjust(u, { moves = -math.floor(0.05 * 100) })
        end
    end
end)

local SHIP_CONTROL_HOOKS = {
    dlg_act_thi_control_start_ship_thi_manual_query = "aftershock_exoplanet:spaceship_navigation.ship_thi_manual_query",
    dlg_act_thi_control_start_ship_ramp = "aftershock_exoplanet:spaceship_navigation.ship_ramp",
    dlg_act_thi_control_manual_ready_ship_thi_manual_control = "aftershock_exoplanet:spaceship_navigation.ship_thi_manual_control",
    dlg_act_thi_control_plot_known_ship_thi_to_salus_orbit = "aftershock_exoplanet:spaceship_navigation.ship_thi_to_salus_orbit",
    dlg_act_thi_control_plot_known_ship_thi_to_spaceport = "aftershock_exoplanet:spaceship_navigation.ship_thi_to_spaceport",
}

for handler_id, hook_id in pairs(SHIP_CONTROL_HOOKS) do
    register_act(handler_id, function(u, npc)
        hooks.call(hook_id, {
            actor = u,
            target = npc,
        })
    end)
end
