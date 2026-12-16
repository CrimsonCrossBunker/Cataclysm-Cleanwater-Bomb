local ccb = require("ccb")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local services = ccb.services

local function set_learn_cost(dctx, spell_id, difficulty, mult, include_level)
    local u = dctx:speaker()
    core.set_var(u, "chronomancer_menu_insight_cost", mult * core.spell_difficulty(u, spell_id, true))
    dctx:set("chronomancer_menu_difficulty", difficulty)
    if include_level then
        dctx:set("chronomancer_spell_level", core.spell_level(u, spell_id))
    end
end

local function set_upgrade_cost(dctx, spell_id, difficulty, mult)
    local u = dctx:speaker()
    local cost = core.spell_level(u, spell_id) * core.spell_difficulty(u, spell_id, true)
    if mult ~= nil then
        cost = cost * mult
    end
    core.set_var(u, "chronomancer_menu_insight_cost", cost)
    dctx:set("chronomancer_menu_difficulty", difficulty)
    dctx:set("chronomancer_spell_level", core.spell_level(u, spell_id))
end

local function apply_purchase(dctx, mode)
    local u = dctx:speaker()
    local learn_id = dctx:get_string("chronomancer_menu_choice_id") or ""
    core.set_var(u, "chronomancer_menu_learn_id", learn_id)
    if mode == "learn_spell" then
        local sg = learn_id ~= "" and core.safe_id("spell", learn_id) or nil
        if u and sg then
            services.spells.set_level(u, sg, 1)
        end
    elseif mode == "upgrade_spell" then
        local sg = learn_id ~= "" and core.safe_id("spell", learn_id) or nil
        if u and sg then
            services.spells.set_level(u, sg, math.floor(core.spell_level(u, learn_id) + 1))
        end
    elseif mode == "remove_trait" then
        core.lose_trait(u, learn_id)
    end
    local cost = math.floor(core.var_num(u, "chronomancer_menu_insight_cost"))
    local vg = core.safe_id("vitamin", "xedra_chronomancer_insight")
    if u and vg then
        services.needs.modify_vitamin(u, vg, -cost)
    end
    core.set_var(u, "xedra_chronomancer_insight_count", core.vitamin(u, "xedra_chronomancer_insight"))
    if mode == "upgrade_spell" then
        core.msg("You improve the spell!", "good", u)
    end
end

ccb.runtime.handler("dlg_cond_chronomancer_chronomancer_menu_spell_conditions", function(dctx)
    local u = dctx:speaker()
    return core.vitamin(u, "xedra_chronomancer_insight") >= core.var_num(u, "chronomancer_menu_insight_cost")
        and dctx:evaluate_conditional("chronomancer_menu_spell_conditions") == true
end)

ccb.runtime.handler("dlg_cond_chronomancer_menu_settings_global_xedra_chronomancy_setting_2", function()
    return core.global_num("global_xedra_chronomancy_setting_hide_insight_messages") == 0
end)

ccb.runtime.handler("dlg_cond_chronomancer_menu_settings_global_xedra_chronomancy_setting", function()
    return core.global_num("global_xedra_chronomancy_setting_hide_insight_messages") == 1
end)

local SPELL_COND_SPECS = {
    {
        spell = "xedra_chronomancer_time_bubble",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_10",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_select",
    },
    {
        spell = "xedra_chronomancer_time_freeze_target",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_15",
    },
    {
        spell = "xedra_chronomancer_normalize_time",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_17",
    },
    {
        spell = "xedra_chronomancer_entropic_burst",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_5",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_14",
    },
    {
        spell = "xedra_chronomancer_revert_wound",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_6",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_4",
    },
    {
        spell = "xedra_chronomancer_time_loop",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_8",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_5",
    },
    {
        spell = "xedra_chronomancer_time_stop",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_14",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_16",
    },
    {
        spell = "xedra_chronomancer_revert_location",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_15",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_10",
    },
    {
        spell = "xedra_chronomancer_cement_time",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_2",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_11",
    },
    {
        spell = "xedra_chronomancer_paradox",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_3",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_7",
    },
    {
        spell = "xedra_chronomancer_chronal_acceleration",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_7",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_8",
    },
    {
        spell = "xedra_chronomancer_stable_loop",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_12",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_2",
    },
    {
        spell = "xedra_chronomancer_destabilizing_strikes",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_12",
    },
    {
        spell = "xedra_chronomancer_stabilize_timeline",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_9",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_3",
    },
    {
        spell = "xedra_chronomancer_reverse_entropy",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_11",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_9",
    },
    {
        spell = "xedra_chronomancer_rewrite_wound_causality",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_4",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_13",
    },
    {
        spell = "xedra_chronomancer_rewrite_equipment_causality",
        learn_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_13",
        upgrade_cond = "dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_6",
    },
}

for _, spec in ipairs(SPELL_COND_SPECS) do
    if spec.learn_cond then
        ccb.runtime.handler(spec.learn_cond, function(dctx)
            return core.spell_level(dctx:speaker(), spec.spell) <= 0
        end)
    end
    ccb.runtime.handler(spec.upgrade_cond, function(dctx)
        local u = dctx:speaker()
        local lvl = core.spell_level(u, spec.spell)
        return lvl > 0 and lvl < formulas.xedra_chronomancer_level(u, 1)
    end)
end

local TRAIT_MENU_CONDS = {
    dlg_cond_chronomancer_insight_menu_main_chronomancer_trait_menu_select_2 = "XEDRA_CHRONOMANCER_LOOPING_WOUND",
    dlg_cond_chronomancer_insight_menu_main_chronomancer_trait_menu_select = "XEDRA_CHRONOMANCER_TIME_SLOWDOWN",
    dlg_cond_chronomancer_insight_menu_main_chronomancer_trait_menu_select_3 = "XEDRA_CHRONOMANCER_UNSTABLE_POWERS",
}

