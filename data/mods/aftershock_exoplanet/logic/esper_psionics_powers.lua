--- Esper active powers, telekinetic movement, battery scanner, and practice focus hooks.
local ccb = require("ccb")
local services = ccb.services
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")
local M = require("logic.shared.esper_maintenance")

-- Electrokin hacking interface and personal battery scanner

local ELECTROHACK_LEVELS = {
    [0] = "electrokinetic_electrohack_1",
    [5] = "electrokinetic_electrohack_2",
    [10] = "electrokinetic_electrohack_3",
    [15] = "electrokinetic_electrohack_4",
    [20] = "electrokinetic_electrohack_5",
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_electrokin_hacking_interface_switcher",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local item_id = ELECTROHACK_LEVELS[H.spell_level(p.actor, "afs_electrokinetic_hacking_interface")]
        if item_id then
            H.spawn_item(p.actor, item_id, 1, false, true, nil)
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner_counter",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.adjust_var_num(p.actor, "afs_electrokin_personal_battery_count", 1, "+=")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner_value_added",
    kind = "action",
    params = { actor = "creature", target_item = "item?" },
    run = function(p)
        local count = H.var_num(p.actor, "afs_electrokin_personal_battery_count", 0)
        if count > 0 and p.target_item then
            local lv = H.spell_level(p.actor, "afs_electrokinetic_personal_battery")
            local sf = M.scaling_factor(H.char_stat(p.actor, "intelligence"))
            local delta = (((lv / 5) + 1) * sf) / count
            H.adjust_var_num(p.target_item, "afs_electrokin_charging_value_counter", delta, "+=")
        end
        return true
    end,
}

local function has_battery_charge_counter(p)
    return H.var_num(p.target_item, "afs_electrokin_charging_value_counter", 0) >= 1
end

local function has_personal_battery_effect(p)
    return H.has_effect(p.actor, "effect_afs_electrokin_personal_battery")
end

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_lectrokin_personal_battery_inv_scanner_charger",
    kind = "action",
    params = { actor = "creature", target_item = "item?" },
    when = has_battery_charge_counter,
    run = function(p)
        if not has_battery_charge_counter(p) then
            return false
        end
        local cur = H.var_num(p.target_item, "afs_electrokin_charging_value_counter", 0)
        for _, step in ipairs({ 5, 4, 3, 2, 1 }) do
            if cur >= step then
                H.set_bionic_power(p.target_item, step, "+=")
                H.adjust_var_num(p.target_item, "afs_electrokin_charging_value_counter", -step, "+=")
                break
            end
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner_finalization",
    kind = "action",
    params = { actor = "creature?" },
    when = has_personal_battery_effect,
    run = function(p)
        if not has_personal_battery_effect(p) then
            return false
        end
        local cr = p.actor and services.inventory.carried_items(p.actor)
        for _, item in ipairs((cr and cr.ok and cr.value) or {}) do
            local args = { actor = p.actor, target_item = item }
            hooks.call("aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner_value_added", args)
            hooks.call("aftershock_exoplanet:esper_psionics.afs_lectrokin_personal_battery_inv_scanner_charger", args)
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner",
    kind = "action",
    params = { actor = "creature?" },
    when = has_personal_battery_effect,
    run = function(p)
        if not has_personal_battery_effect(p) then
            return false
        end
        hooks.schedule(
            M.personal_battery_scanner_delay(p.actor),
            "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner",
            {},
            { scope = "character", actor = p.actor }
        )
        H.set_var(p.actor, "afs_electrokin_personal_battery_count", 0)
        local cr = p.actor and services.inventory.carried_items(p.actor)
        for _, _ in ipairs((cr and cr.ok and cr.value) or {}) do
            hooks.call("aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner_counter", {
                actor = p.actor,
            })
        end
        hooks.schedule(
            1,
            "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner_finalization",
            {},
            { scope = "character", actor = p.actor }
        )
        return true
    end,
}

-- Precog craft bonus switcher, blindness, and forewarning

