local ccb = require("ccb")
local hooks = require("ccb_hooks")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

local LUMBERMILL_ITEMS = {
    "2x4", "plank_short", "plank_long", "wooden_post",
    "wooden_post_short", "wooden_post_long", "wood_panel",
    "wood_sheet", "wood_beam", "log",
}

ccb.runtime.handler("dlg_cond_blacksmith_fabricate_measurements_line", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_wait") == 3)
end)

ccb.runtime.handler("dlg_cond_blacksmith_fabricate_measurements_no", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_wait") == 4)
end)

ccb.runtime.handler("dlg_cond_blacksmith_fabricate_measurements", function(ctx)
    return dlg.has_items(dlg.u(ctx), "FMCNote", math.floor(dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_armor_cost")), 0)
end)

ccb.runtime.handler("dlg_cond_blacksmith_armor_ready_line_blacksmith_services", function(ctx)
    return (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_artisans_u_waiting_on_armor"), 86400) >= (dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_wait") * 7))
end)

local TRADER_GROUP_1 = {
    { "dlg_cond_blacksmith_prototype_blacksmith_prototype_ongoing_4", 604800, "obrez" },
    { "dlg_cond_blacksmith_prototype_blacksmith_prototype_ongoing", 604800, "pressin" },
    { "dlg_cond_blacksmith_prototype_blacksmith_prototype_ongoing_2", 1209600, "LOUVERTURE" },
    { "dlg_cond_blacksmith_prototype_blacksmith_prototype_ongoing_3", 1209600, "DISORDER" },
}
for _, entry in ipairs(TRADER_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_artisans_u_waiting_on_prototype"), 1) < entry[2]) and (entry[3] == (dlg.var_str(dlg.u(ctx), "dialogue_artisans_u_current_project", ""))))
    end)
end

local TRADER_GROUP_2 = {
    { "dlg_cond_blacksmith_prototype_blacksmith_obrez_complete", 604800, "obrez" },
    { "dlg_cond_blacksmith_prototype_blacksmith_pressin_complete", 604800, "pressin" },
    { "dlg_cond_blacksmith_prototype_blacksmith_louverture_complete", 1209600, "LOUVERTURE" },
    { "dlg_cond_blacksmith_prototype_blacksmith_disorder_complete", 1209600, "DISORDER" },
}
for _, entry in ipairs(TRADER_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_artisans_u_waiting_on_prototype"), 1) > entry[2]) and (entry[3] == (dlg.var_str(dlg.u(ctx), "dialogue_artisans_u_current_project", ""))))
    end)
end

ccb.runtime.handler("dlg_cond_blacksmith_weaponsmith_payment", function(ctx)
    return dlg.has_items(dlg.u(ctx), "FMCNote", math.floor(dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_weapon_cost")), 0)
end)

local TRADER_GROUP_3 = {
    { "dlg_cond_gunsmith_convert_confirm", "number_artisans_gunsmith_sum0" },
    { "dlg_cond_gunsmith_convert_confirm_3", "number_artisans_gunsmith_sum1" },
    { "dlg_cond_gunsmith_convert_confirm_2", "number_artisans_gunsmith_sum3" },
    { "dlg_cond_gunsmith_convert_confirm_4", "number_artisans_gunsmith_sum5" },
}
for _, entry in ipairs(TRADER_GROUP_3) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_credit") >= dlg.var_num(dlg.u(ctx), entry[2]))
    end)
end

ccb.runtime.handler("dlg_cond_gunsmith_services_gunsmith_bullet_pickup", function(ctx)
    return dlg.var_exists(dlg.u(ctx), "timer_artisans_u_waiting_on_rounds")
end)

ccb.runtime.handler("dlg_cond_gunsmith_services_gunsmith_convert_to_type", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_artisans_gunsmith_knows_about_conversion", ""))) and (not dlg.var_exists(dlg.u(ctx), "timer_artisans_u_waiting_on_rounds")))
end)

ccb.runtime.handler("dlg_cond_npc_lumbermill_merchant_line_npc_lumbermill_merchant_intro", function(ctx)
    return dlg.var_exists(dlg.npc(ctx), "dialogue_first_meeting_talked_to_merchant")
end)

ccb.runtime.handler("dlg_cond_npc_lumbermill_merchant_npc_lumbermill_merchant_intro", function(ctx)
    return (not dlg.var_exists(dlg.npc(ctx), "dialogue_first_meeting_talked_to_merchant"))
end)

ccb.runtime.handler("dlg_cond_npc_lumbermill_merchant_intro_lumbermill_fabricate", function(ctx)
    return (not dlg.var_exists(dlg.npc(ctx), "timer_fabricate_waiting"))
end)

ccb.runtime.handler("dlg_cond_npc_lumbermill_merchant_intro_lumbermill_fabricate_finished", function(ctx)
    return dlg.var_exists(dlg.npc(ctx), "timer_fabricate_waiting")
end)

ccb.runtime.handler("dlg_cond_ranch_doctor_bionics_line_ranch_doctor_bionics_dunno", function(ctx)
    return dlg.char_has_bionic(dlg.u(ctx), "ANY")
end)

ccb.runtime.handler("dlg_cond_ranch_doctor_bionics_ranch_doctor_bionics_dunno", function(ctx)
    return (not (dlg.char_has_bionic(dlg.u(ctx), "ANY")))
end)

ccb.runtime.handler("dlg_act_blacksmith_coop_about_blacksmith_bought_coop", function(ctx)
    dlg.receive_item(dlg.u(ctx), "id_artisan_member", 1, nil)
    local _u126, _n127 = dlg.u(ctx), dlg.npc(ctx)
    if _u126 and _n127 then services.characters.set_faction_relationship(_u126, _n127, "share public goods", true) end
end)

ccb.runtime.handler("dlg_act_blacksmith_services_blacksmith_bought_coop", function(ctx)
    dlg.receive_item(dlg.u(ctx), "id_artisan_member", 1, nil)
    local _u128, _n129 = dlg.u(ctx), dlg.npc(ctx)
    if _u128 and _n129 then services.characters.set_faction_relationship(_u128, _n129, "share public goods", true) end
end)

local TRADER_GROUP_4 = {
    { "dlg_act_blacksmith_fabricate_blacksmith_fabricate_type_4", 1.2, 350 },
    { "dlg_act_blacksmith_fabricate_blacksmith_fabricate_type_3", 2, 400 },
    { "dlg_act_blacksmith_fabricate_blacksmith_fabricate_type_2", 4, 500 },
    { "dlg_act_blacksmith_fabricate_blacksmith_fabricate_type", 6, 600 },
}
for _, entry in ipairs(TRADER_GROUP_4) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.u(ctx), "number_artisans_blacksmith_thickness", entry[2])
        dlg.set_var(dlg.u(ctx), "number_artisans_blacksmith_armor_cost", entry[3])
    end)
