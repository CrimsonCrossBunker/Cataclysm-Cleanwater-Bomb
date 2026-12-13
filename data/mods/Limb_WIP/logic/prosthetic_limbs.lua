local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")

local services = ccb.services

local function avatar_or_nil()
    if services.characters and services.characters.avatar then
        local ok, av = pcall(services.characters.avatar)
        if ok then
            return av
        end
    end
    return nil
end

local function resolve_actor(p)
    return (p and p.actor) or avatar_or_nil()
end

local function valid_id(kind, name)
    local ok, gid = pcall(services.types.id, kind, name)
    if not ok or not gid or not gid:is_valid() then
        return nil
    end
    return gid
end

local function has_trait(actor, trait_name)
    if not actor then
        return false
    end
    local r = services.mutations.has_id_text(actor, trait_name)
    return r.ok and r.value == true
end

local function assign_timed_activity(actor, act_name, turns)
    if not actor then
        return
    end
    local gid = valid_id("activity", act_name)
    if not gid then
        return
    end
    services.activities.assign_timed(actor, gid, services.time.duration_from_turns(math.floor(turns)))
end

local PROSTHETIC_TRAITS = {
    "LEFT_PROSTHETIC_LEG",
    "LEFT_PEG_LEG",
    "RIGHT_PROSTHETIC_LEG",
    "RIGHT_PEG_LEG",
    "RIGHT_PROSTHETIC_ARM",
    "LEFT_PROSTHETIC_ARM",
    "RIGHT_NEUROPROSTHETIC_ARM",
    "LEFT_NEUROPROSTHETIC_ARM",
    "RIGHT_COSMETIC_PROSTHETIC_ARM",
    "LEFT_COSMETIC_PROSTHETIC_ARM",
}

local function has_any_prosthetic_trait(actor)
    for i = 1, #PROSTHETIC_TRAITS do
        if has_trait(actor, PROSTHETIC_TRAITS[i]) then
            return true
        end
    end
    return false
end

local PROSTHETIC_HP_SPECS = {
    {
        id = "limb_wip:prosthetic_limbs.left_arm_hp_set",
        bodypart = "arm_prosthetic_l",
    },
    {
        id = "limb_wip:prosthetic_limbs.left_cosmetic_arm_hp_set",
        bodypart = "arm_prosthetic_cosmetic_l",
    },
    {
        id = "limb_wip:prosthetic_limbs.left_leg_hp_set",
        bodypart = "leg_prosthetic_l",
    },
    {
        id = "limb_wip:prosthetic_limbs.left_neuroarm_hp_set",
        bodypart = "arm_neuroprosthetic_l",
    },
    {
        id = "limb_wip:prosthetic_limbs.left_peg_leg_old_hp_set",
        bodypart = "leg_peg_l",
    },
    {
        id = "limb_wip:prosthetic_limbs.right_arm_hp_set",
        bodypart = "arm_prosthetic_r",
    },
    {
        id = "limb_wip:prosthetic_limbs.right_cosmetic_arm_hp_set",
        bodypart = "arm_prosthetic_cosmetic_r",
    },
    {
        id = "limb_wip:prosthetic_limbs.right_leg_hp_set",
        bodypart = "leg_prosthetic_r",
    },
    {
        id = "limb_wip:prosthetic_limbs.right_neuroarm_hp_set",
        bodypart = "arm_neuroprosthetic_r",
    },
    {
        id = "limb_wip:prosthetic_limbs.right_peg_leg_old_hp_set",
        bodypart = "leg_peg_r",
    },
}

local function sync_prosthetic_item_hp(actor, item_handle, bp_name)
    if not actor or not item_handle then
        return false
    end
    local bp_id = valid_id("body_part", bp_name)
    if not bp_id then
        return false
    end
    local cur_r = services.characters.hp(actor, bp_id)
    local max_r = services.characters.hp_max(actor, bp_id)
    if not (cur_r.ok and max_r.ok) or not max_r.value or max_r.value <= 0 then
        return false
    end
    local item_r = services.items.snapshot(item_handle)
    if not item_r.ok or not item_r.value then
        return false
    end
    local condition = item_r.value.condition
    local max_damage = (condition and condition.max_damage) or 0
    if max_damage <= 0 then
        return false
    end
    local scaled_hp = math.floor((cur_r.value or 0) * max_damage / max_r.value)
    local clamped_hp = math.max(0, math.min(max_damage, scaled_hp))
    local upd = services.items.update(item_handle, { damage = max_damage - clamped_hp })
    return upd.ok == true