local CRAFT_BONUS_BY_LEVEL = {
    [0] = "AFS_PRECOG_CRAFT_BONUS_01",
    [4] = "AFS_PRECOG_CRAFT_BONUS_02",
    [8] = "AFS_PRECOG_CRAFT_BONUS_03",
    [12] = "AFS_PRECOG_CRAFT_BONUS_04",
    [16] = "AFS_PRECOG_CRAFT_BONUS_05",
    [20] = "AFS_PRECOG_CRAFT_BONUS_06",
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_precog_craft_bonus_switcher",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local trait_id = CRAFT_BONUS_BY_LEVEL[H.spell_level(p.actor, "afs_precog_craft_bonus")]
        if trait_id then
            H.grant_mutation(p.actor, trait_id)
        end
        return true
    end,
}

local function should_add_precog_craft_blindness(p)
    return H.has_effect(p.actor, "effect_afs_precog_craft_bonus")
        and (p.activity == "ACT_MULTIPLE_CRAFT" or p.activity == "ACT_CRAFT")
end

local function should_remove_precog_craft_blindness(p)
    return H.has_effect(p.actor, "effect_afs_precog_craft_bonus")
        and H.has_effect(p.actor, "effect_afs_precog_craft_bonus_blindness")
        and (p.activity == "ACT_MULTIPLE_CRAFT" or p.activity == "ACT_CRAFT")
end

local function has_precog_forewarning(p)
    return H.has_effect(p.actor, "effect_afs_precog_damage_foresee")
end

local function has_focus_30(p)
    return H.char_val_extra(p.actor, "focus") >= 30
end

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_precog_crafting_add_blindness_when_crafting",
    kind = "action",
    params = { activity = "any?", actor = "creature?" },
    when = should_add_precog_craft_blindness,
    run = function(p)
        if not should_add_precog_craft_blindness(p) then
            return false
        end
        H.add_effect(p.actor, "effect_afs_precog_craft_bonus_blindness", 43200)
        H.msg(H.tr("You close your eyes as the visions overtake you."), "mixed")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_precog_crafting_remove_blindness_when_done_crafting",
    kind = "action",
    params = { activity = "any?", actor = "creature?" },
    when = should_remove_precog_craft_blindness,
    run = function(p)
        if not should_remove_precog_craft_blindness(p) then
            return false
        end
        H.remove_effect(p.actor, "effect_afs_precog_craft_bonus_blindness")
        H.msg(H.tr("You open your eyes as the visions fade."), "neutral")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_precog_forewarning_remove",
    kind = "action",
    params = { actor = "creature?" },
    when = has_precog_forewarning,
    run = function(p)
        if not has_precog_forewarning(p) then
            return false
        end
        H.remove_effect(p.actor, "effect_afs_precog_damage_foresee")
        return true
    end,
}

-- Practice focus cascade and metaphysics skill XP

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_psi_practice_focus_mod_4",
    kind = "action",
    params = { actor = "creature?" },
    when = has_focus_30,
    run = function(p)
        if not has_focus_30(p) then
            return false
        end
        H.set_char_val_extra(p.actor, "focus", 5, "-=")
        return true
    end,
}

local FOCUS_CASCADE = {
    {
        id = "aftershock_exoplanet:esper_psionics.afs_psi_practice_focus_mod_3",
        threshold = 34, cost = 10,
        fallback = "aftershock_exoplanet:esper_psionics.afs_psi_practice_focus_mod_4",
    },
    {
        id = "aftershock_exoplanet:esper_psionics.afs_psi_practice_focus_mod_2",
        threshold = 50, cost = 25,
        fallback = "aftershock_exoplanet:esper_psionics.afs_psi_practice_focus_mod_3",
    },
    {
        id = "aftershock_exoplanet:esper_psionics.afs_psi_practice_focus_mod",
        threshold = 75, cost = 50,
        fallback = "aftershock_exoplanet:esper_psionics.afs_psi_practice_focus_mod_2",
    },
}

for _, tier in ipairs(FOCUS_CASCADE) do
    hooks.define {
        id = tier.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            if H.char_val_extra(p.actor, "focus") >= tier.threshold then
                H.set_char_val_extra(p.actor, "focus", tier.cost, "-=")
                return true
            else
                hooks.call(tier.fallback, { actor = p.actor })
                return false
            end
        end,
    }
end

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_psi_skill_increase_on_use_finalize",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local sg = H.safe_id("skill", "metaphysics")
        if p.actor and sg then
            local sr = services.skills.get(p.actor, sg)
            local cur_raw = (sr.ok and sr.value and sr.value.practical_exercise_raw) or 0
            local add_raw = (150 * H.var_num(p.actor, "latest_channeled_power_difficulty", 0))
                * (services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0)
            services.skills.set(p.actor, sg, { exercise_raw = math.floor(cur_raw + add_raw) })
        end
        return true
    end,
}