end

ccb.runtime.handler("dlg_act_blacksmith_fabricate_type_blacksmith_fabricate_measurements_2", function(ctx)
    dlg.set_var(dlg.u(ctx), "number_artisans_blacksmith_wait", 3)
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_type_blacksmith_fabricate_measurements_3", function(ctx)
    dlg.set_var(dlg.u(ctx), "number_artisans_blacksmith_wait", 4)
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_type_blacksmith_fabricate_measurements", function(ctx)
    dlg.set_var(dlg.u(ctx), "number_artisans_blacksmith_wait", 5)
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_measurements_2", function(ctx)
    dlg.transfer_item(dlg.u(ctx), dlg.npc(ctx), "FMCNote", dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_armor_cost"))
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_measurements", function(ctx)
    dlg.set_var(dlg.u(ctx), "timer_artisans_u_waiting_on_armor", services.turn())
    dlg.assign_activity(dlg.u(ctx), "ACT_MEASURE", 600)
end)

ccb.runtime.handler("dlg_act_blacksmith_armor_ready_blacksmith_services", function(ctx)
    local switch_val = dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_wait")
    if switch_val == 3 then
        local switch_val_2 = dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_thickness")
        if switch_val_2 == 1.2 then
            dlg.receive_item(dlg.u(ctx), "hc_chainmail_suit", 1, nil)
        elseif switch_val_2 == 2 then
            dlg.receive_item(dlg.u(ctx), "armor_hc_lightplate", 1, nil)
        elseif switch_val_2 == 4 then
            dlg.receive_item(dlg.u(ctx), "armor_hc_plate", 1, nil)
        elseif switch_val_2 == 6 then
            dlg.receive_item(dlg.u(ctx), "armor_hc_heavyplate", 1, nil)
        end
    elseif switch_val == 4 then
        local switch_val_2 = dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_thickness")
        if switch_val_2 == 1.2 then
            dlg.receive_item(dlg.u(ctx), "qt_chainmail_suit", 1, nil)
        elseif switch_val_2 == 2 then
            dlg.receive_item(dlg.u(ctx), "armor_qt_lightplate", 1, nil)
        elseif switch_val_2 == 4 then
            dlg.receive_item(dlg.u(ctx), "armor_qt_plate", 1, nil)
        elseif switch_val_2 == 6 then
            dlg.receive_item(dlg.u(ctx), "armor_qt_heavyplate", 1, nil)
        end
    elseif switch_val == 5 then
        local switch_val_2 = dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_thickness")
        if switch_val_2 == 1.2 then
            dlg.receive_item(dlg.u(ctx), "armor_nomad_chainmail", 1, nil)
        elseif switch_val_2 == 2 then
            dlg.receive_item(dlg.u(ctx), "armor_nomad_lightplate", 1, nil)
        elseif switch_val_2 == 4 then
            dlg.receive_item(dlg.u(ctx), "armor_nomad_plate", 1, nil)
        elseif switch_val_2 == 6 then
            dlg.receive_item(dlg.u(ctx), "armor_nomad_heavyplate", 1, nil)
        end
    end
end)

local TRADER_GROUP_5 = {
    { "dlg_act_blacksmith_prototype_exodii_blacksmith_prototype_exodii_items", "exodii_ac_kit", "exodii_wire_kit", 1 },
    { "dlg_act_blacksmith_obrez_blacksmith_services", "mosin44", "FMCNote", 50 },
    { "dlg_act_blacksmith_obrez_blacksmith_services_2", "mosin91_30", "FMCNote", 50 },
    { "dlg_act_blacksmith_louverture_blacksmith_services", "flamethrower", "mace", 1 },
}
for _, entry in ipairs(TRADER_GROUP_5) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.consume_item(dlg.u(ctx), entry[2], 1, 0)
        dlg.consume_item(dlg.u(ctx), entry[3], entry[4], 0)
    end)
