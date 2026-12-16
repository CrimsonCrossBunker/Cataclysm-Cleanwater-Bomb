local ccb = require("ccb")
local core = require("logic.shared.core")
local services = ccb.services

local M = {}

local CHAR_VAL_FIELDS = {
    "thirst",
    "rad",
    "sleepiness",
    "sleep_deprivation",
    "stamina",
}

local VITAMIN_FIELDS = {
    "blood",
    "redcells",
    "calcium",
    "iron",
    "vitC",
}

local HP_PARTS = {
    { key = "all", bp = "ALL" },
    { key = "torso", bp = "torso" },
    { key = "head", bp = "head" },
    { key = "eyes", bp = "eyes" },
    { key = "mouth", bp = "mouth" },
    { key = "arm_l", bp = "arm_l" },
    { key = "hand_l", bp = "hand_l" },
    { key = "arm_r", bp = "arm_r" },
    { key = "hand_r", bp = "hand_r" },
    { key = "leg_r", bp = "leg_r" },
    { key = "foot_r", bp = "foot_r" },
    { key = "leg_l", bp = "leg_l" },
    { key = "foot_l", bp = "foot_l" },
}

local function key_for(field, prefix)
    return "xedra_" .. field .. "_before_" .. prefix
end

function M.save_state(actor, prefix)
    if not (actor and type(prefix) == "string" and prefix ~= "") then
        return false
    end
    local pos = core.creature_pos(actor)
    if pos then
        core.set_var(actor, key_for("location", prefix), pos)
    end
    local snap = core.char_snap(actor) or {}
    local needs = snap.needs or {}
    core.set_var(actor, key_for("pain", prefix), core.char_base_pain(actor))
    core.set_var(actor, key_for("kcal", prefix), needs.stored_kcal or 0)
    core.set_var(actor, key_for("thirst", prefix), needs.thirst or 0)
    core.set_var(actor, key_for("sleepiness", prefix), needs.sleepiness or 0)
    core.set_var(actor, key_for("sleep_deprivation", prefix), core.char_val_extra(actor, "sleep_deprivation"))
    core.set_var(actor, key_for("stamina", prefix), needs.stamina or 0)
    core.set_var(actor, key_for("rad", prefix), (((services.needs.get(actor) or {}).value or {}).radiation or 0))
    for _, vit in ipairs(VITAMIN_FIELDS) do
        core.set_var(actor, key_for(vit, prefix), core.vitamin(actor, vit))
    end
    for _, entry in ipairs(HP_PARTS) do
        core.set_var(actor, "xedra_hp_" .. entry.key .. "_before_" .. prefix, core.char_hp(actor, entry.bp, false))
    end
    core.set_var(actor, key_for("bleed", prefix), core.has_effect(actor, "bleed") and 1 or 0)
    return true
end

function M.load_state(actor, prefix, avatar_death, target_pos)
    if not (actor and type(prefix) == "string" and prefix ~= "") then
        return false
    end
    local saved_pos = target_pos or core.var_tripoint(actor, key_for("location", prefix))
    if saved_pos then
        core.teleport_actor(actor, saved_pos, nil, avatar_death == true)
    end
    core.set_base_pain(actor, core.var_num(actor, key_for("pain", prefix)))
    core.adjust_calories(actor, core.var_num(actor, key_for("kcal", prefix)), "=", false)
    for _, field in ipairs(CHAR_VAL_FIELDS) do
        core.set_char_val_extra(actor, field, core.var_num(actor, key_for(field, prefix)), "=")
    end
    for _, vit in ipairs(VITAMIN_FIELDS) do
        core.adjust_vitamin(actor, vit, core.var_num(actor, key_for(vit, prefix)), "=")
    end
    for _, entry in ipairs(HP_PARTS) do
        core.set_char_hp(actor, entry.bp, core.var_num(actor, "xedra_hp_" .. entry.key .. "_before_" .. prefix), "=")
    end
    if core.var_num(actor, key_for("bleed", prefix)) == 0 then
        core.remove_effect(actor, "bleed")
    end
    return true
end

-- Helper exposed for legacy unit lookups when testing
function M.location_key(prefix)
    return key_for("location", prefix)
end

function M.clear_legacy_last_damage(actor)
    if not actor then
        return
    end
    services.variables.remove(actor, "xedra_last_damage_taken")
    services.variables.remove(actor, "xedra_last_pain_taken")
    services.variables.remove(actor, "xedra_last_damage_taken_bodypart")
end

function M.snapshot_legacy_last_damage(actor, prefix, mode)
    if not (actor and type(prefix) == "string" and prefix ~= "") then
        return
    end
    local damage_slot = "xedra_last_damage_before_" .. prefix
    local pain_slot = "xedra_last_pain_before_" .. prefix
    local part_slot = "xedra_last_damage_part_before_" .. prefix
    if mode == "save" then
        core.set_var(actor, damage_slot, core.var_num(actor, "xedra_last_damage_taken"))
        if core.var_exists(actor, "xedra_last_pain_taken") then
            services.variables.copy(actor, "xedra_last_pain_taken", actor, pain_slot)
        else
            services.variables.remove(actor, pain_slot)
        end
        if core.var_exists(actor, "xedra_last_damage_taken_bodypart") then
            services.variables.copy(actor, "xedra_last_damage_taken_bodypart", actor, part_slot)
        else
            services.variables.remove(actor, part_slot)
        end
    else
        M.clear_legacy_last_damage(actor)
        if core.var_num(actor, damage_slot) > 0 and core.var_str(actor, part_slot, "") == "bp_null" then
            core.set_var(actor, "xedra_last_damage_taken", core.var_num(actor, damage_slot))
            if core.var_exists(actor, pain_slot) then
                services.variables.copy(actor, pain_slot, actor, "xedra_last_pain_taken")
            end
            services.variables.copy(actor, part_slot, actor, "xedra_last_damage_taken_bodypart")
        end
    end
end

return M