end

for _, spec in ipairs(PROSTHETIC_HP_SPECS) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature", target_item = "item?", item = "item?" },
        run = function(p)
            return sync_prosthetic_item_hp(p.actor, p.target_item or p.item, spec.bodypart)
        end,
    }
end

local PROSTHETIC_HIT_TARGETS = {
    { item = "left_leg_prosthetic", hook = "limb_wip:prosthetic_limbs.left_leg_hp_set" },
    { item = "right_leg_prosthetic", hook = "limb_wip:prosthetic_limbs.right_leg_hp_set" },
    { item = "left_peg_leg_old", hook = "limb_wip:prosthetic_limbs.left_peg_leg_old_hp_set" },
    { item = "right_peg_leg_old", hook = "limb_wip:prosthetic_limbs.right_peg_leg_old_hp_set" },
    { item = "left_arm_prosthetic", hook = "limb_wip:prosthetic_limbs.left_arm_hp_set" },
    { item = "right_arm_prosthetic", hook = "limb_wip:prosthetic_limbs.right_arm_hp_set" },
    { item = "left_arm_prosthetic_steel_old", hook = "limb_wip:prosthetic_limbs.left_arm_hp_set" },
    { item = "right_arm_prosthetic_steel_old", hook = "limb_wip:prosthetic_limbs.right_arm_hp_set" },
    { item = "left_arm_neuroprosthetic", hook = "limb_wip:prosthetic_limbs.left_neuroarm_hp_set" },
    { item = "right_arm_neuroprosthetic", hook = "limb_wip:prosthetic_limbs.right_neuroarm_hp_set" },
    { item = "left_arm_prosthetic_wood_old", hook = "limb_wip:prosthetic_limbs.left_cosmetic_arm_hp_set" },
    { item = "right_arm_prosthetic_wood_old", hook = "limb_wip:prosthetic_limbs.right_cosmetic_arm_hp_set" },
}

local PROSTHETIC_TARGET_SET = {}
for _, target in ipairs(PROSTHETIC_HIT_TARGETS) do
    PROSTHETIC_TARGET_SET[target.item] = true
end