end

ccb.runtime.handler("dlg_act_blacksmith_blacksmith_services", function(ctx)
    dlg.set_var(dlg.u(ctx), "timer_artisans_u_waiting_on_prototype", services.turn())
end)

local TRADER_GROUP_6 = {
    { "dlg_act_blacksmith_obrez_complete_blacksmith_services", "obrez", 1 },
    { "dlg_act_blacksmith_pressin_complete_blacksmith_services", "pressin", 1 },
    { "dlg_act_blacksmith_louverture_complete_blacksmith_services", "louverture", 1 },
    { "dlg_act_blacksmith_disorder_complete_blacksmith_services", "pulverizer", 1 },
    { "dlg_act_ranch_foreman_prospectus", "commune_prospectus", 1 },
    { "dlg_act_ranch_foreman_bartender_done_on_enter", "FMCNote", 75 },
    { "dlg_act_ranch_foreman_doctor_done_on_enter", "FMCNote", 25 },
}
for _, entry in ipairs(TRADER_GROUP_6) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.receive_item(dlg.u(ctx), entry[2], entry[3], nil)
    end)
end

ccb.runtime.handler("dlg_act_blacksmith_pressin_blacksmith_services_2", function(ctx)
    dlg.consume_item(dlg.u(ctx), "walther_ppk", 1, 0)
    dlg.consume_item(dlg.u(ctx), "switchblade", 1, 0)
    dlg.consume_item(dlg.u(ctx), "FMCNote", 20, 0)
end)

ccb.runtime.handler("dlg_act_blacksmith_pressin_blacksmith_services", function(ctx)
    dlg.consume_item(dlg.u(ctx), "lws32", 1, 0)
    dlg.consume_item(dlg.u(ctx), "switchblade", 1, 0)
    dlg.consume_item(dlg.u(ctx), "FMCNote", 20, 0)
end)