local function can_init_psi_skill_increase(p)
    return H.has_trait(p.actor, "ESPER") and M.ESPER_SCHOOLS[p.school] == true
end

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_psi_skill_increase_on_use_initialize",
    kind = "action",
    params = { actor = "creature?", difficulty = "number?", school = "any?" },
    when = can_init_psi_skill_increase,
    run = function(p)
        if not can_init_psi_skill_increase(p) then
            return false
        end
        H.set_var(p.actor, "latest_channeled_power_difficulty", p.difficulty or 0)
        return hooks.call("aftershock_exoplanet:esper_psionics.afs_psi_skill_increase_on_use_finalize", { actor = p.actor })
    end,
}

-- Telekinetic powers, dual-use menu choices, and shove/wave physics

local TELEKINETIC_OPTIONS = {
    {
        can_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_pull.can",
        act_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_pull",
        spell = "afs_telekinetic_item_pull_real",
    },
    {
        can_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_push.can",
        act_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_push",
        spell = "afs_telekinetic_item_push_real",
    },
    {
        can_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_pull.can",
        act_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_pull",
        spell = "afs_telekinetic_force_shove_toward_target",
    },
    {
        can_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_push.can",
        act_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_push",
        spell = "afs_telekinetic_force_shove_away_target",
    },
}

for _, spec in ipairs(TELEKINETIC_OPTIONS) do
    hooks.define {
        id = spec.can_id,
        kind = "query",
        params = { actor = "creature?" },
        run = function(_)
            return true
        end,
    }
    hooks.define {
        id = spec.act_id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            H.cast_spell(p.actor, spec.spell, { targeted = true })
            return true
        end,
    }
end

local function run_telekinetic_menu(actor, entries)
    local choices = {}
    local targets = {}
    for _, item in ipairs(entries) do
        local enabled = hooks.query(item.can_id, { actor = actor }) == true
        local key = tostring(item.index)
        choices[#choices + 1] = {
            id = key,
            label = H.tr(item.label),
            description = H.tr(item.description),
            enabled = enabled,
            hotkey = item.hotkey,
        }
        targets[key] = item.act_id
    end
    if #choices > 0 then
        local res = services.interaction.choose(choices, { title = H.tr("Select an option"), allow_cancel = false })
        if res and res.accepted and res.id and targets[res.id] then
            hooks.call(targets[res.id], { actor = actor })
        end
    end