hooks.define {
    id = "limb_wip:prosthetic_limbs.prosthetic_hit",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return has_any_prosthetic_trait(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not has_any_prosthetic_trait(actor) then
            return false
        end
        local worn = services.inventory.worn_items(actor)
        if not (worn.ok and worn.value) then
            return true
        end
        local worn_by_id = {}
        for _, item in ipairs(worn.value) do
            local sr = services.items.snapshot(item)
            local snap = sr.ok and sr.value or nil
            local item_id = snap and snap.id and snap.id.value or nil
            if item_id and PROSTHETIC_TARGET_SET[item_id] then
                local list = worn_by_id[item_id]
                if not list then
                    list = {}
                    worn_by_id[item_id] = list
                end
                list[#list + 1] = item
            end
        end
        for _, target in ipairs(PROSTHETIC_HIT_TARGETS) do
            local list = worn_by_id[target.item]
            if list and #list > 0 then
                local picked = (#list == 1) and list[1] or list[services.random.native_int(1, #list)]
                hooks.call(target.hook, { actor = actor, target_item = picked })
            end
        end
        return true
    end,
}

local RESTORE_LIMB_SPECS = {
    {
        id = "limb_wip:prosthetic_limbs.vitakin_restore_limb_right_leg",
        can_id = "limb_wip:prosthetic_limbs.vitakin_restore_limb_right_leg.can",
        trait = "NO_RIGHT_LEG",
        activity = "ACT_VITAKIN_RESTORE_LIMB_RIGHT_LEG",
        label = "Restore Right Leg",
        description = "Attempt to restore your right leg.",
        hotkey = "1",
        fail_msg = "You have a right leg or equivalent thereof.  If it's a prosthetic, please take it off before restoring your leg.",
    },
    {
        id = "limb_wip:prosthetic_limbs.vitakin_restore_limb_left_leg",
        can_id = "limb_wip:prosthetic_limbs.vitakin_restore_limb_left_leg.can",
        trait = "NO_LEFT_LEG",
        activity = "ACT_VITAKIN_RESTORE_LIMB_LEFT_LEG",
        label = "Restore Left Leg",
        description = "Attempt to restore your left leg.",
        hotkey = "2",
        fail_msg = "You have a left leg or equivalent thereof.  If it's a prosthetic, please take it off before restoring your leg.",
    },
    {
        id = "limb_wip:prosthetic_limbs.vitakin_restore_limb_right_arm",
        can_id = "limb_wip:prosthetic_limbs.vitakin_restore_limb_right_arm.can",
        trait = "NO_RIGHT_ARM",
        activity = "ACT_VITAKIN_RESTORE_LIMB_RIGHT_ARM",
        label = "Restore Right Arm",
        description = "Attempt to restore your right arm.",
        hotkey = "3",
        fail_msg = "You have a right arm or equivalent thereof.  If it's a prosthetic, please take it off before restoring your arm.",
    },
    {
        id = "limb_wip:prosthetic_limbs.vitakin_restore_limb_left_arm",
        can_id = "limb_wip:prosthetic_limbs.vitakin_restore_limb_left_arm.can",
        trait = "NO_LEFT_ARM",
        activity = "ACT_VITAKIN_RESTORE_LIMB_LEFT_ARM",
        label = "Restore Left Arm",
        description = "Attempt to restore your left arm.",
        hotkey = "4",
        fail_msg = "You have a left arm or equivalent thereof.  If it's a prosthetic, please take it off before restoring your arm.",
    },
}

for _, spec in ipairs(RESTORE_LIMB_SPECS) do
    hooks.define {
        id = spec.can_id,
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return has_trait(resolve_actor(p), spec.trait)
        end,
    }
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = function(p)
            return has_trait(resolve_actor(p), spec.trait)
        end,
        run = function(p)
            local actor = resolve_actor(p)
            if has_trait(actor, spec.trait) then
                assign_timed_activity(actor, spec.activity, 32400)
                return true
            end
            services.messages.add(services.translate(spec.fail_msg), "mixed")
            return false
        end,
    }
end

hooks.define {
    id = "limb_wip:prosthetic_limbs.vitakin_restore_limb_selector",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local actor = resolve_actor(p)
        local choices = {}
        local action_by_id = {}
        for idx, spec in ipairs(RESTORE_LIMB_SPECS) do
            local key = tostring(idx)
            choices[#choices + 1] = {
                id = key,
                label = services.translate(spec.label),
                description = services.translate(spec.description),
                enabled = hooks.query(spec.can_id, { actor = actor }) == true,
                hotkey = spec.hotkey,
            }
            action_by_id[key] = spec.id
        end
        choices[#choices + 1] = {
            id = "5",
            label = services.translate("Nevermind"),
            description = services.translate("Do nothing for now."),
            -- MindOverMatter's EOC_MOM_NO_EFFECT defines no COND (always enabled no-op).
            enabled = true,
            hotkey = "5",
        }
        local res = services.interaction.choose(choices, {
            title = services.translate("Select an option"),
            allow_cancel = false,
        })
        if res and res.accepted and res.id then
            local target_hook = action_by_id[res.id]
            if target_hook then
                hooks.call(target_hook, { actor = actor })
            elseif res.id == "5" and ccb.content.is_mod_active("mindovermatter") then
                transition.call_eoc("EOC_MOM_NO_EFFECT", { actor = actor }, { optional = true })
            end
        end
        return true
    end,
}

ccb.runtime.handler("limb_wip_character_takes_damage", function(payload)
    local actors = (payload and payload.actors) or {}
    local actor = actors.speaker or actors.avatar_id or actors.character or avatar_or_nil()
    hooks.call("limb_wip:prosthetic_limbs.prosthetic_hit", { actor = actor })
end)
ccb.runtime.on("game:character_takes_damage", "limb_wip_character_takes_damage")