ccb.runtime.handler("dlg_act_blacksmith_disorder_blacksmith_services", function(ctx)
    dlg.consume_item(dlg.u(ctx), "hammer_sledge", 1, 0)
    dlg.consume_item(dlg.u(ctx), "FMCNote", 80, 0)
    dlg.consume_item(dlg.u(ctx), "22_lr", 20, 0)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_steel_blacksmith_weaponsmith_payment", function(ctx)
    dlg.set_var(dlg.u(ctx), "number_artisans_blacksmith_weapon_cost", (dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_weapon_cost")) + (50))
    dlg.set_var(dlg.u(ctx), "number_artisans_blacksmith_weapon_wait", (dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_weapon_wait")) + (2))
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_payment", function(ctx)
    dlg.transfer_item(dlg.u(ctx), dlg.npc(ctx), "FMCNote", dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_weapon_cost"))
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_payment_2", function(ctx)
    dlg.set_var(dlg.u(ctx), "timer_artisans_u_waiting_on_weapon", services.turn())
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_confirm_4", function(ctx)
    dlg.set_var(dlg.u(ctx), "number_artisans_gunsmith_credit", (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_credit")) - (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_sum0")))
    dlg.set_var(dlg.u(ctx), "number_artisans_gunsmith_wait", 6)
    dlg.set_var(dlg.u(ctx), "timer_artisans_u_waiting_on_rounds", services.turn())
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_confirm_2", function(ctx)
    dlg.set_var(dlg.u(ctx), "number_artisans_gunsmith_credit", (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_credit")) - (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_sum1")))
    dlg.set_var(dlg.u(ctx), "number_artisans_gunsmith_wait", 24)
    dlg.set_var(dlg.u(ctx), "timer_artisans_u_waiting_on_rounds", services.turn())
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_confirm", function(ctx)
    dlg.set_var(dlg.u(ctx), "number_artisans_gunsmith_credit", (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_credit")) - (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_sum3")))
    dlg.set_var(dlg.u(ctx), "number_artisans_gunsmith_wait", (3 * 24))
    dlg.set_var(dlg.u(ctx), "timer_artisans_u_waiting_on_rounds", services.turn())
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_confirm_3", function(ctx)
    dlg.set_var(dlg.u(ctx), "number_artisans_gunsmith_credit", (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_credit")) - (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_sum5")))
    dlg.set_var(dlg.u(ctx), "number_artisans_gunsmith_wait", (5 * 24))
    dlg.set_var(dlg.u(ctx), "timer_artisans_u_waiting_on_rounds", services.turn())
end)

ccb.runtime.handler("dlg_act_npc_lumbermill_merchant_npc_lumbermill_merchant_intro", function(ctx)
    dlg.set_var(dlg.npc(ctx), "dialogue_first_meeting_talked_to_merchant", dlg.global_num("yes"))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none_2", function(ctx)
    dlg.receive_item(dlg.u(ctx), "FMCNote", 10, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glasses back.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none", function(ctx)
    dlg.receive_item(dlg.u(ctx), "FMCNote", 5, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glasses back.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none_3", function(ctx)
    dlg.receive_item(dlg.u(ctx), "FMCNote", 4, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glasses back.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none_4", function(ctx)
    dlg.receive_item(dlg.u(ctx), "FMCNote", 3, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glasses back.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none_6", function(ctx)
    dlg.receive_item(dlg.u(ctx), "FMCNote", 2, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glasses back.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none_5", function(ctx)
    dlg.receive_item(dlg.u(ctx), "FMCNote", 1, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glass back.")))
end)

local TRADER_GROUP_7 = {
    { "dlg_act_ranch_barkeep_tap_5", function() return services.translate("<npc_name> sets a glass of water on the counter.") end },
    { "dlg_act_ranch_barkeep_tap_3", function() return services.translate("<npc_name> sets a shot and a token on the counter…") end },
    { "dlg_act_ranch_crop_overseer_purchase_field", function() return services.translate("<npc_name> jots your name down on a ledger and yells out to nearby laborers to begin plowing your new field.") end },
    { "dlg_act_ranch_crop_overseer_upgrade_fence", function() return services.translate("After counting your money, <npc_name> directs a nearby laborer to begin constructing a fence around your plot…") end },
    { "dlg_act_ranch_woodcutter_hire", function() return services.translate("<npc_name> drops the logs off in the garage…") end },
}
for _, entry in ipairs(TRADER_GROUP_7) do
    ccb.runtime.handler(entry[1], function(ctx)
        ccb.presentation.notice(ctx:expand_text(entry[2]()))
    end)
end

ccb.runtime.handler("dlg_act_ranch_barkeep_tap_beer_bottle_glass", function(ctx)
    local _n183, _u184 = dlg.npc(ctx), dlg.u(ctx)
    if _n183 and _u184 then
        local _pay185 = services.trade.pay(_n183, _u184, 800)
        if _pay185.ok and _pay185.value == true then
            dlg.receive_item(_u184, "beer", 2, "bottle_glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_tap", function(ctx)
    local _n186, _u187 = dlg.npc(ctx), dlg.u(ctx)
    if _n186 and _u187 then services.trade.pay(_n186, _u187, 1200) end
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_tap_2", function(ctx)
    local _n188, _u189 = dlg.npc(ctx), dlg.u(ctx)
    if _n188 and _u189 then services.trade.pay(_n188, _u189, 1200) end
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_tap_4", function(ctx)
    local _n190, _u191 = dlg.npc(ctx), dlg.u(ctx)
    if _n190 and _u191 then services.trade.pay(_n190, _u191, 1500) end
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer", function(ctx)
    local _n192 = dlg.npc(ctx)
    if _n192 then services.npcs.open_companion_missions(_n192, "COMMUNE CROPS") end
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer_field_ask_convert_field_none", function(ctx)
    dlg.lose_trait(dlg.npc(ctx), "NPC_CONSTRUCTION_LEV_1")
    dlg.lose_trait(dlg.npc(ctx), "NPC_CONSTRUCTION_LEV_2")
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer_field_ask_convert_field_none_2", function(ctx)
    dlg.lose_trait(dlg.npc(ctx), "NPC_CONSTRUCTION_LEV_1")
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer_field_plant_seeds", function(ctx)
    local _n193 = dlg.npc(ctx)
    if _n193 then services.npcs.open_companion_missions(_n193, "PLANT FIELD") end
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer_field_harvest_plants", function(ctx)
    local _n194 = dlg.npc(ctx)
    if _n194 then services.npcs.open_companion_missions(_n194, "HARVEST FIELD") end
end)

ccb.runtime.handler("dlg_act_ranch_doctor", function(ctx)
    dlg.consume_item(dlg.u(ctx), "makeshift_crutches", 1, 0)
    ccb.presentation.notice(ctx:expand_text(services.translate("These will have to do…")))
end)

local TRADER_GROUP_8 = {
    { "dlg_act_ranch_doctor_aid_ranch_doctor_aid_done_2", 80 },
    { "dlg_act_ranch_doctor_aid_ranch_doctor_aid_done", 200 },
    { "dlg_act_ranch_nurse_aid_ranch_nurse_aid_done_2", 40 },
    { "dlg_act_ranch_nurse_aid_ranch_nurse_aid_done", 100 },
    { "dlg_act_ranch_woodcutter_hire_3", 800 },
    { "dlg_act_ranch_woodcutter_hire_2", 4800 },
}
for _, entry in ipairs(TRADER_GROUP_8) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.consume_item(dlg.u(ctx), "FMCNote", entry[2], 0)
    end)
end

ccb.runtime.handler("dlg_act_ranch_foreman", function(ctx)
    local _n195 = dlg.npc(ctx)
    if _n195 then services.npcs.open_companion_missions(_n195, "FOREMAN") end
end)

ccb.runtime.handler("dlg_act_ranch_foreman_ranch_foreman_nunez", function(ctx)
    dlg.set_var(dlg.u(ctx), "tacoma_nunez_trailer_arrive", dlg.find_location(dlg.u(ctx), nil, nil, nil, nil))
end)

ccb.runtime.handler("dlg_act_ranch_scavenger_1_hire", function(ctx)
    local _n196 = dlg.npc(ctx)
    if _n196 then services.npcs.open_companion_missions(_n196, "SCAVENGER") end
end)

ccb.runtime.handler("dlg_act_ranch_scavenger_anesthetic_for_doctor_ranch_scavenger_1", function(ctx)
    local _n197 = dlg.npc(ctx)
    if _n197 then services.npcs.open_companion_missions(_n197, "SCAVENGER") end
end)

ccb.runtime.handler("dlg_cond_blacksmith_weapon_ready_line_blacksmith_services", function(ctx)
    return (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_artisans_u_waiting_on_weapon"), 86400) >= dlg.var_num(dlg.u(ctx), "number_artisans_blacksmith_weapon_wait"))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_from_type_joined", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_credit") ~= 0)
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_from_type_gunsmith_convert_to_type", function(ctx)
    return ((dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_credit") > 0) and (not dlg.var_exists(dlg.u(ctx), "timer_artisans_u_waiting_on_rounds")))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_line", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_credit") == 0)
end)

local TRADER_GROUP_9 = {
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_11", 55 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_9", 77 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_2", 33 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_10", 22 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm", 25 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_13", 28 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_5", 12 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_16", 38 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_12", 30 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_17", 14 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_3", 16 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_14", 27 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_4", 24 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_6", 26 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_7", 52 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_8", 58 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_15", 154 },
    { "dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_18", 231 },
}
for _, entry in ipairs(TRADER_GROUP_9) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_credit") >= (entry[2] / 2))
    end)
end

ccb.runtime.handler("dlg_cond_gunsmith_bullet_pickup_line", function(ctx)
    return (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_artisans_u_waiting_on_rounds"), 3600) >= dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_wait"))
end)

local TRADER_GROUP_10 = {
    { "dlg_cond_lumbermill_fabricate_joined_8", "number_fabricate_price" },
    { "dlg_cond_lumbermill_fabricate_joined_6", "number_fabricate_2x4" },
    { "dlg_cond_lumbermill_fabricate_joined", "number_fabricate_plank_short" },
    { "dlg_cond_lumbermill_fabricate_joined_4", "number_fabricate_plank_long" },
    { "dlg_cond_lumbermill_fabricate_joined_5", "number_fabricate_wooden_post" },
    { "dlg_cond_lumbermill_fabricate_joined_9", "number_fabricate_wooden_post_short" },
    { "dlg_cond_lumbermill_fabricate_joined_10", "number_fabricate_wooden_post_long" },
    { "dlg_cond_lumbermill_fabricate_joined_7", "number_fabricate_wood_panel" },
    { "dlg_cond_lumbermill_fabricate_joined_2", "number_fabricate_wood_sheet" },
    { "dlg_cond_lumbermill_fabricate_joined_11", "number_fabricate_wood_beam" },
    { "dlg_cond_lumbermill_fabricate_joined_3", "number_fabricate_log" },
}
for _, entry in ipairs(TRADER_GROUP_10) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.var_num(dlg.npc(ctx), entry[2]) ~= 0)
    end)
end

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_finished_line", function(ctx)
    return (dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "timer_fabricate_waiting"), 86400) >= dlg.var_num(dlg.npc(ctx), "number_fabricate_wait"))
end)

ccb.runtime.handler("dlg_cond_npc_lumbermill_logger_intro_friend_conversation", function(ctx)
    return ((dlg.npc_mood_read(dlg.u(ctx), "trust") >= 2) and ("yes" == (dlg.var_str(dlg.npc(ctx), "dialogue_first_meeting_talked_to_logger", ""))))
end)

local TRADER_GROUP_11 = {
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_9", "mace", 200, 3 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_8", "warhammer", 250, 4 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_5", "steel_staff", 200, 3 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_2", "battleaxe", 250, 4 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_15", "longsword", 250, 4 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_10", "nodachi", 250, 4 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_7", "zweihander", 250, 4 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_14", "arming_sword", 200, 3 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_13", "broadsword", 200, 3 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_11", "cavalry_sabre", 200, 3 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_3", "cutlass", 200, 3 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_16", "katana", 200, 3 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_4", "wakizashi", 170, 3 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_17", "kukri", 150, 2 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_12", "estoc", 250, 4 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name", "rapier", 200, 3 },
    { "dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_6", "knife_trench", 70, 2 },
}
for _, entry in ipairs(TRADER_GROUP_11) do
    ccb.runtime.handler(entry[1], function(ctx)
        hooks.call("dda:items_vehicles.blacksmith_weapon_choose_type", { actor = dlg.u(ctx), target = dlg.npc(ctx), name = entry[2], cost = entry[3], wait = entry[4] })
    end)
end

ccb.runtime.handler("dlg_act_blacksmith_weapon_ready_blacksmith_weapon_cleanup", function(ctx)
    dlg.spawn_item(dlg.u(ctx), dlg.var_str(dlg.u(ctx), "general_artisans_blacksmith_weapon", ""), 1, false, false, nil)
    hooks.call("dda:items_vehicles.blacksmith_weapon_cleanup", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
end)

local TRADER_GROUP_12 = {
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_65", "dda:items_vehicles.gunsmith_source", "223", 48 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_32", "dda:items_vehicles.gunsmith_source", "556", 50 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_28", "dda:items_vehicles.gunsmith_source", "556_incendiary", 50 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_22", "dda:items_vehicles.gunsmith_source", "556_mk262", 52 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_5", "dda:items_vehicles.gunsmith_source", "556_mk318", 52 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_13", "dda:items_vehicles.gunsmith_source", "556_m855a1", 56 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_50", "dda:items_vehicles.gunsmith_source", "556_m995", 70 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_23", "dda:items_vehicles.gunsmith_source", "308", 65 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_36", "dda:items_vehicles.gunsmith_source", "762_51", 70 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_62", "dda:items_vehicles.gunsmith_source", "762_51_incendiary", 70 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_14", "dda:items_vehicles.gunsmith_source", "762_51_m993", 90 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_60", "dda:items_vehicles.gunsmith_source", "300blk_ss", 30 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item", "dda:items_vehicles.gunsmith_source", "300blk", 50 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_49", "dda:items_vehicles.gunsmith_source", "9mm", 20 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_26", "dda:items_vehicles.gunsmith_source", "9mmfmj", 23 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_52", "dda:items_vehicles.gunsmith_source", "9mmP", 23 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_31", "dda:items_vehicles.gunsmith_source", "9mmP2", 26 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_43", "dda:items_vehicles.gunsmith_source", "22_lr", 10 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_29", "dda:items_vehicles.gunsmith_source", "22_fmj", 11 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_59", "dda:items_vehicles.gunsmith_source", "545", 50 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_30", "dda:items_vehicles.gunsmith_source", "545_ap", 70 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_20", "dda:items_vehicles.gunsmith_source", "762_jhp", 80 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_54", "dda:items_vehicles.gunsmith_source", "762_m87", 100 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_48", "dda:items_vehicles.gunsmith_source", "shot_bird", 20 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_42", "dda:items_vehicles.gunsmith_source", "shot_00", 35 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_53", "dda:items_vehicles.gunsmith_source", "shot_slug", 50 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_33", "dda:items_vehicles.gunsmith_source", "40sw", 23 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_61", "dda:items_vehicles.gunsmith_source", "40fmj", 26 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_47", "dda:items_vehicles.gunsmith_source", "44magnum", 30 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_57", "dda:items_vehicles.gunsmith_source", "44fmj", 35 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_6", "dda:items_vehicles.gunsmith_source", "45_jhp", 20 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_35", "dda:items_vehicles.gunsmith_source", "45_acp", 23 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_12", "dda:items_vehicles.gunsmith_source", "45_super", 23 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_11", "dda:items_vehicles.gunsmith_source", "380_JHP", 13 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_58", "dda:items_vehicles.gunsmith_source", "380_FMJ", 13 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_55", "dda:items_vehicles.gunsmith_source", "380_p", 15 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_15", "dda:items_vehicles.gunsmith_source", "57mm_ss", 15 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_56", "dda:items_vehicles.gunsmith_source", "57mm_lf", 25 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_24", "dda:items_vehicles.gunsmith_source", "57mm", 30 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_66", "dda:items_vehicles.gunsmith_source", "10mm_jhp", 20 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_19", "dda:items_vehicles.gunsmith_source", "10mm_fmj", 23 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_63", "dda:items_vehicles.gunsmith_source", "10mmP", 25 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_10", "dda:items_vehicles.gunsmith_source", "38_special", 20 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_4", "dda:items_vehicles.gunsmith_source", "38_fmj", 22 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_67", "dda:items_vehicles.gunsmith_source", "38_special_p", 24 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_7", "dda:items_vehicles.gunsmith_source", "357sig_jhp", 23 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_64", "dda:items_vehicles.gunsmith_source", "357sig_fmj", 25 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_40", "dda:items_vehicles.gunsmith_source", "357mag_jhp", 23 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_18", "dda:items_vehicles.gunsmith_source", "357mag_fmj", 25 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_51", "dda:items_vehicles.gunsmith_source", "460sw", 50 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_17", "dda:items_vehicles.gunsmith_source", "500_Magnum", 50 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_34", "dda:items_vehicles.gunsmith_source", "270win_jsp", 48 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_25", "dda:items_vehicles.gunsmith_source", "300_winmag", 50 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_45", "dda:items_vehicles.gunsmith_source", "458wm", 80 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_8", "dda:items_vehicles.gunsmith_source", "454_Casull", 48 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_9", "dda:items_vehicles.gunsmith_source", "3006_jsp", 48 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_3", "dda:items_vehicles.gunsmith_source", "3006", 50 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_44", "dda:items_vehicles.gunsmith_source", "3006_incendiary", 50 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_46", "dda:items_vehicles.gunsmith_source", "3006fmj", 53 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_27", "dda:items_vehicles.gunsmith_source", "410shot_bird", 15 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_21", "dda:items_vehicles.gunsmith_source", "410shot_000", 20 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_39", "dda:items_vehicles.gunsmith_source", "410shot_slug", 30 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_38", "dda:items_vehicles.gunsmith_source", "50bmg", 140 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_41", "dda:items_vehicles.gunsmith_source", "50_incendiary", 140 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_16", "dda:items_vehicles.gunsmith_source", "50match", 140 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_2", "dda:items_vehicles.gunsmith_source", "50ss", 210 },
    { "dlg_act_gunsmith_convert_from_type_gunsmith_source_item_37", "dda:items_vehicles.gunsmith_source", "50_mk211", 210 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_21", "dda:items_vehicles.gunsmith_target", "reloaded_556", 55 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_20", "dda:items_vehicles.gunsmith_target", "reloaded_762_51", 77 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_8", "dda:items_vehicles.gunsmith_target", "reloaded_300blk", 55 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_26", "dda:items_vehicles.gunsmith_target", "reloaded_300blk_ss", 33 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_16", "dda:items_vehicles.gunsmith_target", "reloaded_9mm", 22 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_25", "dda:items_vehicles.gunsmith_target", "reloaded_9mmfmj", 25 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_17", "dda:items_vehicles.gunsmith_target", "reloaded_9mmP2", 28 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item", "dda:items_vehicles.gunsmith_target", "22_fmj", 12 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_3", "dda:items_vehicles.gunsmith_target", "reloaded_545", 55 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_10", "dda:items_vehicles.gunsmith_target", "reloaded_545_ap", 77 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_28", "dda:items_vehicles.gunsmith_target", "reloaded_shot_bird", 22 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_34", "dda:items_vehicles.gunsmith_target", "reloaded_shot_00", 38 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_6", "dda:items_vehicles.gunsmith_target", "reloaded_shot_slug", 55 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_36", "dda:items_vehicles.gunsmith_target", "reloaded_shot_dragon", 30 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_18", "dda:items_vehicles.gunsmith_target", "reloaded_40sw", 25 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_7", "dda:items_vehicles.gunsmith_target", "reloaded_40fmj", 28 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_29", "dda:items_vehicles.gunsmith_target", "reloaded_44magnum", 33 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_5", "dda:items_vehicles.gunsmith_target", "reloaded_44fmj", 38 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_35", "dda:items_vehicles.gunsmith_target", "reloaded_45_jhp", 22 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_14", "dda:items_vehicles.gunsmith_target", "reloaded_45_acp", 25 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_38", "dda:items_vehicles.gunsmith_target", "reloaded_45_super", 25 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_4", "dda:items_vehicles.gunsmith_target", "reloaded_380_JHP", 14 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_12", "dda:items_vehicles.gunsmith_target", "reloaded_380_FMJ", 14 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_37", "dda:items_vehicles.gunsmith_target", "reloaded_380_p", 16 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_22", "dda:items_vehicles.gunsmith_target", "reloaded_57mm", 33 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_30", "dda:items_vehicles.gunsmith_target", "reloaded_10mm_jhp", 22 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_15", "dda:items_vehicles.gunsmith_target", "reloaded_10mm_fmj", 25 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_27", "dda:items_vehicles.gunsmith_target", "reloaded_10mmP", 27 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_11", "dda:items_vehicles.gunsmith_target", "reloaded_38_special", 22 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_19", "dda:items_vehicles.gunsmith_target", "reloaded_38_fmj", 24 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_32", "dda:items_vehicles.gunsmith_target", "reloaded_38_special_p", 26 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_33", "dda:items_vehicles.gunsmith_target", "reloaded_270win_jsp", 52 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_13", "dda:items_vehicles.gunsmith_target", "reloaded_270win_fmj", 55 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_24", "dda:items_vehicles.gunsmith_target", "reloaded_300_winmag", 55 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_31", "dda:items_vehicles.gunsmith_target", "reloaded_3006_jsp", 52 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_2", "dda:items_vehicles.gunsmith_target", "reloaded_3006fmj", 58 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_23", "dda:items_vehicles.gunsmith_target", "reloaded_50bmg", 154 },
    { "dlg_act_gunsmith_convert_to_type_gunsmith_target_item_9", "dda:items_vehicles.gunsmith_target", "reloaded_50ss", 231 },
}
for _, entry in ipairs(TRADER_GROUP_12) do
    ccb.runtime.handler(entry[1], function(ctx)
        hooks.call(entry[2], { actor = dlg.u(ctx), target = dlg.npc(ctx), item = entry[3], coeff = entry[4] })
    end)
end

ccb.runtime.handler("dlg_act_gunsmith_bullet_pickup_gunsmith_cleanup", function(ctx)
    dlg.spawn_item(dlg.u(ctx), dlg.var_str(dlg.u(ctx), "general_artisans_gunsmith_ammo", ""), math.ceil((dlg.var_num(dlg.u(ctx), "number_artisans_gunsmith_wait") * 8.333)), false, false, nil)
    hooks.call("dda:items_vehicles.gunsmith_cleanup", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
end)

local TRADER_GROUP_13 = {
    { "dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_6", "2x4", 200 },
    { "dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_4", "plank_short", 200 },
    { "dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_3", "plank_long", 200 },
    { "dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_10", "wooden_post", 100 },
    { "dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name", "wooden_post_short", 100 },
    { "dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_9", "wooden_post_long", 100 },
    { "dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_2", "wood_panel", 100 },
    { "dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_8", "wood_sheet", 100 },
    { "dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_5", "wood_beam", 50 },
    { "dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_7", "log", 100 },
}
for _, entry in ipairs(TRADER_GROUP_13) do
    ccb.runtime.handler(entry[1], function(ctx)
        hooks.call("dda:items_vehicles.lumbermill_fabricate_order", { actor = dlg.u(ctx), target = dlg.npc(ctx), name = entry[2], max = entry[3] })
    end)
end

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_cleanup", function(ctx)
    hooks.call("dda:items_vehicles.lumbermill_fabricate_cleanup", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_file", function(ctx)
    local _n93, _u94 = dlg.npc(ctx), dlg.u(ctx)
    if _n93 and _u94 then
        local _pay95 = services.trade.pay(_n93, _u94, math.floor((dlg.var_num(dlg.npc(ctx), "number_fabricate_price") * 100)))
        if _pay95.ok and _pay95.value == true then
            dlg.receive_item(_u94, "file", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_finished_name_item_v_item", function(ctx)
    local u, npc = dlg.u(ctx), dlg.npc(ctx)
    for _, item_id in ipairs(LUMBERMILL_ITEMS) do
        local qty = dlg.var_num(npc, "number_fabricate_" .. item_id)
        if qty > 0 then
            dlg.spawn_item(u, item_id, qty, false, false, nil)
        end
    end
    hooks.call("dda:items_vehicles.lumbermill_fabricate_cleanup", { actor = u, target = npc })
end)

ccb.runtime.handler("dlg_act_ranch_barber_ranch_barber_cut", function(ctx)
    dlg.transfer_item(dlg.u(ctx), dlg.npc(ctx), "FMCNote", 3)
end)

ccb.runtime.handler("dlg_act_ranch_barber_ranch_barber_cut_2", function(ctx)
    dlg.transfer_item(dlg.u(ctx), dlg.npc(ctx), "FMCNote", 6)
end)
