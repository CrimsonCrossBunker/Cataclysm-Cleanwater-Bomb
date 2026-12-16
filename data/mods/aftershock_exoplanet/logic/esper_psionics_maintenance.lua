--- Esper psionics maintenance, concentration, consequences, and adverse-event hooks.
local ccb = require("ccb")
local services = ccb.services
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")
local M = require("logic.shared.esper_maintenance")

local function has_any_maintained_power(actor)
    for _, eff in ipairs(M.MAINTAINED_LIST_EFFECTS) do
        if H.has_effect(actor, eff) then
            return true
        end
    end
    return false
end

local function matches_school(actor, school)
    return H.has_trait(actor, "ESPER") and M.ESPER_SCHOOLS[school] == true
end

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.esper_maintained_powers_list",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return has_any_maintained_power(p.actor)
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.esper_trait_and_school_list",
    kind = "query",
    params = { actor = "creature?", school = "any?" },
    run = function(p)
        return matches_school(p.actor, p.school)
    end,
}

local function can_concentration_cost_focus(p)
    return H.char_vitamin(p.actor, "vitamin_afs_maintained_powers") > 0
        and H.char_val_extra(p.actor, "focus") >= 15
end

local function can_train_master_concentration(p)
    return not H.has_proficiency(p.actor, "prof_concentration_master")
        and H.char_vitamin(p.actor, "vitamin_afs_maintained_powers") > 0
end

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_concentration_costs_focus",
    kind = "action",
    params = { actor = "creature?" },
    when = can_concentration_cost_focus,
    run = function(p)
        if not can_concentration_cost_focus(p) then
            return false
        end
        H.set_char_val_extra(p.actor, "focus", 1, "-=")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_concentration_success_proficiency_master",
    kind = "action",
    params = { actor = "creature?" },
    when = can_train_master_concentration,
    run = function(p)
        if not can_train_master_concentration(p) then
            return false
        end
        local amt = (services.random.native_int(0, 4) / 96)
            * (services.gameplay.options.get_number("PROFICIENCY_TRAINING_SPEED") or 0)
        H.add_proficiency_progress(p.actor, "prof_concentration_master", amt, "percent", false, "+=")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_concentration_success_proficiency_int",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if not H.has_proficiency(p.actor, "prof_concentration_intermediate")
            and H.char_vitamin(p.actor, "vitamin_afs_maintained_powers") > 0
        then
            local amt = (services.random.native_int(0, 4) / 48)
                * (services.gameplay.options.get_number("PROFICIENCY_TRAINING_SPEED") or 0)
            H.add_proficiency_progress(p.actor, "prof_concentration_intermediate", amt, "percent", false, "+=")
            return true
        else
            hooks.call("aftershock_exoplanet:esper_psionics.afs_concentration_success_proficiency_master", { actor = p.actor })
            return false
        end
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_concentration_success_proficiency",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if not H.has_proficiency(p.actor, "prof_concentration_basic")
            and H.char_vitamin(p.actor, "vitamin_afs_maintained_powers") > 0
        then
            local amt = (services.random.native_int(0, 4) / 24)
                * (services.gameplay.options.get_number("PROFICIENCY_TRAINING_SPEED") or 0)
            H.add_proficiency_progress(p.actor, "prof_concentration_basic", amt, "percent", false, "+=")
            return true
        else
            hooks.call("aftershock_exoplanet:esper_psionics.afs_concentration_success_proficiency_int", { actor = p.actor })
            return false
        end
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_concentration_vs_limit_calculations",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if H.char_vitamin(p.actor, "vitamin_afs_maintained_powers") > M.concentration_limit(p.actor) then
            H.msg(H.tr("It's taking you a lot of concentration to maintain your powers.  You're not sure you'll be able to do it for very long."), "bad")
            H.add_effect(p.actor, "effect_afs_psi_intense_concentration", -1)
            return true
        else
            if H.has_effect(p.actor, "effect_afs_psi_intense_concentration") then
                H.msg(H.tr("As you stop concentrating, your mind clears a bit.  It's easier to think now."), "good")
                H.remove_effect(p.actor, "effect_afs_psi_intense_concentration")
            end
            return false
        end
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_power_maintenance_minus_one",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        M.adjust_maintained_powers(p.actor, -1)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_power_maintenance_plus_one",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        M.adjust_maintained_powers(p.actor, 1)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_psi_maintenance_makes_you_weary",
    kind = "action",
    params = { actor = "creature?", difficulty = "number?" },
    run = function(p)
        local weariness = M.weariness_cost(p.difficulty or 0)
        H.adjust_calories(p.actor, weariness, "-=", false)
        H.adjust_calories(p.actor, weariness, "+=", H.global_num("true", 0) ~= 0)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_power_maintenance_concentration_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local maint = H.char_vitamin(p.actor, "vitamin_afs_maintained_powers")
        local limit = M.concentration_limit(p.actor)
        local fail_chance = ((maint / math.max(limit, 1)) * 5) + (H.clamp_num(limit, -20, 0) * -10)
        if maint >= limit and H.rand_prob(fail_chance, 100) then
            H.msg(H.tr("Your concentration breaks!"), "bad")
            hooks.call("aftershock_exoplanet:esper_psionics.afs_end_psi_powers_maintained", { actor = p.actor })
            local sg = H.safe_id("skill", "metaphysics")
            if p.actor and sg then
                local sr = services.skills.get(p.actor, sg)
                local cur_raw = (sr.ok and sr.value and sr.value.practical_exercise_raw) or 0
                local add_raw = (35 * H.var_num(p.actor, "latest_channeled_power_difficulty", 0))
                    * (services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0)
                services.skills.set(p.actor, sg, { exercise_raw = math.floor(cur_raw + add_raw) })
            end
            return true
        else
            hooks.call("aftershock_exoplanet:esper_psionics.afs_concentration_success_proficiency", { actor = p.actor })
            hooks.call("aftershock_exoplanet:esper_psionics.afs_psi_skill_increase_on_use_finalize", { actor = p.actor })
            hooks.call("aftershock_exoplanet:esper_psionics.afs_concentration_costs_focus", { actor = p.actor })
            hooks.call("aftershock_exoplanet:esper_psionics.afs_psi_maintenance_makes_you_weary", { actor = p.actor })
            hooks.call("aftershock_exoplanet:esper_psionics.afs_concentration_vs_limit_calculations", { actor = p.actor })
            return false
        end
    end,
}