for handler_name, trait_id in pairs(TRAIT_MENU_CONDS) do
    ccb.runtime.handler(handler_name, function(dctx)
        return core.has_trait_bool(dctx:speaker(), trait_id)
    end)
end

local PURCHASE_HANDLERS = {
    dlg_act_chronomancer_spell_menu_select_chronomancer_menu_choice_id = "learn_spell",
    dlg_act_chronomancer_spell_level_select_chronomancer_menu_choice_id = "upgrade_spell",
    dlg_act_chronomancer_trait_menu_select_chronomancer_menu_choice_id = "remove_trait",
}

for handler_name, mode in pairs(PURCHASE_HANDLERS) do
    ccb.runtime.handler(handler_name, function(dctx)
        apply_purchase(dctx, mode)
    end)
end

ccb.runtime.handler("dlg_act_chronomancer_menu_settings_global_xedra_chronomancy_setting", function()
    core.set_global("global_xedra_chronomancy_setting_hide_insight_messages", 1)
end)

ccb.runtime.handler("dlg_act_chronomancer_menu_settings_global_xedra_chronomancy_setting_2", function()
    core.set_global("global_xedra_chronomancy_setting_hide_insight_messages", 0)
end)

local LEARN_COST_SPECS = {
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_9 = { "xedra_chronomancer_time_bubble", 3, 10, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_26 = { "xedra_chronomancer_entropic_burst", 8, 10, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_30 = { "xedra_chronomancer_revert_wound", 4, 10, true },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_11 = { "xedra_chronomancer_time_loop", 5, 10, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_23 = { "xedra_chronomancer_time_stop", 10, 15, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty = { "xedra_chronomancer_revert_location", 8, 10, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_22 = { "xedra_chronomancer_cement_time", 10, 15, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_16 = { "xedra_chronomancer_paradox", 10, 15, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_27 = { "xedra_chronomancer_chronal_acceleration", 8, 10, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_20 = { "xedra_chronomancer_stable_loop", 5, 10, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_28 = { "xedra_chronomancer_destabilizing_strikes", 6, 10, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_18 = { "xedra_chronomancer_stabilize_timeline", 3, 10, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_17 = { "xedra_chronomancer_reverse_entropy", 3, 10, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_14 = { "xedra_chronomancer_rewrite_wound_causality", 6, 10, false },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_12 = { "xedra_chronomancer_rewrite_equipment_causality", 6, 10, false },
}

for handler_name, spec in pairs(LEARN_COST_SPECS) do
    ccb.runtime.handler(handler_name, function(dctx)
        set_learn_cost(dctx, spec[1], spec[2], spec[3], spec[4])
    end)
end

local UPGRADE_COST_SPECS = {
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_5 = { "xedra_chronomancer_time_bubble", 3, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_24 = { "xedra_chronomancer_time_freeze_target", 3, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_19 = { "xedra_chronomancer_normalize_time", 3, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_21 = { "xedra_chronomancer_entropic_burst", 8, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_3 = { "xedra_chronomancer_revert_wound", 4, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_31 = { "xedra_chronomancer_time_loop", 5, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_4 = { "xedra_chronomancer_time_stop", 10, 1.5 },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_29 = { "xedra_chronomancer_revert_location", 8, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_8 = { "xedra_chronomancer_cement_time", 10, 1.5 },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_7 = { "xedra_chronomancer_paradox", 10, 1.5 },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_25 = { "xedra_chronomancer_chronal_acceleration", 8, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_10 = { "xedra_chronomancer_stable_loop", 5, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_13 = { "xedra_chronomancer_destabilizing_strikes", 6, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_2 = { "xedra_chronomancer_stabilize_timeline", 3, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_15 = { "xedra_chronomancer_reverse_entropy", 3, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_6 = { "xedra_chronomancer_rewrite_wound_causality", 6, nil },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_32 = { "xedra_chronomancer_rewrite_equipment_causality", 6, nil },
}

for handler_name, spec in pairs(UPGRADE_COST_SPECS) do
    ccb.runtime.handler(handler_name, function(dctx)
        set_upgrade_cost(dctx, spec[1], spec[2], spec[3])
    end)
end

local MENU_SPELL_REQ_SPECS = {
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5 = {},
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell = { { "xedra_chronomancer_time_bubble", 16 } },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_2 = { { "xedra_chronomancer_time_freeze_target", 20 } },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_4 = {
        { "xedra_chronomancer_stable_loop", 16 },
        { "xedra_chronomancer_revert_wound", 16 },
    },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_3 = {
        { "xedra_chronomancer_time_freeze_target", 16 },
        { "xedra_chronomancer_time_bubble", 16 },
    },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_8 = {
        { "xedra_chronomancer_cement_time", 15 },
        { "xedra_chronomancer_entropic_burst", 15 },
        { "xedra_chronomancer_stable_loop", 15 },
    },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_7 = { { "xedra_chronomancer_time_loop", 16 } },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_6 = { { "xedra_chronomancer_revert_wound", 10 } },
    dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_9 = { { "xedra_chronomancer_reverse_entropy", 10 } },
}

for handler_name, reqs in pairs(MENU_SPELL_REQ_SPECS) do
    ccb.runtime.handler(handler_name, function(dctx)
        local u = dctx:speaker()
        local met = true
        for _, req in ipairs(reqs) do
            if core.spell_level(u, req[1]) < req[2] then
                met = false
                break
            end
        end
        dctx:set_conditional("chronomancer_menu_spell_conditions", met)
    end)
end

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_trait_menu_select", function(dctx)
    core.set_var(dctx:speaker(), "chronomancer_menu_insight_cost", 50)
end)