end

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    run = function(p)
        run_telekinetic_menu(p.actor, {
            {
                index = 1, hotkey = "1",
                label = "Pull", description = "Pull a set of items to you.",
                can_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_pull.can",
                act_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_pull",
            },
            {
                index = 2, hotkey = "2",
                label = "Push", description = "Push a set of items away from you.",
                can_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_push.can",
                act_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_push",
            },
        })
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    run = function(p)
        run_telekinetic_menu(p.actor, {
            {
                index = 1, hotkey = "1",
                label = "Push", description = "Shove a target away from you.",
                can_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_push.can",
                act_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_push",
            },
            {
                index = 2, hotkey = "2",
                label = "Pull", description = "Grab a target and pull them towards you.",
                can_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_pull.can",
                act_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_pull",
            },
        })
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_push_direction_picker",
    kind = "action",
    params = { actor = "creature?", push_direction_incorrect = "any?" },
    run = function(p)
        local u_pos = H.creature_pos(p.actor)
        local r = p.push_direction_incorrect
        if r == nil then
            r = services.targeting.choose_visible_map_square(H.tr("Select direction."), 20)
            if r == nil then
                return false
            end
        end
        local dir = nil
        if u_pos and r then
            dir = services.coords.tripoint_abs_ms(2 * (u_pos.x or 0) - (r.x or 0), 2 * (u_pos.y or 0) - (r.y or 0), u_pos.z or 0)
        end
        if p.actor then
            services.characters.knockback(p.actor, {
                force = math.floor(H.var_num(p.actor, "afs_telekinesis_shove_spell_level", 0)),
                stun = 1,
                dam_mult = 2,
                direction = dir,
            })
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_push_down_checker",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if H.rand_prob(H.var_num(p.actor, "weight_ratio", 0) * 1000, 1000) then
            H.add_effect(p.actor, "downed", 2)
            H.msg(H.tr("You shove your target off their feet."), "good")
            return true
        else
            H.msg(H.tr("You attempt to shove your target but they are too heavy!"), "bad")
            return false
        end
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_pull_checker",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local intel_factor = (H.char_stat(p.target, "intelligence") + 10) / 20
        local power_lv = H.spell_level(p.target, "afs_telekinetic_move_creature")
        local weight_ratio = ((power_lv * 25) * intel_factor + 10) / (H.creature_weight(p.actor) / 1000000)
        local pull_lv = H.clamp_num((weight_ratio - 1) * 2, 0, 30)
        H.set_var(p.actor, "telekinesis_intelligence", intel_factor)
        H.set_var(p.actor, "telekinesis_power_level", power_lv)
        H.set_var(p.actor, "weight_ratio", weight_ratio)
        H.set_var(p.actor, "telekinesis_pull_spell_level", pull_lv)
        if pull_lv >= 1 then
            H.cast_spell(p.target, "afs_telekinetic_force_shove_toward", {
                target = H.creature_pos(p.actor),
                min_level = math.floor(H.var_num(p.actor, "telekinesis_shove_spell_level", 0)),
            })
            H.msg(H.tr("You pull your target towards you."), "good")
        end
        hooks.call("aftershock_exoplanet:esper_psionics.afs_telekinetic_push_down_checker", { actor = p.actor })
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_push_checker",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local intel_factor = (H.char_stat(p.target, "intelligence") + 10) / 20
        local power_lv = H.spell_level(p.target, "afs_telekinetic_move_creature")
        local weight_ratio = ((power_lv * 25) * intel_factor + 10) / (H.creature_weight(p.actor) / 1000000)
        local shove_lv = H.clamp_num((weight_ratio - 1) * 2, 0, 30)
        H.set_var(p.actor, "telekinesis_intelligence", intel_factor)
        H.set_var(p.actor, "telekinesis_power_level", power_lv)
        H.set_var(p.actor, "weight_ratio", weight_ratio)
        H.set_var(p.actor, "afs_telekinesis_shove_spell_level", shove_lv)
        if shove_lv < 1 then
            hooks.call("aftershock_exoplanet:esper_psionics.afs_telekinetic_push_down_checker", { actor = p.actor })
        elseif H.is_avatar(p.target) then
            H.msg(H.tr("You hurl your target."), "good")
            hooks.call("aftershock_exoplanet:esper_psionics.afs_telekinetic_push_direction_picker", { actor = p.actor })
        else
            H.cast_spell(p.target, "afs_telekinetic_force_shove_away", {
                target = H.creature_pos(p.actor),
                min_level = math.floor(H.var_num(p.actor, "telekinesis_shove_spell_level", 0)),
            })
            hooks.call("aftershock_exoplanet:esper_psionics.afs_telekinetic_push_down_checker", { actor = p.actor })
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_telekin_wave_targets",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    when = function(p)
        return p.actor ~= nil
    end,
    run = function(p)
        if p.actor == nil then
            return false
        end
        local caster_pos = H.creature_pos(p.target)
        local power_lv = H.spell_level(p.target, "afs_telekinetic_wave")
        local intel_factor = (H.char_stat(p.target, "intelligence") + 10) / 20
        local weight_ratio_base = 55
        local weight_ratio = (((power_lv * weight_ratio_base) * intel_factor) + (weight_ratio_base / 2))
            / (H.creature_weight(p.actor) / 1000000)
        local shove_lv = H.clamp_num((weight_ratio - 1) * 2, 0, 30)
        H.set_var(p.actor, "telekinesis_power_level", power_lv)
        H.set_var(p.actor, "telekinesis_intelligence", intel_factor)
        H.set_var(p.actor, "telekinesis_weight_ratio", weight_ratio_base)
        H.set_var(p.actor, "weight_ratio", weight_ratio)
        H.set_var(p.actor, "telekinesis_shove_spell_level", shove_lv)
        if H.rand_prob(weight_ratio * 1000, 1000) then
            H.add_effect(p.actor, "downed", 2)
        end
        services.characters.knockback(p.actor, {
            force = math.floor(shove_lv),
            stun = 2,
            dam_mult = math.floor(1 + (shove_lv * 0.4)),
            direction = caster_pos,
        })
        return true
    end,
}