-- Channeling counters, weariness, focus cost, and adverse events

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_consequences_value_decreaser",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = p.actor or services.characters.avatar()
        if H.var_num(actor, "esper_repeated_channeling_value", 0) > 0 then
            H.adjust_var_num(actor, "esper_repeated_channeling_value", -1, "+=")
            return true
        else
            H.set_var(actor, "esper_repeated_channeling_value", 0)
            return false
        end
    end,
}

hooks.every {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_consequences_value_decreaser",
    scope = "world",
    interval = function(_)
        return math.max(1, H.rand_int(3, 30))
    end,
    start_key = "eoc_glob_started:EOC_AFS_ESPER_CONSEQUENCES_VALUE_DECREASER",
    deact_key = "eoc_deact:EOC_AFS_ESPER_CONSEQUENCES_VALUE_DECREASER",
}

local function can_increase_consequences_value(p)
    return H.var_num(p.actor, "esper_repeated_channeling_value", 0) < 20
end

local function matches_esper_school(p)
    return matches_school(p.actor, p.school)
end

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_consequences_value_increaser_2",
    kind = "action",
    params = { actor = "creature?" },
    when = can_increase_consequences_value,
    run = function(p)
        if not can_increase_consequences_value(p) then
            return false
        end
        H.adjust_var_num(p.actor, "esper_repeated_channeling_value", H.rand_float(1, 5), "+=")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_consequences_value_increaser",
    kind = "action",
    params = { actor = "creature?", school = "any?" },
    when = matches_esper_school,
    run = function(p)
        if not matches_esper_school(p) then
            return false
        end
        return hooks.call("aftershock_exoplanet:esper_psionics.afs_esper_consequences_value_increaser_2", { actor = p.actor })
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_repeated_channeling_value_decreaser",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = p.actor or services.characters.avatar()
        if H.var_num(actor, "afs_psi_repeated_channeling_value", 0) > 0 then
            H.adjust_var_num(actor, "afs_psi_repeated_channeling_value", -1, "+=")
            return true
        else
            H.set_var(actor, "afs_psi_repeated_channeling_value", 0)
            return false
        end
    end,
}

