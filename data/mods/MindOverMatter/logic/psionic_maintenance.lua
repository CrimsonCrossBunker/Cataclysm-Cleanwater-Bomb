-- Psionic maintenance, concentration checks, calorie drain, and power cancellation.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local menus = require("logic.shared.menus")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local CONCENTRATION_DEACT_KEY = "eoc_deact:EOC_CONCENTRATION_LIMIT_INSTANT_UPDATER"
local PSYSHIELD_DEACT_KEY = "eoc_deact:EOC_PSYSHIELD_PARTIAL_EFFECT_GRANTER"

local NONCOMBAT_COMBAT_CANCEL_EFFECTS = {
    "effect_biokin_metabolism_enhance",
    "effect_clair_speed_reader",
    "effect_clair_see_auras",
    "effect_clair_craft_bonus",
    "effect_clair_perfect_shot",
    "effect_photokin_light_local",
    "effect_pyrokinetic_fire_tool",
    "effect_telekinetic_strength",
    "effect_telekinetic_levitation",
    "effect_telepathic_learning_bonus",
}

local NONCOMBAT_COMBAT_CANCEL_ITEMS = {
    "pyrokinetic_torch_weld",
}
for i = 1, 20 do
    NONCOMBAT_COMBAT_CANCEL_ITEMS[#NONCOMBAT_COMBAT_CANCEL_ITEMS + 1] = "telekin_lifting_jack_" .. i
end

local BANNED_CONCENTRATION_EFFECTS = {
    "winded", "weed_high", "high", "datura", "hallu", "nausea", "meth",
}

local CONCENTRATION_TRIGGER_EFFECTS = {
    winded = true,
    nausea = true,
    asthma = true,
    datura = true,
    onfire = true,
    staggered_character = true,
    venom_dmg = true,
    venom_pain = true,
    boomered = true,
    taint = true,
    visuals = true,
    hallu = true,
    formication = true,
    meth = true,
    weed_high = true,
    high = true,
    drunk = true,
    zapped = true,
    effect_psi_reduced_breathing = true,
    effect_psi_null = true,
    effect_psi_null_unbound = true,
    dazed = true,
    psi_dazed = true,
    psi_dazed_zap = true,
    downed = true,
}

local function has_noncombat_cancelled_powers(actor)
    if not actor then
        return false
    end
    for i = 1, #NONCOMBAT_COMBAT_CANCEL_EFFECTS do
        if helpers.has_effect(actor, NONCOMBAT_COMBAT_CANCEL_EFFECTS[i]) then
            return true
        end
    end
    for i = 1, #NONCOMBAT_COMBAT_CANCEL_ITEMS do
        if helpers.has_item(actor, NONCOMBAT_COMBAT_CANCEL_ITEMS[i]) then
            return true
        end
    end
    return false
end

hooks.define({
    id = "mom:psionic_maintenance.list_of_powers_cancelled_by_combat",
    kind = "query",
    params = { target = "creature?", actor = "creature?" },
    run = function(p)
        local target = (p and p.target) or helpers.resolve_actor(p, false)
        return has_noncombat_cancelled_powers(target)
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.banned_effects_to_practice_concentration",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.vitamin(actor, "BAC") > 1000 then
            return true
        end
        for i = 1, #BANNED_CONCENTRATION_EFFECTS do
            if helpers.has_effect(actor, BANNED_CONCENTRATION_EFFECTS[i]) then
                return true
            end
        end
        local flag_gid = helpers.safe_id("json_flag", "EFFECT_ONFIRE")
        if actor and flag_gid then
            local fr = services.creatures.has_flag(actor, flag_gid)
            if fr.ok and fr.value == true then
                return true
            end
        end
        return false
    end,
})

local function update_concentration_intensity(actor, limit)
    local maintained = helpers.vitamin(actor, "vitamin_maintained_powers")
    local calc = limit or psionics.concentration_calculations(actor)
    if maintained > calc and maintained >= 1 then
        if not helpers.has_effect(actor, "effect_psi_intense_concentration") then
            helpers.msg("It's taking you a lot of concentration to maintain your powers.  You're not sure you'll be able to do it for very long.", "bad", actor)
            helpers.add_effect(actor, "effect_psi_intense_concentration", -1)
        end
        return true
    end
    if helpers.has_effect(actor, "effect_psi_intense_concentration") then
        helpers.msg("The pressure on your mind lightens.  It's easier to concentrate now.", "good", actor)
        helpers.remove_effect(actor, "effect_psi_intense_concentration")
    end
    return false
end

hooks.define({
    id = "mom:psionic_maintenance.concentration_vs_limit_calculations",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return update_concentration_intensity(helpers.resolve_actor(p))
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.concentration_limit_instant_updater",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_any_trait(actor, psionics.ALL_SCHOOL_TRAITS) then
            if actor then
                services.variables.set(actor, CONCENTRATION_DEACT_KEY, 1)
            end
            return false
        end
        local maintained = helpers.vitamin(actor, "vitamin_maintained_powers")
        if maintained < 1 then
            return false
        end
        local limit = psionics.concentration_calculations(actor)
        helpers.msg(
            "You are concentrating on <context_val:debug_maintained_powers> / <context_val:debug_concentration_calculations> powers (current/limit).",
            "debug",
            actor,
            nil,
            { debug_maintained_powers = maintained, debug_concentration_calculations = limit }
        )
        update_concentration_intensity(actor, limit)
        return true
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.power_maintenance_plus_one",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.adjust_vitamin(actor, "vitamin_maintained_powers", 1, "+=")
        update_concentration_intensity(actor)
        return true
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.power_maintenance_minus_one",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.adjust_vitamin(actor, "vitamin_maintained_powers", 1, "-=")
        update_concentration_intensity(actor)
        return true
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.concentration_failure_reduce_focus",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.vitamin(actor, "vitamin_maintained_powers") > 0 and helpers.char_val_extra(actor, "focus") >= 20 then
            helpers.set_char_val_extra(actor, "focus", 5, "-=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.concentration_success_reduce_focus",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.vitamin(actor, "vitamin_maintained_powers") > 0 and helpers.char_val_extra(actor, "focus") >= 15 then
            helpers.set_char_val_extra(actor, "focus", 1, "-=")
            return true
        end
        return false
    end,
})

local function train_concentration_tier(actor, prof_id, divisor, next_hook)
    if not helpers.has_proficiency(actor, prof_id)
       and not hooks.query("mom:psionic_maintenance.banned_effects_to_practice_concentration", { actor = actor })
       and helpers.vitamin(actor, "vitamin_maintained_powers") > 0 then
        local speed = services.gameplay.options.get_number("PROFICIENCY_TRAINING_SPEED") or 0
        helpers.add_proficiency_progress(actor, prof_id, (helpers.rand_int(0, 4) / divisor) * speed, "percent", false, "+=")
        return true
    end
    if next_hook then
        hooks.call(next_hook, { actor = actor })
    end
    return false
end

hooks.define({
    id = "mom:psionic_maintenance.concentration_success_proficiency",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return train_concentration_tier(helpers.resolve_actor(p), "prof_concentration_basic", 24, "mom:psionic_maintenance.concentration_success_proficiency_int")
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.concentration_success_proficiency_int",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return train_concentration_tier(helpers.resolve_actor(p), "prof_concentration_intermediate", 48, "mom:psionic_maintenance.concentration_success_proficiency_master")
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.concentration_success_proficiency_master",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return train_concentration_tier(helpers.resolve_actor(p), "prof_concentration_master", 96, nil)
    end,
})

local function stop_all_maintained(actor)
    for i = 1, #psionics.MAINTAINED_POWERS do
        local entry = psionics.MAINTAINED_POWERS[i]
        if helpers.has_effect(actor, entry.effect) then
            hooks.call(entry.hook, { actor = actor })
        end
    end
    helpers.adjust_vitamin(actor, "vitamin_maintained_powers", 0, "=")
    helpers.remove_effect(actor, "effect_psi_intense_concentration")
end

hooks.define({
    id = "mom:psionic_maintenance.end_psi_powers_maintained",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        stop_all_maintained(helpers.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.end_psi_powers",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        stop_all_maintained(actor)
        for i = 1, #psionics.EXTRA_END_EFFECTS do
            helpers.remove_effect(actor, psionics.EXTRA_END_EFFECTS[i])
        end
        helpers.remove_item(actor, "clair_sense_rad_item")
        return true
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.end_psi_powers_specific",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local choices = {}
        for i = 1, #psionics.MAINTAINED_POWERS do
            local entry = psionics.MAINTAINED_POWERS[i]
            choices[#choices + 1] = {
                label = entry.label,
                when = function(a)
                    return helpers.has_effect(a, entry.effect)
                end,
                run = entry.hook,
            }
        end
        choices[#choices + 1] = {
            label = "cancel",
            run = "mom:pyrokinesis.no_effect",
        }
        menus.choose(actor, {
            title = "Stop concentrating on which power?",
            allow_cancel = true,
            choices = choices,
        })
        return true
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.power_toggle_remove_effects",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for i = 1, #psionics.MAINTAINED_POWERS do
            local entry = psionics.MAINTAINED_POWERS[i]
            if entry.noncombat and helpers.has_effect(actor, entry.effect) then
                hooks.call(entry.hook, { actor = actor })
            end
        end
        helpers.remove_effect(actor, "telepathic_ignorance_self")
        helpers.remove_effect(actor, "effect_clair_perfect_shot")
        return true
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.power_maintenance_concentration_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local maintained = helpers.vitamin(actor, "vitamin_maintained_powers")
        local limit = psionics.concentration_calculations(actor)
        local fail_chance = ((maintained / math.max(limit, 1)) * 5) + (helpers.clamp(limit, -20, 0) * -10)
        if maintained >= limit and maintained >= 1 and helpers.prob(fail_chance, 100) then
            helpers.msg("Your concentration breaks!", "bad", actor)
            hooks.call("mom:psionic_maintenance.end_psi_powers_maintained", { actor = actor })
            hooks.call("mom:psionic_maintenance.concentration_failure_reduce_focus", { actor = actor })
            if actor then
                services.activities.cancel(actor)
            end
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", (helpers.rand_float(3, 8) * maintained) / limit, "+=")
            local meta_id = helpers.safe_id("skill", "metaphysics")
            if actor and meta_id then
                local train = services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0
                local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
                services.skills.set(actor, meta_id, {
                    exercise_raw = math.floor(helpers.skill_exp(actor, "metaphysics", true) + (15 * diff * train)),
                })
            end
            hooks.call("mom:nether_attunement.concentration_check_for_nether_attunement_backlash", { actor = actor })
            return true
        end
        hooks.call("mom:psionic_maintenance.concentration_success_proficiency", { actor = actor })
        hooks.call("mom:nether_attunement.concentration_in_nether_areas_attunement", { actor = actor })
        hooks.call("mom:nether_attunement.feedback_check_concentration", { actor = actor })
        hooks.call("mom:psionic_maintenance.concentration_success_reduce_focus", { actor = actor })
        hooks.call("mom:nether_attunement.concentration_check_for_nether_attunement_backlash", { actor = actor })
        update_concentration_intensity(actor, limit)
        local meta_id = helpers.safe_id("skill", "metaphysics")
        if actor and meta_id then
            local train = services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0
            local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
            services.skills.set(actor, meta_id, {
                exercise_raw = math.floor(helpers.skill_exp(actor, "metaphysics", true) + (75 * diff * train)),
            })
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.psionics_kcal_cost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
        helpers.adjust_calories(actor, psionics.psionics_kcal_cost(actor, diff), "-=", false)
        return true
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.psi_maintenance_calorie_cost_calculator",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return hooks.call("mom:psionic_maintenance.psionics_kcal_cost", p)
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.psionics_initial_kcal_cost",
    kind = "action",
    params = { actor = "creature?", school = "string?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" }) then
            helpers.set_var(actor, "latest_channeled_power_difficulty", (p and p.difficulty) or 0)
            hooks.call("mom:psionic_maintenance.psionics_kcal_cost", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.psionics_channel_costs_focus",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" })
           and helpers.char_val_extra(actor, "focus") >= 15 then
            helpers.set_char_val_extra(actor, "focus", 1, "-=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.psionics_channel_maintenance_check",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" })
           and helpers.vitamin(actor, "vitamin_maintained_powers") >= psionics.concentration_calculations(actor) then
            hooks.call("mom:psionic_maintenance.power_maintenance_concentration_check", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.psionics_concentration_effect_gain_check",
    kind = "action",
    params = { actor = "creature?", effect = "string?", intensity = "integer?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local eff = p and p.effect or ""
        local inten = (p and p.intensity) or 0
        local matches = CONCENTRATION_TRIGGER_EFFECTS[eff]
            or (eff == "effect_disease_psionic_drain" and (inten == 5 or inten == 11))
        if matches and helpers.vitamin(actor, "vitamin_maintained_powers") >= 1 then
            hooks.call("mom:psionic_maintenance.power_maintenance_concentration_check", { actor = actor })
            return true
        end
        return false
    end,
})

local function make_combat_cancel_action(hook_id)
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        run = function(p)
            local target = p and p.target or nil
            if target and has_noncombat_cancelled_powers(target) then
                hooks.call("mom:psionic_maintenance.power_toggle_remove_effects", { actor = target })
                return true
            end
            return false
        end,
    })
end

make_combat_cancel_action("mom:psionic_maintenance.psi_no_combat_power_character_damage_check_2")
make_combat_cancel_action("mom:psionic_maintenance.psi_no_combat_power_monster_damage_check_2")

local function make_combat_guard_action(hook_id, inner_hook)
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        run = function(p)
            if p and p.target ~= nil then
                hooks.call(inner_hook, { actor = p.actor, target = p.target })
                return true
            end
            return false
        end,
    })