hooks.every {
    id = "aftershock_exoplanet:esper_psionics.afs_repeated_channeling_value_decreaser",
    scope = "world",
    interval = function(_)
        return math.max(1, H.rand_int(3, 15))
    end,
    start_key = "eoc_glob_started:EOC_AFS_REPEATED_CHANNELING_VALUE_DECREASER",
    deact_key = "eoc_deact:EOC_AFS_REPEATED_CHANNELING_VALUE_DECREASER",
}

local function can_increase_repeated_channeling(p)
    return H.var_num(p.actor, "afs_psi_repeated_channeling_value", 0) < 25
end

local function can_channel_cost_focus(p)
    return matches_school(p.actor, p.school) and H.char_val_extra(p.actor, "focus") >= 15
end

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_repeated_channeling_value_increaser_2",
    kind = "action",
    params = { actor = "creature?" },
    when = can_increase_repeated_channeling,
    run = function(p)
        if not can_increase_repeated_channeling(p) then
            return false
        end
        H.adjust_var_num(p.actor, "afs_psi_repeated_channeling_value", H.rand_float(1, 2.4), "+=")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_repeated_channeling_value_increaser",
    kind = "action",
    params = { actor = "creature?", school = "any?" },
    when = matches_esper_school,
    run = function(p)
        if not matches_esper_school(p) then
            return false
        end
        return hooks.call("aftershock_exoplanet:esper_psionics.afs_repeated_channeling_value_increaser_2", { actor = p.actor })
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_channel_costs_focus",
    kind = "action",
    params = { actor = "creature?", school = "any?" },
    when = can_channel_cost_focus,
    run = function(p)
        if not can_channel_cost_focus(p) then
            return false
        end
        H.set_char_val_extra(p.actor, "focus", 1, "-=")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_psi_makes_you_weary",
    kind = "action",
    params = { actor = "creature?", difficulty = "number?", school = "any?" },
    when = matches_esper_school,
    run = function(p)
        if not matches_esper_school(p) then
            return false
        end
        local weariness = M.weariness_cost(p.difficulty or 0)
        H.adjust_calories(p.actor, weariness, "-=", false)
        H.adjust_calories(p.actor, weariness, "+=", H.global_num("true", 0) ~= 0)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_psionics_adverse_event_headache",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if M.adverse_event_roll(p.actor) then
            H.msg(H.tr("As you unleash your powers, your head begins to throb."), "bad")
            H.add_effect(p.actor, "effect_afs_esper_headache", H.rand_float(900, 3600))
            return true
        end
        return false
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_psionics_adverse_event_health_penalty",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if M.adverse_event_roll(p.actor) then
            H.msg(H.tr("As you unleash your powers, you feel enervated."), "bad")
            H.set_char_health(p.actor, 10 + services.random.native_int(0, 25), "-=")
            return true
        end
        return false
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_psionics_adverse_event_nosebleed",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if M.adverse_event_roll(p.actor) then
            H.msg(H.tr("As you unleash your powers, blood drips from your nose."), "bad")
            H.add_effect(p.actor, "bleed", 300, "head", 1)
            H.set_char_hp(p.actor, "head", 1, "-=")
            return true
        end
        return false
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_psionics_adverse_events",
    kind = "action",
    params = { actor = "creature?", difficulty = "number?", school = "any?" },
    when = matches_esper_school,
    run = function(p)
        if not matches_esper_school(p) then
            return false
        end
        H.set_var(p.actor, "latest_channeled_power_difficulty", p.difficulty or 0)
        local outcomes = {
            "aftershock_exoplanet:esper_psionics.afs_psionics_adverse_event_nosebleed",
            "aftershock_exoplanet:esper_psionics.afs_psionics_adverse_event_headache",
            "aftershock_exoplanet:esper_psionics.afs_psionics_adverse_event_health_penalty",
        }
        hooks.call(outcomes[H.rand_int(1, #outcomes)], { actor = p.actor })
        return true
    end,
}

-- Maintained power termination and interruption handlers

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_end_psi_powers_maintained",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    run = function(p)
        for _, spec in ipairs(M.MAINTAINED_POWERS) do
            if not spec.exclude_from_end_all then
                hooks.call(spec.remove_id, { actor = p.actor })
            end
        end
        H.adjust_vitamin(p.actor, "vitamin_afs_maintained_powers", 0, "=")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_broken_limb_ends_powers",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return hooks.call("aftershock_exoplanet:esper_psionics.afs_end_psi_powers_maintained", { actor = p.actor })
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_dazed_ends_powers_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local score = services.random.native_int(1, 12)
            + (H.char_stat(p.actor, "intelligence") / 2)
            + H.skill_level(p.actor, "metaphysics")
            + (H.has_proficiency(p.actor, "prof_concentration_basic") and 1 or 0)
            + (H.has_proficiency(p.actor, "prof_concentration_intermediate") and 2 or 0)
            + (H.has_proficiency(p.actor, "prof_concentration_master") and 3 or 0)
        if score > 20 then
            return true
        else
            H.msg(H.tr("Your head is swimming.  You can no longer maintain your powers!"), "bad")
            hooks.call("aftershock_exoplanet:esper_psionics.afs_end_psi_powers_maintained", { actor = p.actor })
            return false
        end
    end,
}

local function should_daze_end_powers(p)
    return (p.effect == "dazed" or p.effect == "downed") and has_any_maintained_power(p.actor)
end

local function has_old_esper_effects(p)
    return H.has_effect(p.actor, "effect_telepath_sense_minds")
        or H.has_effect(p.actor, "effect_telepathic_suggestion")
        or H.has_effect(p.actor, "effect_telepathic_psi_armor")
end

local function is_sleep_end_effect(p)
    return p.effect == "sleep" or p.effect == "lying_down"
end

local function should_stun_end_powers(p)
    return (p.effect == "stunned" or p.effect == "psi_stunned") and has_any_maintained_power(p.actor)
end

local function should_weariness_end_powers(p)
    return (p.effect == "weary_7" or p.effect == "weary_8")
        and has_any_maintained_power(p.actor)
        and not H.has_proficiency(p.actor, "prof_concentration_master")
end

local function is_winded_end_effect(p)
    return p.effect == "winded"
end

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_dazed_ends_powers",
    kind = "action",
    params = { actor = "creature?", effect = "any?" },
    when = should_daze_end_powers,
    run = function(p)
        if not should_daze_end_powers(p) then
            return false
        end
        return hooks.call("aftershock_exoplanet:esper_psionics.afs_esper_dazed_ends_powers_2", { actor = p.actor })
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_old_effects_removal",
    kind = "action",
    params = { actor = "creature?" },
    when = has_old_esper_effects,
    run = function(p)
        if not has_old_esper_effects(p) then
            return false
        end
        H.remove_effect(p.actor, "effect_telepath_sense_minds")
        H.remove_effect(p.actor, "effect_telepathic_suggestion")
        H.remove_effect(p.actor, "effect_telepathic_psi_armor")
        hooks.call("aftershock_exoplanet:esper_psionics.afs_end_psi_powers_maintained", { actor = p.actor })
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_sleep_ends_powers",
    kind = "action",
    params = { actor = "creature?", effect = "any?" },
    when = is_sleep_end_effect,
    run = function(p)
        if not is_sleep_end_effect(p) then
            return false
        end
        return hooks.call("aftershock_exoplanet:esper_psionics.afs_end_psi_powers_maintained", { actor = p.actor })
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_stunned_ends_powers",
    kind = "action",
    params = { actor = "creature?", effect = "any?" },
    when = should_stun_end_powers,
    run = function(p)
        if not should_stun_end_powers(p) then
            return false
        end
        H.msg(H.tr("As your head rings and your mind reels, you lose control of your powers!"), "bad")
        return hooks.call("aftershock_exoplanet:esper_psionics.afs_end_psi_powers_maintained", { actor = p.actor })
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_weariness_ends_powers",
    kind = "action",
    params = { actor = "creature?", effect = "any?" },
    when = should_weariness_end_powers,
    run = function(p)
        if not should_weariness_end_powers(p) then
            return false
        end
        H.msg(H.tr("You are almost too tired to think, and can't concentrate on maintaining your powers"), "bad")
        return hooks.call("aftershock_exoplanet:esper_psionics.afs_end_psi_powers_maintained", { actor = p.actor })
    end,
}