end

make_combat_guard_action("mom:psionic_maintenance.psi_no_combat_power_character_damage_check", "mom:psionic_maintenance.psi_no_combat_power_character_damage_check_2")
make_combat_guard_action("mom:psionic_maintenance.psi_no_combat_power_monster_damage_check", "mom:psionic_maintenance.psi_no_combat_power_monster_damage_check_2")

hooks.define({
    id = "mom:psionic_maintenance.eater_drain_3",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.char_need(actor, "stamina") >= 200 then
            helpers.cast_spell(actor, "eater_drain_stamina", false, nil)
            helpers.msg("For a moment, you feel exhausted.", "bad", actor)
            return true
        end
        helpers.cast_spell(actor, "eater_drain_health", false, nil)
        helpers.msg("You feel your life draining away!", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.eater_drain_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.char_mana(actor, "current") >= 150 then
            helpers.cast_spell(actor, "eater_drain_mana", false, nil)
            helpers.msg("You feel a sudden emptiness.", "bad", actor)
            return true
        end
        hooks.call("mom:psionic_maintenance.eater_drain_3", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.eater_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        if actor ~= nil and helpers.char_snap(actor) ~= nil then
            hooks.call("mom:psionic_maintenance.eater_drain_2", { actor = actor })
            return true
        end
        helpers.cast_spell(actor or helpers.resolve_actor(p), "eater_drain_health", false, nil)
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.null_break_concentration_3",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local num = 5
            - (helpers.has_proficiency(actor, "prof_concentration_basic") and 1 or 0)
            - (helpers.has_proficiency(actor, "prof_concentration_intermediate") and 1 or 0)
            - (helpers.has_proficiency(actor, "prof_concentration_master") and 1 or 0)
        if helpers.prob(num, 5) then
            helpers.msg("An icy dagger seems to stab into your brain.", "bad", actor)
            if actor then
                services.needs.modify_base_pain(actor, math.floor(helpers.rand_int(0, 3) + 1))
            end
            hooks.call("mom:psionic_maintenance.end_psi_powers_maintained", { actor = actor })
            return true
        end
        helpers.msg("Icy fingers crawl across your brain for a moment.", "bad", actor)
        if actor then
            services.needs.modify_base_pain(actor, 1)
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.null_break_concentration_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.vitamin(actor, "vitamin_maintained_powers") >= 1 then
            hooks.call("mom:psionic_maintenance.null_break_concentration_3", { actor = actor })
            return true
        end
        helpers.msg("Icy fingers crawl across your brain for a moment.", "bad", actor)
        if actor then
            services.needs.modify_base_pain(actor, 1)
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.null_break_concentration",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_telepathic_psi_armor")
           and helpers.prob(helpers.spell_level(actor, "telepathic_shield"), 12) then
            helpers.msg("Icy fingers crawl across the surface of your mind, but your powers repel them.", "bad", actor)
            return true
        end
        hooks.call("mom:psionic_maintenance.null_break_concentration_2", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.nether_attention_nightmares",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "psi_nether_attention") and helpers.prob(1, 3) then
            services.messages.add(services.snippets.native_random("psi_nether_attention_nightmares") or "", "bad")
            local mgid = helpers.safe_id("morale", "morale_nightmare")
            if actor and mgid then
                services.morale.add(actor, mgid, helpers.rand_int(-30, -15), -30, {
                    duration = services.time.duration(1, "hour"),
                    decay_start = services.time.duration(30, "minute"),
                })
            end
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 7) + 3, "+=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.nether_effect_check_weariness_extra_calorie_effect",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        if drain >= 70 or helpers.has_trait(actor, "PSI_TORRENTIAL_CHANNELING_active") then
            local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
            local chance = helpers.clamp((drain - 90) * 1.5, 0, 127.5)
                + helpers.clamp((drain - 175) * 3, 0, 375)
                + psionics.nether_attune_difficulty_scaler(diff)
                + 30
                + psionics.nether_attune_torrential_channeling_influence(actor)
            if helpers.prob(chance, 1000) then
                helpers.msg("You feel a wave of bone-deep weariness.", "bad", actor)
                helpers.adjust_calories(actor, helpers.rand_float(drain * 4, drain * 10), "-=", false)
            end
            return true
        end
        hooks.call("mom:nether_attunement.psionics_nether_attunement_consequences", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.perk_phoenix_rising",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        if helpers.has_trait(actor, "perk_phoenix_rising") and drain >= 155 then
            helpers.set_spell_adj(actor, "cost", "", "", "", (drain - 154) * (-0.0069), "=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.psi_extended_channeling",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "PSI_EXTENDED_CHANNELING_active") then
            helpers.set_spell_adj(actor, "casting_time", "", "", "", 4, "=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.psyshield_partial_effect_granter",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_worn_flag(actor, "PSYSHIELD_PARTIAL") then
            helpers.add_effect(actor, "effect_psyshield_protection", 480)
            return true
        end
        helpers.remove_effect(actor, "effect_psyshield_protection")
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.raise_attunement_above_threshold_checker_maintenance",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
        local conduit = helpers.var_num(actor, "nether_conduit_repeated_channeling_value")
        local maintained = helpers.vitamin(actor, "vitamin_maintained_powers")
        if helpers.prob((diff * diff) + conduit + (maintained * 3), 100) then
            hooks.call("mom:psionic_maintenance.raise_attunement_above_threshold_maintenance", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.raise_attunement_above_threshold_maintenance",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("As you concentrate on your powers, you feel a strange tingling sensation.", "mixed", actor)
        local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
        local maintained = helpers.vitamin(actor, "vitamin_maintained_powers")
        if helpers.has_effect(actor, "effect_noetic_resilience") or helpers.has_trait(actor, "PSI_EXTENDED_CHANNELING_active") then
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, helpers.round_half_away(diff / 2)) + helpers.rand_int(0, maintained), "+=")
            return true
        end
        local scale = helpers.var_num(actor, "nether_attunement_power_scaling")
        helpers.adjust_vitamin(actor, "vitamin_psionic_drain", (helpers.rand_int(0, helpers.round_half_away(diff)) * scale) + helpers.rand_int(0, maintained), "+=")
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.raise_attunement_below_threshold_checker_maintenance",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
        local conduit = helpers.var_num(actor, "nether_conduit_repeated_channeling_value")
        local maintained = helpers.vitamin(actor, "vitamin_maintained_powers")
        if helpers.prob((diff * diff) + (conduit / 3) + (maintained * 3), 100) then
            hooks.call("mom:psionic_maintenance.raise_attunement_below_threshold_maintenance", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:psionic_maintenance.raise_attunement_below_threshold_maintenance",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("As you concentrate on your powers, you feel a strange tingling sensation.", "mixed", actor)
        local maintained = helpers.vitamin(actor, "vitamin_maintained_powers")
        if helpers.has_effect(actor, "effect_noetic_resilience") or helpers.has_trait(actor, "PSI_EXTENDED_CHANNELING_active") then
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 1) + (helpers.rand_int(0, maintained) / 2), "+=")
            return true
        end
        helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 3) + (helpers.rand_int(0, maintained) / 2), "+=")
        return false
    end,
})

return {
    CONCENTRATION_DEACT_KEY = CONCENTRATION_DEACT_KEY,
    PSYSHIELD_DEACT_KEY = PSYSHIELD_DEACT_KEY,
}