hooks.define {
    id = "aftershock_exoplanet:esper_psionics.afs_esper_winded_ends_powers",
    kind = "action",
    params = { actor = "creature?", effect = "any?" },
    when = is_winded_end_effect,
    run = function(p)
        if not is_winded_end_effect(p) then
            return false
        end
        return hooks.call("aftershock_exoplanet:esper_psionics.afs_end_psi_powers_maintained", { actor = p.actor })
    end,
}

-- Data-driven remove, maintenance, and initiate hooks for all 12 toggleable powers

for _, spec in ipairs(M.MAINTAINED_POWERS) do
    local function has_maintained_effect(p)
        return H.has_effect(p.actor, spec.effect)
    end

    hooks.define {
        id = spec.remove_id,
        kind = "action",
        params = { actor = "creature?" },
        when = has_maintained_effect,
        run = function(p)
            if not has_maintained_effect(p) then
                return false
            end
            for _, item_id in ipairs(spec.remove_items or {}) do
                H.remove_item(p.actor, item_id)
            end
            if not spec.use_begin_helper then
                M.adjust_maintained_powers(p.actor, -1)
            end
            H.remove_effect(p.actor, spec.effect)
            for _, extra_eff in ipairs(spec.extra_remove_effects or {}) do
                H.remove_effect(p.actor, extra_eff)
            end
            for _, trait_id in ipairs(spec.remove_traits or {}) do
                H.lose_trait(p.actor, trait_id)
            end
            if spec.use_begin_helper then
                M.adjust_maintained_powers(p.actor, -1)
            end
            return true
        end,
    }

    hooks.define {
        id = spec.maint_id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            if H.has_effect(p.actor, spec.effect) then
                if spec.use_begin_helper then
                    M.begin_maintenance_tick(p.actor, spec.spell)
                    hooks.call("aftershock_exoplanet:esper_psionics.afs_power_maintenance_concentration_check", { actor = p.actor })
                else
                    H.set_var(p.actor, "latest_channeled_power_difficulty", H.spell_difficulty(p.actor, spec.spell, false))
                    hooks.call("aftershock_exoplanet:esper_psionics.afs_power_maintenance_concentration_check", { actor = p.actor })
                    H.adjust_spell_exp(p.actor, spec.spell, M.maintenance_exp_gain(p.actor), "+=")
                end
                hooks.schedule(M.maintained_delay(p.actor, spec), spec.maint_id, {}, {
                    scope = "character",
                    actor = p.actor,
                })
                return true
            else
                return false
            end
        end,
    }

    hooks.define {
        id = spec.init_id,
        kind = "action",
        params = { actor = "creature?", spell_level = "number?", target = "creature?" },
        run = function(p)
            if not H.has_effect(p.actor, spec.effect) then
                H.msg(H.tr(spec.init_msg), "good")
                M.adjust_maintained_powers(p.actor, spec.budget_delta_on_init)
                for _, rem_id in ipairs(spec.exclusive_removals or {}) do
                    hooks.call(rem_id, { actor = p.actor })
                end
                if spec.on_initiate then
                    spec.on_initiate(p.actor)
                end
                H.add_effect(p.actor, spec.effect, -1)
                hooks.schedule(M.maintained_delay(p.actor, spec), spec.maint_id, {}, {
                    scope = "character",
                    actor = p.actor,
                })
                return true
            else
                hooks.call(spec.remove_id, { actor = p.actor })
                return false
            end
        end,
    }
end
